// SPDX-License-Identifier: Apache-2.0

/// \file session_test.cc
/// \brief Unit tests for SessionRegistry notification routing, disconnection
/// handling, and update suppression.

import asio;
import dallib;
import gb.entities;
import gb.presentation.core;
import gb.services;
import gb.server;
import session;
import test;
import std;

static_assert(std::is_final_v<Session>,
              "Session must be final to enforce shared_from_this invariants");
static_assert(!std::is_constructible_v<Session, asio::ip::tcp::socket,
                                       EntityManager&, SessionRegistry&>,
              "Session must not be directly constructible without Passkey");
static_assert(!std::is_copy_constructible_v<Session>);
static_assert(!std::is_copy_assignable_v<Session>);
static_assert(!std::is_move_constructible_v<Session>);
static_assert(!std::is_move_assignable_v<Session>);

// Mock SessionRegistry for testing with mock session data
class MockSessionRegistry : public SessionRegistry {
public:
  struct SessionData {
    bool connected;
    player_t player;
    governor_t governor;
    OutputBuffer output;
  };

  std::vector<SessionData> sessions;
  bool update_flag = false;

  void notify_race(player_t race, const std::string& message) override {
    if (update_in_progress()) return;
    for (auto& session : sessions) {
      if (session.connected && session.player == race) {
        session.output << message;
      }
    }
  }

  bool notify_player(player_t race, governor_t gov,
                     const std::string& message) override {
    if (update_in_progress()) return false;
    bool delivered = false;
    for (auto& session : sessions) {
      if (session.connected && session.player == race &&
          session.governor == gov) {
        session.output << message;
        delivered = true;
      }
    }
    return delivered;
  }

  [[nodiscard]] bool update_in_progress() const override {
    return update_flag;
  }

  // Aliases for the old test helper names (for minimal test changes)
  bool test_notify_player(player_t race, governor_t gov,
                          const std::string& message) {
    return notify_player(race, gov, message);
  }

  void test_notify_race(player_t race, const std::string& message) {
    notify_race(race, message);
  }
};

int main() {
  // Setup test database and entity manager
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  em.create_race(make_test_race({.player = 1, .name = "SessionRace1"}));
  em.create_race(make_test_race({.player = 2, .name = "SessionRace2"}));

  std::println(std::cout, "Running session module tests...\n");

  // SessionRegistry::notify_player returns false when no sessions
  {
    MockSessionRegistry registry;
    bool delivered = registry.notify_player(1, 1, "Hello");
    test::expect_false(delivered);
    std::println(std::cout, "✓ notify_player returns false with no sessions");
  }

  // SessionRegistry::notify_race does nothing when no sessions
  {
    MockSessionRegistry registry;
    registry.notify_race(1, "Broadcast message");
    std::println(std::cout, "✓ notify_race with no sessions doesn't crash");
  }

  // notify_player with update in progress returns false
  {
    MockSessionRegistry registry;
    registry.update_flag = true;
    bool delivered = registry.notify_player(1, 1, "Hello");
    test::expect_false(delivered);

    // Also test with mock data
    registry.sessions.push_back({true, 1, 1, {}});
    delivered = registry.test_notify_player(1, 1, "Hello");
    test::expect_false(delivered);  // Should still be false due to update flag

    std::println(std::cout, "✓ notify_player returns false during update");
  }

  // notify_race during update does nothing
  {
    MockSessionRegistry registry;
    registry.sessions.push_back(
        {.connected = true, .player = 1, .governor = 1, .output = {}});

    registry.update_flag = true;
    registry.test_notify_race(1, "Test message");

    // Message should not be in buffer since update is in progress
    test::expect_true(registry.sessions[0].output.str().empty());
    std::println(std::cout, "✓ notify_race suppressed during update");
  }

  // notify_player delivers to correct session
  {
    MockSessionRegistry registry;

    // Create multiple sessions
    registry.sessions.push_back({.connected = true,
                                 .player = 1,
                                 .governor = 1,
                                 .output = {}});  // Match
    registry.sessions.push_back({.connected = true,
                                 .player = 1,
                                 .governor = 2,
                                 .output = {}});  // Different governor
    registry.sessions.push_back({.connected = true,
                                 .player = 2,
                                 .governor = 1,
                                 .output = {}});  // Different player

    // Send to player 1, governor 1
    bool delivered = registry.test_notify_player(1, 1, "Message for P1G1\n");
    test::expect_true(delivered);

    // Check only first session received the message
    test::expect_eq(registry.sessions[0].output.str(), "Message for P1G1\n");
    test::expect_true(registry.sessions[1].output.str().empty());
    test::expect_true(registry.sessions[2].output.str().empty());

    std::println(std::cout, "✓ notify_player delivers to correct session");
  }

  // notify_race delivers to all governors of a race
  {
    MockSessionRegistry registry;

    registry.sessions.push_back(
        {.connected = true, .player = 1, .governor = 1, .output = {}});
    registry.sessions.push_back(
        {.connected = true, .player = 1, .governor = 2, .output = {}});
    registry.sessions.push_back(
        {.connected = true, .player = 2, .governor = 1, .output = {}});

    // Broadcast to race 1
    registry.test_notify_race(1, "Race 1 broadcast\n");

    // Check sessions 0 and 1 received message, but not session 2
    test::expect_eq(registry.sessions[0].output.str(), "Race 1 broadcast\n");
    test::expect_eq(registry.sessions[1].output.str(), "Race 1 broadcast\n");
    test::expect_true(registry.sessions[2].output.str().empty());

    std::println(std::cout, "✓ notify_race delivers to all governors of race");
  }

  // Disconnected sessions don't receive notifications
  {
    MockSessionRegistry registry;

    registry.sessions.push_back({.connected = false,
                                 .player = 1,
                                 .governor = 1,
                                 .output = {}});  // Disconnected
    registry.sessions.push_back({.connected = true,
                                 .player = 1,
                                 .governor = 1,
                                 .output = {}});  // Connected

    // Send to player 1, governor 1
    bool delivered = registry.test_notify_player(1, 1, "Test\n");
    test::expect_true(delivered);  // Should deliver to session 1

    // Only connected session should receive message
    test::expect_true(registry.sessions[0].output.str().empty());
    test::expect_eq(registry.sessions[1].output.str(), "Test\n");

    std::println(std::cout,
                 "✓ Disconnected sessions don't receive notifications");
  }

  // notify_player to wrong player/governor returns false
  {
    MockSessionRegistry registry;

    registry.sessions.push_back(
        {.connected = true, .player = 1, .governor = 1, .output = {}});
    registry.sessions.push_back(
        {.connected = true, .player = 2, .governor = 2, .output = {}});

    // Try to send to player 3, governor 1 (no matching session)
    bool delivered = registry.test_notify_player(3, 1, "Test\n");
    test::expect_false(delivered);

    // No sessions should have received message
    test::expect_true(registry.sessions[0].output.str().empty());
    test::expect_true(registry.sessions[1].output.str().empty());

    std::println(std::cout,
                 "✓ notify_player to non-existent player returns false");
  }

  // notify_race to race with no sessions
  {
    MockSessionRegistry registry;

    registry.sessions.push_back(
        {.connected = true, .player = 1, .governor = 1, .output = {}});
    registry.sessions.push_back(
        {.connected = true, .player = 2, .governor = 1, .output = {}});

    // Broadcast to race 3 (no sessions)
    registry.test_notify_race(3, "Nobody home\n");

    // No sessions should have received message
    test::expect_true(registry.sessions[0].output.str().empty());
    test::expect_true(registry.sessions[1].output.str().empty());

    std::println(std::cout,
                 "✓ notify_race to race with no sessions (no crash)");
  }

  // Multiple messages to same session accumulate
  {
    MockSessionRegistry registry;

    registry.sessions.push_back(
        {.connected = true, .player = 1, .governor = 1, .output = {}});

    // Send multiple messages
    registry.test_notify_player(1, 1, "Message 1\n");
    registry.test_notify_player(1, 1, "Message 2\n");
    registry.test_notify_race(1, "Broadcast\n");

    // All messages should be in the buffer
    std::string expected = "Message 1\nMessage 2\nBroadcast\n";
    test::expect_eq(registry.sessions[0].output.str(), expected);

    std::println(std::cout, "✓ Multiple messages accumulate in output buffer");
  }

  // notify_player can deliver to multiple matching sessions
  // (same player/governor logged in multiple times)
  {
    MockSessionRegistry registry;

    registry.sessions.push_back(
        {.connected = true, .player = 1, .governor = 1, .output = {}});
    registry.sessions.push_back({.connected = true,
                                 .player = 1,
                                 .governor = 1,
                                 .output = {}});  // Same player/governor
    registry.sessions.push_back(
        {.connected = true, .player = 2, .governor = 1, .output = {}});

    bool delivered = registry.test_notify_player(1, 1, "Duplicate login\n");
    test::expect_true(delivered);

    // Both sessions with player 1, governor 1 should receive message
    test::expect_eq(registry.sessions[0].output.str(), "Duplicate login\n");
    test::expect_eq(registry.sessions[1].output.str(), "Duplicate login\n");
    test::expect_true(registry.sessions[2].output.str().empty());

    std::println(std::cout,
                 "✓ notify_player delivers to multiple matching sessions");
  }

  // Empty message is still delivered
  {
    MockSessionRegistry registry;

    registry.sessions.push_back(
        {.connected = true, .player = 1, .governor = 1, .output = {}});

    bool delivered = registry.test_notify_player(1, 1, "");
    test::expect_true(delivered);  // Delivery succeeds even with empty message

    // Buffer should be empty but delivery still succeeded
    test::expect_true(registry.sessions[0].output.str().empty());

    std::println(std::cout, "✓ Empty message can be delivered");
  }

  // update_in_progress state transitions
  {
    MockSessionRegistry registry;

    test::expect_false(registry.update_in_progress());

    registry.update_flag = true;
    test::expect_true(registry.update_in_progress());

    registry.update_flag = false;
    test::expect_false(registry.update_in_progress());

    std::println(std::cout, "✓ update_in_progress state management");
  }

  // Long messages are handled correctly
  {
    MockSessionRegistry registry;

    registry.sessions.push_back(
        {.connected = true, .player = 1, .governor = 1, .output = {}});

    std::string long_message(1000, 'X');
    long_message += "\n";

    bool delivered = registry.test_notify_player(1, 1, long_message);
    test::expect_true(delivered);
    test::expect_eq(registry.sessions[0].output.str(), long_message);

    std::println(std::cout, "✓ Long messages handled correctly");
  }

  // Real Session state accessors, quota rate-limiting, and async I/O
  {
    asio::io_context io;
    asio::ip::tcp::acceptor acceptor(
        io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
    asio::ip::tcp::socket client_socket(io);
    client_socket.connect(acceptor.local_endpoint());
    asio::ip::tcp::socket server_socket = acceptor.accept();

    MockSessionRegistry registry;
    auto session = Session::create(std::move(server_socket), em, registry);

    // Initial pre-login state: only PreLoginPrefs exist, and identity/scope
    // accessors fail fast until authenticate() runs.
    const Session& const_session = *session;
    test::expect_false(session->authenticated());
    test::expect_false(session->is_active());
    test::expect_false(session->is_disconnected());
    test::expect_true(session->ui_mode() == UiMode::ASCII);
    test::expect_false(session->color());
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->game_obj(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)const_session.game_obj(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->player(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->governor(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->real_player(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->real_governor(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->is_emulating(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->god(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->snum(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->pnum(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->shipno(); });
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->level(); });
    test::expect_eq(session->quota(), COMMAND_BURST_SIZE);
    test::expect_true(session->last_time() ==
                      std::chrono::steady_clock::time_point{});
    test::expect_false(session->has_pending_input());
    test::expect_eq(session->pop_input(), "");
    test::expect_false(session->has_pending_output());
    test::expect_eq(session->write_queue_size(), 0u);
    test::expect_true(&session->entity_manager() == &em);
    test::expect_true(&session->registry() == &registry);

    // Pre-login preferences survive failed authenticate() without leaving
    // state_ valueless, and transfer into GameObj on success.
    session->set_ui_mode(UiMode::JSON);
    session->set_color(true);
    for (const player_t bad_player : {player_t{0}, player_t{-1}}) {
      test::expect_throws<std::invalid_argument>(
          [&]() { (void)session->authenticate(bad_player, 1, false); });
      test::expect_false(session->authenticated());
      test::expect_false(session->is_active());
      test::expect_true(session->ui_mode() == UiMode::JSON);
      test::expect_true(session->color());
      test::expect_throws<std::bad_variant_access>(
          [&]() { (void)session->game_obj(); });
    }
    test::expect_throws<EntityNotFoundError>(
        [&]() { (void)session->authenticate(player_t{999}, 1, false); });
    test::expect_false(session->authenticated());
    test::expect_false(session->is_active());
    test::expect_true(session->ui_mode() == UiMode::JSON);
    test::expect_true(session->color());
    test::expect_throws<std::bad_variant_access>(
        [&]() { (void)session->game_obj(); });

    // State mutations via Session and GameObj stay synchronized after login
    GameObj& authed = session->authenticate(2, 3, true);
    test::expect_true(&authed == &session->game_obj());
    test::expect_true(&authed.entity_manager == &em);
    test::expect_true(&authed.session_registry == &registry);
    test::expect_true(session->ui_mode() == UiMode::JSON);
    test::expect_true(authed.ui_mode() == UiMode::JSON);
    test::expect_true(session->color());
    test::expect_true(authed.color());
    // Mutating color/ui_mode via GameObj (as `toggle color` does) is visible on
    // Session without drift.
    authed.set_color(false);
    test::expect_false(session->color());
    authed.set_ui_mode(UiMode::ASCII);
    test::expect_true(session->ui_mode() == UiMode::ASCII);
    test::expect_throws<std::logic_error>(
        [&]() { (void)session->authenticate(4, 1, false); });
    session->game_obj().set_scope_planet(PlanetId{4, 5});
    session->touch();

    test::expect_true(session->authenticated());
    test::expect_true(session->is_active());
    test::expect_eq(session->player().value, 2);
    test::expect_eq(session->governor().value, 3);
    test::expect_true(session->god());
    test::expect_eq(session->snum(), 4);
    test::expect_eq(session->pnum(), 5);
    test::expect_eq(session->shipno(), 0);
    test::expect_true(session->level() == ScopeLevel::LEVEL_PLAN);
    test::expect_true(session->last_time() >
                      std::chrono::steady_clock::time_point{});
    test::expect_eq(const_session.game_obj().player().value, 2);
    test::expect_eq(const_session.game_obj().governor().value, 3);
    test::expect_true(const_session.game_obj().god());
    test::expect_eq(const_session.game_obj().snum(), 4);
    test::expect_eq(const_session.game_obj().pnum(), 5);
    test::expect_eq(const_session.game_obj().shipno(), 0);
    test::expect_true(const_session.game_obj().level() ==
                      ScopeLevel::LEVEL_PLAN);

    // Hierarchy zeroing on GameObj scope transitions: STAR clears pnum, UNIV
    // clears snum
    session->game_obj().set_scope_star(9);
    test::expect_true(session->level() == ScopeLevel::LEVEL_STAR);
    test::expect_eq(session->snum(), 9);
    test::expect_eq(session->pnum(), 0);
    session->game_obj().set_scope_univ();
    test::expect_true(session->level() == ScopeLevel::LEVEL_UNIV);
    test::expect_eq(session->snum(), 0);
    test::expect_eq(session->pnum(), 0);
    test::expect_throws<std::invalid_argument>(
        [&]() { session->game_obj().set_scope_star(0); });
    test::expect_throws<std::invalid_argument>(
        [&]() { session->game_obj().set_scope_planet(PlanetId{0, 1}); });
    test::expect_throws<std::invalid_argument>(
        [&]() { session->game_obj().set_scope_planet(PlanetId{1, 0}); });
    test::expect_throws<std::invalid_argument>(
        [&]() { session->game_obj().set_scope_ship(0); });

    // Rate limiting quota mechanics
    session->use_quota();
    test::expect_eq(session->quota(), COMMAND_BURST_SIZE - 1);
    session->add_quota(10);
    test::expect_eq(session->quota(), COMMAND_BURST_SIZE);
    for (int i = 0; i < COMMAND_BURST_SIZE + 5; ++i) {
      session->use_quota();
    }
    test::expect_eq(session->quota(), 0);
    session->add_quota(5);
    test::expect_eq(session->quota(), 5);

    // Async input reading (\n, \r\n, and empty line filtering)
    session->start();
    std::string raw_input = "first_cmd\nsecond_cmd\r\n\n";
    client_socket.write_some(asio::buffer(raw_input));
    io.poll();

    test::expect_true(session->has_pending_input());
    test::expect_eq(session->pop_input(), "first_cmd");
    test::expect_true(session->has_pending_input());
    test::expect_eq(session->pop_input(), "second_cmd");
    test::expect_false(session->has_pending_input());

    // Output buffering and network flush (including multi-flush queueing before
    // poll)
    session->send("Server reply line\n");
    test::expect_true(session->has_pending_output());
    test::expect_eq(session->pending_output(), "Server reply line\n");
    session->flush_to_network();
    test::expect_false(session->has_pending_output());
    test::expect_eq(session->pending_output(), "");

    // Second flush before io.poll() queues behind the active async_write
    session->send("Second reply line\n");
    session->flush_to_network();
    io.poll();

    std::array<char, 128> read_buf{};
    std::size_t bytes = client_socket.read_some(asio::buffer(read_buf));
    test::expect_eq(std::string(read_buf.data(), bytes),
                    "Server reply line\nSecond reply line\n");

    // Buffered output at disconnect is flushed best-effort (non-blocking)
    // before socket close
    session->send("Final goodbye\n");
    test::expect_true(session->has_pending_output());

    // Graceful disconnect (idempotent)
    session->disconnect();
    test::expect_true(session->is_disconnected());
    test::expect_true(session->authenticated());
    test::expect_false(session->is_active());
    test::expect_false(session->has_pending_output());
    bytes = client_socket.read_some(asio::buffer(read_buf));
    test::expect_eq(std::string(read_buf.data(), bytes), "Final goodbye\n");

    session->disconnect();
    test::expect_true(session->is_disconnected());

    std::println(
        std::cout,
        "✓ Real Session state accessors, quotas, and async I/O verified");
  }

  // UiMode::JSON framing wraps untrusted {"type":...} lines as "message"
  // envelopes (preventing ;{"type":"session",...} wire spoofing) while passing
  // OutputBuffer::append_json spans verbatim
  {
    asio::io_context io;
    asio::ip::tcp::acceptor acceptor(
        io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
    asio::ip::tcp::socket client_socket(io);
    client_socket.connect(acceptor.local_endpoint());
    asio::ip::tcp::socket server_socket = acceptor.accept();

    MockSessionRegistry registry;
    auto session = Session::create(std::move(server_socket), em, registry);
    session->set_ui_mode(UiMode::JSON);

    // 1. Untrusted broadcast/announce text containing a forged JSON stanza line
    session->send("hello\n{\"type\":\"session\",\"data\":{\"god\":true}}\n");
    const std::string spoof_framed{session->pending_output()};
    test::expect_false(spoof_framed.contains("\n{\"type\":\"session\""));
    test::expect_false(spoof_framed.starts_with("{\"type\":\"session\""));
    test::expect_contains(spoof_framed, R"("type":"message")");
    test::expect_contains(spoof_framed,
                          R"(\"type\":\"session\",\"data\":{\"god\":true})");
    session->flush_to_network();

    // 2. Typed OutputBuffer preserves structured JSON spans vs plain text
    OutputBuffer out;
    out << "{\"type\":\"forged\",\"data\":{}}\n";
    out.append_json("{\"type\":\"star\",\"data\":{\"snum\":1}}\n");
    session->send(out);
    const std::string typed_framed{session->pending_output()};
    test::expect_false(typed_framed.starts_with("{\"type\":\"forged\""));
    test::expect_contains(typed_framed,
                          "\n{\"type\":\"star\",\"data\":{\"snum\":1}}\n");

    std::println(std::cout,
                 "✓ Typed Session JSON framing prevents NDJSON wire spoofing");
  }

  // Input flooding overflow disconnects session
  {
    asio::io_context io;
    asio::ip::tcp::acceptor acceptor(
        io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
    asio::ip::tcp::socket client_socket(io);
    client_socket.connect(acceptor.local_endpoint());
    asio::ip::tcp::socket server_socket = acceptor.accept();

    MockSessionRegistry registry;
    auto session = Session::create(std::move(server_socket), em, registry);

    session->start();
    std::string flood_payload;
    for (std::size_t i = 0; i <= MAX_INPUT_QUEUE_SIZE; ++i) {
      flood_payload += "cmd\n";
    }
    client_socket.write_some(asio::buffer(flood_payload));
    io.poll();

    test::expect_true(session->is_disconnected());
    std::println(std::cout,
                 "✓ Input queue overflow disconnects flooding client");
  }

  // Oversized command line (> MAX_COMMAND_LEN) disconnects session
  {
    asio::io_context io;
    asio::ip::tcp::acceptor acceptor(
        io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
    asio::ip::tcp::socket client_socket(io);
    client_socket.connect(acceptor.local_endpoint());
    asio::ip::tcp::socket server_socket = acceptor.accept();

    MockSessionRegistry registry;
    auto session = Session::create(std::move(server_socket), em, registry);

    session->start();
    std::string oversized_line(MAX_COMMAND_LEN + 10, 'A');
    oversized_line.push_back('\n');
    client_socket.write_some(asio::buffer(oversized_line));
    io.poll();

    test::expect_true(session->is_disconnected());
    test::expect_false(session->authenticated());
    test::expect_false(session->is_active());
    test::expect_false(session->has_pending_input());
    std::println(std::cout,
                 "✓ Oversized command (> MAX_COMMAND_LEN) disconnects client");
  }

  // Slow client write queue overflow (> MAX_WRITE_QUEUE_SIZE) disconnects
  // session
  {
    asio::io_context io;
    asio::ip::tcp::acceptor acceptor(
        io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
    asio::ip::tcp::socket client_socket(io);
    client_socket.connect(acceptor.local_endpoint());
    asio::ip::tcp::socket server_socket = acceptor.accept();

    MockSessionRegistry registry;
    auto session = Session::create(std::move(server_socket), em, registry);

    // Queue an initial write exceeding MAX_WRITE_QUEUE_SIZE without draining io
    session->send(std::string(MAX_WRITE_QUEUE_SIZE + 1, 'B'));
    session->flush_to_network();
    test::expect_false(session->is_disconnected());
    test::expect_gt(session->write_queue_size(), MAX_WRITE_QUEUE_SIZE);

    // Subsequent flush while write queue exceeds MAX_WRITE_QUEUE_SIZE
    // disconnects the slow client
    session->send("overflow\n");
    session->flush_to_network();
    test::expect_true(session->is_disconnected());

    std::println(std::cout,
                 "✓ Write queue overflow (> MAX_WRITE_QUEUE_SIZE) disconnects "
                 "slow client");
  }

  // Telnet IAC stripping and RFC 1091 TTYPE capability negotiation
  {
    using GB::presentation::detect_terminal_capabilities;
    using GB::presentation::TerminalCapabilities;

    static_assert(
        detect_terminal_capabilities("xterm-256color") ==
        TerminalCapabilities{.ansi_sgr = true, .color = true, .utf8 = true});
    static_assert(
        detect_terminal_capabilities("VT100") ==
        TerminalCapabilities{.ansi_sgr = true, .color = false, .utf8 = false});
    static_assert(
        detect_terminal_capabilities("dumb") ==
        TerminalCapabilities{.ansi_sgr = false, .color = false, .utf8 = false});

    asio::io_context io;
    asio::ip::tcp::acceptor acceptor(
        io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
    asio::ip::tcp::socket client_socket(io);
    client_socket.connect(acceptor.local_endpoint());
    asio::ip::tcp::socket server_socket = acceptor.accept();

    MockSessionRegistry registry;
    auto session = Session::create(std::move(server_socket), em, registry);
    session->start();

    test::expect_false(session->color());

    // Send Telnet IAC WILL TTYPE (0xFF 0xFB 0x18), IAC DO SGA (0xFF 0xFD 0x03),
    // and IAC SB TTYPE IS "xterm-256color" IAC SE followed by a login command.
    using namespace std::string_literals;
    const std::string telnet_payload =
        "\xff\xfb\x18\xff\xfd\x03\xff\xfa\x18\x00"
        "xterm-256color\xff\xf0"
        "1 1\r\n"s;
    client_socket.write_some(asio::buffer(telnet_payload));
    io.poll();

    // Verify IAC sequences were stripped from the command line
    test::expect_true(session->has_pending_input());
    test::expect_eq(session->pop_input(), "1 1");
    test::expect_eq(session->terminal_type(), "xterm-256color");
    test::expect_true(session->terminal_capabilities().ansi_sgr);
    test::expect_true(session->terminal_capabilities().color);
    test::expect_true(session->terminal_capabilities().utf8);
    test::expect_true(session->color());
    test::expect_true(session->authenticate(1, 1, false).color());

    // Verify server replied with IAC SB TTYPE SEND IAC SE
    std::array<char, 32> reply_buf{};
    std::size_t reply_bytes = client_socket.read_some(asio::buffer(reply_buf));
    test::expect_eq(std::string_view(reply_buf.data(), reply_bytes),
                    std::string_view("\xff\xfa\x18\x01\xff\xf0", 6));

    std::println(std::cout,
                 "✓ Telnet IAC stripping and RFC 1091 TTYPE negotiation "
                 "verified");
  }

  // Un-delimited Telnet negotiation and dynamic post-login TTYPE color
  // switching
  {
    asio::io_context io;
    asio::ip::tcp::acceptor acceptor(
        io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
    asio::ip::tcp::socket client_socket(io);
    client_socket.connect(acceptor.local_endpoint());
    asio::ip::tcp::socket server_socket = acceptor.accept();

    MockSessionRegistry registry;
    auto session = Session::create(std::move(server_socket), em, registry);
    session->start();

    // Verify initial colour state is false
    test::expect_false(session->color());

    // Send un-delimited IAC WILL TTYPE (no trailing \n)
    using namespace std::string_literals;
    client_socket.write_some(asio::buffer("\xff\xfb\x18"s));
    io.poll();

    // Verify server replied with IAC SB TTYPE SEND IAC SE immediately
    std::array<char, 32> reply_buf{};
    std::size_t reply_bytes = client_socket.read_some(asio::buffer(reply_buf));
    test::expect_eq(std::string_view(reply_buf.data(), reply_bytes),
                    std::string_view("\xff\xfa\x18\x01\xff\xf0", 6));

    // Simulate an already-connected session
    (void)session->authenticate(1, 1, false);

    // Send post-login IAC SB TTYPE IS "xterm-256color" IAC SE without \n
    client_socket.write_some(
        asio::buffer("\xff\xfa\x18\x00xterm-256color\xff\xf0"s));
    io.run_one();

    test::expect_true(session->color());
    test::expect_true(session->game_obj().color());
    test::expect_eq(session->terminal_type(), "xterm-256color");
    test::expect_false(session->has_pending_input());

    // Manual override via Session::set_color
    session->set_color(false);
    test::expect_false(session->color());
    session->set_color(true);
    test::expect_true(session->color());

    // Send post-login IAC SB TTYPE IS "vt100" IAC SE without \n to disable
    // colour
    client_socket.write_some(asio::buffer("\xff\xfa\x18\x00vt100\xff\xf0"s));
    io.run_one();

    test::expect_false(session->color());
    test::expect_false(session->game_obj().color());
    test::expect_eq(session->terminal_type(), "vt100");
    test::expect_false(session->has_pending_input());

    std::println(std::cout,
                 "✓ Un-delimited Telnet negotiation and dynamic TTYPE colour "
                 "switching verified");
  }

  // Telnet IAC escaping, trailing lone IAC, and unterminated subnegotiation
  {
    asio::io_context io;
    asio::ip::tcp::acceptor acceptor(
        io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
    asio::ip::tcp::socket client_socket(io);
    client_socket.connect(acceptor.local_endpoint());
    asio::ip::tcp::socket server_socket = acceptor.accept();

    MockSessionRegistry registry;
    auto session = Session::create(std::move(server_socket), em, registry);
    session->start();

    // 1. Escaped IAC (0xFF 0xFF -> 0xFF) does not consume 'w' as a Telnet
    // command; the resulting 0xFF byte is then stripped as invalid UTF-8.
    using namespace std::string_literals;
    client_socket.write_some(asio::buffer("hello\xff\xffworld\r\n"s));
    io.poll();
    test::expect_true(session->has_pending_input());
    test::expect_eq(session->pop_input(), "helloworld"s);

    // 2. Trailing lone IAC is consumed safely without out-of-bounds access
    client_socket.write_some(asio::buffer("hello\xff\r\n"s));
    io.poll();
    test::expect_true(session->has_pending_input());
    test::expect_eq(session->pop_input(), "hello");

    // Establish a known terminal type
    client_socket.write_some(
        asio::buffer("\xff\xfa\x18\x00xterm-256color\xff\xf0"s));
    io.poll();
    test::expect_eq(session->terminal_type(), "xterm-256color");

    // 3. Unterminated IAC SB does not overwrite terminal type
    client_socket.write_some(asio::buffer("\xff\xfa\x18\x00unterminated\r\n"s));
    io.poll();
    test::expect_eq(session->terminal_type(), "xterm-256color");

    std::println(
        std::cout,
        "✓ Telnet escaped IAC, lone IAC, and unterminated SB verified");
  }

  // Unterminated line bounds, exact MAX_COMMAND_LEN boundaries, and pipelining
  {
    auto make_pair = [&](asio::io_context& io, MockSessionRegistry& registry) {
      asio::ip::tcp::acceptor acceptor(
          io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
      asio::ip::tcp::socket client(io);
      client.connect(acceptor.local_endpoint());
      client.set_option(asio::ip::tcp::no_delay(true));
      auto session = Session::create(acceptor.accept(), em, registry);
      session->start();
      return std::pair{std::move(client), std::move(session)};
    };
    auto send_chunk = [](asio::io_context& io, asio::ip::tcp::socket& client,
                         std::string_view data) {
      io.poll();
      while (!data.empty()) {
        data.remove_prefix(client.write_some(asio::buffer(data)));
      }
      io.run_one();
      io.poll();
    };

    const std::string max_a(MAX_COMMAND_LEN, 'A');
    const std::string max_b(MAX_COMMAND_LEN, 'B');

    // Exact MAX_COMMAND_LEN with \n, split \r\n, and pipelined reads succeed
    {
      asio::io_context io;
      MockSessionRegistry registry;
      auto [client, session] = make_pair(io, registry);

      send_chunk(io, client, max_a + "\n");
      test::expect_false(session->is_disconnected());
      test::expect_eq(session->pop_input(), max_a);

      // Split across 3 reads: MAX_COMMAND_LEN, trailing '\r', then '\n'
      send_chunk(io, client, max_b);
      test::expect_false(session->is_disconnected());
      send_chunk(io, client, "\r");
      test::expect_false(session->is_disconnected());
      send_chunk(io, client, "\n");
      test::expect_false(session->is_disconnected());
      test::expect_eq(session->pop_input(), max_b);

      // Multiple pipelined exact-max lines in a single read (> MAX_COMMAND_LEN
      // total chunk size) all enqueue cleanly
      send_chunk(io, client, max_a + "\n" + max_b + "\r\nthird\n");
      test::expect_false(session->is_disconnected());
      test::expect_eq(session->pop_input(), max_a);
      test::expect_eq(session->pop_input(), max_b);
      test::expect_eq(session->pop_input(), "third");
      test::expect_false(session->has_pending_input());
    }

    // Unterminated MAX_COMMAND_LEN + 1 non-'\r' disconnects promptly
    {
      asio::io_context io;
      MockSessionRegistry registry;
      auto [client, session] = make_pair(io, registry);

      send_chunk(io, client, max_a);
      test::expect_false(session->is_disconnected());
      send_chunk(io, client, "X");
      test::expect_true(session->is_disconnected());
      test::expect_false(session->has_pending_input());
    }

    // Unterminated MAX_COMMAND_LEN + '\r' + extra byte disconnects promptly
    {
      asio::io_context io;
      MockSessionRegistry registry;
      auto [client, session] = make_pair(io, registry);

      send_chunk(io, client, max_a + "\r");
      test::expect_false(session->is_disconnected());
      send_chunk(io, client, "\r");
      test::expect_true(session->is_disconnected());
      test::expect_false(session->has_pending_input());
    }

    // Stateful Telnet parsing split byte-by-byte across TCP reads, plus
    // oversized subnegotiation discard and recovery
    {
      asio::io_context io;
      MockSessionRegistry registry;
      auto [client, session] = make_pair(io, registry);
      auto send_bytes = [&](std::string_view bytes) {
        for (char ch : bytes) {
          send_chunk(io, client, std::string_view(&ch, 1));
        }
      };

      // Split escaped IAC, WILL TTYPE (only one expecting a reply), WILL SGA,
      // DO TTYPE, WONT/DONT, and TTYPE IS across single-byte reads
      using namespace std::string_view_literals;
      send_bytes("hi\xff\xff!"sv);
      send_bytes(
          "\xff\xfb\x18\xff\xfb\x03\xff\xfd\x18\xff\xfc\x01\xff\xfe\x01"sv);
      send_bytes("\xff\xfa\x18\x00xterm-256color\xff\xf0\r\n"sv);

      test::expect_false(session->is_disconnected());
      test::expect_eq(session->pop_input(), "hi!"sv);
      test::expect_eq(session->terminal_type(), "xterm-256color");
      test::expect_true(session->color());

      std::array<char, 6> reply{};
      std::size_t got = 0;
      while (got < reply.size()) {
        got += client.read_some(
            asio::buffer(reply.data() + got, reply.size() - got));
      }
      test::expect_eq(std::string_view(reply.data(), reply.size()),
                      "\xff\xfa\x18\x01\xff\xf0"sv);
      io.poll();
      test::expect_eq(client.available(), 0U);

      // Empty, non-TTYPE, non-IS, and oversized SB..SE sequences (including
      // escaped IAC IAC followed by SE and an embedded IAC NOP) leave TTYPE
      // untouched without leaking bytes; a later valid TTYPE still applies
      send_bytes(
          "\xff\xfa\xff\xf0\xff\xfa\x01\x00x\xff\xf0\xff\xfa\x18\x01\xff\xf0"sv);
      send_bytes("\xff\xfa\x18\x00vt\xff\xff\xf0"sv);
      send_chunk(io, client, std::string(256, 'z'));
      send_bytes("\xff\xf1\xff\xf0"
                 "after\n"sv);

      test::expect_false(session->is_disconnected());
      test::expect_eq(session->terminal_type(), "xterm-256color");
      test::expect_eq(session->pop_input(), "after");

      send_bytes("\xff\xfa\x18\x00vt100\xff\xf0"sv);
      test::expect_eq(session->terminal_type(), "vt100");
      test::expect_false(session->color());

      // Duplicate IAC WILL TTYPE and post-negotiation request_terminal_type()
      // do not emit redundant Telnet traffic
      send_bytes("\xff\xfb\x18"sv);
      test::expect_eq(client.available(), 0U);
      session->request_terminal_type();
      test::expect_eq(session->pending_output(), ""sv);
    }

    // request_terminal_type() emits IAC DO TTYPE once for connected ASCII
    // sessions and stays silent for JSON, disconnected, and pre-negotiated ones
    {
      using namespace std::string_view_literals;
      asio::io_context io;
      MockSessionRegistry registry;

      auto [ascii_client, ascii_session] = make_pair(io, registry);
      ascii_session->request_terminal_type();
      ascii_session->request_terminal_type();
      test::expect_eq(ascii_session->pending_output(), "\xff\xfd\x18"sv);
      ascii_session->flush_to_network();
      io.poll();
      std::array<char, 3> do_buf{};
      std::size_t got = 0;
      while (got < do_buf.size()) {
        got += ascii_client.read_some(
            asio::buffer(do_buf.data() + got, do_buf.size() - got));
      }
      test::expect_eq(std::string_view(do_buf.data(), do_buf.size()),
                      "\xff\xfd\x18"sv);

      // Client replies WILL TTYPE, server replies TTYPE SEND, client sends IS
      send_chunk(io, ascii_client, "\xff\xfb\x18"sv);
      std::array<char, 6> send_buf{};
      got = 0;
      while (got < send_buf.size()) {
        got += ascii_client.read_some(
            asio::buffer(send_buf.data() + got, send_buf.size() - got));
      }
      test::expect_eq(std::string_view(send_buf.data(), send_buf.size()),
                      "\xff\xfa\x18\x01\xff\xf0"sv);
      send_chunk(io, ascii_client, "\xff\xfa\x18\x00xterm-256color\xff\xf0"sv);
      test::expect_true(ascii_session->color());

      // Disconnected session ignores request_terminal_type()
      auto [disc_client, disc_session] = make_pair(io, registry);
      disc_session->disconnect();
      disc_session->request_terminal_type();
      test::expect_eq(disc_session->pending_output(), ""sv);

      // JSON session suppresses both IAC DO TTYPE and IAC SB TTYPE SEND
      auto [json_client, json_session] = make_pair(io, registry);
      json_session->set_ui_mode(UiMode::JSON);
      json_session->request_terminal_type();
      test::expect_eq(json_session->pending_output(), ""sv);
      send_chunk(io, json_client, "\xff\xfb\x18"sv);
      test::expect_eq(json_client.available(), 0U);
      test::expect_eq(json_session->write_queue_size(), 0U);
    }

    // disconnect() performs a single non-blocking flush and does not stall when
    // the peer stops reading and the socket send buffer is full
    {
      asio::io_context io;
      asio::ip::tcp::acceptor acceptor(
          io, asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), 0));
      acceptor.set_option(asio::socket_base::send_buffer_size(4096));
      asio::ip::tcp::socket client(io);
      client.open(asio::ip::tcp::v6());
      client.set_option(asio::socket_base::receive_buffer_size(4096));
      client.connect(acceptor.local_endpoint());
      asio::ip::tcp::socket server_sock = acceptor.accept();
      server_sock.set_option(asio::socket_base::send_buffer_size(4096));

      MockSessionRegistry registry;
      auto session = Session::create(std::move(server_sock), em, registry);
      constexpr std::size_t payload_size = std::size_t{1024} * 1024;
      session->send(std::string(payload_size, 'Z'));

      const auto start = std::chrono::steady_clock::now();
      session->disconnect();
      const auto elapsed = std::chrono::steady_clock::now() - start;

      test::expect_true(session->is_disconnected());
      test::expect_false(session->has_pending_output());
      test::expect_true(elapsed < std::chrono::seconds{1});

      // Drain what fit into the kernel buffer to confirm backpressure dropped
      // the remainder rather than blocking for the full 1 MiB.
      std::array<char, 8192> buf{};
      std::size_t received = 0;
      asio::error_code ec;
      while (!ec) {
        const std::size_t n = client.read_some(asio::buffer(buf), ec);
        received += n;
        if (n == 0) break;
      }
      test::expect_gt(received, 0U);
      test::expect_lt(received, payload_size);
    }

    // Wire sanitization strips C0, DEL, C1 controls, and invalid UTF-8 while
    // preserving valid UTF-8 and enforcing MAX_COMMAND_LEN before stripping
    {
      using namespace std::string_view_literals;
      asio::io_context io;
      MockSessionRegistry registry;
      auto [client, session] = make_pair(io, registry);

      // C0 controls (NUL, BEL, BS, TAB, embedded CR, ESC, US) and DEL
      send_chunk(io, client,
                 " ~a\x00"
                 "b\x07"
                 "c\x08"
                 "d\te\rf\x1b[31mg\x1f"
                 "h\x7f"
                 "i\r\n"sv);
      test::expect_eq(session->pop_input(), " ~abcdef[31mghi");

      // C1 controls (U+0080, U+009B CSI, U+009F) stripped; valid 2-, 3-, and
      // 4-byte UTF-8 boundaries preserved (U+00A0, À, é, U+0800, U+D7FF, €,
      // U+10000, 🚀, U+10FFFF)
      send_chunk(io, client,
                 "\xc2\x80\xc2\x9b"
                 "2J\xc2\x9f"
                 "\xc2\xa0\xc3\x80\xc3\xa9\xe0\xa0\x80\xed\x9f\xbf"
                 "\xe2\x82\xac\xf0\x90\x80\x80\xf0\x9f\x9a\x80"
                 "\xf4\x8f\xbf\xbf\n"sv);
      test::expect_eq(session->pop_input(),
                      "2J\xc2\xa0\xc3\x80\xc3\xa9\xe0\xa0\x80\xed\x9f\xbf"
                      "\xe2\x82\xac\xf0\x90\x80\x80\xf0\x9f\x9a\x80"
                      "\xf4\x8f\xbf\xbf"sv);

      // Invalid UTF-8 (lone continuation, overlong 2/3/4-byte, surrogate,
      // above U+10FFFF, 0xF5 lead, bad continuation bytes) dropped one byte at
      // a time so adjacent valid ASCII/UTF-8 survives
      send_chunk(io, client,
                 "1\x80"
                 "2\xc0\xaf"
                 "3\xc1\xbf"
                 "4\xe0\x9f\x80"
                 "5\xed\xa0\x80"
                 "6\xf0\x8f\x80\x80"
                 "7\xf4\x90\x80\x80"
                 "8\xf5\x80\x80\x80"
                 "9\xc3"
                 "a\xe2\x82"
                 "b\xf0\x9f"
                 "c\x80\xf0\x9f\x9a"
                 "d\xe2\xc3\xa9\n"sv);
      test::expect_eq(session->pop_input(), "123456789abcd\xc3\xa9"sv);

      // Truncated 2-, 3-, and 4-byte sequences at end of line
      send_chunk(io, client, "t2\xc3\nt3\xe2\x82\nt4\xf0\x9f\x9a\n"sv);
      test::expect_eq(session->pop_input(), "t2");
      test::expect_eq(session->pop_input(), "t3");
      test::expect_eq(session->pop_input(), "t4");

      // All-control lines within MAX_COMMAND_LEN stay connected and enqueue
      // nothing; MAX_COMMAND_LEN + 1 disconnects before stripping
      send_chunk(io, client, "\x1b\x07\x00\x7f\xc2\x9b\n"sv);
      send_chunk(io, client, std::string(MAX_COMMAND_LEN, '\x1b') + "\n");
      test::expect_false(session->is_disconnected());
      test::expect_false(session->has_pending_input());

      send_chunk(io, client, std::string(MAX_COMMAND_LEN + 1, '\x1b') + "\n");
      test::expect_true(session->is_disconnected());
      test::expect_false(session->has_pending_input());
      test::expect_false(session->feed_input_bytes("ignored\n"));
      test::expect_false(session->has_pending_input());
    }

    std::println(std::cout,
                 "✓ Unterminated line bounds and byte-split Telnet state "
                 "machine verified");
  }

  std::println(std::cout, "\n✅ All session module tests passed!");
  return 0;
}
