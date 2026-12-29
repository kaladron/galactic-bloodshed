// SPDX-License-Identifier: Apache-2.0

/// \file bombard_test.cc
/// \brief Unit tests for bombard command

import commands;
import gb.entities;
import gb.mechanics;
import gb.services;
import test;
import std;

namespace {

constexpr player_t attacker = 2;
constexpr player_t defender = 3;
constexpr player_t guest_player = 4;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, attacker);
  world.add_race("Klingons", 100.0, false, defender);

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(attacker);
    s.mark_inhabited_by(attacker);
    s.set_AP(attacker, 50);
    s.mark_explored_by(defender);
    s.mark_inhabited_by(defender);
    s.set_AP(defender, 50);
  });

  // Configure target sector (5,5) on planet (1,1) for defender
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& sect = smap.get(Coordinates{5, 5});
    sect.set_condition(SectorType::SEC_LAND);
    sect.set_popn_exact(100);
    sect.set_owner(defender);
    sect.set_troops(10);
  });
  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.mark_explored_by(attacker);
    planet.mark_explored_by(defender);
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  // Create attacker ship in orbit with guns and ammo
  TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
      .owned_by(attacker, 1)
      .named("Battleship")
      .in_planet_orbit(1, 1)
      .with_guns(guntype_t::LIGHT, 10)
      .with_destruct(100)
      .with_crew(10, 10)
      .with_fuel(1000.0)
      .build();
}

void test_bombard_happy_paths() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Execute bombard command on sector 5,5 with strength 10 (deducts 1 Star AP
  // dynamically)
  ctx.assert_dispatch_success(g, "bombard #1 5,5 10", 1);

  // Verify ship and planet still exist in database (persisted via
  // EntityManager)
  const auto* ship = ctx.em.peek_ship(1);
  test::expect_true(ship != nullptr);
  test::expect_eq(ship->number(), 1);
  test::expect_lt(ship->destruct(), 100);  // Ammo consumed

  const auto* planet_after = ctx.em.peek_planet(1, 1);
  test::expect_true(planet_after != nullptr);

  // Verify sector map persisted and target was damaged
  const auto* smap_after = ctx.em.peek_sectormap(1, 1);
  test::expect_true(smap_after != nullptr);

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "bombard #1 5,5 10", 1);
  test::expect_contains(g.out.str(), R"("type":"combat_event")");
  test::expect_contains(g.out.str(), R"("kind":"bombard")");
  test::expect_contains(g.out.str(), R"("sectors_destroyed":)");

  ctx.verify_universe_invariants();
}

void test_bombard_insufficient_ap() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set Star AP to 0
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(attacker, 0); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_rejected(g, "bombard #1 5,5 10");
  test::expect_contains(g.out.str(), "action points");

  ctx.verify_universe_invariants();
}

void test_bombard_role_and_scope_rejections() {
  TestContext ctx;
  setup_test_world(ctx);

  // Create Guest Race
  TestWorldBuilder(ctx).add_race("GuestAttacker", 100.0, /*guest=*/true,
                                 guest_player);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, guest_player, governor_t{1});

  // 1. Guest race rejection
  ctx.setup_game_obj(g, guest_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_rejected(g, "bombard #1 5,5 10");
  test::expect_contains(g.out.str(), "Guest races cannot use this command.");

  // 2. Scope rejection (LEVEL_UNIV is not allowed for bombard)
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_univ();

  ctx.assert_dispatch_rejected(g, "bombard #1 5,5 10");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");

  ctx.verify_universe_invariants();
}

void test_bombard_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Min args check (< 2 args) and max args check (> 4 args)
  ctx.assert_dispatch_rejected(g, "bombard");
  test::expect_contains(g.out.str(),
                        "Syntax: bombard <ship> [<x,y> [<strength>]]");

  ctx.assert_dispatch_rejected(g, "bombard #1 5,5 10 extra");
  test::expect_contains(g.out.str(),
                        "Syntax: bombard <ship> [<x,y> [<strength>]]");

  // 2. Inactive ship
  ctx.em.mutate_ship(1, [](Ship& s) { s.set_active(false); });
  ctx.assert_dispatch_rejected(g, "bombard #1 5,5 10");
  test::expect_contains(g.out.str(), "inactive");

  ctx.verify_universe_invariants();
}

void test_bombard_preconditions_afv_and_retaliation() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  const ap_t ap_before = ctx.em.peek_star(1)->AP(attacker);

  // 1. Invalid sector format and out-of-bounds sector do NOT deduct Star AP
  ctx.assert_dispatch_rejected(g, "bombard #1 bad_coords 10");
  test::expect_contains(g.out.str(), "Invalid sector format.");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), ap_before);

  ctx.assert_dispatch_rejected(g, "bombard #1 99,99 10");
  test::expect_contains(g.out.str(), "Illegal sector.");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), ap_before);

  // 2. Non-numeric, zero, or negative strength does NOT deduct Star AP
  for (const std::string_view bad_strength : {"abc", "0", "-5"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(
        g, std::format("bombard #1 5,5 {}", bad_strength));
    test::expect_contains(g.out.str(),
                          "Invalid strength: expected a positive integer.");
    test::expect_contains(g.out.str(),
                          "Syntax: bombard <ship> [<x,y> [<strength>]]");
    test::expect_eq(ctx.em.peek_star(1)->AP(attacker), ap_before);
  }

  const auto saved_destruct = ctx.em.peek_ship(1)->destruct();
  ctx.em.mutate_ship(1, [](Ship& s) { s.admin_override_destruct(0); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "bombard #1 5,5");
  test::expect_contains(g.out.str(), "No attack.");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), ap_before);
  ctx.em.mutate_ship(1, [&](Ship& s) {
    s.admin_override_destruct(saved_destruct);
    const auto neg_res = bombard_single_ship(
        ctx.em, s, "5,5", weapon_power_t{-1}, attacker, false);
    test::expect_false(neg_res.has_value());
    test::expect_eq(neg_res.error().reason, BombardErrorReason::NoAttack);
  });

  // 3. Spaceborne AFV cannot bombard
  const auto afv_id = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                          .owned_by(attacker, 1)
                          .in_planet_orbit(1, 1)
                          .with_guns(guntype_t::LIGHT, 5)
                          .with_destruct(20)
                          .with_crew(5, 5)
                          .build();
  ctx.assert_dispatch_rejected(g, std::format("bombard #{} 5,5", afv_id.value));
  test::expect_contains(g.out.str(), "This ship is not landed on the planet.");

  // 4. Landed AFV must be adjacent to target sector; adjacent sector succeeds
  // without planetary retaliation
  ctx.em.mutate_ship(afv_id, [](Ship& s) { s.land_on_planet({0, 0}); });
  ctx.assert_dispatch_rejected(g, std::format("bombard #{} 5,5", afv_id.value));
  test::expect_contains(g.out.str(), "You are not adjacent to that sector.");

  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& adj = smap.get({0, 1});
    adj.set_condition(SectorType::SEC_SEA);
    adj.set_type(SectorType::SEC_SEA);
    adj.set_owner(defender);
    adj.set_popn_exact(100);
  });
  ctx.assert_dispatch_success(g, std::format("bombard #{} 0,1 5", afv_id.value),
                              1);
  ctx.em.mutate_star(1,
                     [ap_before](Star& s) { s.set_AP(attacker, ap_before); });

  // 5. Planetary defense network blocks orbital bombardment without AP loss
  const auto pdef_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                           .owned_by(defender, 1)
                           .landed_on(1, 1, {5, 5})
                           .with_guns(guntype_t::MEDIUM, 5)
                           .with_destruct(20)
                           .with_crew(5, 5)
                           .build();
  ctx.assert_dispatch_rejected(g, "bombard #1 5,5 10");
  test::expect_contains(g.out.str(), "Target has planetary defense networks.");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), ap_before);

  // Remove planetary defense network
  ctx.em.mutate_ship(pdef_id, [&](Ship& s) { ctx.em.destroy_ship(s); });

  // 6. Laser bombardment + planetary defense gun retaliation + orbital
  // protector ship retaliation + random sector selection
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.install_laser();
    s.set_fire_laser(5);
    s.install_crystal_mount();
    s.mount_crystal();
    s.set_planet_defense(true);
  });
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    for (int y = 0; y < 2; ++y) {
      for (int x = 0; x < 10; ++x) {
        auto& s = smap.get({x, y});
        s.set_owner(defender);
        s.set_popn_exact(1000);
        s.set_mobilization(100);
      }
    }
    auto& target = smap.get({5, 5});
    target.set_condition(SectorType::SEC_WASTED);
    target.set_owner(defender);
    target.set_popn_exact(50000);
    target.set_troops(50000);
  });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
    p.admin_override_colony_demographics(defender, {.guns = 3});
    auto& col = p.ensure_colony(defender);
    col.drain_stockpile();
    col.deposit(CommodType::DESTRUCT, 5);
  });
  const auto protector_id = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                                .owned_by(defender, 1)
                                .in_planet_orbit(1, 1)
                                .with_guns(guntype_t::LIGHT, 5)
                                .with_destruct(50)
                                .with_crew(10, 10)
                                .with_fuel(500.0)
                                .build();
  ctx.em.mutate_ship(protector_id, [](Ship& s) { s.set_planet_defense(true); });

  const auto inactive_protector_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
          .owned_by(defender, 1)
          .in_planet_orbit(1, 1)
          .with_guns(guntype_t::LIGHT, 5)
          .with_destruct(50)
          .with_crew(10, 10)
          .build();
  ctx.em.mutate_ship(inactive_protector_id, [](Ship& s) {
    s.set_planet_defense(true);
    s.set_active(false);
  });

  // Bombard with excessive strength (clamped to maxstrength) on (5,5)
  ctx.assert_dispatch_success(g, "bombard #1 5,5 999", 1);
  test::expect_contains(g.out.str(), "Laser strength set to");
  test::expect_lt(ctx.em.peek_planet(1, 1)->colony(defender).commodity(
                      CommodType::DESTRUCT),
                  5, g.out.str());
  test::expect_lt(ctx.em.peek_ship(protector_id)->destruct(), 50);

  // Bombard retaliation still fires when colony destruct exceeds INT32_MAX
  const resource_t huge_destruct =
      static_cast<resource_t>(std::numeric_limits<weapon_power_t>::max()) + 1;
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.admin_override_colony_demographics(defender, {.guns = 3});
    auto& col = p.ensure_colony(defender);
    col.drain_stockpile();
    col.deposit(CommodType::DESTRUCT, huge_destruct);
  });
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.set_armor(100);
    s.admin_override_damage(0);
    s.add_fuel(100.0);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, "bombard #1 5,5 5", 1);
  test::expect_lt(ctx.em.peek_planet(1, 1)->colony(defender).commodity(
                      CommodType::DESTRUCT),
                  huge_destruct, g.out.str());

  // Bombard with omitted coordinates (random sector selection)
  ctx.assert_dispatch_success(g, "bombard #1", 1);
}

void test_bombard_crystal_overload_burnout_and_explosion() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Friendly OTYPE_PLANDEF on the planet does NOT block bombardment
  const auto friendly_pdef = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                                 .owned_by(attacker, 1)
                                 .landed_on(1, 1, {2, 2})
                                 .with_guns(guntype_t::MEDIUM, 5)
                                 .with_destruct(20)
                                 .with_crew(5, 5)
                                 .build();
  ctx.assert_dispatch_success(g, "bombard #1 5,5 1", 1);
  ctx.em.mutate_ship(friendly_pdef, [&](Ship& s) { ctx.em.destroy_ship(s); });

  // 2. Non-lethal crystal burnout during laser bombardment commits and deducts
  // 1 Star AP
  shipnum_t burnout_bomber = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                                 .owned_by(attacker, 1)
                                 .named("BurnoutBomber")
                                 .in_planet_orbit(1, 1)
                                 .with_crew(10, 10)
                                 .with_fuel(1000.0)
                                 .build();
  ctx.em.mutate_ship(burnout_bomber, [](Ship& s) {
    s.set_tech(2.0);
    s.install_laser();
    s.set_fire_laser(1);
    s.install_crystal_mount();
    s.mount_crystal();
  });

  bool burned_out = false;
  for (int attempt = 0; attempt < 40 && !burned_out; ++attempt) {
    ctx.em.mutate_star(1, [](Star& s) { s.set_AP(attacker, 10); });
    g.out.str("");
    ctx.assert_dispatch_success(
        g, std::format("bombard #{} 5,5 1", burnout_bomber.value), 1);
    const auto* s = ctx.em.peek_ship(burnout_bomber);
    test::expect_true(s != nullptr && s->alive());
    if (!s->mounted()) {
      burned_out = true;
      test::expect_eq(s->fire_laser(), 0u);
      test::expect_contains(g.out.str(), "No attack.");
      test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 9);
    }
  }
  test::expect_true(burned_out);

  // 3. Lethal crystal explosion during laser bombardment commits ship
  // destruction and deducts 1 Star AP
  shipnum_t explode_bomber = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                                 .owned_by(attacker, 1)
                                 .named("ExplodeBomber")
                                 .in_planet_orbit(1, 1)
                                 .with_crew(10, 10)
                                 .with_fuel(30000.0)
                                 .build();
  ctx.em.mutate_ship(explode_bomber, [](Ship& s) {
    s.set_tech(0.0);
    s.install_laser();
    s.set_fire_laser(10000);
    s.install_crystal_mount();
    s.mount_crystal();
  });
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(attacker, 5); });
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("bombard #{} 5,5 10000", explode_bomber.value), 1);
  test::expect_contains(g.out.str(), "No attack.");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 4);
  test::expect_throws<EntityNotFoundError>(
      [&]() { ctx.em.peek_ship(explode_bomber); });

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_bombard_happy_paths();
  test_bombard_insufficient_ap();
  test_bombard_role_and_scope_rejections();
  test_bombard_domain_errors();
  test_bombard_preconditions_afv_and_retaliation();
  test_bombard_crystal_overload_burnout_and_explosion();

  std::println(std::cout, "✓ bombard_test passed!");
  return 0;
}
