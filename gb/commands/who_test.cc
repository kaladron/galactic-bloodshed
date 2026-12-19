// SPDX-License-Identifier: Apache-2.0

/// \file who_test.cc
/// \brief Unit tests for who command.

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_who_matrix() {
  TestContext ctx;
  RecordingSessionRegistry mock_registry;
  GameObj g(ctx.em, mock_registry);

  TestWorldBuilder(ctx)
      .add_race("Federation", 50.0, false, player_t{1})
      .add_race("Klingons", 50.0, false, player_t{2})
      .add_race("Deity", 50.0, false, player_t{3});

  ctx.em.mutate_race(player_t{1}, [](Race& race1) {
    race1.leader().name = "Kirk";
    race1.leader().toggle.invisible = false;
    race1.leader().toggle.gag = false;
  });

  ctx.em.mutate_race(player_t{2}, [](Race& race2) {
    race2.leader().name = "Kang";
    race2.leader().toggle.invisible = true;
    race2.leader().toggle.gag = true;
  });

  ctx.em.mutate_race(player_t{3}, [](Race& god_race) {
    god_race.set_role(RaceRole::God);
    god_race.leader().name = "Admin";
  });

  ctx.create_star("Sol", starnum_t{1}).build();

  const auto now = std::chrono::steady_clock::now();
  mock_registry.sessions = {
      SessionInfo{.player = 1,
                  .governor = 1,
                  .snum = 1,
                  .connected = true,
                  .god = false,
                  .last_time = now - std::chrono::seconds{10}},
      SessionInfo{.player = 2,
                  .governor = 1,
                  .snum = 1,
                  .connected = true,
                  .god = false,
                  .last_time = now - std::chrono::seconds{5}},
      SessionInfo{.player = 3,
                  .governor = 1,
                  .snum = 1,
                  .connected = true,
                  .god = true,
                  .last_time = now - std::chrono::seconds{1}},
  };

  // --- Case 1: Happy Path (Normal player viewing who) & extra-arg syntax ---
  ctx.setup_game_obj(g, 1, 1);
  g.set_god(false);
  g.set_scope_star(1);

  test::expect_false(GB::commands::dispatch_command(g, GB::commands::who_cmd,
                                                    {"who", "extra"}));
  test::expect_contains(g.out.str(), "Syntax: who");
  g.out.str("");

  test::expect_true(
      GB::commands::dispatch_command(g, GB::commands::who_cmd, {"who"}));
  std::string out = g.out.str();
  test::expect_contains(out, "Current Players:");
  test::expect_contains(out, "Federation");
  test::expect_contains(out, "\"Kirk\"");
  test::expect_contains(out, "[1,1]");
  // Player 2 is invisible, so non-god Player 1 should not see "Klingons" in
  // table
  test::expect_false(out.contains("Klingons"));
  // Deity session should be visible to normal players when not invisible
  test::expect_contains(out, "Deity");
  // Non-god sees Finished when show_cowards = false and coward count when true
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_who({"who"}, g, /*show_cowards=*/false));
  test::expect_contains(g.out.str(), "Finished.");
  test::expect_false(g.out.str().contains("coward"));

  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_who({"who"}, g, /*show_cowards=*/true));
  test::expect_contains(g.out.str(), "1 coward");

  // Deity toggles invisible -> hidden from normal Player 1, coward count
  // increases
  ctx.em.mutate_race(player_t{3},
                     [](Race& r) { r.leader().toggle.invisible = true; });
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, GB::commands::who_cmd, {"who"}));
  out = g.out.str();
  test::expect_false(out.contains("Deity"));
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_who({"who"}, g, /*show_cowards=*/true));
  test::expect_contains(g.out.str(), "2 cowards");
  // Reset deity invisible toggle
  ctx.em.mutate_race(player_t{3},
                     [](Race& r) { r.leader().toggle.invisible = false; });

  // --- Case 2: Invisible player viewing who sees themselves ---
  ctx.setup_game_obj(g, 2, 1);
  g.set_god(false);

  test::expect_true(
      GB::commands::dispatch_command(g, GB::commands::who_cmd, {"who"}));
  out = g.out.str();
  test::expect_contains(out, "Federation");
  test::expect_contains(out, "Klingons");
  test::expect_contains(out, "INVISIBLE");
  test::expect_contains(out, "GAG");
  test::expect_true(out.contains("0 cowards") || out.contains("Finished."));

  // --- Case 3: God viewing who sees all and star names ---
  ctx.setup_game_obj(g, 3, 1);
  g.set_god(true);

  test::expect_true(
      GB::commands::dispatch_command(g, GB::commands::who_cmd, {"who"}));
  out = g.out.str();
  test::expect_contains(out, "Federation");
  test::expect_contains(out, "Klingons");
  test::expect_contains(out, "Sol");
  test::expect_contains(out, "INVISIBLE");

  // God viewing session with snum == 0 (e.g. universe scope): empty star name,
  // no exception
  mock_registry.sessions.push_back(SessionInfo{.player = 3,
                                               .governor = 1,
                                               .snum = 0,
                                               .connected = true,
                                               .god = true,
                                               .last_time = now});
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, GB::commands::who_cmd, {"who"}));
  out = g.out.str();
  test::expect_contains(out, "Deity");
  mock_registry.sessions.pop_back();

  // Stale session entries for revoked governors or dissolved races are skipped
  // cleanly without throwing std::out_of_range
  mock_registry.sessions.push_back(SessionInfo{.player = 1,
                                               .governor = 6,
                                               .snum = 1,
                                               .connected = true,
                                               .god = false,
                                               .last_time = now});
  ctx.em.mutate_race(player_t{2}, [](Race& r) { r.set_dissolved(true); });
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, GB::commands::who_cmd, {"who"}));
  test::expect_not_contains(g.out.str(), "[1,6]");
  test::expect_not_contains(g.out.str(), "Klingons");
  ctx.em.mutate_race(player_t{2}, [](Race& r) { r.set_dissolved(false); });
  mock_registry.sessions.pop_back();

  // --- Case 4: JSON mode rendering ---
  g.set_ui_mode(UiMode::JSON);
  test::expect_true(
      GB::commands::dispatch_command(g, GB::commands::who_cmd, {"who"}));
  out = g.out.str();
  test::expect_contains(out, "\"type\":\"who\"");
  test::expect_contains(out, "\"governor_name\":\"Kirk\"");
  test::expect_contains(out, "\"star_name\":\"Sol\"");
  g.set_ui_mode(UiMode::ASCII);

  // --- Case 5: Scope Testing (Works across all scopes: UNIV, STAR, PLAN, SHIP)
  // ---
  const auto probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                            .owned_by(3, 1)
                            .in_star_orbit(1)
                            .build();
  for (const Place& place : {Place::universe(), Place::star(1),
                             Place::planet(1, 1), Place::ship(probe_id)}) {
    g.set_scope(place);
    test::expect_true(
        GB::commands::dispatch_command(g, GB::commands::who_cmd, {"who"}));
  }
}

}  // namespace

int main() {
  test_who_matrix();
  std::println(std::cout, "✓ who_test passed!");
  return 0;
}
