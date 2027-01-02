// SPDX-License-Identifier: Apache-2.0

/// \file power_test.cc
/// \brief Test power command functionality and report output via
/// CommandDescriptor.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import commands;
import std;

namespace {

constexpr player_t p1 = 2;
constexpr player_t p2 = 3;
constexpr player_t p3 = 4;
constexpr player_t p4 = 5;

void test_power_dispatch() {
  std::println(std::cout, "Test: power command dispatch and reporting");

  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, p1);
  world.add_race("Klingons", 100.0, false, p2);
  world.add_race("Romulans", 100.0, false, p3);
  world.add_race("Cardassians", 100.0, false, p4);
  JsonStore store(ctx.db);

  ctx.em.mutate_universe([](Universe& u) {
    u.set_vn_hits(p1, 3);
    u.set_vn_hits(p2, 7);
  });

  ctx.em.mutate_race(p1, [](Race& r) {
    r.set_victory_score(100);
    r.set_translation(p2, 50);
    r.set_translation(p3, 5);
    r.set_translation(p4, 50);
    r.declare_alliance_with(p2);
    r.declare_war_on(p3);
  });
  ctx.em.mutate_race(p2, [](Race& r) {
    r.set_victory_score(150);
    r.set_translation(p1, 50);
    r.declare_alliance_with(p1);
  });
  ctx.em.mutate_race(p3, [](Race& r) { r.declare_war_on(p1); });
  ctx.em.mutate_race(p4, [](Race& r) { r.set_dissolved(true); });

  PowerRepository powers(store);
  powers.save(make_test_power(p1, {.troops = 200,
                                   .popn = 5000,
                                   .ships_owned = 10,
                                   .planets_owned = 2,
                                   .money = 1000}));
  powers.save(make_test_power(p2, {.troops = 400,
                                   .popn = 8000,
                                   .ships_owned = 15,
                                   .planets_owned = 3,
                                   .money = 2000}));

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, p1, governor_t{1});
  ctx.setup_game_obj(g, p1, 1);

  // 1. All players report (covers dissolved + low-knowledge filtering)
  g.out.str("");
  ctx.assert_dispatch_success(g, "power");
  std::string out = g.out.str();
  test::expect_contains(out, "Galactic Bloodshed Power Report");
  test::expect_true(out.contains("Federation") && out.contains("Klingons"));
  test::expect_false(out.contains("Romulans"));
  test::expect_false(out.contains("Cardassians"));
  std::println(std::cout, "    ✓ power all players report succeeded");

  // 2. Specific player filter
  g.out.str("");
  ctx.assert_dispatch_success(g, "power 3");
  out = g.out.str();
  test::expect_contains(out, "Galactic Bloodshed Power Report");
  test::expect_contains(out, "Klingons");
  std::println(std::cout, "    ✓ power target player succeeded");

  // 3. Error case: invalid/dissolved player & extra-arg, plus God/JSON mode
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "power 99");
  test::expect_contains(g.out.str(), "No such player.");
  test::expect_false(g.out.str().contains("Syntax:"));
  ctx.assert_dispatch_rejected(g, "power 5");
  test::expect_contains(g.out.str(), "That player has dissolved.");
  test::expect_false(g.out.str().contains("Syntax:"));
  ctx.assert_dispatch_rejected(g, "power 2 extra");
  test::expect_contains(g.out.str(), "Syntax: power [<player>]");
  std::println(std::cout, "    ✓ power rejected non-existent/dissolved/extra");

  // Power report god view follows session g.god(), not RaceRole::God.
  g.set_god(true);
  ctx.assert_dispatch_success(g, "power");
  test::expect_contains(g.out.str(), "VNs");
  test::expect_not_contains(g.out.str(), "know");
  g.set_god(false);

  ctx.setup_game_obj(g, player_t{1}, 1);
  g.set_god(false);
  ctx.assert_dispatch_success(g, "power");
  test::expect_contains(g.out.str(), "know");
  test::expect_not_contains(g.out.str(), "VNs");

  ctx.setup_game_obj(g, player_t{1}, 1);
  ctx.assert_dispatch_success(g, "power");
  test::expect_contains(g.out.str(), "VNs");

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "power");
  test::expect_contains(g.out.str(), R"("type":"race")");

  ctx.verify_universe_invariants();

  // Intentional missing-Power row defensive path
  {
    const auto suppress = ctx.suppress_auto_invariants();
    powers.remove(p3);
    ctx.em.clear_cache();
    g.set_ui_mode(UiMode::ASCII);
    ctx.assert_dispatch_success(g, "power 4");
    test::expect_false(g.out.str().contains("Romulans"));
  }
}

}  // namespace

int main() {
  test_power_dispatch();

  std::println(std::cout, "All power tests passed!");
  return 0;
}
