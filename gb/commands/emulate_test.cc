// SPDX-License-Identifier: Apache-2.0

/// \file emulate_test.cc
/// \brief Unit tests for emulate command.

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_emulate_matrix() {
  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder(ctx).add_race("Klingons", 100.0, false, player_t{2});
  ctx.em.mutate_race(1, [](Race& r) {
    r.set_name("DeityRace");
    r.leader().name = "Supreme";
  });
  ctx.em.mutate_race(2, [](Race& r) {
    r.leader().name = "Leader";
    r.appoint_governor(2, {.name = "Governor2"});
  });
  ctx.em.mutate_star(3, [](Star& s) { s.mark_explored_by(2); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{1}, governor_t{1});

  // --- Case 1: Happy Path (God user emulating player 2 governor 2) ---
  // Deity scoped to a foreign mortal ship on an unexplored planet steps up to
  // the explored star when dropping god privileges via emulate.
  TestWorldBuilder(ctx).add_race("Observers", 100.0, false, player_t{5});
  const shipnum_t deity_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                   .owned_by(5, 1)
                                   .in_planet_orbit(3, 1)
                                   .build();
  ctx.em.mutate_planet(3, 1, [](Planet& p) { p.clear_explored_by(2); });
  ctx.setup_game_obj(g, 1, 1);
  g.set_god(true);
  ctx.assert_dispatch_success(g, std::format("cs #{}", deity_ship));
  g.out.str("");

  test::expect_true(GB::commands::dispatch_command(g, GB::commands::emulate_cmd,
                                                   "emulate 2 2"));
  test::expect_contains(g.out.str(), "Emulating Klingons \"Governor2\" [2,2]");
  test::expect_eq(g.player(), 2);
  test::expect_eq(g.governor(), 2);
  test::expect_false(g.god());  // Emulated session drops god privileges
  test::expect_eq(g.level(), ScopeLevel::LEVEL_STAR);
  test::expect_eq(g.snum(), starnum_t{3});
  ctx.em.mutate_planet(3, 1, [](Planet& p) { p.mark_explored_by(2); });

  // --- Case 2: Role Rejection (Mortal player cannot emulate) ---
  ctx.setup_game_obj(g, 2, 1);
  g.set_god(false);
  g.out.str("");

  test::expect_false(GB::commands::dispatch_command(
      g, GB::commands::emulate_cmd, "emulate 1 1"));
  test::expect_contains(g.out.str(), "Only deity can use this command.");
  ctx.assert_dispatch_rejected(g, "emulate");
  test::expect_contains(g.out.str(), "Only deity can use this command.");
  test::expect_eq(g.player(), 2);
  test::expect_eq(g.governor(), 1);

  // --- Case 3: Argument count checks ---
  ctx.setup_game_obj(g, 1, 1);
  g.set_god(true);
  g.out.str("");

  test::expect_false(
      GB::commands::dispatch_command(g, GB::commands::emulate_cmd, "emulate"));
  test::expect_contains(g.out.str(), "Not currently emulating any player.");
  test::expect_contains(g.out.str(), "Syntax: emulate [<player> <governor>]");

  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(
      g, GB::commands::emulate_cmd, "emulate 2"));
  test::expect_contains(g.out.str(), "Syntax: emulate [<player> <governor>]");

  // --- Case 4: Domain Errors ---
  // Non-numeric args
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(
      g, GB::commands::emulate_cmd, "emulate abc 1"));
  test::expect_contains(g.out.str(),
                        "Invalid player: expected a positive integer.");

  // Non-existent player
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(
      g, GB::commands::emulate_cmd, "emulate 99 1"));
  test::expect_contains(g.out.str(), "Player 99 does not exist.");

  // Invalid governor (< 1)
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(
      g, GB::commands::emulate_cmd, "emulate 2 0"));
  test::expect_contains(g.out.str(),
                        "Invalid governor: expected a positive integer.");

  // Inactive governor
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(
      g, GB::commands::emulate_cmd, "emulate 2 3"));
  test::expect_contains(g.out.str(), "Governor 3 is not active.");

  // Trailing garbage, bad governor number, and extra arguments
  ctx.assert_dispatch_rejected(g, "emulate 2abc 1");
  test::expect_contains(g.out.str(),
                        "Invalid player: expected a positive integer.");
  for (const std::string_view bad : {"emulate 2 1xyz", "emulate 2 bad"}) {
    ctx.assert_dispatch_rejected(g, bad);
    test::expect_contains(g.out.str(),
                          "Invalid governor: expected a positive integer.");
  }
  ctx.assert_dispatch_rejected(g, "emulate 2 1 extra");
  test::expect_contains(g.out.str(), "Syntax: emulate [<player> <governor>]");

  // Reject self, another governor of own race, and another deity race
  ctx.assert_dispatch_rejected(g, "emulate 1 1");
  test::expect_contains(g.out.str(), "You cannot emulate your own empire.");
  TestWorldBuilder(ctx).add_race("OtherGod", 100.0, false, player_t{3});
  ctx.em.mutate_race(3, [](Race& r) { r.set_role(RaceRole::God); });
  ctx.assert_dispatch_rejected(g, "emulate 3 1");
  test::expect_contains(g.out.str(), "You cannot emulate a deity empire.");

  // Reject already-connected target governor
  {
    RecordingSessionRegistry rec;
    rec.sessions.push_back(
        {.player = 2, .governor = 2, .connected = true, .god = false});
    GameObj cg(ctx.em, rec, player_t{1}, governor_t{1});
    ctx.setup_game_obj(cg, 1, 1);
    ctx.assert_dispatch_rejected(cg, "emulate 2 2");
    test::expect_contains(cg.out.str(),
                          "Player 2 governor 2 is currently connected.");
  }

  // Nested emulate is rejected; other god_only commands stay rejected;
  // mutating commands (read, highlight) act as the target; bare emulate exits
  push_telegram(ctx.em, 2, 2, "Secret mission\n");
  ctx.assert_dispatch_success(g, "emulate 2 2");
  ctx.assert_dispatch_rejected(g, "emulate 2 1");
  test::expect_contains(g.out.str(), "Already emulating another player");
  test::expect_eq(g.player(), 2);
  test::expect_eq(g.governor(), 2);
  ctx.assert_dispatch_rejected(g, "log status");
  test::expect_contains(g.out.str(), "Only deity can use this command.");
  ctx.assert_dispatch_success(g, "read telegram");
  test::expect_contains(g.out.str(), "Secret mission");
  test::expect_true(ctx.em.get_telegrams(2, 2).empty());
  ctx.assert_dispatch_success(g, "highlight 1");
  test::expect_eq(ctx.em.peek_race(2)->governor(2).toggle.highlight,
                  player_t{1});
  ctx.assert_dispatch_success(g, "emulate");
  test::expect_contains(
      g.out.str(),
      "Emulated session ended; restored DeityRace \"Supreme\" [1,1].");
  test::expect_eq(g.player(), 1);
  test::expect_eq(g.governor(), 1);
  test::expect_true(g.god());
  test::expect_false(g.is_emulating());

  // Bare emulate also exits cleanly when emulating a read-only Guest race
  TestWorldBuilder(ctx).add_race("Visitors", 100.0, false, player_t{4});
  ctx.em.mutate_race(4, [](Race& r) { r.set_role(RaceRole::Guest); });
  ctx.assert_dispatch_success(g, "emulate 4 1");
  ctx.assert_dispatch_success(g, "emulate");
  test::expect_true(g.god());
  test::expect_false(g.is_emulating());

  // JSON mode enter and exit
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, "emulate 2 2");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(),
                        R"(Emulating Klingons \"Governor2\" [2,2])");
  test::expect_not_contains(g.out.str(), R"("type":"session")");
  test::expect_eq(g.player(), 2);
  test::expect_eq(g.governor(), 2);
  ctx.assert_dispatch_success(g, "emulate");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Emulated session ended; restored");
  test::expect_true(g.god());
  ctx.assert_dispatch_success(g, "emulate 2 2");

  // Revoking the emulated governor restores native Deity identity cleanly
  ctx.em.mutate_race(2, [](Race& r) { (void)r.revoke_governor(2, 1); });
  g.set_ui_mode(UiMode::ASCII);
  ctx.assert_dispatch_rejected(g, "treasury");
  test::expect_contains(
      g.out.str(),
      "Emulated session ended; restored DeityRace \"Supreme\" [1,1].");
  test::expect_eq(g.player(), 1);
  test::expect_eq(g.governor(), 1);
  test::expect_true(g.god());
  test::expect_false(g.disconnect_requested());

  // Cannot emulate a dissolved empire
  ctx.em.mutate_race(2, [](Race& r) { r.set_dissolved(true); });
  ctx.assert_dispatch_rejected(g, "emulate 2 1");
  test::expect_contains(g.out.str(), "Player 2 has dissolved.");
  ctx.em.mutate_race(2, [](Race& r) { r.set_dissolved(false); });

  // If the Deity's own governor or race is also gone when emulation ends,
  // reconcile_session requests disconnect
  ctx.em.mutate_race(1, [](Race& r) { r.appoint_governor(2, {.name = "D2"}); });
  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_rejected(g, "emulate 1 2");
  test::expect_contains(g.out.str(), "You cannot emulate your own empire.");
  ctx.setup_game_obj(g, 1, 2);
  g.set_god(true);
  ctx.assert_dispatch_success(g, "emulate 2 1");
  ctx.em.mutate_race(2, [](Race& r) { r.set_dissolved(true); });
  ctx.em.mutate_race(1, [](Race& r) { (void)r.revoke_governor(2, 1); });
  ctx.assert_dispatch_rejected(g, "treasury");
  test::expect_true(g.disconnect_requested());
  test::expect_contains(g.out.str(), "Your session is no longer active.");

  g.set_disconnect_requested(false);
  ctx.setup_game_obj(g, 1, 1);
  g.set_god(true);
  ctx.em.mutate_race(2, [](Race& r) { r.set_dissolved(false); });
  ctx.assert_dispatch_success(g, "emulate 2 1");
  ctx.em.mutate_race(2, [](Race& r) { r.set_dissolved(true); });
  ctx.em.mutate_race(1, [](Race& r) { r.set_dissolved(true); });
  ctx.assert_dispatch_rejected(g, "treasury");
  test::expect_true(g.disconnect_requested());
}

}  // namespace

int main() {
  test_emulate_matrix();
  std::println(std::cout, "✓ emulate_test passed!");
  return 0;
}
