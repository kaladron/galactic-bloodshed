// SPDX-License-Identifier: Apache-2.0

/// \file move_test.cc
/// \brief Unit tests for get_move() numeric (1-9) and vi-key directional
/// mappings, boundary conditions, and cylindrical wrapping.

import dallib;
import gb.entities;
import gb.mechanics;
import gb.presentation.combat;
import gb.services;
import gb.turn;
import test;
import std;

int main() {
  // Create a test planet with known dimensions
  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 8}};

  // Test numeric direction mappings (1-9, excluding 5)

  // Direction '1' (southwest): x-1, y+1 with x-wrapping
  {
    auto result = get_move(planet, '1', {5, 3});
    test::expect_eq(result.x, 4);
    test::expect_eq(result.y, 4);

    // Test x-wrapping at left boundary
    result = get_move(planet, '1', {0, 3});
    test::expect_eq(result.x, 9);  // wraps to Maxx-1
    test::expect_eq(result.y, 4);
  }

  // Direction '2' (south): x unchanged, y+1
  {
    auto result = get_move(planet, '2', {5, 3});
    test::expect_eq(result.x, 5);
    test::expect_eq(result.y, 4);
  }

  // Direction '3' (southeast): x+1, y+1 with x-wrapping
  {
    auto result = get_move(planet, '3', {5, 3});
    test::expect_eq(result.x, 6);
    test::expect_eq(result.y, 4);

    // Test x-wrapping at right boundary
    result = get_move(planet, '3', {9, 3});
    test::expect_eq(result.x, 0);  // wraps to 0
    test::expect_eq(result.y, 4);
  }

  // Direction '4' (west): x-1, y unchanged with x-wrapping
  {
    auto result = get_move(planet, '4', {5, 3});
    test::expect_eq(result.x, 4);
    test::expect_eq(result.y, 3);

    // Test x-wrapping at left boundary
    result = get_move(planet, '4', {0, 3});
    test::expect_eq(result.x, 9);  // wraps to Maxx-1
    test::expect_eq(result.y, 3);
  }

  // Direction '6' (east): x+1, y unchanged with x-wrapping
  {
    auto result = get_move(planet, '6', {5, 3});
    test::expect_eq(result.x, 6);
    test::expect_eq(result.y, 3);

    // Test x-wrapping at right boundary
    result = get_move(planet, '6', {9, 3});
    test::expect_eq(result.x, 0);  // wraps to 0
    test::expect_eq(result.y, 3);
  }

  // Direction '7' (northwest): x-1, y-1 with x-wrapping
  {
    auto result = get_move(planet, '7', {5, 3});
    test::expect_eq(result.x, 4);
    test::expect_eq(result.y, 2);

    // Test x-wrapping at left boundary
    result = get_move(planet, '7', {0, 3});
    test::expect_eq(result.x, 9);  // wraps to Maxx-1
    test::expect_eq(result.y, 2);
  }

  // Direction '8' (north): x unchanged, y-1
  {
    auto result = get_move(planet, '8', {5, 3});
    test::expect_eq(result.x, 5);
    test::expect_eq(result.y, 2);
  }

  // Direction '9' (northeast): x+1, y-1 with x-wrapping
  {
    auto result = get_move(planet, '9', {5, 3});
    test::expect_eq(result.x, 6);
    test::expect_eq(result.y, 2);

    // Test x-wrapping at right boundary
    result = get_move(planet, '9', {9, 3});
    test::expect_eq(result.x, 0);  // wraps to 0
    test::expect_eq(result.y, 2);
  }

  // Test letter direction mappings (vi-like movement keys)

  // 'b' maps to '1' (southwest)
  {
    auto result = get_move(planet, 'b', {5, 3});
    test::expect_eq(result.x, 4);
    test::expect_eq(result.y, 4);
  }

  // 'k' maps to '2' (south)
  {
    auto result = get_move(planet, 'k', {5, 3});
    test::expect_eq(result.x, 5);
    test::expect_eq(result.y, 4);
  }

  // 'n' maps to '3' (southeast)
  {
    auto result = get_move(planet, 'n', {5, 3});
    test::expect_eq(result.x, 6);
    test::expect_eq(result.y, 4);
  }

  // 'h' maps to '4' (west)
  {
    auto result = get_move(planet, 'h', {5, 3});
    test::expect_eq(result.x, 4);
    test::expect_eq(result.y, 3);
  }

  // 'l' maps to '6' (east)
  {
    auto result = get_move(planet, 'l', {5, 3});
    test::expect_eq(result.x, 6);
    test::expect_eq(result.y, 3);
  }

  // 'y' maps to '7' (northwest)
  {
    auto result = get_move(planet, 'y', {5, 3});
    test::expect_eq(result.x, 4);
    test::expect_eq(result.y, 2);
  }

  // 'j' maps to '8' (north)
  {
    auto result = get_move(planet, 'j', {5, 3});
    test::expect_eq(result.x, 5);
    test::expect_eq(result.y, 2);
  }

  // 'u' maps to '9' (northeast)
  {
    auto result = get_move(planet, 'u', {5, 3});
    test::expect_eq(result.x, 6);
    test::expect_eq(result.y, 2);
  }

  // Test boundary conditions for y-coordinates (no wrapping)

  // Moving south from bottom edge
  {
    auto result = get_move(planet, '2', {5, 7});  // Maxy-1
    test::expect_eq(result.x, 5);
    test::expect_eq(result.y, 8);  // Can go beyond Maxy
  }

  // Moving north from top edge
  {
    auto result = get_move(planet, '8', {5, 0});
    test::expect_eq(result.x, 5);
    test::expect_eq(result.y, -1);  // Can go below 0
  }

  // Test edge cases with different planet sizes

  // Test with minimal planet size
  Planet small_planet{PlanetId{1, 2}, PlanetType::ASTEROID, Coordinates{2, 3}};

  {
    // Test wrapping on small planet
    auto result = get_move(small_planet, '6', {1, 1});  // east from x=1
    test::expect_eq(result.x, 0);                       // wraps to 0
    test::expect_eq(result.y, 1);

    result = get_move(small_planet, '4', {0, 1});  // west from x=0
    test::expect_eq(result.x, 1);                  // wraps to Maxx-1
    test::expect_eq(result.y, 1);
  }

  // Test invalid directions (should return original coordinates)
  {
    auto result =
        get_move(planet, '5', {5, 3});  // '5' is not a valid direction
    test::expect_eq(result.x, 5);
    test::expect_eq(result.y, 3);  // unchanged

    result = get_move(planet, 'z', {5, 3});  // 'z' is not a valid direction
    test::expect_eq(result.x, 5);
    test::expect_eq(result.y, 3);  // unchanged

    result = get_move(planet, '0', {5, 3});  // '0' is not a valid direction
    test::expect_eq(result.x, 5);
    test::expect_eq(result.y, 3);  // unchanged
  }

  // Test at exact boundary conditions
  {
    // Test at planet.dimensions().x-1 boundary (rightmost valid position)
    auto result =
        get_move(planet, '6', {9, 3});  // x == dimensions().x-1, moving east
    test::expect_eq(result.x, 0);       // wraps to 0
    test::expect_eq(result.y, 3);

    // Test at x == 0 boundary (leftmost position)
    result = get_move(planet, '4', {0, 3});  // west from x=0
    test::expect_eq(result.x, 9);            // wraps to dimensions().x-1
    test::expect_eq(result.y, 3);
  }

  // Test coordinates preservation in Coordinates struct
  {
    Coordinates start{7, 2};
    auto result = get_move(planet, '6', start);
    test::expect_eq(result.x, 8);
    test::expect_eq(result.y, 2);
    // Verify original coordinates unchanged
    test::expect_eq(start.x, 7);
    test::expect_eq(start.y, 2);
  }

  // Test mech_defend, mech_attack_people, people_attack_mech, and ground_attack
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    const player_t attacker_id = races.empire;
    const player_t defender_id = races.newcomer;
    ctx.em.mutate_race(attacker_id, [](Race& r) {
      r.set_tech(50.0);
      r.set_fighters(5);
      r.set_morale(1000);
      r.set_like(SectorType::SEC_LAND, 1.0);
    });
    ctx.em.mutate_race(defender_id, [](Race& r) {
      r.set_tech(20.0);
      r.set_fighters(2);
      r.set_morale(500);
      r.set_like(SectorType::SEC_LAND, 1.0);
    });

    auto& registry = get_test_session_registry();
    GameObj g(ctx.em, registry, attacker_id, governor_t{1});
    ctx.setup_game_obj(g, attacker_id, 1);
    g.set_scope_planet(PlanetId{1, 1});

    // Create a hostile defender AFV landed at (3, 3) with 1 destruct
    const shipnum_t afv_id = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                                 .owned_by(defender_id, 1)
                                 .landed_on(1, 1, Coordinates{3, 3})
                                 .with_crew(1, 0)
                                 .with_guns(guntype_t::MEDIUM, 2)
                                 .with_retaliate(2)
                                 .with_destruct(1)
                                 .with_tech(20.0)
                                 .build();

    const auto* p_earth = ctx.em.peek_planet(1, 1);
    const auto* smap = ctx.em.peek_sectormap(1, 1);
    const Sector& target_sect = smap->get(Coordinates{3, 3});

    // 1. Allied AFVs do not fire on allied troops
    ctx.em.mutate_race(attacker_id,
                       [&](Race& r) { r.declare_alliance_with(defender_id); });
    ctx.em.mutate_race(defender_id,
                       [&](Race& r) { r.declare_alliance_with(attacker_id); });
    ctx.setup_game_obj(g, attacker_id, 1);
    population_t entering_troops = 1000;
    const auto allied_defend =
        mech_defend(ctx.em, g.race(), &entering_troops, PopulationType::MIL,
                    *p_earth, Coordinates{3, 3}, target_sect);
    test::expect_eq(entering_troops, 1000u);
    test::expect_true(allied_defend.rounds.empty());

    // 2. Hostile AFV engages entering troops and takes counter-attack damage
    // even when its destruct drops to 0 after firing its last shell
    ctx.em.mutate_race(attacker_id,
                       [&](Race& r) { r.rescind_alliance_with(defender_id); });
    ctx.em.mutate_race(defender_id,
                       [&](Race& r) { r.rescind_alliance_with(attacker_id); });
    ctx.setup_game_obj(g, attacker_id, 1);
    seed_rand(42);
    const auto hostile_defend =
        mech_defend(ctx.em, g.race(), &entering_troops, PopulationType::MIL,
                    *p_earth, Coordinates{3, 3}, target_sect);
    test::expect_eq(hostile_defend.rounds.size(), 1u);
    const auto* afv_after = ctx.em.peek_ship(afv_id);
    test::expect_eq(afv_after->destruct(), 0);
    test::expect_true(afv_after->damage() > 0 || !afv_after->alive());

    // 3. Direct mech_attack_people with ignore=false (consumes full salvo)
    ctx.em.mutate_ship(afv_id, [](Ship& s) {
      s.admin_override_alive(true);
      s.repair_damage(100);
      s.admin_override_popn(1);
      s.set_primary_battery(2, guntype_t::MEDIUM);
      s.set_retaliate(2);
      s.admin_override_destruct(5);
    });
    population_t civ = 20;
    population_t mil = 10;
    ctx.em.mutate_ship(afv_id, [&](Ship& s) {
      const auto res = mech_attack_people(
          ctx.em, s, &civ, &mil, *ctx.em.peek_race(defender_id),
          *ctx.em.peek_race(attacker_id), target_sect, false);
      const auto long_msg =
          GB::presentation::render_mech_attack_people_long(res);
      test::expect_contains(long_msg, "Battle at 3,3");
      test::expect_eq(s.destruct(), 3);  // 5 - 2 salvo
    });

    // 4. ground_attack with CIV and MIL attackers
    const auto outcome = ground_attack({
        .attacker = *ctx.em.peek_race(attacker_id),
        .defender = *ctx.em.peek_race(defender_id),
        .attacker_force = 100,
        .attacker_type = PopulationType::CIV,
        .defender_civ = 20,
        .defender_mil = 5,
        .attacker_defense_bonus = 1,
        .defender_defense_bonus = 1,
        .attacker_compatibility = 1.0,
        .defender_compatibility = 1.0,
    });
    test::expect_true(outcome.attack_strength > 0.0);
    test::expect_true(outcome.defense_strength > 0.0);
    test::expect_eq(outcome.surviving_attackers + outcome.attacker_casualties,
                    100);
    test::expect_eq(
        outcome.surviving_defender_civ + outcome.defender_civ_casualties, 20);
    test::expect_eq(
        outcome.surviving_defender_mil + outcome.defender_mil_casualties, 5);
  }

  // Test unit-vector navigation geometry, zero-distance hyperjump guard, and
  // hyperjump / carrier-docking fuel formula parity
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    const player_t pilot = races.empire;

    ctx.em.mutate_star(1, [](Star& s) {
      s.set_coordinates({0.0, 0.0});
      s.set_AP(2, 50);
    });
    ctx.em.mutate_star(2,
                       [](Star& s) { s.set_coordinates({30000.0, 40000.0}); });

    const auto target_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                               .owned_by(pilot, 1)
                               .in_star_orbit(1)
                               .with_coordinates({300.0, 400.0})
                               .with_crew(50, 0)
                               .build();
    const auto chaser_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                               .owned_by(pilot, 1)
                               .in_star_orbit(1)
                               .with_coordinates({0.0, 0.0})
                               .with_crew(50, 0)
                               .with_speed(4)
                               .with_max_speed(9)
                               .with_fuel(500.0)
                               .with_max_fuel(1000.0)
                               .with_tech(100.0)
                               .with_mount(1)
                               .with_crystals(1)
                               .build();

    // 1. Sublight unit-vector step along exact 3-4-5 triangle (0,0) ->
    // (300,400)
    ctx.em.mutate_ship(chaser_id, [&](Ship& s) {
      s.set_ship_destination(target_id);
      moveship(ctx.em, s, false, false, false);
      const double step_len = std::hypot(s.coordinates().x, s.coordinates().y);
      test::expect_true(step_len > 0.0);
      test::expect_true(std::abs(s.coordinates().x - 0.6 * step_len) < 1e-9 &&
                        std::abs(s.coordinates().y - 0.8 * step_len) < 1e-9);
    });

    // 2. compute_hyperjump_fuel vs query_ship_order parity (quadratic & linear)
    ctx.em.mutate_ship(chaser_id, [&](Ship& s) {
      s.set_coordinates({0.0, 0.0});
      s.set_star_destination(2);
      s.install_hyperdrive();
      s.dismount_crystal();
      s.charge_hyperdrive();
      test::expect_true(s.engage_hyperdrive());
      const auto quad_order = query_ship_order(ctx.em, s);
      test::expect_true(std::abs(quad_order.jump_fuel_cost -
                                 compute_hyperjump_fuel(s, 50000.0)) < 1e-12);

      s.install_crystal_mount();
      s.mount_crystal();
      const auto lin_order = query_ship_order(ctx.em, s);
      test::expect_true(lin_order.jump_fuel_cost < quad_order.jump_fuel_cost);
      test::expect_true(std::abs(lin_order.jump_fuel_cost -
                                 compute_hyperjump_fuel(s, 50000.0)) < 1e-12);

      // 3. Hyperjump arrival at exact 3-4-5 standoff along (0,0) ->
      // (30000,40000)
      s.admin_override_fuel(1000.0);
      moveship(ctx.em, s, true, false, false);
      test::expect_true(std::abs(s.coordinates().x -
                                 (30000.0 - 0.6 * 0.9 * SYSTEMSIZE)) < 1e-9);
      test::expect_true(std::abs(s.coordinates().y -
                                 (40000.0 - 0.8 * 0.9 * SYSTEMSIZE)) < 1e-9);

      // 4. Zero-distance hyperjump guard (dist == 0.0 avoids NaN)
      s.set_coordinates({0.0, 0.0});
      s.set_star_destination(1);
      s.install_hyperdrive();
      test::expect_true(s.engage_hyperdrive());
      moveship(ctx.em, s, true, false, false);
      test::expect_true(std::isfinite(s.coordinates().x) &&
                        std::isfinite(s.coordinates().y));
      test::expect_true(std::abs(s.coordinates().x) < 1e-9);
      test::expect_true(std::abs(s.coordinates().y - (-0.9 * SYSTEMSIZE)) <
                        1e-9);
    });

    // 5. Carrier landing consumes exact Ship::docking_fuel_cost(carrier)
    const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                .owned_by(pilot, 1)
                                .in_star_orbit(1)
                                .with_coordinates({0.0, 0.0})
                                .with_crew(100, 0)
                                .build();
    const auto fighter_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                .owned_by(pilot, 1)
                                .in_star_orbit(1)
                                .with_coordinates({3.0, 4.0})
                                .with_crew(1, 0)
                                .with_fuel(20.0)
                                .with_max_fuel(20.0)
                                .build();
    ctx.em.mutate_ship(fighter_id, [&](Ship& fighter) {
      const double expected_fuel =
          fighter.docking_fuel_cost(*ctx.em.peek_ship(carrier_id));
      const auto land_res = land_single_ship(
          ctx.em, fighter, std::format("#{}", carrier_id.value), pilot, 1,
          std::nullopt, false);
      test::expect_true(land_res.has_value());
      test::expect_true(std::abs(land_res->fuel_used - expected_fuel) < 1e-12);
    });
  }

  std::println(std::cout, "All get_move tests passed!");
  return 0;
}
