// SPDX-License-Identifier: Apache-2.0

/// \file victory_test.cc
/// \brief Test victory command functionality and standings output via
/// CommandDescriptor.

import gb.entities;
import gb.services;
import test;
import commands;
import std;

namespace {

void test_victory_dispatch() {
  std::println(std::cout, "Test: victory command dispatch and rankings");

  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder(ctx)
      .add_race("Terrans", 50.0, false, player_t{2})
      .add_race("Martians", 80.0, false, player_t{3});

  ctx.em.mutate_race(2, [](Race& race1) {
    race1.set_victory_score(100);
    race1.set_iq(120);
    race1.set_password("secret1");
    race1.leader().password = "govsec1";
  });

  ctx.em.mutate_race(3, [](Race& race2) {
    race2.set_metamorph(true);
    race2.set_victory_score(250);
    race2.set_iq(140);
    race2.set_password("secret2");
    race2.leader().password = "govsec2";
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 2, 1);
  g.race = ctx.em.peek_race(g.player());

  // 1. Victory standings (no args - shows all players)
  g.out.str("");
  ctx.assert_dispatch_success(g, {"victory"});
  std::string out = g.out.str();
  test::expect_contains(out, "PLAYER RANKINGS");
  test::expect_true(out.contains("Martians") && out.contains("Terrans"));
  test::expect_contains(out, "M");
  std::println(std::cout, "    ✓ victory all players standings succeeded");

  // 2. Victory top count (victory 1 - top 1 player)
  g.out.str("");
  ctx.assert_dispatch_success(g, {"victory", "1"});
  out = g.out.str();
  test::expect_contains(out, "PLAYER RANKINGS");
  test::expect_contains(out, "Martians");
  test::expect_false(out.contains("Terrans"));
  std::println(std::cout, "    ✓ victory top 1 player standings succeeded");

  // 3. Error case: invalid count and extra argument
  for (const std::string_view bad : {"0", "abc", "1abc"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"victory", std::string{bad}});
    test::expect_contains(g.out.str(),
                          "Invalid count: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: victory [<count>]");
  }
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"victory", "5", "extra"});
  test::expect_contains(g.out.str(), "Syntax: victory [<count>]");
  std::println(std::cout, "    ✓ victory rejected invalid and extra counts");

  // 4. God mode includes passwords
  g.set_god(true);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"victory"});
  out = g.out.str();
  test::expect_true(out.contains("Password") && out.contains("Gov Pass"));
  test::expect_true(out.contains("secret1") && out.contains("secret2"));
  test::expect_true(out.contains("govsec1") && out.contains("govsec2"));
  std::println(std::cout, "    ✓ victory god mode details succeeded");

  // 5. JSON mode
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"victory", "2"});
  out = g.out.str();
  test::expect_contains(out, R"("type":"race")");
  test::expect_contains(out, R"("name":"Terrans")");
  test::expect_contains(out, R"("name":"Martians")");
  g.set_ui_mode(UiMode::ASCII);

  // 6. God, Guest, and dissolved races mark no_count=true in
  // create_victory_list and compute_power_blocks aggregates allied member power
  TestWorldBuilder(ctx)
      .add_race("Visitor", 100.0, false, player_t{4})
      .add_race("Fallen", 100.0, false, player_t{5});
  ctx.em.mutate_race(4, [](Race& r) { r.set_role(RaceRole::Guest); });
  ctx.em.mutate_race(5, [](Race& r) { r.set_dissolved(true); });
  const auto vics = create_victory_list(ctx.em);
  test::expect_eq(vics.size(), 5U);

  ctx.em.mutate_block(2, [](Block& b) {
    b.invite(player_t{2});
    b.pledge(player_t{2});
  });
  compute_power_blocks(ctx.em);

  ctx.verify_universe_invariants();
}

void test_victory_sparse_player_ids() {
  std::println(std::cout, "Test: victory command handles sparse player IDs");

  TestContext ctx;
  TestWorldBuilder(ctx)
      .add_race("Terrans", 100.0, false, 1)
      .add_race("Vulcans", 120.0, false, 4);

  ctx.em.mutate_race(1, [](Race& r) { r.set_victory_score(100); });
  ctx.em.mutate_race(4, [](Race& r) { r.set_victory_score(250); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);
  g.race = ctx.em.peek_race(g.player());

  // 1. victory (all players) - both Terrans (1) and Vulcans (4) present
  g.out.str("");
  ctx.assert_dispatch_success(g, {"victory"});
  std::string out = g.out.str();
  test::expect_contains(out, "PLAYER RANKINGS");
  test::expect_true(out.contains("Terrans") && out.contains("Vulcans"));

  // 2. victory 1 - only top rank (Vulcans)
  g.out.str("");
  ctx.assert_dispatch_success(g, {"victory", "1"});
  out = g.out.str();
  test::expect_contains(out, "Vulcans");
  test::expect_false(out.contains("Terrans"));

  // 3. victory 10 - clamped to total (2), both present
  g.out.str("");
  ctx.assert_dispatch_success(g, {"victory", "10"});
  out = g.out.str();
  test::expect_true(out.contains("Terrans") && out.contains("Vulcans"));

  std::println(std::cout, "    ✓ victory sparse player IDs succeeded");
}

}  // namespace

int main() {
  test_victory_dispatch();
  test_victory_sparse_player_ids();

  std::println(std::cout, "All victory tests passed!");
  return 0;
}
