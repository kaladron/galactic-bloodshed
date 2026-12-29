// SPDX-License-Identifier: Apache-2.0

/// \file server_test.cc
/// \brief Comprehensive unit tests for Server class implementing
/// SessionRegistry and async network handling.

#include <csignal>

import asio;
import auth;
import commands;
import dallib;
import gb.entities;
import gb.log;
import gb.services;
import gb.server;
import notification;
import server;
import session;
import test;
import std;

namespace {

void test_server_initialization_and_registry_primitives() {
  TestContext ctx;
  asio::io_context io;
  Server server(io, 0, ctx.em);

  test::expect_eq(server.session_count(), 0u);
  test::expect_false(server.is_connected(1, 1));
  test::expect_true(server.get_connected_sessions().empty());
  test::expect_false(server.update_in_progress());
  test::expect_true(&server.entity_manager() == &ctx.em);

  server.set_update_in_progress(true);
  test::expect_true(server.update_in_progress());
  server.set_update_in_progress(false);
  test::expect_false(server.update_in_progress());

  test::expect_false(server.has_pending_turn());
  server.request_next_thing();
  test::expect_true(server.has_pending_turn());
  server.clear_pending_turn();
  test::expect_false(server.has_pending_turn());

  // Notification methods should safely handle empty session list
  server.notify_race(1, "Broadcast message\n");
  test::expect_false(server.notify_player(1, 1, "Personal message\n"));
  server.flush_all();

  server.shutdown();
}

void setup_test_universe(TestContext& ctx) {
  Race race = make_test_race({
      .player = 1,
      .name = "ServerTestRace",
      .password = "raceword",
      .gov_name = "Gov1",
      .gov_password = "govword",
      .role = RaceRole::God,
  });
  race.leader().set_default_scope_univ();
  race.appoint_governor({.name = "Gov2", .password = "govword2"});

  ctx.em.create_race(race);

  Race mortal = make_test_race({
      .player = 2,
      .name = "MortalRace",
      .password = "mortalpass",
      .gov_name = "MortalGov",
      .gov_password = "mortalword",
  });
  mortal.leader().set_default_scope_star(1);
  ctx.em.create_race(mortal);

  ctx.create_star("Sol", 1).with_position({300.0, 400.0}).build();

  ctx.em.mutate_server_state([](ServerState& state) {
    state.next_update_time = std::time(nullptr) + 3600;
    state.next_segment_time = std::time(nullptr) + 1800;
    state.segments = 3;
    state.nsegments_done = 0;
  });
}

std::string drain_socket(asio::ip::tcp::socket& socket) {
  std::string result;
  std::array<char, 1024> buf{};
  asio::error_code ec;
  std::size_t first = socket.read_some(asio::buffer(buf), ec);
  if (!ec && first > 0) {
    result.append(buf.data(), first);
  }
  while (socket.available(ec) > 0 && !ec) {
    std::size_t n = socket.read_some(asio::buffer(buf), ec);
    if (ec || n == 0) break;
    result.append(buf.data(), n);
  }
  return result;
}

std::string drain_socket_available(asio::ip::tcp::socket& socket) {
  std::string result;
  std::array<char, 1024> buf{};
  asio::error_code ec;
  while (socket.available(ec) > 0 && !ec) {
    std::size_t n = socket.read_some(asio::buffer(buf), ec);
    if (ec || n == 0) break;
    result.append(buf.data(), n);
  }
  return result;
}

void test_server_network_lifecycle_and_session_handling() {
  TestContext ctx;
  setup_test_universe(ctx);

  asio::io_context io;
  Server server(io, 0, ctx.em);
  server.start();
  // Calling start() a second time is a safe no-op
  server.start();

  // 1. Failed authentication attempt disconnects with "Goodbye!\n"
  {
    asio::ip::tcp::socket bad_client(io);
    bad_client.connect(asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(),
                                               server.port()));
    io.poll();
    test::expect_eq(server.session_count(), 1u);

    std::string welcome = drain_socket(bad_client);
    test::expect_contains(welcome, "Welcome to Galactic Bloodshed");

    std::string bad_creds = "wrongpass badgov\n";
    bad_client.write_some(asio::buffer(bad_creds));
    io.poll();
    server.process_commands();
    io.poll();

    std::string bad_reply = drain_socket(bad_client);
    test::expect_contains(bad_reply, "Connection refused.");
    test::expect_contains(bad_reply, "Goodbye!");
    test::expect_eq(server.session_count(), 0u);
  }

  // 2. Valid login, SessionRegistry queries, notifications, commands, and quit
  asio::ip::tcp::socket client_socket(io);
  client_socket.connect(
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port()));
  io.poll();
  test::expect_eq(server.session_count(), 1u);

  std::string welcome_msg = drain_socket(client_socket);
  test::expect_contains(welcome_msg, "Welcome to Galactic Bloodshed");

  // Send valid credentials and process login
  std::string creds = "raceword govword\n";
  client_socket.write_some(asio::buffer(creds));
  io.poll();
  server.on_timer();
  io.poll();

  test::expect_true(server.is_connected(1, 1));
  test::expect_false(server.is_connected(1, 2));
  auto connected = server.get_connected_sessions();
  test::expect_eq(connected.size(), 1u);
  test::expect_eq(connected[0].player.value, 1);
  test::expect_eq(connected[0].governor.value, 1);
  test::expect_true(connected[0].god);

  std::string login_reply = drain_socket(client_socket);
  test::expect_contains(login_reply, "ServerTestRace");

  // Test notify_player and notify_race with connected session
  test::expect_true(server.notify_player(1, 1, "Direct alert\n"));
  test::expect_false(server.notify_player(2, 1, "Other race alert\n"));
  server.notify_race(1, "Race announcement\n");

  // Suppressed while update_in_progress is true
  server.set_update_in_progress(true);
  test::expect_false(server.notify_player(1, 1, "Suppressed direct\n"));
  server.notify_race(1, "Suppressed race\n");
  server.set_update_in_progress(false);

  server.flush_all();
  io.poll();

  std::string notify_reply = drain_socket(client_socket);
  test::expect_contains(notify_reply, "Direct alert");
  test::expect_contains(notify_reply, "Race announcement");

  // Execute a valid command (`cs /Sol`) and an unknown command (`unknown_xyz`)
  std::string cmds = "cs /Sol\nunknown_xyz\n";
  client_socket.write_some(asio::buffer(cmds));
  io.poll();
  server.process_commands();
  io.poll();

  std::string cmd_reply = drain_socket(client_socket);
  test::expect_contains(cmd_reply, "'unknown_xyz':illegal command error.");
  test::expect_contains(cmd_reply, "/Sol");

  // Verify GameObj viewport state (center and zoom) persists across commands
  std::string viewport_set_cmds = "cs /\ncenter /Sol\nzoom 2.5\n";
  client_socket.write_some(asio::buffer(viewport_set_cmds));
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(client_socket);

  std::string viewport_query_cmd = "zoom\n";
  client_socket.write_some(asio::buffer(viewport_query_cmd));
  io.poll();
  server.process_commands();
  io.poll();

  std::string viewport_reply = drain_socket(client_socket);
  test::expect_contains(viewport_reply,
                        "Zoom value 2.5, lastx = 300, lasty = 400.");

  // Disconnect via `quit` command
  std::string quit_cmd = "quit\n";
  client_socket.write_some(asio::buffer(quit_cmd));
  io.poll();
  server.process_commands();
  io.poll();

  std::string quit_reply = drain_socket(client_socket);
  test::expect_eq(quit_reply, "Goodbye!\n");
  test::expect_eq(server.session_count(), 0u);
  test::expect_false(server.is_connected(1, 1));

  server.shutdown();
}

void test_server_quotas_idle_timeout_and_turn_events() {
  TestContext ctx;
  setup_test_universe(ctx);

  asio::io_context io;
  Server server(io, 0, ctx.em);
  server.start();

  // Connect and log in a session
  asio::ip::tcp::socket client_socket(io);
  client_socket.connect(
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port()));
  io.poll();
  (void)drain_socket(client_socket);

  std::string creds = "raceword govword\n";
  client_socket.write_some(asio::buffer(creds));
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(client_socket);

  test::expect_true(server.is_connected(1, 1));

  // Replenish command quotas across slices
  server.update_quotas(std::chrono::steady_clock::now() +
                       std::chrono::milliseconds(COMMAND_TIME_MSEC * 2 + 50));

  // Non-idle check below IDLE_TIMEOUT does not disconnect active session
  const auto steady_base = std::chrono::steady_clock::now();
  server.check_idle_sessions(steady_base + IDLE_TIMEOUT -
                             std::chrono::seconds{5});
  test::expect_eq(server.session_count(), 1u);

  // Monotonic steady_clock timeout disconnects session exceeding IDLE_TIMEOUT
  server.check_idle_sessions(steady_base + IDLE_TIMEOUT +
                             std::chrono::seconds{10});
  std::string timeout_reply = drain_socket(client_socket);
  test::expect_contains(timeout_reply,
                        "Connection timed out due to inactivity.");
  test::expect_eq(server.session_count(), 0u);

  // Turn events: segment trigger and update trigger
  const auto* state = ctx.em.peek_server_state();
  test::expect_true(state != nullptr);
  std::time_t seg_time = state->next_segment_time;
  server.check_turn_events(seg_time + 1);

  state = ctx.em.peek_server_state();
  std::time_t upd_time = state->next_update_time;
  server.check_turn_events(upd_time + 1);

  // Explicit request_next_thing() pending turn trigger
  server.request_next_thing();
  test::expect_true(server.has_pending_turn());
  server.check_turn_events(std::time(nullptr));
  test::expect_false(server.has_pending_turn());

  // Manual @@update / @@segment clears pending_turn_ so check_turn_events()
  // does not double-fire a second turn step on the next tick.
  server.request_next_thing();
  test::expect_true(server.has_pending_turn());
  GameObj deity(ctx.em, server, player_t{1}, governor_t{1});
  ctx.setup_game_obj(deity, 1, 1);
  test::expect_true(GB::commands::dispatch_command(
      deity, GB::commands::update_cmd, "@@update"));
  test::expect_false(server.has_pending_turn());
  server.request_next_thing();
  test::expect_true(GB::commands::dispatch_command(
      deity, GB::commands::segment_cmd, "@@segment"));
  test::expect_false(server.has_pending_turn());
  const turn_t updates_after_forced = ctx.em.peek_server_state()->nupdates_done;
  const segments_t segs_after_forced =
      ctx.em.peek_server_state()->nsegments_done;
  server.check_turn_events(std::time(nullptr));
  test::expect_eq(ctx.em.peek_server_state()->nupdates_done,
                  updates_after_forced);
  test::expect_eq(ctx.em.peek_server_state()->nsegments_done,
                  segs_after_forced);

  // Single-segment game with nsegments_done == 0 still runs an update rather
  // than treating segment 0 as a remaining movement segment.
  ctx.em.mutate_server_state([](ServerState& s) {
    s.segments = 1;
    s.nsegments_done = 0;
  });
  const turn_t updates_before_single =
      ctx.em.peek_server_state()->nupdates_done;
  server.request_next_thing();
  server.check_turn_events(std::time(nullptr));
  test::expect_eq(ctx.em.peek_server_state()->nupdates_done,
                  updates_before_single + 1);

  server.shutdown();
}

void test_server_slow_client_flush_reaping() {
  TestContext ctx;
  setup_test_universe(ctx);

  asio::io_context io;
  Server server(io, 0, ctx.em);
  server.start();

  // Connect two active sessions (Gov 1 and Gov 2 of Race 1)
  asio::ip::tcp::socket client1(io);
  client1.connect(
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port()));
  asio::ip::tcp::socket client2(io);
  client2.connect(
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port()));
  io.poll();
  (void)drain_socket(client1);
  (void)drain_socket(client2);

  std::string creds1 = "raceword govword\n";
  client1.write_some(asio::buffer(creds1));
  std::string creds2 = "raceword govword2\n";
  client2.write_some(asio::buffer(creds2));
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(client1);
  (void)drain_socket(client2);

  test::expect_eq(server.session_count(), 2u);
  test::expect_true(server.is_connected(1, 1));
  test::expect_true(server.is_connected(1, 2));

  // Queue a large payload on client1 exceeding MAX_WRITE_QUEUE_SIZE without
  // draining io
  server.notify_player(1, 1, std::string(MAX_WRITE_QUEUE_SIZE + 1, 'Z'));
  server.flush_all();
  test::expect_eq(server.session_count(), 2u);

  // Broadcast to both governors and flush_all(); client1 overflows and
  // disconnects mid-iteration while client2 receives the broadcast cleanly
  server.notify_race(1, "Broadcast after slow client overflow\n");
  server.flush_all();

  test::expect_eq(server.session_count(), 1u);
  test::expect_false(server.is_connected(1, 1));
  test::expect_true(server.is_connected(1, 2));

  io.poll();
  std::string reply2 = drain_socket(client2);
  test::expect_contains(reply2, "Broadcast after slow client overflow\n");

  server.shutdown();
}

void test_server_deity_departure_broadcast() {
  TestContext ctx;
  setup_test_universe(ctx);

  asio::io_context io;
  Server server(io, 0, ctx.em);
  server.start();

  // 1. Connect a mortal client (Race 2, MortalRace)
  asio::ip::tcp::socket mortal_client(io);
  mortal_client.connect(
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port()));
  io.poll();
  (void)drain_socket(mortal_client);

  std::string mortal_creds = "mortalpass mortalword\n";
  mortal_client.write_some(asio::buffer(mortal_creds));
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(mortal_client);
  test::expect_true(server.is_connected(2, 1));

  // 2. Connect Deity client (Race 1, ServerTestRace)
  asio::ip::tcp::socket deity_client(io);
  deity_client.connect(
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port()));
  io.poll();
  (void)drain_socket(deity_client);

  std::string deity_creds = "raceword govword\n";
  deity_client.write_some(asio::buffer(deity_creds));
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(deity_client);
  test::expect_true(server.is_connected(1, 1));

  // Mortal receives arrival broadcast
  std::string arrival_broadcast = drain_socket(mortal_client);
  test::expect_contains(
      arrival_broadcast,
      "*** Deity ServerTestRace \"Gov1\" [1,1] has entered the universe. ***");

  // 3. Deity disconnects via `quit`
  std::string deity_quit = "quit\n";
  deity_client.write_some(asio::buffer(deity_quit));
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(deity_client);
  test::expect_false(server.is_connected(1, 1));

  // Mortal receives departure broadcast
  std::string departure_broadcast = drain_socket(mortal_client);
  test::expect_contains(
      departure_broadcast,
      "*** Deity ServerTestRace \"Gov1\" [1,1] has departed the universe. ***");

  // 4. Another mortal client connects, logs in, and disconnects: NO departure
  // broadcast sent to first mortal
  asio::ip::tcp::socket mortal2_client(io);
  mortal2_client.connect(
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port()));
  io.poll();
  (void)drain_socket(mortal2_client);

  // Appoint second governor for mortal race
  ctx.em.mutate_race(2, [](Race& r) {
    r.appoint_governor({.name = "MortalGov2", .password = "mortalword2"});
  });
  std::string mortal2_creds = "mortalpass mortalword2\n";
  mortal2_client.write_some(asio::buffer(mortal2_creds));
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(mortal2_client);
  test::expect_true(server.is_connected(2, 2));

  // Clear any pending messages on first mortal
  (void)drain_socket_available(mortal_client);

  // Mortal 2 quits
  std::string mortal2_quit = "quit\n";
  mortal2_client.write_some(asio::buffer(mortal2_quit));
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(mortal2_client);
  test::expect_false(server.is_connected(2, 2));

  // Mortal 1 receives NO departure broadcast from Mortal 2
  std::string mortal1_after_mortal_quit = drain_socket_available(mortal_client);
  test::expect_false(
      mortal1_after_mortal_quit.contains("has departed the universe"));

  // 5. Connect Deity again, then trigger server.shutdown(): NO departure
  // broadcast sent
  asio::ip::tcp::socket deity2_client(io);
  deity2_client.connect(
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port()));
  io.poll();
  (void)drain_socket(deity2_client);

  deity2_client.write_some(asio::buffer(deity_creds));
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(deity2_client);
  test::expect_true(server.is_connected(1, 1));
  (void)drain_socket(mortal_client);  // Drain arrival broadcast

  // Server shutdown with connected deity
  server.shutdown();
  io.poll();

  std::string mortal_after_shutdown = drain_socket_available(mortal_client);
  test::expect_false(
      mortal_after_shutdown.contains("has departed the universe"));
}

void test_server_json_mode_single_session_stanza() {
  TestContext ctx;
  setup_test_universe(ctx);
  ctx.em.mutate_server_state([](ServerState& state) {
    state.update_time_minutes = 60;
    state.record_server_start(1700000000);
    state.record_update_completed(1700003600, false);
    state.record_segment_completed(1700005400);
  });

  asio::io_context io;
  Server server(io, 0, ctx.em);
  server.start();

  asio::ip::tcp::socket client(io);
  client.connect(
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port()));
  io.poll();
  test::expect_eq(server.session_count(), 1u);
  (void)drain_socket(client);  // Drain ASCII welcome message

  auto send_cmd = [&](std::string_view line) {
    std::string payload = std::format("{}\n", line);
    client.write_some(asio::buffer(payload));
    io.poll();
    server.process_commands();
    io.poll();
    return drain_socket(client);
  };

  // 1. Connect in JSON mode: exactly 1 "session" and 1 "race", 0 "message"
  const std::string login_reply = send_cmd("raceword govword json");
  test::expect_count(login_reply, R"("type":"session")", 1);
  test::expect_count(login_reply, R"("type":"race")", 1);
  test::expect_count(login_reply, R"("type":"message")", 0);
  test::expect_contains(login_reply, R"("race_name":"ServerTestRace")");

  // 2. Command 'cs /Sol': scope change reflected in single canonical session,
  // and 'cs ..' back to '/' zeroes snum and pnum in JSON SessionScopeView and
  // clears [Star] from Deity 'who' output
  const std::string cs_reply = send_cmd("cs /Sol");
  test::expect_count(cs_reply, R"("type":"session")", 1);
  test::expect_count(cs_reply, R"("type":"message")", 0);
  test::expect_contains(cs_reply, R"("star":"Sol")");
  test::expect_contains(cs_reply, R"("path":"/Sol")");
  test::expect_contains(send_cmd("who"), R"("star_name":"Sol")");

  const std::string cs_up_reply = send_cmd("cs ..");
  test::expect_contains(cs_up_reply,
                        R"("level":0,"snum":0,"pnum":0,"shipno":0)");
  test::expect_contains(send_cmd("who"), R"("star_name":"")");
  test::expect_contains(send_cmd("cs /Sol"), R"("path":"/Sol")");

  // 3. Command 'center /Sol': viewport center reflected in single session
  const std::string center_reply = send_cmd("center /Sol");
  test::expect_count(center_reply, R"("type":"session")", 1);
  test::expect_count(center_reply, R"("type":"message")", 0);
  test::expect_contains(center_reply, R"("universe_center":{"x":300,"y":400})");

  // 4. Command 'time': ServerState timestamps reflected in single session clock
  const std::string time_reply = send_cmd("time");
  test::expect_count(time_reply, R"("type":"session")", 1);
  test::expect_count(time_reply, R"("type":"message")", 0);
  test::expect_contains(time_reply, R"("server_start_time":1700000000)");
  test::expect_contains(time_reply, R"("last_update_time":1700003600)");
  test::expect_contains(time_reply, R"("last_segment_time":1700005400)");

  // 5. Command 'schedule': schedule fields reflected in single session clock
  const std::string sched_reply = send_cmd("schedule");
  test::expect_count(sched_reply, R"("type":"session")", 1);
  test::expect_count(sched_reply, R"("type":"message")", 0);
  test::expect_contains(sched_reply, R"("segments_per_update":3)");
  test::expect_contains(sched_reply, R"("next_segment_time":)");
  test::expect_contains(sched_reply, R"("next_update_time":)");

  // 6. Command 'toggle': governor toggles reflected in single session
  const std::string toggle_reply = send_cmd("toggle");
  test::expect_count(toggle_reply, R"("type":"session")", 1);
  test::expect_count(toggle_reply, R"("type":"message")", 0);
  test::expect_contains(toggle_reply, R"("toggles":)");

  // 7. Command 'highlight 2': 1 dirty race stanza + 1 session stanza (0
  // messages)
  const std::string highlight_reply = send_cmd("highlight 2");
  test::expect_count(highlight_reply, R"("type":"session")", 1);
  test::expect_count(highlight_reply, R"("type":"race")", 1);
  test::expect_count(highlight_reply, R"("type":"message")", 0);
  test::expect_contains(highlight_reply, R"("highlight":2)");

  // 8. Command 'emulate 2 1': 1 confirmation message + 1 session stanza with
  // emulated identity
  const std::string emulate_reply = send_cmd("emulate 2 1");
  test::expect_count(emulate_reply, R"("type":"session")", 1);
  test::expect_count(emulate_reply, R"("type":"message")", 1);
  test::expect_contains(emulate_reply, R"("race_name":"MortalRace")");
  test::expect_contains(emulate_reply, R"("governor_name":"MortalGov")");

  const std::string unemulate_reply = send_cmd("emulate");
  test::expect_count(unemulate_reply, R"("type":"session")", 1);
  test::expect_count(unemulate_reply, R"("type":"message")", 1);
  test::expect_contains(unemulate_reply, "Emulated session ended; restored");
  test::expect_contains(unemulate_reply, R"("race_name":"ServerTestRace")");
  test::expect_contains(unemulate_reply, R"("god":true)");

  server.shutdown();
}

void test_server_fail_fast_boundaries() {
  // 1a. check_turn_events (update phase) logs [FATAL] on EntityNotFoundError,
  //     resets update_in_progress, shuts down server, and rethrows
  {
    TestContext ctx;
    setup_test_universe(ctx);
    ctx.em.mutate_server_state(
        [](ServerState& s) { s.nsegments_done = s.segments; });
    test::expect_true(JsonStore(ctx.db).remove("tbl_universe", 1));
    ctx.em.clear_cache();

    asio::io_context io;
    Server server(io, 0, ctx.em);
    server.request_next_thing();

    std::ostringstream log_buf;
    GB::log::ScopedSink sink{log_buf};

    bool caught = false;
    try {
      server.check_turn_events(std::time(nullptr));
    } catch (const EntityNotFoundError&) {
      caught = true;
    }

    test::expect_true(caught);
    test::expect_false(server.update_in_progress());
    test::expect_true(server.is_shutdown());
    test::expect_true(server.has_fatal_error());
    test::expect_true(io.stopped());
    test::expect_contains(
        log_buf.str(),
        "[FATAL] Unhandled exception during turn processing (phase=update):");
  }

  // 1b. check_turn_events (segment phase) logs [FATAL] on SqliteError, shuts
  //     down server, and rethrows
  {
    TestContext ctx;
    setup_test_universe(ctx);
    (void)ctx.em.peek_server_state();
    {
      Database closed = std::move(ctx.db);
    }

    asio::io_context io;
    Server server(io, 0, ctx.em);
    server.request_next_thing();

    std::ostringstream log_buf;
    GB::log::ScopedSink sink{log_buf};

    bool caught = false;
    try {
      server.check_turn_events(std::time(nullptr));
    } catch (const SqliteError&) {
      caught = true;
    }

    test::expect_true(caught);
    test::expect_false(server.update_in_progress());
    test::expect_true(server.is_shutdown());
    test::expect_true(server.has_fatal_error());
    test::expect_true(io.stopped());
    test::expect_contains(
        log_buf.str(),
        "[FATAL] Unhandled exception during turn processing (phase=segment):");
  }

  // 2. do_accept logs [FATAL], stops server, and rethrows on welcome DB error
  {
    TestContext ctx;
    {
      Database closed = std::move(ctx.db);
    }

    asio::io_context io;
    Server server(io, 0, ctx.em);
    server.start();

    asio::ip::tcp::socket client(io);
    client.connect(asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(),
                                           server.port()));

    std::ostringstream log_buf;
    GB::log::ScopedSink sink{log_buf};

    bool caught = false;
    try {
      io.poll();
    } catch (const SqliteError&) {
      caught = true;
    }

    test::expect_true(caught);
    test::expect_true(server.is_shutdown());
    test::expect_true(server.has_fatal_error());
    test::expect_true(io.stopped());
    test::expect_contains(
        log_buf.str(),
        "[FATAL] Unhandled exception accepting client connection:");
  }

  // 3. Login handshake crash logs [FATAL] without leaking password tokens
  {
    TestContext ctx;
    setup_test_universe(ctx);

    asio::io_context io;
    Server server(io, 0, ctx.em);
    server.start();

    asio::ip::tcp::socket client(io);
    client.connect(asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(),
                                           server.port()));
    io.poll();
    (void)drain_socket(client);

    // Close underlying DB after welcome banner so check_connect fails fast
    {
      Database closed = std::move(ctx.db);
    }

    const std::string creds = "raceword govword\n";
    client.write_some(asio::buffer(creds));
    io.poll();

    std::ostringstream log_buf;
    GB::log::ScopedSink sink{log_buf};

    bool caught = false;
    try {
      server.process_commands();
    } catch (const SqliteError&) {
      caught = true;
    }

    test::expect_true(caught);
    test::expect_true(server.is_shutdown());
    test::expect_true(server.has_fatal_error());
    test::expect_true(io.stopped());
    test::expect_eq(server.session_count(), 0u);
    test::expect_contains(
        log_buf.str(),
        "[FATAL] Unhandled exception during login handshake: unauthenticated:");
    test::expect_not_contains(log_buf.str(), "raceword");
    test::expect_not_contains(log_buf.str(), "govword");
  }

  // 4. Cross-session revoke evicts mortal/deity subordinate sessions, restores
  //    emulating Deities, and keeps who/reap_disconnected_sessions crash-free
  {
    TestContext ctx;
    setup_test_universe(ctx);
    ctx.em.mutate_race(2, [](Race& r) {
      r.appoint_governor(2, {.name = "SubMortal", .password = "subword"});
      r.appoint_governor(3, {.name = "OfflineSub", .password = "subword3"});
    });

    asio::io_context io;
    Server server(io, 0, ctx.em);
    server.start();

    auto connect_login = [&](std::string_view creds) {
      asio::ip::tcp::socket sock(io);
      sock.connect(asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(),
                                           server.port()));
      io.poll();
      (void)drain_socket(sock);
      const std::string line = std::format("{}\n", creds);
      sock.write_some(asio::buffer(line));
      io.poll();
      server.process_commands();
      io.poll();
      (void)drain_socket(sock);
      return sock;
    };

    auto deity1 = connect_login("raceword govword");
    auto deity2 = connect_login("raceword govword2");
    auto mortal_leader = connect_login("mortalpass mortalword");
    auto mortal_sub = connect_login("mortalpass subword json");

    // Deity 1 cannot emulate connected [2,2], emulates offline [2,3] instead;
    // Deity 1's second Deity governor [1,2] is revoked without crashing
    // reap_disconnected_sessions; then Mortal Leader revokes [2,2] and [2,3],
    // evicting mortal_sub while restoring deity1 to [1,1]!
    const std::string d1_cmds = "emulate 2 2\nrevoke 2 govword2\nemulate 2 3\n";
    (void)drain_socket(deity1);
    deity1.write_some(asio::buffer(d1_cmds));
    io.poll();
    server.process_commands();
    io.poll();
    test::expect_contains(drain_socket(deity1),
                          "Player 2 governor 2 is currently connected.");
    test::expect_false(server.is_connected(1, 2));
    test::expect_contains(drain_socket(deity2),
                          "Your governorship has been revoked.");

    const std::string m1_cmds = "revoke 2 subword\nrevoke 3 subword3\nwho\n";
    mortal_leader.write_some(asio::buffer(m1_cmds));
    io.poll();
    server.process_commands();
    io.poll();

    test::expect_false(server.is_connected(2, 2));
    test::expect_true(server.is_connected(1, 1));
    test::expect_contains(drain_socket(mortal_sub),
                          "Your governorship has been revoked.");
    test::expect_contains(
        drain_socket(deity1),
        "Emulated session ended; restored ServerTestRace \"Gov1\" [1,1].");
    test::expect_contains(drain_socket(mortal_leader), "ServerTestRace");

    // Deity @@segment reconciles connected sessions' scopes across turns
    const shipnum_t m_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                 .owned_by(2, 1)
                                 .in_star_orbit(1)
                                 .with_crew(2, 0)
                                 .build();
    ctx.em.mutate_star(1, [](Star& s) { s.mark_explored_by(2); });
    const std::string scope_ship_cmd = std::format("cs #{}\n", m_ship);
    mortal_leader.write_some(asio::buffer(scope_ship_cmd));
    io.poll();
    server.process_commands();
    io.poll();
    (void)drain_socket(mortal_leader);
    ctx.em.mutate_ship(m_ship, [](Ship& s) {
      s.set_commander(Recipient{player_t{1}, Race::leader_id});
    });
    const std::string seg_cmd = "@@segment\n";
    deity1.write_some(asio::buffer(seg_cmd));
    io.poll();
    server.process_commands();
    io.poll();
    (void)drain_socket(deity1);
    (void)drain_socket(mortal_leader);
    const auto infos = server.get_connected_sessions();
    const auto ml_it = std::ranges::find_if(
        infos, [](const SessionInfo& s) { return s.player == 2; });
    test::expect_true(ml_it != infos.end());
    test::expect_eq(ml_it->snum, starnum_t{1});

    // Server::sync_race_god updates live mortal session authority while
    // preserving emulated mortal identity
    server.sync_race_god(2, true);
    const auto infos_god = server.get_connected_sessions();
    const auto ml_god = std::ranges::find_if(
        infos_god, [](const SessionInfo& s) { return s.player == 2; });
    test::expect_true(ml_god != infos_god.end() && ml_god->god);
    ctx.em.mutate_race(2, [](Race& r) {
      r.appoint_governor(4, {.name = "OfflineSub4", .password = "subword4"});
    });
    const std::string d1_emul = "emulate 2 4\n";
    deity1.write_some(asio::buffer(d1_emul));
    io.poll();
    server.process_commands();
    io.poll();
    (void)drain_socket(deity1);
    server.sync_race_god(2, true);
    test::expect_true(std::ranges::any_of(
        server.get_connected_sessions(),
        [](const SessionInfo& s) { return s.player == 1 && !s.god; }));
    server.sync_race_god(2, false);

    // An unauthenticated client at the login prompt must not be touched (or
    // throw on variant access) when disconnect_race evicts another empire.
    const std::size_t count_before_unauth = server.session_count();
    asio::ip::tcp::socket unauth_client(io);
    unauth_client.connect(asio::ip::tcp::endpoint(
        asio::ip::address_v6::loopback(), server.port()));
    io.poll();
    (void)drain_socket(unauth_client);
    test::expect_eq(server.session_count(), count_before_unauth + 1);

    // Outbox-staged disconnect_race evicts all sessions of race 2 cleanly
    ctx.em.mutate_race(2, [](Race& r) { r.set_dissolved(true); });
    server.begin_outbox();
    server.disconnect_race(2, "Your empire has been dissolved.\n");
    (void)server.commit_outbox();
    server.process_commands();
    io.poll();
    test::expect_false(server.is_connected(2, 1));
    test::expect_eq(server.session_count(), count_before_unauth);
    test::expect_contains(drain_socket(mortal_leader),
                          "Your empire has been dissolved.");

    // Dissolved Deity disconnect reaping skips departure broadcast safely
    ctx.em.mutate_race(1, [](Race& r) { r.set_dissolved(true); });
    deity1.close();
    io.poll();
    server.process_commands();
    test::expect_false(server.has_fatal_error());

    server.shutdown();
  }
}

void test_server_command_logging() {
  TestContext ctx;
  setup_test_universe(ctx);
  ctx.em.mutate_star(1, [](Star& s) { s.mark_explored_by(2); });

  asio::io_context io;
  Server server(io, 0, ctx.em);
  server.start();

  test::expect_eq(server.command_log_policy(), CommandLogPolicy::off());

  auto connect_login = [&](std::string_view creds) {
    asio::ip::tcp::socket sock(io);
    sock.connect(asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(),
                                         server.port()));
    // Disable Nagle so a command sent right after a silent blank line is not
    // delayed behind the server's deferred TCP ACK.
    sock.set_option(asio::ip::tcp::no_delay(true));
    io.poll();
    (void)drain_socket(sock);
    const std::string line = std::format("{}\n", creds);
    sock.write_some(asio::buffer(line));
    io.poll();
    server.process_commands();
    io.poll();
    (void)drain_socket(sock);
    return sock;
  };

  auto send_line = [&](asio::ip::tcp::socket& sock, std::string_view line) {
    const std::string wire = std::format("{}\n", line);
    sock.write_some(asio::buffer(wire));
    io.poll();
    server.process_commands();
    io.poll();
    (void)drain_socket_available(sock);
  };

  // Even under All, login handshakes and the initial synthetic `cs` are not
  // recorded as player commands.
  server.set_command_log_policy(CommandLogPolicy::all());
  std::ostringstream login_logs;
  asio::ip::tcp::socket deity(io);
  asio::ip::tcp::socket mortal(io);
  {
    GB::log::ScopedSink sink{login_logs};
    deity = connect_login("raceword govword");
    mortal = connect_login("mortalpass mortalword");
  }
  test::expect_true(server.is_connected(1, 1));
  test::expect_true(server.is_connected(2, 1));
  test::expect_not_contains(login_logs.str(), "CMD ");

  // Off policy emits no CMD lines.
  server.set_command_log_policy(CommandLogPolicy::off());
  {
    std::ostringstream logs;
    GB::log::ScopedSink sink{logs};
    send_line(mortal, "who");
    test::expect_not_contains(logs.str(), "CMD ");
  }

  // All policy logs commands with scope, skips whitespace-only lines, and
  // records wire lines after Session strips embedded control characters
  // (GB::log escaping itself is tested directly in log_test).
  server.set_command_log_policy(CommandLogPolicy::all());
  {
    std::ostringstream logs;
    GB::log::ScopedSink sink{logs};
    send_line(mortal, "   \t  ");
    send_line(mortal, "who\r\x1b[31m");
    test::expect_contains(logs.str(),
                          "[INFO] CMD [2,1] scope=STAR(snum=1) who[31m\n");
    test::expect_not_contains(logs.str(), "     ");
    test::expect_eq(std::ranges::count(logs.str(), '\n'), 1);
  }

  // Selected policy logs only matching players, and tags emulated commands
  // whether the emulated player or the originating Deity is selected.
  ctx.em.mutate_race(2, [](Race& r) {
    r.appoint_governor(2, {.name = "OfflineSub", .password = "subword"});
  });
  server.set_command_log_policy(CommandLogPolicy::for_players({player_t{2}}));
  {
    std::ostringstream logs;
    GB::log::ScopedSink sink{logs};
    send_line(deity, "who");
    send_line(mortal, "who");
    send_line(deity, "emulate 2 2");
    send_line(deity, "who");
    test::expect_not_contains(logs.str(), "CMD [1,1]");
    test::expect_contains(logs.str(),
                          "[INFO] CMD [2,1] scope=STAR(snum=1) who\n");
    test::expect_contains(logs.str(),
                          "[INFO] CMD [2,2] emulated_by=[1,1] scope=UNIV "
                          "who\n");
  }

  server.set_command_log_policy(CommandLogPolicy::for_players({player_t{1}}));
  {
    std::ostringstream logs;
    GB::log::ScopedSink sink{logs};
    send_line(mortal, "who");
    send_line(deity, "who");
    test::expect_not_contains(logs.str(), "CMD [2,1] scope=");
    test::expect_contains(logs.str(),
                          "[INFO] CMD [2,2] emulated_by=[1,1] scope=UNIV "
                          "who\n");
  }

  server.shutdown();
}

void test_server_sighup_handler() {
  TestContext ctx;
  asio::io_context io;
  Server server(io, 0, ctx.em);

  int calls = 0;
  server.set_sighup_handler([&]() { ++calls; });

  auto wait_for_calls = [&](int expected) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (calls < expected && std::chrono::steady_clock::now() < deadline) {
      io.run_one_for(std::chrono::milliseconds{50});
    }
  };

  // Handler fires on SIGHUP and re-arms for subsequent rotations.
  test::expect_eq(std::raise(SIGHUP), 0);
  wait_for_calls(1);
  test::expect_eq(calls, 1);

  test::expect_eq(std::raise(SIGHUP), 0);
  wait_for_calls(2);
  test::expect_eq(calls, 2);

  // Clearing and shutting down disarms the signal cleanly.
  server.set_sighup_handler({});
  server.shutdown();
  server.set_sighup_handler([&]() { ++calls; });
  test::expect_eq(calls, 2);
}

void test_server_process_commands_defers_reaping_during_flush() {
  auto connect_raw = [](asio::io_context& io, Server& server) {
    asio::ip::tcp::socket sock(io);
    sock.connect(asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(),
                                         server.port()));
    sock.set_option(asio::ip::tcp::no_delay(true));
    io.poll();
    (void)drain_socket(sock);
    return sock;
  };

  auto connect_login = [&](asio::io_context& io, Server& server,
                           std::string_view creds) {
    auto sock = connect_raw(io, server);
    const std::string line = std::format("{}\n", creds);
    sock.write_some(asio::buffer(line));
    io.poll();
    server.process_commands();
    io.poll();
    (void)drain_socket(sock);
    return sock;
  };

  auto wait_for_contains = [](asio::io_context& io, asio::ip::tcp::socket& sock,
                              std::string_view needle) {
    std::string buf;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (!buf.contains(needle) &&
           std::chrono::steady_clock::now() < deadline) {
      io.poll();
      buf += drain_socket_available(sock);
      if (!buf.contains(needle)) {
        io.run_one_for(std::chrono::milliseconds{10});
      }
    }
    return buf;
  };

  // 1. Slow-client overflow triggered by @@next -> flush_all() mid-tick:
  //    order-independent because flush_all() disconnects slow_client whenever
  //    deity executes @@next. Verify reaping waits until after all sessions'
  //    commands finish and neither deity nor observer is skipped.
  {
    TestContext ctx;
    setup_test_universe(ctx);

    asio::io_context io;
    Server server(io, 0, ctx.em);
    server.start();

    auto slow_client = connect_login(io, server, "mortalpass mortalword");
    auto deity = connect_login(io, server, "raceword govword");
    auto observer = connect_login(io, server, "raceword govword2");
    io.poll();
    (void)drain_socket_available(slow_client);
    (void)drain_socket_available(deity);
    (void)drain_socket_available(observer);
    test::expect_eq(server.session_count(), 3u);

    // Queue commands into server input queues before priming slow_client's
    // unread write queue so io.poll() does not drain the overflow payload.
    const std::string next_cmd = "@@next\n";
    const std::string who_cmd = "who\n";
    deity.write_some(asio::buffer(next_cmd));
    observer.write_some(asio::buffer(who_cmd));
    io.poll();

    server.notify_player(2, 1, std::string(MAX_WRITE_QUEUE_SIZE + 1, 'Z'));
    server.flush_all();
    server.notify_player(2, 1, "trigger overflow during next\n");
    test::expect_eq(server.session_count(), 3u);

    server.set_command_log_policy(CommandLogPolicy::all());
    std::ostringstream logs;
    {
      GB::log::ScopedSink sink{logs};
      server.process_commands();
    }

    test::expect_eq(server.session_count(), 2u);
    test::expect_false(server.is_connected(2, 1));
    test::expect_true(server.is_connected(1, 1));
    test::expect_true(server.is_connected(1, 2));

    const std::string log_text = logs.str();
    const auto next_pos = log_text.find("[INFO] CMD [1,1] scope=UNIV @@next\n");
    const auto who_pos = log_text.find("[INFO] CMD [1,2] scope=UNIV who\n");
    const auto overflow_pos =
        log_text.find("Disconnecting slow client (queue overflow)");
    const auto reap_pos = log_text.find("DISCONNECT Race=2 Governor=1");
    test::expect_true(next_pos != std::string::npos);
    test::expect_true(who_pos != std::string::npos);
    test::expect_true(overflow_pos != std::string::npos);
    test::expect_true(reap_pos != std::string::npos);
    test::expect_true(overflow_pos < reap_pos);
    test::expect_true(reap_pos > std::max(next_pos, who_pos));

    test::expect_contains(
        wait_for_contains(io, deity, "Segment 1/3 completed."),
        "Segment 1/3 completed.");
    test::expect_contains(wait_for_contains(io, observer, "ServerTestRace"),
                          "ServerTestRace");
    server.shutdown();
  }

  // 2. Same-tick failed login and deity quit alongside @@next and who:
  //    reaping runs once after the snapshot loop, every surviving session runs,
  //    and the departing deity broadcast is still delivered.
  {
    TestContext ctx;
    setup_test_universe(ctx);
    ctx.em.mutate_star(1, [](Star& s) { s.mark_explored_by(2); });

    asio::io_context io;
    Server server(io, 0, ctx.em);
    server.start();

    auto bad_client = connect_raw(io, server);
    auto departing_deity = connect_login(io, server, "raceword govword2");
    auto deity = connect_login(io, server, "raceword govword");
    auto observer = connect_login(io, server, "mortalpass mortalword");
    io.poll();
    (void)drain_socket_available(departing_deity);
    (void)drain_socket_available(deity);
    (void)drain_socket_available(observer);
    test::expect_eq(server.session_count(), 4u);

    const std::string bad_creds = "wrong bad\n";
    const std::string quit_cmd = "quit\n";
    const std::string next_cmd = "@@next\n";
    const std::string who_cmd = "who\n";
    bad_client.write_some(asio::buffer(bad_creds));
    departing_deity.write_some(asio::buffer(quit_cmd));
    deity.write_some(asio::buffer(next_cmd));
    observer.write_some(asio::buffer(who_cmd));
    io.poll();

    server.set_command_log_policy(CommandLogPolicy::all());
    std::ostringstream logs;
    {
      GB::log::ScopedSink sink{logs};
      server.process_commands();
    }

    test::expect_eq(server.session_count(), 2u);
    test::expect_true(server.is_connected(1, 1));
    test::expect_true(server.is_connected(2, 1));
    test::expect_false(server.is_connected(1, 2));

    const std::string log_text = logs.str();
    const auto quit_pos = log_text.find("[INFO] CMD [1,2] scope=UNIV quit\n");
    const auto next_pos = log_text.find("[INFO] CMD [1,1] scope=UNIV @@next\n");
    const auto who_pos =
        log_text.find("[INFO] CMD [2,1] scope=STAR(snum=1) who\n");
    const auto last_cmd_pos = std::max({quit_pos, next_pos, who_pos});
    const auto reap_deity_pos = log_text.find("DISCONNECT Race=1 Governor=2");
    const auto reap_bad_pos = log_text.find("DISCONNECT never connected");
    test::expect_true(quit_pos != std::string::npos);
    test::expect_true(next_pos != std::string::npos);
    test::expect_true(who_pos != std::string::npos);
    test::expect_true(reap_deity_pos != std::string::npos);
    test::expect_true(reap_bad_pos != std::string::npos);
    test::expect_true(reap_deity_pos > last_cmd_pos);
    test::expect_true(reap_bad_pos > last_cmd_pos);

    test::expect_contains(drain_socket(bad_client), "Connection refused.");
    test::expect_contains(wait_for_contains(io, departing_deity, "Goodbye!\n"),
                          "Goodbye!\n");
    test::expect_contains(
        wait_for_contains(io, deity, "Segment 1/3 completed."),
        "Segment 1/3 completed.");
    const std::string observer_out =
        wait_for_contains(io, observer, "has departed the universe");
    test::expect_contains(observer_out, "MortalRace");
    test::expect_contains(observer_out, "has departed the universe");
    server.shutdown();
  }
}

void test_server_session_cap_login_timeout_and_accept_retry() {
  // MC/DC on accept-error retry predicate
  const auto transient_ec =
      asio::error::make_error_code(asio::error::try_again);
  const auto aborted_ec =
      asio::error::make_error_code(asio::error::operation_aborted);
  test::expect_true(should_retry_accept(false, transient_ec));
  test::expect_false(should_retry_accept(true, transient_ec));
  test::expect_false(should_retry_accept(false, aborted_ec));
  test::expect_false(should_retry_accept(true, aborted_ec));

  TestContext ctx;
  setup_test_universe(ctx);

  asio::io_context io;
  Server server(io, 0, ctx.em, 2);
  server.start();
  const auto endpoint =
      asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(), server.port());

  auto connect_client = [&]() {
    asio::ip::tcp::socket client(io);
    client.connect(endpoint);
    io.run_one();
    io.poll();
    return client;
  };

  auto c1 = connect_client();
  auto c2 = connect_client();
  const auto accepted_at = std::chrono::steady_clock::now();
  test::expect_contains(drain_socket(c1), "Welcome to Galactic Bloodshed");
  test::expect_contains(drain_socket(c2), "Welcome to Galactic Bloodshed");
  test::expect_eq(server.session_count(), 2U);

  // Authenticate c1 while leaving c2 unauthenticated
  const std::string creds = "raceword govword\n";
  c1.write_some(asio::buffer(creds));
  io.run_one();
  io.poll();
  server.process_commands();
  io.poll();
  (void)drain_socket(c1);
  test::expect_true(server.is_connected(1, 1));

  // Third connection hits the cap, receives busy notice, and closes cleanly
  auto c3 = connect_client();
  test::expect_contains(drain_socket(c3),
                        "Server is full. Please try again later.\n");
  std::array<char, 16> eof_buf{};
  asio::error_code eof_ec;
  test::expect_eq(c3.read_some(asio::buffer(eof_buf), eof_ec), 0U);
  test::expect_true(static_cast<bool>(eof_ec));
  test::expect_eq(server.session_count(), 2U);

  // Below LOGIN_TIMEOUT, c2 stays open; pre-auth `protocol json` does not reset
  // its login deadline, so it still times out past LOGIN_TIMEOUT while c1 stays
  server.check_idle_sessions(accepted_at + LOGIN_TIMEOUT -
                             std::chrono::seconds{5});
  test::expect_eq(server.session_count(), 2U);

  const std::string proto = "protocol json\n";
  c2.write_some(asio::buffer(proto));
  io.run_one();
  io.poll();
  server.process_commands();
  io.poll();
  server.check_idle_sessions(accepted_at + LOGIN_TIMEOUT +
                             std::chrono::seconds{5});
  test::expect_contains(drain_socket(c2),
                        "Connection timed out due to inactivity.");
  test::expect_eq(server.session_count(), 1U);
  test::expect_true(server.is_connected(1, 1));

  // Acceptor remained armed after rejecting c3 and accepts c4 once a slot frees
  auto c4 = connect_client();
  test::expect_contains(drain_socket(c4), "Welcome to Galactic Bloodshed");
  test::expect_eq(server.session_count(), 2U);

  // Disconnected c4 is reaped on accept before checking max_sessions
  c4.close();
  io.run_one();
  io.poll();
  auto c5 = connect_client();
  test::expect_contains(drain_socket(c5), "Welcome to Galactic Bloodshed");
  test::expect_eq(server.session_count(), 2U);

  // Already-disconnected c5 is skipped and reaped by check_idle_sessions()
  c5.close();
  io.run_one();
  io.poll();
  server.check_idle_sessions(accepted_at + LOGIN_TIMEOUT +
                             std::chrono::seconds{10});
  test::expect_eq(server.session_count(), 1U);

  // Shutdown cancels timers/acceptor so io.run() exits promptly
  server.shutdown();
  test::expect_eq(server.session_count(), 0U);
  io.run();
}

void test_server_emulation_identity_isolation() {
  TestContext ctx;
  setup_test_universe(ctx);
  ctx.em.mutate_race(1, [](Race& r) {
    r.appoint_governor({.name = "Gov3", .password = "govword3"});
  });
  ctx.em.mutate_race(2, [](Race& r) {
    r.appoint_governor({.name = "MortalGov2", .password = "mortalword2"});
  });

  asio::io_context io;
  Server server(io, 0, ctx.em);
  server.start();

  // GameObj enforces single-level emulation and active-emulation exit
  {
    GameObj g(ctx.em, server, player_t{1}, governor_t{1});
    ctx.setup_game_obj(g, 1, 1);
    test::expect_throws<std::logic_error>([&]() { (void)g.end_emulation(); });
    g.emulate(2, 1);
    test::expect_eq(g.real_player(), player_t{1});
    test::expect_eq(g.real_governor(), governor_t{1});
    test::expect_throws<std::logic_error>([&]() { g.emulate(2, 2); });
    test::expect_eq(g.end_emulation(), SessionStatus::EmulationRestored);
    test::expect_eq(g.player(), player_t{1});
    test::expect_true(g.god());
  }

  auto connect_and_send = [&](std::string_view line) {
    asio::ip::tcp::socket sock(io);
    sock.connect(asio::ip::tcp::endpoint(asio::ip::address_v6::loopback(),
                                         server.port()));
    sock.set_option(asio::ip::tcp::no_delay(true));
    io.poll();
    (void)drain_socket(sock);
    const std::string wire = std::format("{}\n", line);
    sock.write_some(asio::buffer(wire));
    io.poll();
    server.process_commands();
    io.poll();
    return sock;
  };
  auto send_cmd = [&](asio::ip::tcp::socket& sock, std::string_view cmd) {
    const std::string wire = std::format("{}\n", cmd);
    sock.write_some(asio::buffer(wire));
    io.poll();
    server.process_commands();
    io.poll();
    return drain_socket(sock);
  };

  auto deity1 = connect_and_send("raceword govword");
  (void)drain_socket(deity1);
  test::expect_contains(send_cmd(deity1, "emulate 2 1"), "Emulating");

  // Routing and connection status follow real identity, not emulated target
  test::expect_true(server.is_connected(1, 1));
  test::expect_false(server.is_connected(2, 1));
  test::expect_true(server.is_emulated(2, 1));
  test::expect_false(server.is_emulated(1, 1));
  const auto infos = server.get_connected_sessions();
  test::expect_eq(infos.size(), 1U);
  test::expect_eq(infos[0].player, player_t{1});
  test::expect_false(infos[0].god);

  // Duplicate login as the real deity is still refused while emulating
  auto dup_deity = connect_and_send("raceword govword");
  test::expect_contains(drain_socket(dup_deity), "Connection refused.");

  // Target notifications fall back to telegrams; real deity gets its own
  warn_player(server, ctx.em, 2, 1, "Target alert\n");
  warn_player(server, ctx.em, 1, 1, "Deity ping\n");
  server.notify_race(2, "Race 2 notice\n");
  server.notify_race(1, "Race 1 notice\n");
  server.flush_all();
  io.poll();
  const std::string d1_msgs = drain_socket(deity1);
  test::expect_not_contains(d1_msgs, "Target alert");
  test::expect_not_contains(d1_msgs, "Race 2 notice");
  test::expect_contains(d1_msgs, "Deity ping");
  test::expect_contains(d1_msgs, "Race 1 notice");
  test::expect_eq(ctx.em.get_telegrams(2, 1).size(), 1U);
  test::expect_true(ctx.em.get_telegrams(1, 1).empty());

  // Real target login succeeds and cleanly restores the emulating deity
  auto mortal = connect_and_send("mortalpass mortalword");
  const std::string mortal_welcome = drain_socket(mortal);
  test::expect_not_contains(mortal_welcome, "Connection refused.");
  test::expect_true(server.is_connected(2, 1));
  test::expect_false(server.is_emulated(2, 1));
  const std::string restored = drain_socket(deity1);
  test::expect_contains(restored, "Player 2 governor 1 has logged in.");
  test::expect_contains(restored, "Emulated session ended; restored");

  // Revoking an emulating subordinate deity evicts it and logs its real ID
  auto deity2 = connect_and_send("raceword govword2");
  (void)drain_socket(deity2);
  (void)send_cmd(deity2, "emulate 2 2");
  test::expect_true(server.is_emulated(2, 2));
  test::expect_contains(send_cmd(deity1, "emulate 2 2"),
                        "Player 2 governor 2 is already being emulated.");
  {
    std::ostringstream logs;
    GB::log::ScopedSink sink{logs};
    (void)send_cmd(deity1, "revoke 2 govword2");
    test::expect_contains(logs.str(), "DISCONNECT Race=1 Governor=2\n");
  }
  test::expect_false(server.is_connected(1, 2));
  test::expect_false(server.is_emulated(2, 2));
  test::expect_contains(drain_socket(deity2),
                        "Your governorship has been revoked.");

  // Disconnecting mid-emulation logs real identity and broadcasts departure
  auto deity3 = connect_and_send("raceword govword3");
  (void)drain_socket(deity3);
  (void)send_cmd(deity3, "emulate 2 2");
  (void)drain_socket(mortal);
  {
    std::ostringstream logs;
    GB::log::ScopedSink sink{logs};
    (void)send_cmd(deity3, "quit");
    test::expect_contains(logs.str(),
                          "DISCONNECT Race=1 Governor=3 (emulating [2,2])\n");
  }
  test::expect_contains(drain_socket(mortal),
                        "Deity ServerTestRace \"Gov3\" [1,3] has departed");

  server.shutdown();
}

}  // namespace

int main() {
  test_server_initialization_and_registry_primitives();
  test_server_network_lifecycle_and_session_handling();
  test_server_quotas_idle_timeout_and_turn_events();
  test_server_slow_client_flush_reaping();
  test_server_deity_departure_broadcast();
  test_server_json_mode_single_session_stanza();
  test_server_fail_fast_boundaries();
  test_server_command_logging();
  test_server_sighup_handler();
  test_server_process_commands_defers_reaping_during_flush();
  test_server_session_cap_login_timeout_and_accept_retry();
  test_server_emulation_identity_isolation();

  std::println(std::cout, "✓ server_test passed!");
  return 0;
}
