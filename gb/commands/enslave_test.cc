// SPDX-License-Identifier: Apache-2.0

/// \file enslave_test.cc
/// \brief Unit tests for enslave command

import commands;
import gb.entities;
import gb.presentation;
import gb.services;
import test;
import std;

namespace {

constexpr player_t enslaver = 2;
constexpr player_t victim = 3;
constexpr player_t guest_player = 4;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, enslaver);
  world.add_race("Klingons", 100.0, false, victim);

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(enslaver);
    s.mark_inhabited_by(enslaver);
    s.set_AP(enslaver, 50);
  });

  // Setup planet info
  ctx.em.mutate_planet(1, 1, [](Planet& planet) {
    planet.mark_explored_by(enslaver);
    planet.admin_override_colony_demographics(enslaver, {.numsectsowned = 5});
    planet.admin_override_colony_demographics(
        victim, {.popn = 1000, .numsectsowned = 5});
    auto& enslaver_col = planet.ensure_colony(enslaver);
    enslaver_col.drain_stockpile();
    enslaver_col.deposit(CommodType::DESTRUCT, 1000);
    auto& victim_col = planet.ensure_colony(victim);
    victim_col.drain_stockpile();
    victim_col.deposit(CommodType::DESTRUCT, 10);
    planet.free_slaves();
  });

  // Create OAP ship in planet orbit with destruct > 0
  TestShipBuilder(ctx.em, ShipType::STYPE_OAP)
      .owned_by(enslaver, 1)
      .named("Observer")
      .in_planet_orbit(1, 1)
      .with_destruct(100)
      .build();
}

void test_enslave_happy_path() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, enslaver, governor_t{1});
  ctx.setup_game_obj(g, enslaver, 1);
  g.set_scope_univ();

  // Enslave victim race
  ctx.assert_dispatch_success(g, "enslave 1");
  test::expect_contains(g.out.str(), "Enslavement successful");
  test::expect_contains(g.out.str(), "0.1% the population");

  // Verify planet is slaved to enslaver
  const auto* planet = ctx.em.peek_planet(1, 1);
  test::expect_true(planet != nullptr);
  test::expect_eq(planet->slaved_to(), enslaver);

  ctx.verify_universe_invariants();
}

void test_enslave_repulsed_and_json() {
  TestContext ctx;
  setup_test_world(ctx);

  // Give defender an orbiting ship with high destruct and an inactive ship
  TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
      .owned_by(victim, 1)
      .in_planet_orbit(1, 1)
      .with_destruct(500)
      .build();
  TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
      .owned_by(victim, 1)
      .in_planet_orbit(1, 1)
      .with_active(false)
      .with_destruct(500)
      .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, enslaver, governor_t{1});
  ctx.setup_game_obj(g, enslaver, 1);
  g.set_scope_univ();

  ctx.assert_dispatch_success(g, "enslave 1");
  test::expect_contains(g.out.str(), "Enslavement repulsed.");
  test::expect_eq(ctx.em.peek_planet(1, 1)->slaved_to(), std::nullopt);

  // Now boost attacker destruct and test JSON mode
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.set_max_destruct(1000);
    s.admin_override_destruct(1000);
  });
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "enslave 1");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"(Enslavement successful.)");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("slaved_to":2)");
  test::expect_contains(g.out.str(), R"("type":"star")");

  ctx.verify_universe_invariants();
}

void test_enslave_insufficient_ap() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set AP to 0
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(enslaver, 0); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, enslaver, governor_t{1});
  ctx.setup_game_obj(g, enslaver, 1);
  g.set_scope_univ();

  ctx.assert_dispatch_rejected(g, "enslave 1");
  test::expect_contains(g.out.str(), "action points");

  ctx.verify_universe_invariants();
}

void test_enslave_role_rejection() {
  TestContext ctx;
  setup_test_world(ctx);

  // Create guest race
  TestWorldBuilder(ctx).add_race("GuestEnslaver", 100.0, true, guest_player);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, guest_player, governor_t{1});
  ctx.setup_game_obj(g, guest_player, 1);
  g.set_scope_univ();

  ctx.assert_dispatch_rejected(g, "enslave 1");
  test::expect_contains(g.out.str(), "Guest races cannot use this command.");

  ctx.verify_universe_invariants();
}

void test_enslave_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, enslaver, governor_t{1});
  ctx.setup_game_obj(g, enslaver, 1);
  g.set_scope_univ();

  // 1. Min/max args check (< 2 or > 2 args)
  ctx.assert_dispatch_rejected(g, "enslave");
  test::expect_contains(g.out.str(), "Syntax: enslave <ship>");
  ctx.assert_dispatch_rejected(g, "enslave #1 extra");
  test::expect_contains(g.out.str(), "Syntax: enslave <ship>");

  // 2. Invalid ship string & non-existent ship
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "enslave invalid");
  test::expect_contains(g.out.str(), "Specify a valid ship number.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "enslave 999");
  test::expect_contains(g.out.str(), "Ship not found.");

  // 3. No aliens on planet
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(victim, {.numsectsowned = 0});
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "enslave 1");
  test::expect_contains(g.out.str(),
                        "There is no one else on this planet to enslave!");

  // 4. No garrison on planet
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(enslaver, {.numsectsowned = 0});
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "enslave 1");
  test::expect_contains(g.out.str(),
                        "You don't have a garrison on the planet.");

  // 5. Ship not orbiting a planet
  ctx.em.mutate_ship(1, [](Ship& s) { s.enter_star_orbit(1); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "enslave 1");
  test::expect_contains(g.out.str(), "doesn't orbit a planet.");

  // 6. Ship not an OAP
  const auto cargo_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                            .owned_by(enslaver, 1)
                            .in_planet_orbit(1, 1)
                            .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, std::format("enslave {}", cargo_id.value));
  test::expect_contains(g.out.str(), "not an Ob Asst Pltfrm");

  // 7. Ship owned by another player
  ctx.em.mutate_ship(
      1, [](Ship& s) { s.set_commander(Recipient{victim, Race::leader_id}); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "enslave 1");

  ctx.verify_universe_invariants();
}

void test_enslave_maxplayers_boundary() {
  TestContext ctx;
  TestWorldBuilder(ctx)
      .add_race("Enslavers", 100.0, false, enslaver)
      .add_race("VictimMax", 100.0, false, player_t{100})
      .add_star("TestStar", 100, starnum_t{1})
      .add_planet(1, PlanetType::EARTH);

  ctx.em.mutate_planet(1, 1, [](Planet& planet) {
    planet.admin_override_colony_demographics(enslaver, {.numsectsowned = 5});
    planet.admin_override_colony_demographics(
        100, {.popn = 1000, .numsectsowned = 5});
    auto& enslaver_col = planet.ensure_colony(enslaver);
    enslaver_col.drain_stockpile();
    enslaver_col.deposit(CommodType::DESTRUCT, 1000);
    auto& p100_col = planet.ensure_colony(100);
    p100_col.drain_stockpile();
    p100_col.deposit(CommodType::DESTRUCT, 10);
    planet.free_slaves();
  });

  TestShipBuilder(ctx.em, ShipType::STYPE_OAP)
      .owned_by(enslaver, 1)
      .named("Observer")
      .in_planet_orbit(1, 1)
      .with_destruct(100)
      .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, enslaver, governor_t{1});
  ctx.setup_game_obj(g, enslaver, 1);
  g.set_scope_univ();

  ctx.assert_dispatch_success(g, "enslave 1");
  test::expect_contains(g.out.str(), "Enslavement successful");

  const auto* planet = ctx.em.peek_planet(1, 1);
  test::expect_true(planet != nullptr);
  test::expect_eq(planet->slaved_to(), enslaver);

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_enslave_happy_path();
  test_enslave_repulsed_and_json();
  test_enslave_insufficient_ap();
  test_enslave_role_rejection();
  test_enslave_domain_errors();
  test_enslave_maxplayers_boundary();

  std::println(std::cout, "✓ enslave_test passed!");
  return 0;
}
