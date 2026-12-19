// SPDX-License-Identifier: Apache-2.0

/// \file deploy_test.cc
/// \brief Unit tests for the deploy command.

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

constexpr player_t p1 = 2;
constexpr player_t p2 = 3;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, p1);
  world.add_race("Klingons", 100.0, false, p2);
  ctx.em.mutate_race(p1, [](Race& r) { r.set_fighters(10); });

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(p1);
    s.mark_inhabited_by(p1);
    s.set_AP(p1, 50);
  });

  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{0, 0}).set_owner(0);
    smap.get(Coordinates{0, 0}).set_popn_exact(0);

    smap.get(Coordinates{5, 5}).set_owner(p1);
    smap.get(Coordinates{5, 5}).set_popn_exact(1000);
    smap.get(Coordinates{5, 5}).set_troops(500);
    smap.get(Coordinates{5, 5}).set_condition(SectorType::SEC_MOUNT);

    smap.get(Coordinates{5, 6}).set_owner(p1);
    smap.get(Coordinates{5, 6}).set_popn_exact(0);
    smap.get(Coordinates{5, 6}).set_troops(0);
    smap.get(Coordinates{5, 6}).set_condition(SectorType::SEC_LAND);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.mark_explored_by(p1);
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });
}

void test_deploy_happy_paths_and_json() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  ctx.assert_dispatch_success(g, {"deploy", "5,5", "k", "200"});

  ctx.em.clear_cache();
  const auto* smap = ctx.em.peek_sectormap(1, 1);
  test::expect_true(smap != nullptr);
  test::expect_eq(smap->get(Coordinates{5, 5}).get_troops(), 300);
  test::expect_eq(smap->get(Coordinates{5, 6}).get_troops(), 200);

  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"deploy", "5,5", "k", "100"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"(100 troops moved.)");
  test::expect_contains(g.out.str(), R"("type":"sectors")");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("type":"star")");

  ctx.verify_universe_invariants();
}

void test_deploy_military_assault() {
  TestContext ctx;
  setup_test_world(ctx);

  ctx.em.mutate_race(p1, [](Race& r) {
    r.set_fighters(50);
    r.set_tech(100.0);
    r.set_morale(150);
    r.set_absorb(true);
    r.set_like(SectorType::SEC_LAND, 0.5);
  });

  ctx.em.mutate_race(p2, [](Race& r) {
    r.set_fighters(1);
    r.set_tech(10.0);
    r.set_morale(20);
    r.set_absorb(false);
    r.set_like(SectorType::SEC_LAND, 0.1);
  });

  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{5, 5}).set_owner(p1);
    smap.get(Coordinates{5, 5}).set_popn_exact(500);
    smap.get(Coordinates{5, 5}).set_troops(500);

    smap.get(Coordinates{5, 6}).set_owner(p2);
    smap.get(Coordinates{5, 6}).set_popn_exact(10);
    smap.get(Coordinates{5, 6}).set_troops(10);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  ctx.assert_dispatch_success(g, {"deploy", "5,5", "k", "200"});
  test::expect_contains(g.out.str(), "VICTORY");
  test::expect_contains(g.out.str(), "mil assault");

  ctx.em.clear_cache();
  const auto* smap = ctx.em.peek_sectormap(1, 1);
  test::expect_true(smap != nullptr);
  test::expect_eq(smap->get(Coordinates{5, 6}).get_owner(), p1);
  test::expect_ge(smap->get(Coordinates{5, 6}).get_troops(), 1);
  ctx.verify_universe_invariants();

  ctx.em.mutate_race(p2, [](Race& r) {
    r.set_fighters(100);
    r.set_tech(200.0);
    r.set_morale(200);
    r.set_absorb(false);
    r.set_like(SectorType::SEC_LAND, 1.0);
  });

  ctx.em.mutate_sectormap(1, 1, [](SectorMap& sm) {
    sm.get(Coordinates{5, 7}).set_owner(p2);
    sm.get(Coordinates{5, 7}).set_popn_exact(1000);
    sm.get(Coordinates{5, 7}).set_troops(500);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  g.out.str("");
  ctx.assert_dispatch_success(g, {"deploy", "5,6", "k", "10"});
  test::expect_contains(g.out.str(), "repulsed");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"deploy", "5,5", "k", "10", "extra"});
  test::expect_contains(g.out.str(),
                        "Syntax: deploy <from_sector> <path> [<amount>]");

  TestCommandMatrix(ctx, "deploy")
      .with_valid_argv({"deploy", "5,5", "k", "10"})
      .with_invalid_argv({"deploy", "5,5"})
      .run_matrix(g);

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_deploy_happy_paths_and_json();
  test_deploy_military_assault();

  std::println(std::cout, "✓ deploy_test passed!");
  return 0;
}
