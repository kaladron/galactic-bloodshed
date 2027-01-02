// SPDX-License-Identifier: Apache-2.0

/// \file auth_test.cc
/// \brief Unit tests for password parsing, authentication, and login handshake.

import asio;
import auth;
import commands;
import dallib;
import gb.entities;
import gb.services;
import gb.server;
import session;
import test;
import std;

namespace {

void test_parse_connect() {
  for (const std::string_view blank : {"", "   \t\r\n  "}) {
    auto p0 = parse_connect(blank);
    test::expect_true(p0.player.empty() && p0.governor.empty());
  }

  auto p1 = parse_connect("single_word");
  test::expect_true(p1.player.empty() && p1.governor.empty());

  auto p2 = parse_connect("racepass govpass");
  test::expect_eq(p2.player, "racepass");
  test::expect_eq(p2.governor, "govpass");
  test::expect_true(p2.ui_mode == UiMode::ASCII);

  auto p_json = parse_connect("racepass govpass json");
  test::expect_eq(p_json.player, "racepass");
  test::expect_eq(p_json.governor, "govpass");
  test::expect_true(p_json.ui_mode == UiMode::JSON);

  auto p_ws_json = parse_connect("racepass\tgovpass  JSON\r\n");
  test::expect_eq(p_ws_json.player, "racepass");
  test::expect_eq(p_ws_json.governor, "govpass");
  test::expect_true(p_ws_json.ui_mode == UiMode::JSON);

  auto p_bad_mode = parse_connect("racepass govpass ascii");
  test::expect_true(p_bad_mode.player.empty() && p_bad_mode.governor.empty());

  for (const std::string_view extra :
       {"too many arguments passed", "racepass govpass json extra"}) {
    auto p3 = parse_connect(extra);
    test::expect_true(p3.player.empty() && p3.governor.empty());
  }
}

void test_welcome_user() {
  TestContext ctx;
  ctx.em.mutate_server_state(
      [](ServerState& s) { s.welcome_message = "Custom Welcome MotD\n"; });

  asio::io_context io;
  asio::ip::tcp::acceptor acceptor(
      io, asio::ip::tcp::endpoint(asio::ip::tcp::v4(), 0));
  asio::ip::tcp::socket client_sock(io);
  client_sock.connect(acceptor.local_endpoint());
  asio::ip::tcp::socket server_sock = acceptor.accept();

  auto& registry = get_test_session_registry();
  auto session = Session::create(std::move(server_sock), ctx.em, registry);

  welcome_user(*session, ctx.em);
  io.poll();

  std::array<char, 512> buf{};
  std::size_t len = client_sock.read_some(asio::buffer(buf));
  std::string output(buf.data(), len);
  test::expect_contains(
      output, std::format("Welcome to Galactic Bloodshed v{}", GB_VERSION));
  test::expect_contains(output, "Custom Welcome MotD");
}

void test_check_connect_failure() {
  TestContext ctx;
  asio::io_context io;
  asio::ip::tcp::socket socket1(io);
  auto& registry = get_test_session_registry();
  auto session1 = Session::create(std::move(socket1), ctx.em, registry);

  // 1. Invalid argument count
  check_connect(*session1, "only_one");
  test::expect_false(session1->authenticated());

  // 2. Non-existent credentials
  asio::ip::tcp::socket socket2(io);
  auto session2 = Session::create(std::move(socket2), ctx.em, registry);
  check_connect(*session2, "wrong password");
  test::expect_false(session2->authenticated());
  test::expect_contains(session2->pending_output(), "Connection refused.");

  // 3. Dissolved empire credentials rejected at login
  Race dead = make_test_race({.player = 2,
                              .name = "Fallen",
                              .gov_password = "deadgov",
                              .dissolved = true});
  dead.set_password("deadpass");
  ctx.em.create_race(dead);
  asio::ip::tcp::socket socket3(io);
  auto session3 = Session::create(std::move(socket3), ctx.em, registry);
  check_connect(*session3, "deadpass deadgov");
  test::expect_false(session3->authenticated());
  test::expect_contains(session3->pending_output(), "Connection refused.");
}

void test_check_connect_duplicate_session_rejection() {
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.set_name("TestRace");
    race.set_password("raceword");
    race.leader().name = "Gov1";
    race.leader().password = "govword";
  });

  // Use RecordingSessionRegistry configured with active session for Imperium
  // governor 1
  RecordingSessionRegistry busy_registry;
  busy_registry.sessions = {
      SessionInfo{.player = races.empire, .governor = 1, .connected = true},
  };

  asio::io_context io;
  asio::ip::tcp::socket socket(io);
  auto session = Session::create(std::move(socket), ctx.em, busy_registry);

  check_connect(*session, "raceword govword");
  test::expect_false(session->authenticated());
  test::expect_throws<std::bad_variant_access>(
      [&]() { (void)session->game_obj(); });
  test::expect_contains(session->pending_output(), "Connection refused.");

  ctx.verify_universe_invariants();
}

void test_check_connect_success_and_clamping() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const auto gov_id = races.empire_gov_ship;

  ctx.em.mutate_race(races.empire, [&](Race& race) {
    race.set_name("TestRace");
    race.set_password("raceword");
    race.set_morale(100);
    race.leader().name = "Gov1";
    race.leader().password = "govword";
    race.leader().set_default_scope_planet(PlanetId{1, 1});
    race.leader().login = 1000000;
  });

  asio::io_context io;
  asio::ip::tcp::socket socket(io);
  auto& registry = get_test_session_registry();
  auto session = Session::create(std::move(socket), ctx.em, registry);

  check_connect(*session, "raceword govword");

  test::expect_true(session->authenticated());
  test::expect_eq(session->player(), races.empire);
  test::expect_eq(session->governor(), governor_t{1});
  test::expect_eq(session->snum(), starnum_t{1});
  test::expect_eq(session->pnum(), planetnum_t{1});

  // Verify race login time updated in database
  const auto* updated_race = ctx.em.peek_race(races.empire);
  test::expect_true(updated_race != nullptr);
  test::expect_gt(updated_race->leader().login, 1000000);

  // Verify login output (including RFC 1091 IAC DO TTYPE for ASCII sessions)
  using namespace std::string_view_literals;
  std::string_view output = session->pending_output();
  test::expect_contains(output, "\xff\xfd\x18"sv);
  test::expect_contains(
      output,
      std::format("TestRace \"Gov1\" [{},1] logged on.", races.empire.value));
  test::expect_contains(
      output, std::format("Government Center #{} is active.", gov_id));
  test::expect_contains(
      output, std::format("Last login      : {}", format_timestamp(1000000)));
  test::expect_contains(output, "Morale: 100");
  test::expect_contains(output, "You have:");

  // 0-planet star with deflevel = LEVEL_STAR logs in cleanly with pnum = 0
  ctx.create_star("VoidStar", 4).with_explored(races.empire).build();
  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.leader().set_default_scope_star(4);
  });
  RecordingSessionRegistry empty_reg;
  asio::ip::tcp::socket socket_void(io);
  auto session_void =
      Session::create(std::move(socket_void), ctx.em, empty_reg);
  check_connect(*session_void, "raceword govword");
  test::expect_true(session_void->authenticated());
  test::expect_eq(session_void->level(), ScopeLevel::LEVEL_STAR);
  test::expect_eq(session_void->snum(), starnum_t{4});
  test::expect_eq(session_void->pnum(), planetnum_t{0});

  // Corrupt out-of-bounds defsystem fails fast via EntityNotFoundError
  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.leader().set_default_scope_star(999);
  });
  RecordingSessionRegistry corrupt_reg;
  asio::ip::tcp::socket socket_corrupt(io);
  auto session_corrupt =
      Session::create(std::move(socket_corrupt), ctx.em, corrupt_reg);
  check_connect(*session_corrupt, "raceword govword");
  test::expect_contains(session_corrupt->pending_output(),
                        "Connection refused.");
  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.leader().set_default_scope_planet(PlanetId{1, 1});
  });

  ctx.verify_universe_invariants();
}

void test_check_connect_json_mode() {
  TestContext ctx;
  const auto races = ctx.with_races();

  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.set_name("JsonRace");
    race.set_password("raceword");
    race.set_morale(85);
    race.leader().name = "JsonGov";
    race.leader().password = "govword";
    race.leader().login = 1000000;
  });

  asio::io_context io;
  asio::ip::tcp::socket socket(io);
  auto& registry = get_test_session_registry();
  auto session = Session::create(std::move(socket), ctx.em, registry);

  check_connect(*session, "raceword govword json");
  test::expect_true(session->authenticated());
  test::expect_true(session->ui_mode() == UiMode::JSON);

  // Verify race login time updated in database
  const auto* updated_race = ctx.em.peek_race(races.empire);
  test::expect_true(updated_race != nullptr);
  const std::time_t updated_login = updated_race->leader().login;
  test::expect_gt(updated_login, 1000000);

  // Also send a plain-text notification to verify Session::send text wrapping
  session->send("Broadcast alert\n");

  // check_connect() itself emits only the initial RaceView snapshot (no ASCII
  // login banner/time text, no Telnet IAC bytes, and no premature session
  // stanza before 'cs' runs)
  using namespace std::string_view_literals;
  std::string_view output = session->pending_output();
  test::expect_not_contains(output, "\xff"sv);
  test::expect_count(output, R"("type":"session")", 0);
  test::expect_not_contains(output, "logged on.");
  test::expect_not_contains(output, "Last login");
  test::expect_count(output, R"("type":"race")", 1);
  test::expect_contains(output, R"("name":"JsonRace")");
  test::expect_contains(output, R"("name":"JsonGov")");
  test::expect_contains(output, R"("morale":85)");
  test::expect_contains(output, R"("money":10000)");
  test::expect_not_contains(output, R"("last_login":1000000)");
  test::expect_contains(output,
                        std::format(R"("last_login":{})", updated_login));
  test::expect_count(output, R"("type":"message")", 1);
  test::expect_contains(output, R"("message":"Broadcast alert")");

  ctx.verify_universe_invariants();
}

void test_check_connect_deity_arrival_broadcast() {
  TestContext ctx;
  ctx.with_races();

  ctx.em.mutate_race(1, [](Race& race) {
    race.set_name("GodRace");
    race.set_password("godword");
    race.leader().name = "Almighty";
    race.leader().password = "govword";
  });

  ctx.em.mutate_race(2, [](Race& race) {
    race.set_name("MortalRace");
    race.set_password("mortalword");
    race.leader().name = "Peasant";
    race.leader().password = "govword";
  });

  // Active session for mortal Player 2 in RecordingSessionRegistry
  RecordingSessionRegistry registry;
  registry.sessions = {
      SessionInfo{.player = 2, .governor = 1, .connected = true},
  };

  asio::io_context io;

  // 1. Deity (Race 1, God = true) logs in: mortal receives arrival broadcast
  {
    asio::ip::tcp::socket socket1(io);
    auto session1 = Session::create(std::move(socket1), ctx.em, registry);
    check_connect(*session1, "godword govword");
    test::expect_true(session1->authenticated());
    test::expect_true(session1->god());
    test::expect_true(
        registry.has_received(player_t{2}, "has entered the universe"));
    test::expect_true(registry.has_received(
        player_t{2},
        "*** Deity GodRace \"Almighty\" [1,1] has entered the universe. ***"));
  }

  // 2. Mortal (Race 2, God = false) logs in: player 1 does NOT receive arrival
  // broadcast
  registry.clear_notifications();
  {
    // Clear active session for Player 2 so login is permitted
    registry.sessions = {
        SessionInfo{.player = 1, .governor = 1, .connected = true},
    };
    asio::ip::tcp::socket socket2(io);
    auto session2 = Session::create(std::move(socket2), ctx.em, registry);
    check_connect(*session2, "mortalword govword");
    test::expect_true(session2->authenticated());
    test::expect_false(session2->god());
    test::expect_false(
        registry.has_received(player_t{1}, "has entered the universe"));
  }

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_parse_connect();
  test_welcome_user();
  test_check_connect_failure();
  test_check_connect_duplicate_session_rejection();
  test_check_connect_success_and_clamping();
  test_check_connect_json_mode();
  test_check_connect_deity_arrival_broadcast();

  std::println(std::cout, "✓ auth_test passed!");
  return 0;
}
