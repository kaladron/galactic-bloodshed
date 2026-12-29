// SPDX-License-Identifier: Apache-2.0

/// \file detonate_test.cc
/// \brief Unit tests for detonate command

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

constexpr player_t p1 = 2;
constexpr player_t p2 = 3;
constexpr player_t guest_player = 4;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, p1);
  world.add_race("Klingons", 100.0, false, p2);

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(p1);
    s.mark_inhabited_by(p1);
    s.set_AP(p1, 50);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.mark_explored_by(p1); });

  // Create mine ship (activated)
  TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
      .owned_by(p1, 1)
      .named("Mine")
      .in_star_orbit(1, SystemCoordinates{100.0, 100.0})
      .with_destruct(10)
      .with_on(true)
      .with_size(10)
      .with_tech(10.0)
      .build();

  // Create target ship nearby
  TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
      .owned_by(p2, 1)
      .named("Target")
      .in_star_orbit(1, SystemCoordinates{105.0, 105.0})
      .with_armor(10)
      .with_crew(10, 0)
      .with_size(20)
      .with_tech(10.0)
      .build();
}

void test_detonate_happy_path() {
  TestContext ctx;
  setup_test_world(ctx);

  // Create GameObj
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, p1, governor_t{1});
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_star(1);

  // Execute detonate command: detonate #1
  ctx.assert_dispatch_success(g, "detonate #1");

  std::println(std::cout, "Command output: {}", g.out.str());
  test::expect_contains(g.out.str(), "detonated at");

  // Verify mine was detonated (hard-deleted)
  test::expect_throws<EntityNotFoundError>([&]() { ctx.em.peek_ship(1); });

  // Target ship should either be destroyed (hard-deleted) or damaged
  ctx.em.with_ship(2, [](const Ship& affected_target) {
    test::expect_gt(affected_target.damage(), 0);
  });

  std::println(std::cout,
               "✓ detonate command: Mine detonation persisted to database");

  ctx.verify_universe_invariants();
}

void test_detonate_role_rejection() {
  TestContext ctx;
  setup_test_world(ctx);

  // Create Guest Race
  TestWorldBuilder(ctx).add_race("GuestMineLayer", 100.0, /*guest=*/true,
                                 guest_player);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, guest_player, governor_t{1});
  ctx.setup_game_obj(g, guest_player, 1);
  g.set_scope_star(1);

  ctx.assert_dispatch_rejected(g, "detonate #1");
  test::expect_contains(g.out.str(), "Guest races cannot use this command.");

  ctx.verify_universe_invariants();
}

void test_detonate_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, p1, governor_t{1});
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_star(1);

  // 1. Min/max args check (< 2 or > 2 args)
  ctx.assert_dispatch_rejected(g, "detonate");
  test::expect_contains(g.out.str(), "Syntax: detonate <mine>");
  ctx.assert_dispatch_rejected(g, "detonate #1 extra");
  test::expect_contains(g.out.str(), "Syntax: detonate <mine>");

  // 2. Explicit foreign ship (#2 is owned by p2)
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "detonate #2");
  test::expect_contains(g.out.str(), "You don't own ship #2.");

  // 2b. Owned ship is not a mine
  const auto non_mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                               .owned_by(p1, 1)
                               .in_star_orbit(1)
                               .build();
  ctx.assert_dispatch_rejected(g, std::format("detonate #{}", non_mine_id));

  // 3. Mine is not activated (on = false)
  ctx.em.mutate_ship(1, [](Ship& s) { s.power_off(); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "detonate #1");
  test::expect_contains(g.out.str(), "not activated");

  // 4. Mine is docked (not Spaceborne)
  ctx.em.mutate_ship(1, [](Ship& s) { s.power_on(); });
  test::expect_true(ctx.em.moor_ships(shipnum_t{1}, shipnum_t{2}).has_value());
  ctx.assert_dispatch_rejected(g, "detonate #1");
  test::expect_contains(g.out.str(), "The mine is docked or landed.");
  test::expect_true(ctx.em.unmoor_ships(shipnum_t{1}).has_value());

  // 4b. Active, undocked mine in deep space cannot detonate and emits explicit
  // error while remaining alive
  const auto deep_mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                                .owned_by(p1, 1)
                                .in_deep_space()
                                .with_destruct(10)
                                .with_on(true)
                                .build();
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_rejected(g,
                               std::format("detonate #{}", deep_mine_id.value));
  test::expect_contains(g.out.str(),
                        "Mines cannot be detonated in deep space.");
  test::expect_true(ctx.em.peek_ship(deep_mine_id)->alive());
  g.set_scope_star(1);

  // 5. Mine in planetary orbit detonating against planet surface
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.enter_planet_orbit(PlanetId{1, 1});
    s.set_max_destruct(30);
    s.admin_override_destruct(30);
  });
  ctx.assert_dispatch_success(g, "detonate #1");
  test::expect_contains(g.out.str(), "detonated at");

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_detonate_happy_path();
  test_detonate_role_rejection();
  test_detonate_domain_errors();

  std::println(std::cout, "✓ detonate_test passed!");
  return 0;
}
