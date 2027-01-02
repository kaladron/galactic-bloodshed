// SPDX-License-Identifier: Apache-2.0

/// \file ground_attack_test.cc
/// \brief Unit tests for mech_attack_people and people_attack_mech ground
/// combat calculations.

import dallib;
import gb.entities;
import gb.mechanics;
import gb.presentation.combat;
import gb.services;
import gb.turn;
import test;
import std;

void test_mech_attack_people() {
  std::println(std::cout, "Test: mech_attack_people");

  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  Race race{};
  race.set_player_id(player_t{2});
  race.set_name("AttackerRace");
  race.set_tech(10.0);
  race.set_morale(10);
  race.set_like(SectorType::SEC_LAND, 1.0);

  Race alien{};
  alien.set_player_id(player_t{3});
  alien.set_name("DefenderRace");
  alien.set_tech(10.0);
  alien.set_morale(10);
  alien.set_like(SectorType::SEC_LAND, 1.0);

  Sector sect{};
  sect.set_condition(SectorType::SEC_LAND);

  auto ship_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_AFV, Recipient{player_t{2}, Race::leader_id});
  Ship& ship = *ship_ptr;
  ship.set_number(1);
  ship.set_tech(10.0);
  ship.set_armor(10);
  ship.admin_override_popn(10);
  ship.admin_override_destruct(100);
  ship.set_primary_battery(10, guntype_t::HEAVY);
  ship.set_active_battery(PRIMARY);
  ship.set_retaliate(100);

  population_t civ = 100;
  population_t mil = 50;

  const auto res =
      mech_attack_people(em, ship, &civ, &mil, race, alien, sect, true);
  const auto short_buf = GB::presentation::render_mech_attack_people_short(res);
  const auto long_buf = GB::presentation::render_mech_attack_people_long(res);

  test::expect_false(short_buf.empty());
  test::expect_false(long_buf.empty());
  test::expect_contains(long_buf, "Battle at");
  test::expect_eq(res.initial_civ, 100u);
  test::expect_eq(res.initial_mil, 50u);
  test::expect_eq(res.surviving_civ, civ);
  test::expect_eq(res.surviving_mil, mil);

  // Zero-defense and zero-attack edge cases
  population_t zero_civ = 0;
  population_t zero_mil = 0;
  const auto zero_def_res = mech_attack_people(em, ship, &zero_civ, &zero_mil,
                                               race, alien, sect, false);
  test::expect_contains(
      GB::presentation::render_mech_attack_people_short(zero_def_res),
      "slaughtered");

  ship.set_tech(0.0);
  const auto zero_both_res = mech_attack_people(em, ship, &zero_civ, &zero_mil,
                                                race, alien, sect, true);
  test::expect_eq(zero_both_res.attack_strength, 0.0);
  test::expect_eq(zero_both_res.defense_strength, 0.0);

  // Extreme armor and garrison counts do not overflow before widening to double
  auto heavy_mech = TestShipBuilder(ShipType::STYPE_CRUISER)
                        .numbered(2)
                        .owned_by(player_t{2})
                        .with_armor(std::numeric_limits<armor_t>::max())
                        .with_guns(guntype_t::HEAVY, 10)
                        .with_crew(10, 0)
                        .with_destruct(100)
                        .build_in_memory();
  heavy_mech->set_tech(100.0);
  heavy_mech->set_retaliate(100);
  alien.set_fighters(10);
  population_t huge_civ = std::numeric_limits<population_t>::max() / 2;
  population_t huge_mil = huge_civ;
  const auto huge_res = mech_attack_people(em, *heavy_mech, &huge_civ,
                                           &huge_mil, race, alien, sect, true);
  test::expect_true(std::isfinite(huge_res.attack_strength));
  test::expect_true(std::isfinite(huge_res.defense_strength));
  test::expect_gt(huge_res.attack_strength, 0.0);
  test::expect_gt(huge_res.defense_strength, 0.0);

  std::println(
      std::cout,
      "  ✓ mech_attack_people passed (civ remaining={}, mil remaining={})", civ,
      mil);
}

void test_people_attack_mech() {
  std::println(std::cout, "Test: people_attack_mech");

  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t attacker_id = races.newcomer;
  const player_t defender_id = races.nomad;
  ctx.em.mutate_race(attacker_id, [](Race& race) {
    race.set_name("AttackerPeople");
    race.set_tech(10.0);
    race.set_fighters(5);
    race.set_morale(10);
    race.set_like(SectorType::SEC_LAND, 1.0);
  });
  ctx.em.mutate_race(defender_id, [](Race& alien) {
    alien.set_name("MechOwner");
    alien.set_tech(10.0);
    alien.set_morale(10);
    alien.set_like(SectorType::SEC_LAND, 1.0);
  });

  const auto& race = *ctx.em.peek_race(attacker_id);
  const auto& alien = *ctx.em.peek_race(defender_id);

  Sector sect{};
  sect.set_condition(SectorType::SEC_LAND);

  auto ship_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_AFV, Recipient{defender_id, Race::leader_id});
  Ship& ship = *ship_ptr;
  ship.set_tech(10.0);
  ship.set_armor(5);
  ship.admin_override_popn(10);
  ship.admin_override_destruct(100);
  ship.set_primary_battery(5, guntype_t::HEAVY);
  ship.set_active_battery(PRIMARY);
  ship.set_retaliate(100);

  const auto res = people_attack_mech(ctx.em, ship, 100, 50, race, alien, sect,
                                      Coordinates{1, 1});
  const auto short_buf = GB::presentation::render_people_attack_mech_short(res);
  const auto long_buf = GB::presentation::render_people_attack_mech_long(res);

  test::expect_false(short_buf.empty());
  test::expect_false(long_buf.empty());
  test::expect_contains(long_buf, "assault");
  test::expect_eq(res.attacker_civ, 100u);
  test::expect_eq(res.attacker_mil, 50u);

  // Zero-defense and zero-attack edge cases (including mech destruction)
  ship.set_tech(0.0);
  std::ignore = ship.apply_damage(99);
  const auto zero_def_res = people_attack_mech(ctx.em, ship, 100, 50, race,
                                               alien, sect, Coordinates{1, 1});
  test::expect_eq(zero_def_res.defense_strength, 0.0);

  ship.admin_override_alive(true);
  ship.repair_damage(100);
  const auto zero_both_res = people_attack_mech(ctx.em, ship, 0, 0, race, alien,
                                                sect, Coordinates{1, 1});
  test::expect_eq(zero_both_res.attack_strength, 0.0);
  test::expect_eq(zero_both_res.defense_strength, 0.0);

  std::println(std::cout, "  ✓ people_attack_mech passed (ship damage={})",
               ship.damage());
}

void test_mech_defend_mcdc() {
  std::println(std::cout, "Test: mech_defend_mcdc");

  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t attacker_id = races.newcomer;
  const player_t defender_id = races.nomad;
  ctx.em.mutate_race(attacker_id, [](Race& r) {
    r.set_tech(10.0);
    r.set_fighters(1);
    r.set_morale(100);
    r.set_like(SectorType::SEC_LAND, 1.0);
  });
  ctx.em.mutate_race(defender_id, [](Race& r) {
    r.set_tech(500.0);
    r.set_fighters(10);
    r.set_morale(5000);
    r.set_like(SectorType::SEC_LAND, 1.0);
  });

  // 1. Friendly AFV at target (ship.owner() == attacker_race.player_id()) ->
  // skipped
  TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
      .owned_by(attacker_id, 1)
      .landed_on(1, 1, Coordinates{3, 3})
      .with_crew(1, 0)
      .with_guns(guntype_t::MEDIUM, 2)
      .with_retaliate(2)
      .with_destruct(5)
      .build();

  // 2. Enemy non-AFV ship at target (ship.type() != ShipType::OTYPE_AFV) ->
  // skipped
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(defender_id, 1)
      .landed_on(1, 1, Coordinates{3, 3})
      .with_crew(5, 0)
      .with_guns(guntype_t::MEDIUM, 2)
      .with_retaliate(2)
      .with_destruct(5)
      .build();

  // 3. Enemy AFV in orbit (not Landed) -> skipped
  TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
      .owned_by(defender_id, 1)
      .in_planet_orbit(1, 1)
      .with_crew(1, 0)
      .with_guns(guntype_t::MEDIUM, 2)
      .with_retaliate(2)
      .with_destruct(5)
      .build();

  // 4. Enemy landed AFV with 0 destruct (ship.retal_strength() == 0) -> skipped
  TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
      .owned_by(defender_id, 1)
      .landed_on(1, 1, Coordinates{3, 3})
      .with_crew(1, 0)
      .with_guns(guntype_t::MEDIUM, 2)
      .with_retaliate(2)
      .with_destruct(0)
      .build();

  // 5. Enemy landed AFV on different sector (ship.land_coords() !=
  // target_coords) -> skipped
  TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
      .owned_by(defender_id, 1)
      .landed_on(1, 1, Coordinates{4, 4})
      .with_crew(1, 0)
      .with_guns(guntype_t::MEDIUM, 2)
      .with_retaliate(2)
      .with_destruct(5)
      .build();

  // 6. Hostile enemy landed AFV #1 at (3, 3) with overwhelming firepower
  const shipnum_t hostile_afv1 = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                                     .owned_by(defender_id, 1)
                                     .landed_on(1, 1, Coordinates{3, 3})
                                     .with_crew(1, 0)
                                     .with_guns(guntype_t::HEAVY, 2)
                                     .with_retaliate(2)
                                     .with_destruct(10)
                                     .with_tech(500.0)
                                     .build();

  // 7. Trailing ship on planet so `if (civ + mil == 0) break;` is exercised
  // after hostile_afv1 wipes out the entering civilian force
  TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
      .owned_by(defender_id, 1)
      .landed_on(1, 1, Coordinates{3, 3})
      .with_crew(1, 0)
      .with_guns(guntype_t::HEAVY, 2)
      .with_retaliate(2)
      .with_destruct(10)
      .with_tech(500.0)
      .build();

  const auto& p_earth = *ctx.em.peek_planet(1, 1);
  const auto& smap = *ctx.em.peek_sectormap(1, 1);
  const Sector& target_sect = smap.get(Coordinates{3, 3});

  // One-way alliance: attacker allied with defender, but defender NOT allied
  // with attacker -> AFV still defends and slaughters the 1 entering civilian!
  ctx.em.mutate_race(attacker_id,
                     [&](Race& r) { r.declare_alliance_with(defender_id); });
  ctx.em.mutate_race(defender_id,
                     [&](Race& r) { r.rescind_alliance_with(attacker_id); });

  population_t entering_civs = 1;
  const auto defend_res =
      mech_defend(ctx.em, *ctx.em.peek_race(attacker_id), &entering_civs,
                  PopulationType::CIV, p_earth, Coordinates{3, 3}, target_sect);
  test::expect_eq(entering_civs, 0u);
  test::expect_eq(defend_res.surviving_people, 0u);
  test::expect_eq(defend_res.rounds.size(), 1u);
  test::expect_false(defend_res.rounds[0].people_counterattack.has_value());
  test::expect_true(ctx.em.peek_ship(hostile_afv1)->alive());

  // Mutual alliance: defender reciprocates alliance -> AFVs do not attack
  ctx.em.mutate_race(defender_id,
                     [&](Race& r) { r.declare_alliance_with(attacker_id); });
  population_t allied_civs = 50;
  const auto allied_res =
      mech_defend(ctx.em, *ctx.em.peek_race(attacker_id), &allied_civs,
                  PopulationType::CIV, p_earth, Coordinates{3, 3}, target_sect);
  test::expect_eq(allied_civs, 50u);
  test::expect_true(allied_res.rounds.empty());

  // Defending AFV exhausts ammo while entering troops survive (`(civ + mil) > 0
  // && ship.retal_strength() == 0`)
  ctx.em.mutate_race(defender_id, [&](Race& r) {
    r.rescind_alliance_with(attacker_id);
    r.set_tech(1.0);
  });
  TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
      .owned_by(defender_id, 1)
      .landed_on(1, 1, Coordinates{5, 5})
      .with_crew(1, 0)
      .with_guns(guntype_t::LIGHT, 1)
      .with_retaliate(1)
      .with_destruct(1)
      .with_tech(1.0)
      .with_armor(10)
      .build();
  population_t entering_troops = 500;
  const auto ammo_res =
      mech_defend(ctx.em, *ctx.em.peek_race(attacker_id), &entering_troops,
                  PopulationType::MIL, p_earth, Coordinates{5, 5}, target_sect);
  test::expect_gt(entering_troops, 0u);
  test::expect_eq(ammo_res.rounds.size(), 1u);
  test::expect_true(ammo_res.rounds[0].people_counterattack.has_value());

  std::println(std::cout, "  ✓ mech_defend_mcdc passed");
}

void test_ground_assault_matrix() {
  std::println(std::cout, "Test: ground_assault_matrix");

  player_t attacker{1};
  player_t defender{2};
  Star star(starnum_t{5});

  test::expect_eq(star.ground_assault_count(attacker, defender), 0U);
  star.record_ground_assault(attacker, defender, 3);
  test::expect_eq(star.ground_assault_count(attacker, defender), 3U);

  // Bounds rejection tests
  test::expect_throws<std::out_of_range>(
      [&] { (void)star.ground_assault_count(player_t{0}, defender); });
  test::expect_throws<std::out_of_range>(
      [&] { (void)star.ground_assault_count(attacker, player_t{0}); });

  // Clear specific pair and all tallies
  star.clear_ground_assaults(attacker, defender);
  test::expect_eq(star.ground_assault_count(attacker, defender), 0U);

  star.record_ground_assault(attacker, defender, 2);
  star.clear_all_ground_assaults();
  test::expect_eq(star.ground_assault_count(attacker, defender), 0U);

  // Zero-defender and zero-attacker ground_attack guard (no 0 * Inf NaN UB)
  Race r1{};
  r1.set_player_id(2);
  r1.set_fighters(5);
  r1.set_morale(10);
  Race r2{};
  r2.set_player_id(3);
  r2.set_fighters(5);
  r2.set_morale(10);
  const auto zero_def = ground_attack({
      .attacker = r1,
      .defender = r2,
      .attacker_force = 50,
      .attacker_type = PopulationType::MIL,
      .defender_civ = 0,
      .defender_mil = 0,
      .attacker_defense_bonus = 1,
      .defender_defense_bonus = 1,
      .attacker_compatibility = 100.0,
      .defender_compatibility = 100.0,
  });
  test::expect_eq(zero_def.surviving_attackers, 50);
  test::expect_eq(zero_def.attacker_casualties, 0);
  test::expect_eq(zero_def.defender_civ_casualties, 0);
  test::expect_eq(zero_def.defender_mil_casualties, 0);
  std::println(std::cout, "  ✓ ground_assault_matrix passed");
}

int main() {
  test_mech_attack_people();
  test_people_attack_mech();
  test_mech_defend_mcdc();
  test_ground_assault_matrix();

  std::println(std::cout, "\n✅ All ground attack tests passed!");
  return 0;
}
