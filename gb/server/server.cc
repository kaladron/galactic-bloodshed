// SPDX-License-Identifier: Apache-2.0

/// \file server.cc
/// \brief Server service implementation.

module;

#include <csignal>

module server;

import asio;
import auth;
import commands;
import gb.entities;
import gb.log;
import gb.presentation.session;
import gb.services;
import gb.turn;
import notification;
import session;
import std;

namespace {

std::string format_scope_context(const GameObj& g) {
  switch (g.level()) {
    case ScopeLevel::LEVEL_UNIV:
      return "scope=UNIV";
    case ScopeLevel::LEVEL_STAR:
      return std::format("scope=STAR(snum={})", g.snum());
    case ScopeLevel::LEVEL_PLAN:
      return std::format("scope=PLAN(snum={},pnum={})", g.snum(), g.pnum());
    case ScopeLevel::LEVEL_SHIP:
      break;
  }
  return std::format("scope=SHIP(snum={},pnum={},shipno={})", g.snum(),
                     g.pnum(), g.shipno());
}

std::string_view turn_phase_name(const ServerState* state) noexcept {
  if (!state) return "turn";
  return state->has_remaining_segments() ? "segment" : "update";
}

// Record authenticated, non-blank commands matching the active policy,
// including commands executed while a Deity is emulating another empire.
void maybe_log_player_command(const CommandLogPolicy& policy, const GameObj& g,
                              std::string_view comm) {
  if (!GB::commands::ArgCursor{comm}.peek()) return;
  const auto origin = g.emulated_deity();
  const bool log_active = policy.matches(g.player());
  const bool log_origin = origin.has_value() && policy.matches(origin->player);
  if (!log_active && !log_origin) return;
  if (origin.has_value()) {
    GB::log::info("CMD [{},{}] emulated_by=[{},{}] {} {}", g.player(),
                  g.governor(), origin->player, origin->governor,
                  format_scope_context(g), comm);
    return;
  }
  GB::log::info("CMD [{},{}] {} {}", g.player(), g.governor(),
                format_scope_context(g), comm);
}

// Keeps reaping deferred across a session-iteration pass, restoring the prior
// state even if a command unwinds via an exception.
class ReapDeferGuard {
public:
  explicit ReapDeferGuard(bool& flag) noexcept
      : flag_(flag), previous_(std::exchange(flag, true)) {}
  ~ReapDeferGuard() noexcept {
    flag_ = previous_;
  }
  ReapDeferGuard(const ReapDeferGuard&) = delete;
  ReapDeferGuard& operator=(const ReapDeferGuard&) = delete;
  ReapDeferGuard(ReapDeferGuard&&) = delete;
  ReapDeferGuard& operator=(ReapDeferGuard&&) = delete;

private:
  bool& flag_;
  bool previous_;
};

void reject_socket_nonblocking(asio::ip::tcp::socket& socket,
                               std::string_view message) noexcept {
  asio::error_code ec;
  if (!socket.non_blocking(true, ec)) {
    (void)socket.write_some(asio::buffer(message), ec);
  }
  (void)socket.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
  (void)socket.close(ec);
}

}  // namespace

Server::Server(asio::io_context& io, int port, EntityManager& em,
               std::size_t max_sessions)
    : io_(io),
      acceptor_(io, asio::ip::tcp::endpoint(asio::ip::tcp::v6(), port)),
      timer_(io), accept_retry_timer_(io), signals_(io, SIGINT, SIGTERM),
      sighup_signal_(io), entity_manager_(em), max_sessions_(max_sessions),
      last_quota_update_(std::chrono::steady_clock::now()) {
  // Set socket options (equivalent to old setsockopt calls)
  acceptor_.set_option(asio::socket_base::reuse_address(true));
  acceptor_.set_option(asio::socket_base::keep_alive(true));

  // Handle signals for graceful shutdown
  signals_.async_wait([this](asio::error_code ec, int signum) {
    if (!ec) {
      GB::log::info("Received signal {}, shutting down...", signum);
      shutdown();
    }
  });
}

void Server::start() {
  if (started_) return;
  started_ = true;
  do_accept();
  schedule_next_event();
}

void Server::run() {
  start();
  io_.run();
}

void Server::shutdown() {
  shutdown_flag_ = true;
  signals_.cancel();
  sighup_signal_.cancel();
  sighup_signal_.clear();
  timer_.cancel();
  accept_retry_timer_.cancel();
  acceptor_.close();
  for (auto& session : sessions_) {
    session->disconnect();
  }
  reap_disconnected_sessions();
}

void Server::set_sighup_handler(std::function<void()> handler) {
  sighup_signal_.cancel();
  sighup_signal_.clear();
  sighup_handler_ = std::move(handler);
  if (sighup_handler_ && !shutdown_flag_) {
    sighup_signal_.add(SIGHUP);
    schedule_sighup();
  }
}

void Server::schedule_sighup() {
  sighup_signal_.async_wait([this](asio::error_code ec, int) {
    if (ec || shutdown_flag_) return;
    if (sighup_handler_) {
      sighup_handler_();
    }
    if (!shutdown_flag_ && sighup_handler_) {
      schedule_sighup();
    }
  });
}

void Server::fail_fast() {
  fatal_error_ = true;
  shutdown();
  io_.stop();
}

void Server::do_accept() {
  acceptor_.async_accept([this](asio::error_code ec,
                                asio::ip::tcp::socket socket) {
    if (ec) {
      if (should_retry_accept(shutdown_flag_, ec)) {
        GB::log::error("Accept error (retrying): {}", ec.message());
        schedule_accept_retry();
      }
      return;
    }

    try {
      reap_disconnected_sessions();
      if (sessions_.size() >= max_sessions_) {
        GB::log::warn("Rejecting connection: MAX_SESSIONS ({}) reached",
                      max_sessions_);
        reject_socket_nonblocking(socket,
                                  "Server is full. Please try again later.\n");
        do_accept();
        return;
      }

      auto session = Session::create(std::move(socket), entity_manager_, *this);
      // Seed the login timeout deadline from acceptance (Session::last_time()
      // defaults to epoch 0 until touched).
      session->touch();
      sessions_.insert(session);
      welcome_user(*session, entity_manager_);
      session->start();

      do_accept();  // Accept next connection
    } catch (const std::exception& e) {
      GB::log::fatal("Unhandled exception accepting client connection: {}",
                     e.what());
      fail_fast();
      throw;
    }
  });
}

void Server::schedule_accept_retry() {
  constexpr auto accept_retry_delay = std::chrono::milliseconds{100};
  accept_retry_timer_.expires_after(accept_retry_delay);
  accept_retry_timer_.async_wait([this](asio::error_code ec) {
    if (!ec && !shutdown_flag_ && acceptor_.is_open()) {
      do_accept();
    }
  });
}

void Server::schedule_next_event() {
  constexpr auto server_tick_interval = std::chrono::milliseconds{100};
  timer_.expires_after(server_tick_interval);
  timer_.async_wait([this](asio::error_code ec) {
    if (ec || shutdown_flag_) return;
    on_timer();
    schedule_next_event();
  });
}

void Server::on_timer() {
  update_quotas();
  process_commands();
  check_idle_sessions();
  check_turn_events();
}

void Server::update_quotas(std::chrono::steady_clock::time_point now) {
  auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
      now - last_quota_update_);
  if (elapsed.count() >= COMMAND_TIME_MSEC) {
    int nslices = static_cast<int>(elapsed.count() / COMMAND_TIME_MSEC);
    for (auto& session : sessions_) {
      session->add_quota(COMMANDS_PER_TIME * nslices);
    }
    last_quota_update_ +=
        std::chrono::milliseconds(nslices * COMMAND_TIME_MSEC);
  }
}

void Server::check_idle_sessions(std::chrono::steady_clock::time_point now) {
  for (auto& session : sessions_) {
    if (session->is_disconnected()) continue;
    const std::chrono::seconds timeout =
        session->connected() ? std::chrono::seconds{IDLE_TIMEOUT}
                             : LOGIN_TIMEOUT;
    if ((now - session->last_time()) > timeout) {
      GB::log::info("Disconnecting idle {} session (timeout)",
                    session->connected() ? "connected" : "unauthenticated");
      session->send("Connection timed out due to inactivity.\n");
      session->disconnect();
    }
  }
  reap_disconnected_sessions();
}

void Server::check_turn_events(std::time_t current_time) {
  std::string_view phase = "schedule_check";
  try {
    const auto* state = entity_manager_.peek_server_state();
    if (state && go_time_ == 0) {
      if (current_time >= state->next_update_time) {
        const auto jitter = std::chrono::minutes{
            uniform_rand(0, DEFAULT_RANDOM_UPDATE_RANGE.count())};
        go_time_ = current_time + std::chrono::seconds{jitter}.count();
      } else if (current_time >= state->next_segment_time &&
                 state->has_remaining_segments()) {
        const auto jitter = std::chrono::minutes{
            uniform_rand(0, DEFAULT_RANDOM_SEGMENT_RANGE.count())};
        go_time_ = current_time + std::chrono::seconds{jitter}.count();
      }
    }
    if (pending_turn_ || (go_time_ > 0 && current_time >= go_time_)) {
      phase = turn_phase_name(state);
      do_next_thing(entity_manager_, *this);
      clear_pending_turn();
    }
  } catch (const std::exception& e) {
    GB::log::fatal("Unhandled exception during turn processing (phase={}): {}",
                   phase, e.what());
    fail_fast();
    throw;
  }
}

void Server::process_commands() {
  reap_disconnected_sessions();

  // Snapshot sessions and defer reaping because commands such as @@next,
  // @@update, and @@segment call flush_all() -> reap_disconnected_sessions()
  // mid-loop, which would erase from the flat_set and invalidate iterators.
  {
    const ReapDeferGuard defer_reap(processing_commands_);
    const std::vector<std::shared_ptr<Session>> snapshot(sessions_.begin(),
                                                         sessions_.end());
    for (const auto& session : snapshot) {
      while (!session->is_disconnected() && session->quota() > 0 &&
             session->has_pending_input()) {
        std::string command = session->pop_input();
        session->use_quota();
        // Do not extend the login timeout on pre-auth commands such as
        // `protocol json`; refresh last_time() once authenticated.
        if (session->connected()) {
          session->touch();
        }

        if (!do_command(*session, command)) {
          session->disconnect();
          break;
        }
      }
    }
  }

  reap_disconnected_sessions();

  // Check if shutdown was requested during command processing
  if (shutdown_flag_) {
    shutdown();
    return;  // Don't flush output, server is shutting down
  }

  // Flush all dirty output buffers to network
  // This handles both direct command output AND cross-player notifications
  flush_all();
}

void Server::notify_race(player_t race, const std::string& message) {
  if (update_in_progress()) return;
  if (stage_race_notification(race, message)) return;
  for (auto& session : sessions_) {
    if (!session->is_disconnected() && session->connected() &&
        session->real_player() == race) {
      session->send(message);
    }
  }
}

bool Server::notify_player(player_t race, governor_t gov,
                           const std::string& message) {
  if (update_in_progress()) return false;
  if (!is_player_connected(race, gov)) return false;
  if (stage_player_notification(race, gov, message)) return true;
  bool delivered = false;
  for (auto& session : sessions_) {
    if (!session->is_disconnected() && session->connected() &&
        session->real_player() == race && session->real_governor() == gov) {
      session->send(message);
      delivered = true;
    }
  }
  return delivered;
}

void Server::disconnect_governor(player_t race, governor_t gov,
                                 const std::string& message) {
  if (stage_player_disconnect(race, gov, message)) return;
  evict_matching_sessions(race, gov, message);
}

void Server::disconnect_race(player_t race, const std::string& message) {
  if (stage_race_disconnect(race, message)) return;
  evict_matching_sessions(race, std::nullopt, message);
}

void Server::evict_matching_sessions(player_t race,
                                     std::optional<governor_t> gov,
                                     const std::string& message) {
  auto matches = [&](player_t p, governor_t g) noexcept {
    return p == race && (!gov.has_value() || g == *gov);
  };
  for (auto& session : sessions_) {
    if (session->is_disconnected() || !session->connected()) continue;
    if (!matches(session->real_player(), session->real_governor()) &&
        !matches(session->player(), session->governor())) {
      continue;
    }

    auto& sg = session->game_obj();
    if (sg.disconnect_requested()) continue;
    if (sg.reconcile_session() == SessionStatus::EmulationRestored) {
      session->clear_pending_input();
      session->send(sg.format_emulation_restored_message());
      continue;
    }
    sg.set_disconnect_requested(true);
    session->send(message);
    session->disconnect();
  }
}

void Server::flush_all() {
  for (auto& session : sessions_) {
    if (!session->is_disconnected()) {
      session->flush_to_network();
    }
  }
  reap_disconnected_sessions();
}

void Server::reconcile_connected_scopes() {
  for (auto& session : sessions_) {
    if (!session->is_disconnected() && session->connected()) {
      session->game_obj().reconcile_scope();
    }
  }
}

void Server::sync_race_god(player_t race, bool god) {
  for (auto& session : sessions_) {
    if (session->is_disconnected() || !session->connected()) continue;
    if (session->real_player() != race) continue;
    session->game_obj().sync_god_from_race(god);
  }
}

bool Server::is_connected(player_t race, governor_t gov) const {
  for (const auto& session : sessions_) {
    if (!session->is_disconnected() && session->connected() &&
        session->real_player() == race && session->real_governor() == gov) {
      return true;
    }
  }
  return false;
}

bool Server::is_emulated(player_t race, governor_t gov) const {
  for (const auto& session : sessions_) {
    if (!session->is_disconnected() && session->connected() &&
        session->is_emulating() && session->player() == race &&
        session->governor() == gov) {
      return true;
    }
  }
  return false;
}

void Server::restore_emulators(player_t race, governor_t gov,
                               std::string_view reason) {
  for (auto& session : sessions_) {
    if (session->is_disconnected() || !session->connected() ||
        !session->is_emulating()) {
      continue;
    }
    if (session->player() != race || session->governor() != gov) continue;
    auto& sg = session->game_obj();
    if (sg.end_emulation() == SessionStatus::EmulationRestored) {
      // Discard commands queued while emulating so they cannot run with
      // restored deity privileges in the same tick.
      session->clear_pending_input();
      session->send(
          std::format("{}{}", reason, sg.format_emulation_restored_message()));
    } else {
      session->send("Your session is no longer active.\n");
      session->disconnect();
    }
  }
}

std::vector<SessionInfo> Server::get_connected_sessions() const {
  std::vector<SessionInfo> result;
  for (const auto& session : sessions_) {
    if (!session->is_disconnected() && session->connected()) {
      result.push_back({.player = session->real_player(),
                        .governor = session->real_governor(),
                        .snum = session->snum(),
                        .connected = true,
                        .god = session->god(),
                        .last_time = session->last_time()});
    }
  }
  return result;
}

void Server::reap_disconnected_sessions() {
  // Defer erasure while iterating sessions in process_commands(), except during
  // shutdown (e.g. fail_fast() unwinding out of a command) so sessions_ is
  // still emptied immediately; process_commands() iterates a snapshot.
  if (processing_commands_ && !shutdown_flag_) {
    return;
  }

  std::vector<std::pair<player_t, governor_t>> departing_deities;

  std::erase_if(sessions_, [&](const auto& session) {
    if (!session->is_disconnected()) return false;
    if (session->connected()) {
      const player_t real_p = session->real_player();
      const governor_t real_g = session->real_governor();
      if (session->is_emulating()) {
        GB::log::info("DISCONNECT Race={} Governor={} (emulating [{},{}])",
                      real_p, real_g, session->player(), session->governor());
      } else {
        GB::log::info("DISCONNECT Race={} Governor={}", real_p, real_g);
      }
      if ((session->god() || session->is_emulating()) && !shutdown_flag_) {
        departing_deities.emplace_back(real_p, real_g);
      }
    } else {
      GB::log::info("DISCONNECT never connected");
    }
    return true;
  });

  for (const auto& [player, governor] : departing_deities) {
    std::string race_name;
    std::string gov_name;
    bool active_gov = false;
    entity_manager_.with_race(player, [&](const Race& race) {
      if (!race.dissolved() && race.has_governor(governor)) {
        race_name = race.name();
        gov_name = race.governor(governor).name;
        active_gov = true;
      }
    });
    if (active_gov) {
      d_shout(
          *this, entity_manager_, player, governor,
          std::format(
              "\n*** Deity {} \"{}\" [{},{}] has departed the universe. ***\n",
              race_name, gov_name, player, governor));
    }
  }
}

bool Server::do_command(Session& session, std::string_view comm) {
  if (comm == "protocol json") {
    session.set_ui_mode(UiMode::JSON);
    return true;
  }
  if (comm == "protocol ascii") {
    session.set_ui_mode(UiMode::ASCII);
    return true;
  }
  if (!session.connected()) {
    try {
      check_connect(session, comm);
      if (!session.connected()) {
        session.send("Goodbye!\n");
        return false;
      }
      session.touch();
      auto& g = session.game_obj();
      g.out.clear();
      check_for_telegrams(g);
    } catch (const std::exception& e) {
      if (session.connected()) {
        GB::log::fatal("Unhandled exception during login handshake: player={} "
                       "governor={}: {}",
                       session.player(), session.governor(), e.what());
      } else {
        GB::log::fatal("Unhandled exception during login handshake: "
                       "unauthenticated: {}",
                       e.what());
      }
      fail_fast();
      throw;
    }
    auto& g = session.game_obj();
    process_command(g, "cs");
    session.send(g.out);
    g.out.clear();
    return true;
  }

  auto& g = session.game_obj();

  g.out.clear();
  maybe_log_player_command(command_log_policy(), g, comm);
  process_command(g, comm);

  if (g.shutdown_requested()) {
    shutdown_flag_ = true;
  }

  session.send(g.out);
  g.out.clear();

  return !g.disconnect_requested();
}

void Server::process_command(GameObj& g, std::string_view command_line) {
  const auto cmd_name = GB::commands::ArgCursor{command_line}.peek();
  if (!cmd_name) return;

  try {
    if (const auto* desc = GB::commands::find_command_descriptor(*cmd_name)) {
      GB::commands::dispatch_command(g, *desc, command_line);
    } else {
      switch (g.reconcile_session()) {
        case SessionStatus::Active:
          g.out << std::format("'{}':illegal command error.\n", *cmd_name);
          break;
        case SessionStatus::EmulationRestored:
          g.out << g.format_emulation_restored_message();
          break;
        case SessionStatus::Invalidated:
          break;
      }
    }

    /* compute the prompt and send to the player */
    if (!g.disconnect_requested() && !g.shutdown_requested()) {
      g.reconcile_scope();
      if (g.ui_mode() == UiMode::JSON) {
        g.out.append_json(GB::presentation::do_prompt(g));
      } else {
        g.out.append(GB::presentation::do_prompt(g));
      }
    }
  } catch (const std::exception& e) {
    GB::log::fatal(
        "Unhandled exception in command execution: player={} governor={} {} "
        "raw_command=\"{}\": {}",
        g.player(), g.governor(), format_scope_context(g), command_line,
        e.what());
    fail_fast();
    throw;
  }
}
