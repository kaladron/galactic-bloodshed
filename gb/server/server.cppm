// SPDX-License-Identifier: Apache-2.0

/// \file server.cppm
/// \brief Server service module implementing SessionRegistry and asynchronous
/// network loop.

export module server;

import asio;
import auth;
import commands;
import gb.entities;
import gb.services;
import notification;
import session;
import std;

/// Returns true when an `async_accept` error should be retried after a short
/// backoff (transient errors while the server is not shutting down).
export [[nodiscard]] bool
should_retry_accept(bool shutdown_requested,
                    const asio::error_code& ec) noexcept {
  return !shutdown_requested && ec != asio::error::operation_aborted;
}

export class Server : public SessionRegistry {
public:
  Server(asio::io_context& io, int port, EntityManager& em,
         std::size_t max_sessions = MAX_SESSIONS);

  void start();
  void run();
  void shutdown();
  void set_sighup_handler(std::function<void()> handler);

  // SessionRegistry interface - notification primitives
  void notify_race(player_t race, const std::string& message) override;
  bool notify_player(player_t race, governor_t gov,
                     const std::string& message) override;
  void disconnect_governor(player_t race, governor_t gov,
                           const std::string& message) override;
  void disconnect_race(player_t race, const std::string& message) override;
  [[nodiscard]] bool update_in_progress() const override {
    return update_flag_;
  }
  void set_update_in_progress(bool v) override {
    update_flag_ = v;
  }
  void flush_all() override;
  void reconcile_connected_scopes() override;
  void sync_race_god(player_t race, bool god) override;
  [[nodiscard]] bool is_connected(player_t race, governor_t gov) const override;
  [[nodiscard]] bool is_emulated(player_t race, governor_t gov) const override;
  void restore_emulators(player_t race, governor_t gov,
                         std::string_view reason) override;
  [[nodiscard]] std::vector<SessionInfo>
  get_connected_sessions() const override;
  void request_next_thing() override {
    pending_turn_ = true;
  }
  [[nodiscard]] bool has_pending_turn() const override {
    return pending_turn_;
  }
  void clear_pending_turn() override {
    pending_turn_ = false;
    go_time_ = 0;
  }

  EntityManager& entity_manager() {
    return entity_manager_;
  }

  [[nodiscard]] unsigned short port() const {
    return acceptor_.local_endpoint().port();
  }

  [[nodiscard]] std::size_t session_count() const {
    return sessions_.size();
  }

  [[nodiscard]] bool is_shutdown() const noexcept {
    return shutdown_flag_;
  }

  [[nodiscard]] bool has_fatal_error() const noexcept {
    return fatal_error_;
  }

  void on_timer();
  void update_quotas(std::chrono::steady_clock::time_point now =
                         std::chrono::steady_clock::now());
  void process_commands();
  void process_command(GameObj& g, std::string_view command_line);
  void check_idle_sessions(std::chrono::steady_clock::time_point now =
                               std::chrono::steady_clock::now());
  void check_turn_events(std::time_t current_time = std::time(nullptr));

private:
  void do_accept();
  void schedule_accept_retry();
  void schedule_next_event();
  void schedule_sighup();
  void evict_matching_sessions(player_t race, std::optional<governor_t> gov,
                               const std::string& message);
  void reap_disconnected_sessions();
  void fail_fast();
  bool do_command(Session& session, std::string_view comm);

  asio::io_context& io_;
  asio::ip::tcp::acceptor acceptor_;
  asio::steady_timer timer_;
  asio::steady_timer accept_retry_timer_;
  asio::signal_set signals_;  // For graceful shutdown on SIGINT/SIGTERM
  asio::signal_set sighup_signal_;
  std::function<void()> sighup_handler_;
  EntityManager& entity_manager_;

  std::flat_set<std::shared_ptr<Session>> sessions_;
  std::size_t max_sessions_;
  bool started_ = false;
  bool shutdown_flag_ = false;
  bool fatal_error_ = false;
  bool update_flag_ = false;
  bool pending_turn_ = false;
  bool processing_commands_ = false;

  std::time_t go_time_ = 0;
  std::chrono::steady_clock::time_point last_quota_update_;
};
