// SPDX-License-Identifier: Apache-2.0

/// \file doship_test.cc
/// \brief Unit tests for doship() turn simulation actions: domass, doown,
/// habitat population/resource growth, and weapon plant production.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import gb.turn;
import test;
import std;

namespace {

void expect_near(double actual, double expected, double tolerance = 1e-5) {
  test::expect_true(std::abs(actual - expected) <= tolerance,
                    std::format("Expected {} to be near {}, difference is {}",
                                actual, expected, std::abs(actual - expected)));
}

Race createTestRace(player_t playernum = player_t{1}) {
  return make_test_race({
      .player = playernum,
      .tech = 50.0,
      .mass = 1.0,
      .birthrate = 0.1,
  });
}

Star createTestStar(starnum_t id = starnum_t{1}) {
  Star star{id, "TestStar"};
  star.set_planet_name(1, "Earth");
  return star;
}

void test_domass_and_doown() {
  TestContext ctx;
  const auto races = ctx.with_races();

  shipnum_t parent_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                            .owned_by(races.empire)
                            .in_star_orbit(1)
                            .build();

  shipnum_t child_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                           .owned_by(races.newcomer)
                           .docked_to(parent_id)
                           .with_crew(10, 0)
                           .build();

  ctx.em.mutate_ship(parent_id, [&](Ship& parent) { doown(parent, ctx.em); });

  const auto* child = ctx.em.peek_ship(child_id);
  test::expect_eq(child->owner(), races.empire);

  ctx.em.mutate_ship(parent_id, [&](Ship& parent) {
    domass(parent, ctx.em);
    test::expect_gt(parent.mass(), 0.0);
  });
}

void test_do_habitat() {
  seed_rand(42);
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_birthrate(0.1); });

  shipnum_t ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                          .owned_by(races.empire)
                          .in_star_orbit(1)
                          .with_fuel(100.0)
                          .with_crew(1000, 1)
                          .with_resource(10)
                          .with_on(true)
                          .build();

  ctx.em.mutate_ship(ship_id, [&](Ship& ship) {
    // crew_ratio = 1000 / 2000 = 0.5, hull_efficiency = 1.0 -> fuse = 50.0 ->
    // produces floor(50.0 * HABITAT_PROD_RATE) = 2 resources for 40.0 fuel.
    do_habitat(ship, ctx.em);
    test::expect_eq(ship.resource(),
                    10 + static_cast<resource_t>(50.0 * HABITAT_PROD_RATE));
    expect_near(ship.fuel(), 100.0 - (2.0 / HABITAT_PROD_RATE));
    test::expect_gt(ship.popn(), 1000);
  });

  // Sub-threshold fuel just under 3 resource batches (nextafter(60.0, 0.0))
  // must produce 2 resources, never rounding up to 3 via 0.05 precision drift.
  shipnum_t boundary_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                              .owned_by(races.empire)
                              .in_star_orbit(1)
                              .with_fuel(std::nextafter(60.0, 0.0))
                              .with_crew(2000, 0)
                              .with_resource(0)
                              .with_on(true)
                              .build();
  ctx.em.mutate_ship(boundary_id, [&](Ship& ship) {
    do_habitat(ship, ctx.em);
    test::expect_eq(ship.resource(), 2);
    expect_near(ship.fuel(), std::nextafter(60.0, 0.0) - 40.0);
  });
}

void test_do_weapon_plant() {
  seed_rand(42);
  TestContext ctx;
  const auto races = ctx.with_races();

  shipnum_t ship_id = TestShipBuilder(ctx.em, ShipType::OTYPE_WPLANT)
                          .owned_by(races.empire)
                          .in_star_orbit(1)
                          .with_fuel(100.0)
                          .with_crew(100, 1)
                          .with_resource(500)
                          .build();

  ctx.em.mutate_ship(ship_id, [&](Ship& ship) {
    const resource_t produced = do_weapon_plant(ship, ctx.em);
    test::expect_gt(produced, 0);
    test::expect_lt(ship.resource(), 500);
  });
}

void test_do_habitat_zero_rate_and_offline() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Case 1: Ship offline (on == 0)
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(100.0)
                       .with_crew(1000, 1)
                       .with_resource(10)
                       .with_on(false)
                       .build();

    ctx.em.mutate_ship(id, [&](Ship& ship) {
      do_habitat(ship, ctx.em);
      expect_near(ship.fuel(), 100.0);
      test::expect_eq(ship.resource(), 10);
    });
  }

  // Case 2: Zero crew (crew_ratio == 0)
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(100.0)
                       .with_crew(0, 1)
                       .with_resource(10)
                       .with_on(true)
                       .build();

    ctx.em.mutate_ship(id, [&](Ship& ship) {
      do_habitat(ship, ctx.em);
      expect_near(ship.fuel(), 100.0);
      test::expect_eq(ship.resource(), 10);
    });
  }

  // Case 3: 100% damage (hull_efficiency == 0)
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(100.0)
                       .with_crew(1000, 1)
                       .with_resource(10)
                       .with_damage(100)
                       .with_on(true)
                       .build();

    ctx.em.mutate_ship(id, [&](Ship& ship) {
      do_habitat(ship, ctx.em);
      expect_near(ship.fuel(), 100.0);
      test::expect_eq(ship.resource(), 10);
    });
  }
}

void test_do_habitat_capacity_capped() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Full resource capacity: available_resource_capacity() == 0
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(100.0)
                       .with_crew(2000, 1)
                       .with_resource(5000)
                       .with_on(true)
                       .build();

    ctx.em.mutate_ship(id, [&](Ship& ship) {
      do_habitat(ship, ctx.em);
      expect_near(ship.fuel(), 100.0);
      test::expect_eq(ship.resource(), 5000);
    });
  }

  // Partial capacity: only 1 unit of resource room
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(100.0)
                       .with_crew(2000, 1)
                       .with_resource(4999)
                       .with_on(true)
                       .build();

    // fuse would be 100.0, add would be 5, but room is only 1.
    // add = 1, fuse = 20.0, fuel consumed = 20.0 -> remaining fuel 80.0
    ctx.em.mutate_ship(id, [&](Ship& ship) {
      do_habitat(ship, ctx.em);
      test::expect_eq(ship.resource(), 5000);
      expect_near(ship.fuel(), 80.0);
    });
  }
}

void test_do_habitat_nested_weapon_plant() {
  seed_rand(42);
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(50.0); });

  shipnum_t hab_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                         .owned_by(races.empire)
                         .in_star_orbit(1)
                         .with_fuel(100.0)
                         .with_crew(100, 1)
                         .with_resource(500)
                         .with_destruct(0)
                         .with_on(true)
                         .build();

  shipnum_t wplant_id = TestShipBuilder(ctx.em, ShipType::OTYPE_WPLANT)
                            .owned_by(races.empire)
                            .docked_to(hab_id)
                            .with_fuel(50.0)
                            .with_crew(50, 0)
                            .with_resource(100)
                            .build();

  // Irradiated (inactive) Weapon Plant and non-Weapon-Plant craft inside a
  // Habitat must not produce destruct or consume stock
  shipnum_t rad_wplant_id = TestShipBuilder(ctx.em, ShipType::OTYPE_WPLANT)
                                .owned_by(races.empire)
                                .docked_to(hab_id)
                                .with_fuel(50.0)
                                .with_crew(50, 0)
                                .with_resource(100)
                                .with_active(false)
                                .build();
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(races.empire)
      .docked_to(hab_id)
      .with_active(true)
      .build();

  ctx.em.mutate_ship(hab_id, [&](Ship& habitat) {
    do_habitat(habitat, ctx.em);
    test::expect_gt(habitat.destruct(), 0);
  });

  const auto* wplant = ctx.em.peek_ship(wplant_id);
  test::expect_lt(wplant->resource(), 100);
  test::expect_lt(wplant->fuel(), 50.0);
  const auto* rad_wplant = ctx.em.peek_ship(rad_wplant_id);
  test::expect_eq(rad_wplant->resource(), 100);
  expect_near(rad_wplant->fuel(), 50.0);

  // Full Habitat destruct magazine does not waste Weapon Plant stock
  const resource_t rem_res = wplant->resource();
  const double rem_fuel = wplant->fuel();
  ctx.em.mutate_ship(hab_id, [&](Ship& habitat) {
    habitat.admin_override_destruct(habitat.max_destruct_capacity());
    do_habitat(habitat, ctx.em);
  });
  test::expect_eq(ctx.em.peek_ship(wplant_id)->resource(), rem_res);
  expect_near(ctx.em.peek_ship(wplant_id)->fuel(), rem_fuel);
}

void test_do_weapon_plant_zero_rate_and_shortages() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Case 1: 100% damage (hull_efficiency == 0)
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::OTYPE_WPLANT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(100.0)
                       .with_crew(100, 1)
                       .with_resource(500)
                       .with_damage(100)
                       .build();

    ctx.em.mutate_ship(id, [&](Ship& ship) {
      const resource_t produced = do_weapon_plant(ship, ctx.em);
      test::expect_eq(produced, 0);
      expect_near(ship.fuel(), 100.0);
      test::expect_eq(ship.resource(), 500);
    });
  }

  // Case 2: Zero crew (crew_ratio == 0)
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::OTYPE_WPLANT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(100.0)
                       .with_crew(0, 1)
                       .with_resource(500)
                       .build();

    ctx.em.mutate_ship(id, [&](Ship& ship) {
      const resource_t produced = do_weapon_plant(ship, ctx.em);
      test::expect_eq(produced, 0);
      expect_near(ship.fuel(), 100.0);
      test::expect_eq(ship.resource(), 500);
    });
  }

  // Case 3: Zero fuel
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::OTYPE_WPLANT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(0.0)
                       .with_crew(100, 1)
                       .with_resource(500)
                       .build();

    ctx.em.mutate_ship(id, [&](Ship& ship) {
      const resource_t produced = do_weapon_plant(ship, ctx.em);
      test::expect_eq(produced, 0);
      test::expect_eq(ship.resource(), 500);
    });
  }

  // Case 4: Zero resource
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::OTYPE_WPLANT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(100.0)
                       .with_crew(100, 1)
                       .with_resource(0)
                       .build();

    ctx.em.mutate_ship(id, [&](Ship& ship) {
      const resource_t produced = do_weapon_plant(ship, ctx.em);
      test::expect_eq(produced, 0);
      expect_near(ship.fuel(), 100.0);
    });
  }

  // Case 5: Non-positive max_output guard
  {
    shipnum_t id = TestShipBuilder(ctx.em, ShipType::OTYPE_WPLANT)
                       .owned_by(races.empire)
                       .in_star_orbit(1)
                       .with_fuel(100.0)
                       .with_crew(100, 1)
                       .with_resource(500)
                       .build();

    ctx.em.mutate_ship(id, [&](Ship& ship) {
      test::expect_eq(do_weapon_plant(ship, ctx.em, 0), 0);
      test::expect_eq(ship.resource(), 500);
      expect_near(ship.fuel(), 100.0);
    });
  }
}

void test_do_weapon_plant_tech_capping_and_consumption() {
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(4.0); });

  shipnum_t id = TestShipBuilder(ctx.em, ShipType::OTYPE_WPLANT)
                     .owned_by(races.empire)
                     .in_star_orbit(1)
                     .with_fuel(100.0)
                     .with_crew(100, 1)
                     .with_resource(500)
                     .build();

  ctx.em.mutate_ship(id, [&](Ship& ship) {
    const resource_t produced = do_weapon_plant(ship, ctx.em);
    // Tech = 4.0 caps production to at most 2
    test::expect_eq(produced, 2);
    test::expect_eq(ship.resource(), 500 - 2 * RES_COST_WPLANT);
    expect_near(ship.fuel(), 100.0 - 2.0 * FUEL_COST_WPLANT);
  });
}

void test_do_meta_infect() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race1 = createTestRace(player_t{1});
  race1.set_number_sexes(2);
  race1.set_likesbest(SectorType::SEC_LAND);

  Race race2 = createTestRace(player_t{2});
  race2.set_number_sexes(2);
  race2.set_fighters(0);

  RaceRepository races(store);
  races.save(race1);
  races.save(race2);

  Star star = createTestStar(starnum_t{1});
  StarRepository(store).save(star);

  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, 2}};
  PlanetRepository(store).save(planet);

  SectorMap smap(planet);
  smap.get({0, 0}).set_owner(0);
  smap.get({0, 0}).set_type(SectorType::SEC_LAND);
  smap.get({1, 0}).set_owner(1);
  smap.get({1, 0}).set_type(SectorType::SEC_LAND);
  smap.get({0, 1}).set_owner(2);
  smap.get({0, 1}).set_type(SectorType::SEC_LAND);
  smap.get({0, 1}).set_troops(0);
  smap.get({1, 1}).set_owner(2);
  smap.get({1, 1}).set_type(SectorType::SEC_LAND);
  smap.get({1, 1}).set_troops(1000);

  SectorRepository(store).save_map(smap);

  // Infect planet sector (2 of the 4 sectors are infectable)
  seed_rand(42);
  for (int attempt = 0;
       attempt < 16 && !planet.colony(player_t{1}).has_sectors(); ++attempt) {
    do_meta_infect(player_t{1}, planet, em);
  }
  test::expect_gt(planet.sectors_owned_by(player_t{1}), 0);
  test::expect_true(planet.is_explored_by(player_t{1}));

  // Verify pod_terraform = false preserves native sector type vs
  // pod_terraform = true terraforming to race.likesbest
  Planet pod_planet{PlanetId{1, 2}, PlanetType::WATER, Coordinates{1, 1}};
  PlanetRepository(store).save(pod_planet);
  SectorMap pod_smap(pod_planet);
  pod_smap.get({0, 0}).set_owner(0);
  pod_smap.get({0, 0}).set_type(SectorType::SEC_SEA);
  pod_smap.get({0, 0}).set_condition(SectorType::SEC_WASTED);
  SectorRepository(store).save_map(pod_smap);

  do_meta_infect(1, pod_planet, em, /*pod_terraform=*/false);
  test::expect_eq(em.peek_sectormap(1, 2)->get({0, 0}).get_condition(),
                  SectorType::SEC_SEA);

  em.mutate_sectormap(1, 2, [](SectorMap& m) { m.get({0, 0}).set_owner(0); });
  do_meta_infect(1, pod_planet, em, /*pod_terraform=*/true);
  test::expect_eq(em.peek_sectormap(1, 2)->get({0, 0}).get_condition(),
                  SectorType::SEC_LAND);

  // Infecting an already-owned enemy sector decrements victim demographics and
  // keeps planet and colony totals synchronized
  Planet enemy_planet{PlanetId{1, 3}, PlanetType::EARTH, Coordinates{1, 1}};
  SectorMap enemy_smap(enemy_planet);
  auto& enemy_sec = enemy_smap.get({0, 0});
  enemy_sec.colonize(player_t{2}, 500);
  enemy_sec.set_troops(0);
  enemy_sec.set_mobilization(40);
  enemy_sec.set_type(SectorType::SEC_DESERT);
  enemy_planet.sync_demographics(enemy_smap);
  PlanetRepository(store).save(enemy_planet);
  SectorRepository(store).save_map(enemy_smap);

  do_meta_infect(player_t{1}, enemy_planet, em, /*pod_terraform=*/true);
  test::expect_eq(enemy_planet.colony(2).sectors_owned(), 0U);
  test::expect_eq(enemy_planet.colony(2).popn(), 0);
  test::expect_eq(enemy_planet.colony(2).mob_points(), 0U);
  test::expect_eq(enemy_planet.colony(1).sectors_owned(), 1U);
  test::expect_eq(enemy_planet.colony(1).popn(), 2);
  test::expect_eq(enemy_planet.colony(1).mob_points(), 40U);
  test::expect_eq(enemy_planet.popn(), 2);
  test::expect_eq(enemy_planet.troops(), 0);
}

void test_intercept_missile_by_pdn() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Create missile targeting Planet (1, 1)
  shipnum_t missile_id = TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
                             .owned_by(races.empire)
                             .in_planet_orbit(1, 1)
                             .targeting_planet(1, 1)
                             .build();

  // 1. Non-PDN ship (shuttle) does not intercept
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(races.newcomer)
      .in_planet_orbit(1, 1)
      .build();

  ctx.em.mutate_ship(missile_id, [&](Ship& m) {
    test::expect_false(intercept_missile_by_pdn(m, ctx.em));
    test::expect_true(m.destination() ==
                      ShipDestination{PlanetDestination{
                          PlanetId{starnum_t{1}, planetnum_t{1}}}});
  });

  // 2. Dead or unlanded orbital PDN does not intercept
  shipnum_t dead_pdn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                              .owned_by(races.newcomer)
                              .landed_on(1, 1, {0, 0})
                              .build();
  ctx.em.mutate_ship(dead_pdn_id, [&](Ship& s) { ctx.em.destroy_ship(s); });

  TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
      .owned_by(races.newcomer)
      .in_planet_orbit(1, 1, SystemCoordinates{15.0, 25.0})
      .with_on(true)
      .build();

  ctx.em.mutate_ship(missile_id, [&](Ship& m) {
    test::expect_false(intercept_missile_by_pdn(m, ctx.em));
    test::expect_true(m.destination() ==
                      ShipDestination{PlanetDestination{
                          PlanetId{starnum_t{1}, planetnum_t{1}}}});
  });

  // 3. Active alive landed PDN intercepts and redirects missile
  shipnum_t pdn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                         .owned_by(races.newcomer)
                         .landed_on(1, 1, {0, 0})
                         .build();

  ctx.em.mutate_ship(missile_id, [&](Ship& m) {
    test::expect_true(intercept_missile_by_pdn(m, ctx.em));
    test::expect_true(m.destination() == ShipDestination{ShipTarget{pdn_id}});
    const auto* pdn = ctx.em.peek_ship(pdn_id);
    test::expect_eq(m.coordinates().x, pdn->coordinates().x);
    test::expect_eq(m.coordinates().y, pdn->coordinates().y);
  });
}

void test_execute_missile_planet_strike() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Colonize sector (5, 3) on Planet (1, 1) owned by Newcomers
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    smap.get(Coordinates{5, 3}).colonize(races.newcomer, 500);
  });

  // 1. Targeted strike with positive coordinate wrapping (15, 3) on 10x10
  // planet -> wraps to (5, 3)
  shipnum_t m1_id = TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
                        .owned_by(races.empire)
                        .in_planet_orbit(1, 1)
                        .targeting_planet(1, 1)
                        .with_destruct(20)
                        .with_impact(Coordinates{15, 3}, /*scatter=*/false)
                        .with_on(true)
                        .build();

  ctx.em.mutate_ship(m1_id, [&](Ship& m) {
    execute_missile_planet_strike(m, ctx.em);
    test::expect_false(m.alive());
  });

  const auto& smap_after1 = *ctx.em.peek_sectormap(1, 1);
  const auto& sec1 = smap_after1.get(Coordinates{5, 3});
  test::expect_true(sec1.is_wasted() || sec1.get_popn() < 500);

  // 2. Targeted strike with negative coordinate wrapping (-1, 2) on 10x10
  // planet -> wraps to (9, 2)
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    smap.get(Coordinates{9, 2}).colonize(races.newcomer, 500);
  });

  shipnum_t m2_id = TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
                        .owned_by(races.empire)
                        .in_planet_orbit(1, 1)
                        .targeting_planet(1, 1)
                        .with_destruct(20)
                        .with_impact(Coordinates{-1, 2}, /*scatter=*/false)
                        .with_on(true)
                        .build();

  ctx.em.mutate_ship(m2_id, [&](Ship& m) {
    execute_missile_planet_strike(m, ctx.em);
    test::expect_false(m.alive());
  });

  const auto& smap_after2 = *ctx.em.peek_sectormap(1, 1);
  const auto& sec2 = smap_after2.get(Coordinates{9, 2});
  test::expect_true(sec2.is_wasted() || sec2.get_popn() < 500);

  // 3. Scattered strike
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    for (auto& sec : smap) {
      sec.colonize(races.newcomer, 500);
    }
  });

  shipnum_t m3_id = TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
                        .owned_by(races.empire)
                        .in_planet_orbit(1, 1)
                        .targeting_planet(1, 1)
                        .with_destruct(20)
                        .with_impact(Coordinates{0, 0}, /*scatter=*/true)
                        .with_on(true)
                        .build();

  ctx.em.mutate_ship(m3_id, [&](Ship& m) {
    execute_missile_planet_strike(m, ctx.em);
    test::expect_false(m.alive());
  });

  const auto& smap_after3 = *ctx.em.peek_sectormap(1, 1);
  int damaged = 0;
  for (const auto& sec : smap_after3) {
    if (sec.is_wasted() || sec.get_popn() < 500) {
      ++damaged;
    }
  }
  test::expect_gt(damaged, 0);
}

void test_execute_missile_ship_strike() {
  TestContext ctx;
  const auto races = ctx.with_races();

  shipnum_t target_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                            .owned_by(races.newcomer)
                            .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
                            .with_size(10)
                            .with_tech(10.0)
                            .build();

  // 1. Target out of strike range (dist = 500.0, strike_range = 9 * 5.5 * 1.0
  // = 49.5)
  shipnum_t distant_missile_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
          .owned_by(races.empire)
          .in_star_orbit(1, SystemCoordinates{500.0, 0.0})
          .targeting_ship(target_id)
          .with_speed(9)
          .with_destruct(20)
          .with_on(true)
          .build();

  ctx.em.mutate_ship(distant_missile_id, [&](Ship& m) {
    execute_missile_ship_strike(m, ctx.em);
    test::expect_true(m.alive());
  });
  const auto* target_before = ctx.em.peek_ship(target_id);
  test::expect_eq(target_before->damage(), 0);

  // 2. Target within strike range (dist = 10.0 <= 49.5)
  shipnum_t close_missile_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
          .owned_by(races.empire)
          .in_star_orbit(1, SystemCoordinates{10.0, 0.0})
          .targeting_ship(target_id)
          .with_speed(9)
          .with_destruct(20)
          .with_on(true)
          .build();

  ctx.em.mutate_ship(close_missile_id, [&](Ship& m) {
    execute_missile_ship_strike(m, ctx.em);
    test::expect_false(m.alive());
  });
  test::expect_throws<EntityNotFoundError>(
      [&] { ctx.em.peek_ship(target_id); });
}

void test_domissile_integration() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // 1. Missile arrives at planet with landed PDN present -> re-targeted to PDN
  shipnum_t pdn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                         .owned_by(races.newcomer)
                         .landed_on(1, 1, {0, 0})
                         .build();

  shipnum_t m1_id = TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
                        .owned_by(races.empire)
                        .in_planet_orbit(1, 1)
                        .targeting_planet(1, 1)
                        .with_destruct(20)
                        .with_on(true)
                        .build();

  ctx.em.mutate_ship(m1_id, [&](Ship& m) {
    domissile(m, ctx.em);
    test::expect_true(m.alive());
    test::expect_true(m.destination() == ShipDestination{ShipTarget{pdn_id}});
  });

  // Remove PDN for subsequent tests (destroy m1 first so its ShipTarget FK
  // isn't violated)
  ctx.em.mutate_ship(m1_id, [&](Ship& m) { ctx.em.destroy_ship(m); });
  ctx.em.mutate_ship(pdn_id, [&](Ship& s) { ctx.em.destroy_ship(s); });

  // 2. Missile arrives at planet without PDN -> strikes planet surface
  ctx.em.mutate_planet_and_sectors(1, 1, [&](Planet& p, SectorMap& smap) {
    smap.get(Coordinates{2, 2}).colonize(races.newcomer, 500);
    p.sync_demographics(smap);
  });

  shipnum_t m2_id = TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
                        .owned_by(races.empire)
                        .in_planet_orbit(1, 1)
                        .targeting_planet(1, 1)
                        .with_destruct(20)
                        .with_impact(Coordinates{2, 2}, /*scatter=*/false)
                        .with_on(true)
                        .build();

  ctx.em.mutate_ship(m2_id, [&](Ship& m) {
    domissile(m, ctx.em);
    test::expect_false(m.alive());
  });
  const auto& smap = *ctx.em.peek_sectormap(1, 1);
  const auto& sec = smap.get(Coordinates{2, 2});
  test::expect_true(sec.is_wasted() || sec.get_popn() < 500);

  // 3. Missile arrives targeting ship in range -> strikes target
  shipnum_t victim_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                            .owned_by(races.newcomer)
                            .in_planet_orbit(1, 1, SystemCoordinates{0.0, 0.0})
                            .with_size(10)
                            .with_tech(10.0)
                            .build();

  shipnum_t m3_id = TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
                        .owned_by(races.empire)
                        .in_planet_orbit(1, 1, SystemCoordinates{5.0, 0.0})
                        .targeting_ship(victim_id)
                        .with_speed(9)
                        .with_destruct(20)
                        .with_on(true)
                        .build();

  ctx.em.mutate_ship(m3_id, [&](Ship& m) {
    domissile(m, ctx.em);
    test::expect_false(m.alive());
  });
  test::expect_throws<EntityNotFoundError>(
      [&] { ctx.em.peek_ship(victim_id); });

  // 4. Armed missile flying into DIST_TO_LAND via doship() preserves its
  // PlanetDestination and impacts planet instead of becoming an orbital dud;
  // unarmed missile clears its destination and orbits safely
  ctx.em.mutate_planet_and_sectors(1, 1, [&](Planet& p, SectorMap& smap) {
    smap.get(Coordinates{3, 3}).colonize(races.newcomer, 500);
    p.sync_demographics(smap);
  });
  const auto planet_abs =
      ctx.em.peek_planet(1, 1)->absolute_coordinates(*ctx.em.peek_star(1));
  const UniverseCoordinates approach_pos{planet_abs.x + 10.0, planet_abs.y};

  const shipnum_t armed_flight_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
          .owned_by(races.empire)
          .in_planet_orbit(1, 1, approach_pos)
          .targeting_planet(1, 1)
          .with_speed(6)
          .with_fuel(100.0)
          .with_destruct(20)
          .with_impact(Coordinates{3, 3}, /*scatter=*/false)
          .with_on(true)
          .build();
  const shipnum_t unarmed_flight_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
          .owned_by(races.empire)
          .in_planet_orbit(1, 1, approach_pos)
          .targeting_planet(1, 1)
          .with_speed(6)
          .with_fuel(100.0)
          .with_destruct(20)
          .with_on(false)
          .build();

  TurnStats flight_stats{};
  {
    auto barrier = ctx.em.create_deletion_barrier();
    ctx.em.mutate_ship(armed_flight_id, [&](Ship& m) {
      doship(m, /*update=*/true, ctx.em, flight_stats);
      test::expect_true(m.destination() ==
                        ShipDestination{PlanetDestination{
                            PlanetId{starnum_t{1}, planetnum_t{1}}}});
      domissile(m, ctx.em);
      test::expect_false(m.alive());
    });
    ctx.em.mutate_ship(unarmed_flight_id, [&](Ship& m) {
      doship(m, /*update=*/true, ctx.em, flight_stats);
      test::expect_true(m.destination() == ShipDestination{NoDestination{}});
      domissile(m, ctx.em);
      test::expect_true(m.alive());
    });
  }
  const auto& impacted = ctx.em.peek_sectormap(1, 1)->get(Coordinates{3, 3});
  test::expect_true(impacted.is_wasted() || impacted.get_popn() < 500);
}

void test_check_mine_proximity_trigger() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const auto star_origin = ctx.em.peek_star(2)->coordinates();
  ctx.em.mutate_race(races.empire,
                     [&](Race& r) { r.declare_alliance_with(races.nomad); });
  ctx.em.mutate_race(races.nomad,
                     [&](Race& r) { r.declare_alliance_with(races.empire); });

  // Imperium mine at Star 2 (Vega) origin with trigger radius 20
  shipnum_t mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                          .owned_by(races.empire)
                          .in_star_orbit(2, SystemCoordinates{0.0, 0.0})
                          .with_destruct(50)
                          .with_trigger_radius(20)
                          .with_on(true)
                          .build();

  // 1. Enemy ship out of range (distance 25 > 20)
  shipnum_t enemy_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                           .owned_by(races.newcomer)
                           .in_star_orbit(2, SystemCoordinates{25.0, 0.0})
                           .build();

  ctx.em.with_ship(mine_id, [&](const Ship& mine) {
    test::expect_false(check_mine_proximity_trigger(mine, ctx.em));
  });

  // 2. Enemy ship moves into range (distance 15 <= 20)
  ctx.em.mutate_ship(enemy_id, [&](Ship& s) {
    s.set_coordinates(UniverseCoordinates{star_origin.x + 15.0, star_origin.y});
  });
  ctx.em.with_ship(mine_id, [&](const Ship& mine) {
    test::expect_true(check_mine_proximity_trigger(mine, ctx.em));
  });

  // 3. Allied ship in range (distance 5 <= 20) does not trigger
  // Move enemy far away first
  ctx.em.mutate_ship(enemy_id, [&](Ship& s) {
    s.set_coordinates(
        UniverseCoordinates{star_origin.x + 500.0, star_origin.y});
  });
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(races.nomad)
      .in_star_orbit(2, SystemCoordinates{5.0, 0.0})
      .build();
  ctx.em.with_ship(mine_id, [&](const Ship& mine) {
    test::expect_false(check_mine_proximity_trigger(mine, ctx.em));
  });

  // 4. Own ship in range (distance 0 <= 20) does not trigger
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(races.empire)
      .in_star_orbit(2, SystemCoordinates{0.0, 0.0})
      .build();
  ctx.em.with_ship(mine_id, [&](const Ship& mine) {
    test::expect_false(check_mine_proximity_trigger(mine, ctx.em));
  });

  // 5. Offline mine (on = false) does not trigger even with enemy nearby
  ctx.em.mutate_ship(enemy_id, [&](Ship& s) {
    s.set_coordinates(UniverseCoordinates{star_origin.x + 5.0, star_origin.y});
  });
  ctx.em.mutate_ship(mine_id, [](Ship& m) { m.power_off(); });
  ctx.em.with_ship(mine_id, [&](const Ship& mine) {
    test::expect_false(check_mine_proximity_trigger(mine, ctx.em));
  });

  // 6. Dead mine (alive = false) does not trigger
  SimulatedShip dead_mine{*ctx.em.peek_ship(mine_id)};
  dead_mine.power_on();
  dead_mine.mark_destroyed();
  test::expect_false(check_mine_proximity_trigger(dead_mine, ctx.em));

  // 7. Planet-orbit mine triggers only on ships orbiting the same planet
  shipnum_t plan_mine_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
          .owned_by(races.empire)
          .in_planet_orbit(2, 1, SystemCoordinates{0.0, 0.0})
          .with_destruct(50)
          .with_trigger_radius(20)
          .with_on(true)
          .build();

  // Enemy on planet 2 does not trigger planet 1 mine
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(races.newcomer)
      .in_planet_orbit(2, 2, SystemCoordinates{0.0, 0.0})
      .build();
  ctx.em.with_ship(plan_mine_id, [&](const Ship& mine) {
    test::expect_false(check_mine_proximity_trigger(mine, ctx.em));
  });

  // Enemy on planet 1 within range triggers!
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(races.newcomer)
      .in_planet_orbit(2, 1, SystemCoordinates{10.0, 0.0})
      .build();
  ctx.em.with_ship(plan_mine_id, [&](const Ship& mine) {
    test::expect_true(check_mine_proximity_trigger(mine, ctx.em));
  });
}

void test_detonate_mine_against_ships() {
  TestContext ctx;
  const auto races = ctx.with_races();

  shipnum_t mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                          .owned_by(races.empire)
                          .in_star_orbit(2)
                          .with_destruct(50)
                          .with_on(true)
                          .build();

  shipnum_t target_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                            .owned_by(races.newcomer)
                            .in_star_orbit(2)
                            .with_size(10)
                            .with_tech(10.0)
                            .build();

  shipnum_t dead_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                          .owned_by(races.newcomer)
                          .in_star_orbit(2)
                          .build();
  ctx.em.mutate_ship(dead_id, [&](Ship& s) { ctx.em.destroy_ship(s); });

  shipnum_t can_id = TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
                         .owned_by(races.newcomer)
                         .in_star_orbit(2)
                         .build();

  ctx.em.mutate_ship(mine_id, [&](Ship& mine) {
    const auto victims = detonate_mine_against_ships(mine, ctx.em);
    test::expect_eq(victims.size(), 2u);
    for (const auto& victim : victims) {
      test::expect_eq(test::require_value(victim.victim).player,
                      races.newcomer);
      test::expect_false(victim.shot.target_alive);
    }
  });

  test::expect_throws<EntityNotFoundError>(
      [&] { ctx.em.peek_ship(target_id); });

  test::expect_throws<EntityNotFoundError>([&] { ctx.em.peek_ship(dead_id); });

  test::expect_throws<EntityNotFoundError>([&] { ctx.em.peek_ship(can_id); });
}

void test_detonate_mine_against_planet() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Populate sectors on Planet (2, 2)
  int initial_populated_sectors = 0;
  ctx.em.mutate_sectormap(2, 2, [&](SectorMap& smap) {
    for (auto& sec : smap) {
      sec.colonize(races.newcomer, 500);
      ++initial_populated_sectors;
    }
  });

  // 1. Star-orbit mine does not damage planet
  shipnum_t star_mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                               .owned_by(races.empire)
                               .in_star_orbit(2)
                               .with_destruct(100)
                               .with_on(true)
                               .build();

  ctx.em.mutate_ship(star_mine_id, [&](Ship& mine) {
    test::expect_false(detonate_mine_against_planet(mine, ctx.em).has_value());
  });
  const auto& smap_star = *ctx.em.peek_sectormap(2, 2);
  int populated_sectors = 0;
  for (const auto& sec : smap_star) {
    if (sec.is_populated()) ++populated_sectors;
  }
  test::expect_eq(populated_sectors, initial_populated_sectors);

  // 2. Planet-orbit mine detonates against planet
  shipnum_t plan_mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                               .owned_by(races.empire)
                               .in_planet_orbit(2, 2)
                               .with_destruct(100)
                               .with_on(true)
                               .build();

  ctx.em.mutate_ship(plan_mine_id, [&](Ship& mine) {
    test::expect_true(detonate_mine_against_planet(mine, ctx.em).has_value());
  });
  const auto& smap_after = *ctx.em.peek_sectormap(2, 2);
  int damaged_sectors = 0;
  for (const auto& sec : smap_after) {
    if (sec.is_wasted() || sec.get_popn() < 500) {
      ++damaged_sectors;
    }
  }
  test::expect_gt(damaged_sectors, 0);
}

void test_domine_trigger_and_detonation() {
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire,
                     [&](Race& r) { r.declare_alliance_with(races.nomad); });
  ctx.em.mutate_race(races.nomad,
                     [&](Race& r) { r.declare_alliance_with(races.empire); });

  // 1. Allied ship in trigger range does NOT trigger mine detonation
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(races.nomad)
      .in_star_orbit(2, SystemCoordinates{5.0, 5.0})
      .with_size(10)
      .with_tech(10.0)
      .build();

  shipnum_t mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                          .owned_by(races.empire)
                          .in_star_orbit(2, SystemCoordinates{0.0, 0.0})
                          .with_size(1)
                          .with_tech(10.0)
                          .with_destruct(50)
                          .with_trigger_radius(20)
                          .with_on(true)
                          .build();

  ctx.em.mutate_ship(mine_id, [&](Ship& m) {
    test::expect_false(domine(m, /*detonate=*/false, ctx.em).has_value());
    test::expect_true(m.alive());
  });

  // 2. Enemy ship in trigger range triggers natural mine detonation
  shipnum_t enemy_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                           .owned_by(races.newcomer)
                           .in_star_orbit(2, SystemCoordinates{5.0, 5.0})
                           .with_size(10)
                           .with_tech(10.0)
                           .build();

  ctx.em.mutate_ship(mine_id, [&](Ship& m) {
    const auto report = domine(m, /*detonate=*/false, ctx.em);
    test::expect_true(report.has_value());
    test::expect_false(m.alive());
    test::expect_false(report->ship_victims.empty());
  });

  test::expect_throws<EntityNotFoundError>([&] { ctx.em.peek_ship(enemy_id); });

  // 3. Forced detonation (detonate = true) in planet orbit detonates without
  // proximity
  shipnum_t plan_mine_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
          .owned_by(races.empire)
          .in_planet_orbit(2, 2, SystemCoordinates{0.0, 0.0})
          .with_destruct(50)
          .with_trigger_radius(20)
          .with_on(true)
          .build();

  shipnum_t plan_target_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
          .owned_by(races.newcomer)
          .in_planet_orbit(2, 2, SystemCoordinates{100.0, 100.0})
          .with_size(10)
          .with_tech(10.0)
          .build();

  ctx.em.mutate_ship(plan_mine_id, [&](Ship& m) {
    const auto report = domine(m, /*detonate=*/true, ctx.em);
    test::expect_true(report.has_value());
    test::expect_false(m.alive());
    test::expect_true(report->planet_strike.has_value());
  });

  test::expect_throws<EntityNotFoundError>(
      [&] { ctx.em.peek_ship(plan_target_id); });
}

void test_doabm_intercept() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race1 = createTestRace(player_t{1});
  Race race2 = createTestRace(player_t{2});
  Race race3 = createTestRace(player_t{3});
  race1.declare_alliance_with(player_t{3});
  race3.declare_alliance_with(player_t{1});
  RaceRepository(store).save(race1);
  RaceRepository(store).save(race2);
  RaceRepository(store).save(race3);

  Star star = createTestStar(starnum_t{1});
  StarRepository(store).save(star);

  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{4, 4}};
  PlanetRepository(store).save(planet);

  // 1. Hostile enemy missile in orbit
  auto hostile_handle = TestShipBuilder(em, ShipType::STYPE_MISSILE)
                            .owned_by(2)
                            .with_size(1)
                            .with_tech(10.0)
                            .in_planet_orbit(1, 1)
                            .with_active(true)
                            .with_alive(true)
                            .build_handle();

  // 2. Allied missile in orbit (should be spared)
  auto allied_handle = TestShipBuilder(em, ShipType::STYPE_MISSILE)
                           .owned_by(3)
                           .with_size(1)
                           .with_tech(10.0)
                           .in_planet_orbit(1, 1)
                           .with_active(true)
                           .with_alive(true)
                           .build_handle();

  // 3. Out-of-range hostile missile in orbit (must not drain ABM destruct)
  auto distant_handle =
      TestShipBuilder(em, ShipType::STYPE_MISSILE)
          .owned_by(2)
          .with_size(1)
          .with_tech(10.0)
          .in_planet_orbit(1, 1, UniverseCoordinates{10000.0, 10000.0})
          .with_active(true)
          .with_alive(true)
          .build_handle();

  auto abm_handle = TestShipBuilder(em, ShipType::OTYPE_ABM)
                        .owned_by(1)
                        .with_size(1)
                        .with_max_crew(10)
                        .with_tech(10.0)
                        .with_destruct(50)
                        .with_crew(10, 1)
                        .in_planet_orbit(1, 1)
                        .targeting_planet(1, 1)
                        .with_retaliate(10)
                        .with_guns(guntype_t::HEAVY, 10, ActiveBattery::PRIMARY)
                        .with_active(true)
                        .with_alive(true)
                        .build_handle();
  Ship& abm = *abm_handle;
  abm.power_on();
  abm.land_on_planet({0, 0});

  doabm(abm, em);
  // Only the in-range hostile missile fired 10 destruct; the out-of-range
  // missile did not drain an extra salvo
  test::expect_eq(abm.destruct(), 40);
  test::expect_eq(em.peek_ship(distant_handle->number())->damage(), 0);
  em.with_ship(hostile_handle->number(), [](const Ship& updated_hostile) {
    test::expect_gt(updated_hostile.damage(), 0);
  });

  const auto* updated_allied = em.peek_ship(allied_handle->number());
  test::expect_eq(updated_allied->damage(), 0);
}

void test_do_oap() {
  TestContext ctx;
  const auto races = ctx.with_races();
  TurnStats stats{};

  // 1. Newly built STYPE_OAP has has_switch() == false and default on() ==
  // false, and MUST intimidate the orbited planet
  shipnum_t oap_id = TestShipBuilder(ctx.em, ShipType::STYPE_OAP)
                         .owned_by(races.empire)
                         .in_planet_orbit(1, 1)
                         .with_on(false)
                         .build();

  test::expect_false(ctx.em.peek_ship(oap_id)->has_switch());
  test::expect_false(stats.is_intimidated(PlanetId{1, 1}));
  ctx.em.mutate_ship(oap_id, [&](Ship& oap) {
    do_oap(oap, stats);
    test::expect_true(stats.is_intimidated(PlanetId{1, 1}));
  });

  // 2. Integration via doship() update pass (with default on() == false)
  stats.set_intimidated(PlanetId{1, 1}, false);
  ctx.em.mutate_ship(oap_id, [&](Ship& oap) {
    doship(oap, /*update=*/false, ctx.em, stats);
    test::expect_false(stats.is_intimidated(PlanetId{1, 1}));

    doship(oap, /*update=*/true, ctx.em, stats);
    test::expect_true(stats.is_intimidated(PlanetId{1, 1}));
  });

  // 3. Domain guards: landed, star orbit, inactive, and switch-equipped ship
  // power state
  {
    // Landed OAP does not intimidate
    stats.set_intimidated(PlanetId{1, 1}, false);
    shipnum_t landed_oap = TestShipBuilder(ctx.em, ShipType::STYPE_OAP)
                               .owned_by(races.empire)
                               .landed_on(1, 1, Coordinates{0, 0})
                               .build();
    ctx.em.mutate_ship(landed_oap, [&](Ship& oap) {
      do_oap(oap, stats);
      test::expect_false(stats.is_intimidated(PlanetId{1, 1}));
    });

    // Switch-equipped ship (has_switch() == true) requires on() == true
    stats.set_intimidated(PlanetId{1, 1}, false);
    shipnum_t switch_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_AP)
                                .owned_by(races.empire)
                                .in_planet_orbit(1, 1)
                                .with_on(false)
                                .build();
    ctx.em.mutate_ship(switch_ship, [&](Ship& s) {
      test::expect_true(s.has_switch());
      do_oap(s, stats);
      test::expect_false(stats.is_intimidated(PlanetId{1, 1}));
      s.power_on();
      do_oap(s, stats);
      test::expect_true(stats.is_intimidated(PlanetId{1, 1}));
    });

    // Star-orbiting OAP does not intimidate a planet
    stats.set_intimidated(PlanetId{1, 1}, false);
    shipnum_t star_oap = TestShipBuilder(ctx.em, ShipType::STYPE_OAP)
                             .owned_by(races.empire)
                             .in_star_orbit(1)
                             .build();
    ctx.em.mutate_ship(star_oap, [&](Ship& oap) {
      do_oap(oap, stats);
      test::expect_false(stats.is_intimidated(PlanetId{1, 1}));
    });

    // Inactive OAP does not intimidate
    stats.set_intimidated(PlanetId{1, 1}, false);
    shipnum_t inactive_oap = TestShipBuilder(ctx.em, ShipType::STYPE_OAP)
                                 .owned_by(races.empire)
                                 .in_planet_orbit(1, 1)
                                 .with_active(false)
                                 .build();
    ctx.em.mutate_ship(inactive_oap, [&](Ship& oap) {
      do_oap(oap, stats);
      test::expect_false(stats.is_intimidated(PlanetId{1, 1}));
    });
  }
}

void test_do_ap_and_god() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // 1. Test do_god fills Deity ship to maximum capacity and propagates mass
  // delta to enclosing carrier when berthed
  shipnum_t deity_carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                   .owned_by(races.deity)
                                   .in_star_orbit(1)
                                   .with_max_hangar(500)
                                   .build();
  shipnum_t god_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                              .owned_by(races.deity)
                              .in_star_orbit(1)
                              .with_fuel(0.0)
                              .with_destruct(0)
                              .with_resource(0)
                              .build();
  test::expect_true(
      ctx.em.dock_carrier(god_ship_id, deity_carrier_id).has_value());
  const double carrier_mass_before_god =
      ctx.em.peek_ship(deity_carrier_id)->mass();
  const double god_mass_before = ctx.em.peek_ship(god_ship_id)->mass();

  ctx.em.mutate_ship(god_ship_id, [&](Ship& god_ship) {
    do_god(god_ship, ctx.em);
    test::expect_eq(god_ship.fuel(), god_ship.max_fuel_capacity());
    test::expect_eq(god_ship.destruct(), god_ship.max_destruct_capacity());
    test::expect_eq(god_ship.resource(), god_ship.max_resource_capacity());
  });
  const double god_delta =
      ctx.em.peek_ship(god_ship_id)->mass() - god_mass_before;
  test::expect_gt(god_delta, 0.0);
  expect_near(ctx.em.peek_ship(deity_carrier_id)->mass(),
              carrier_mass_before_god + god_delta);

  // 2. Test do_ap (modifies planetary atmosphere gases without altering temp)
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_condition(AtmosphereConditions::METHANE, 80);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.set_temp(-50);
    p.set_condition(AtmosphereConditions::METHANE, 10);
  });

  shipnum_t ap_ship_id = TestShipBuilder(ctx.em, ShipType::OTYPE_AP)
                             .owned_by(races.empire)
                             .landed_on(1, 1, {0, 0})
                             .with_fuel(10.0)
                             .with_crew(100, 0)
                             .with_max_crew(100)
                             .with_on(true)
                             .build();

  ctx.em.mutate_ship(ap_ship_id, [&](Ship& ap_ship) {
    do_ap(ap_ship, ctx.em);
    test::expect_lt(ap_ship.fuel(), 10.0);
  });
  const auto* p_after = ctx.em.peek_planet(1, 1);
  test::expect_eq(p_after->temp(), -50);
  test::expect_gt(p_after->conditions(AtmosphereConditions::METHANE), 10);

  // 2b. Uncrewed AP does not burn fuel or modify planetary atmosphere
  const auto methane_before_uncrewed =
      p_after->conditions(AtmosphereConditions::METHANE);
  ctx.em.mutate_ship(ap_ship_id, [&](Ship& ap_ship) {
    ap_ship.admin_override_popn(0);
    ap_ship.admin_override_fuel(10.0);
    do_ap(ap_ship, ctx.em);
    expect_near(ap_ship.fuel(), 10.0);
    test::expect_true(ap_ship.on());
  });
  test::expect_eq(
      ctx.em.peek_planet(1, 1)->conditions(AtmosphereConditions::METHANE),
      methane_before_uncrewed);

  // 2c. Crewed AP within FUEL_EPSILON of ATMOSPHERE_PROCESSOR_FUEL_USE runs
  // and drains cleanly to 0; subsequent already-notified OOF still turns off
  ctx.em.mutate_ship(ap_ship_id, [&](Ship& ap_ship) {
    ap_ship.admin_override_popn(100);
    ap_ship.admin_override_fuel(ATMOSPHERE_PROCESSOR_FUEL_USE -
                                Ship::FUEL_EPSILON * 0.5);
    ap_ship.set_notified(false);
    do_ap(ap_ship, ctx.em);
    expect_near(ap_ship.fuel(), 0.0);
    test::expect_true(ap_ship.on());

    ap_ship.set_notified(true);
    const auto telegrams_before = ctx.em.get_telegrams(races.empire, 0).size();
    do_ap(ap_ship, ctx.em);
    test::expect_false(ap_ship.on());
    test::expect_eq(ctx.em.get_telegrams(races.empire, 0).size(),
                    telegrams_before);
  });
}

void test_do_pod() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // 1. Pod in star system with temperature below POD_THRESHOLD -> warms up,
  // remains alive
  shipnum_t warming_pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                                 .owned_by(races.empire)
                                 .in_star_orbit(1)
                                 .with_pod(10, 1)
                                 .build();

  ctx.em.mutate_as<SporePodShip>(warming_pod_id, [&](SporePodShip& pod) {
    do_pod(pod, ctx.em);
    test::expect_true(pod.alive());
    test::expect_gt(pod.temperature(), 10);
  });

  // 2. Pod in star system with temperature >= POD_THRESHOLD -> warms, explodes,
  // infects planet
  shipnum_t exploding_pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                                   .owned_by(races.empire)
                                   .in_star_orbit(1)
                                   .with_pod(POD_THRESHOLD + 10, 1)
                                   .build();

  ctx.em.mutate_as<SporePodShip>(exploding_pod_id, [&](SporePodShip& pod) {
    do_pod(pod, ctx.em);
    test::expect_false(pod.alive());
  });

  // 3. Pod in planet orbit with decay < POD_DECAY -> decays incrementally,
  // remains alive
  shipnum_t decaying_pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                                  .owned_by(races.empire)
                                  .in_planet_orbit(1, 1)
                                  .with_pod(0, 1)
                                  .build();

  ctx.em.mutate_as<SporePodShip>(decaying_pod_id, [&](SporePodShip& pod) {
    do_pod(pod, ctx.em);
    test::expect_true(pod.alive());
    test::expect_ge(pod.decay(), 1);
  });

  // 4. Pod in planet orbit with decay >= POD_DECAY -> decays to death, killed
  shipnum_t dead_pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                              .owned_by(races.empire)
                              .in_planet_orbit(1, 1)
                              .with_pod(0, POD_DECAY)
                              .build();

  ctx.em.mutate_as<SporePodShip>(dead_pod_id, [&](SporePodShip& pod) {
    do_pod(pod, ctx.em);
    test::expect_false(pod.alive());
  });
}

void test_do_mirror() {
  TestContext ctx;
  const auto races = ctx.with_races();
  TurnStats stats{};

  // 1. Space mirror aimed at another ship in same star system
  shipnum_t target_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                            .owned_by(races.newcomer)
                            .in_star_orbit(1, SystemCoordinates{10.0, 10.0})
                            .with_size(10)
                            .with_tech(10.0)
                            .build();

  shipnum_t mirror_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                                 .owned_by(races.empire)
                                 .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
                                 .with_aim(AimedAtData::at_ship(target_id, 100))
                                 .build();

  ctx.em.mutate_as<SpaceMirrorShip>(
      mirror_ship_id,
      [&](SpaceMirrorShip& mirror) { do_mirror(mirror, ctx.em, stats); });
  ctx.em.with_ship(target_id, [](const Ship& target) {
    test::expect_ge(target.damage(), 0);
  });

  // 2. Space mirror aimed at planet (verifies
  // planet.absolute_coordinates(star) and same-system requirement)
  shipnum_t mirror_plan_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
          .owned_by(races.empire)
          .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
          .with_aim(AimedAtData::at_planet(PlanetId{1, 1}, 50))
          .build();

  ctx.em.mutate_as<SpaceMirrorShip>(
      mirror_plan_id,
      [&](SpaceMirrorShip& mirror) { do_mirror(mirror, ctx.em, stats); });
  const auto temp_after_same_system = stats.temp_add(PlanetId{1, 1});
  test::expect_gt(temp_after_same_system, 0);

  // Aimed at a planet in a different star system does not heat local planet
  ctx.em.mutate_as<SpaceMirrorShip>(mirror_plan_id,
                                    [&](SpaceMirrorShip& mirror) {
                                      mirror.aim_at_planet(PlanetId{2, 1});
                                      mirror.set_intensity(50);
                                      do_mirror(mirror, ctx.em, stats);
                                    });
  test::expect_eq(stats.temp_add(PlanetId{1, 1}), temp_after_same_system);

  // 3. Space mirror aimed at star
  int initial_stability = ctx.em.peek_star(1)->stability();
  shipnum_t mirror_star_id = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                                 .owned_by(races.empire)
                                 .in_star_orbit(1)
                                 .with_aim(AimedAtData::at_star(1, 50))
                                 .build();

  ctx.em.mutate_as<SpaceMirrorShip>(
      mirror_star_id,
      [&](SpaceMirrorShip& mirror) { do_mirror(mirror, ctx.em, stats); });
  test::expect_ge(ctx.em.peek_star(1)->stability(), initial_stability);

  // 3b. Space mirror clamps non-nova star stability at <= 100 and skips stars
  // already undergoing a nova
  ctx.em.mutate_star(1, [](Star& s) {
    s.set_nova_stage(0);
    s.set_stability(100);
  });
  for (int i = 0; i < 8; ++i) {
    ctx.em.mutate_as<SpaceMirrorShip>(
        mirror_star_id,
        [&](SpaceMirrorShip& mirror) { do_mirror(mirror, ctx.em, stats); });
  }
  test::expect_eq(ctx.em.peek_star(1)->stability(), 100);

  ctx.em.mutate_star(1, [](Star& s) {
    s.set_nova_stage(3);
    s.set_stability(50);
  });
  for (int i = 0; i < 8; ++i) {
    ctx.em.mutate_as<SpaceMirrorShip>(
        mirror_star_id,
        [&](SpaceMirrorShip& mirror) { do_mirror(mirror, ctx.em, stats); });
  }
  test::expect_eq(ctx.em.peek_star(1)->stability(), 50);

  // 4. Unaimed mirror (LEVEL_UNIV) does nothing
  shipnum_t mirror_unaimed_id = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                                    .owned_by(races.empire)
                                    .in_star_orbit(1)
                                    .with_aim(AimedAtData::unaimed())
                                    .build();

  auto temp_before = stats.temp_add(PlanetId{1, 1});
  ctx.em.mutate_as<SpaceMirrorShip>(
      mirror_unaimed_id,
      [&](SpaceMirrorShip& mirror) { do_mirror(mirror, ctx.em, stats); });
  test::expect_eq(stats.temp_add(PlanetId{1, 1}), temp_before);
}

void test_ship_domain_operations() {
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_CRUISER)
                      .with_max_crew(150)
                      .with_max_resource(500)
                      .with_max_destruct(100)
                      .with_max_fuel(100.0)
                      .with_fuel(50.0)
                      .with_destruct(10)
                      .with_resource(200)
                      .with_crew(50, 20)
                      .with_damage(10)
                      .with_radiation(30)
                      .build_in_memory();
  Ship& ship = *ship_ptr;

  // 1. Damage clamping
  const auto res1 = ship.apply_damage(50);
  test::expect_eq(res1.damage_applied, 50u);
  test::expect_eq(ship.damage(), 60);
  const auto res2 = ship.apply_damage(60);
  test::expect_eq(res2.damage_applied, 40u);
  test::expect_true(res2.destroyed);
  test::expect_eq(ship.damage(), 100);  // Clamped at 100

  ship.repair_damage(40);
  test::expect_eq(ship.damage(), 60);
  ship.repair_damage(80);
  test::expect_eq(ship.damage(), 0);  // Clamped at 0

  // 2. Radiation repair
  ship.repair_radiation(10);
  test::expect_eq(ship.rad(), 20);
  ship.repair_radiation(50);
  test::expect_eq(ship.rad(), 0);  // Clamped at 0

  // 3. Fuel operations & mass tracking
  double initial_mass = ship.mass();
  ship.consume_fuel(10.0);
  test::expect_eq(ship.fuel(), 40.0);
  test::expect_eq(ship.mass(), initial_mass - 10.0 * MASS_FUEL);

  ship.add_fuel(20.0);
  test::expect_eq(ship.fuel(), 60.0);
  test::expect_eq(ship.mass(), initial_mass + 10.0 * MASS_FUEL);

  // 4. Resource operations & mass tracking
  initial_mass = ship.mass();
  ship.consume_resource(50);
  test::expect_eq(ship.resource(), 150);
  test::expect_eq(ship.mass(), initial_mass - 50.0 * MASS_RESOURCE);

  ship.add_resource(100);
  test::expect_eq(ship.resource(), 250);
  test::expect_eq(ship.mass(), initial_mass + 50.0 * MASS_RESOURCE);

  // 5. Destruct ordnance operations & mass tracking
  initial_mass = ship.mass();
  ship.consume_destruct(5);
  test::expect_eq(ship.destruct(), 5);
  test::expect_eq(ship.mass(), initial_mass - 5.0 * MASS_DESTRUCT);

  ship.add_destruct(15);
  test::expect_eq(ship.destruct(), 20);
  test::expect_eq(ship.mass(), initial_mass + 10.0 * MASS_DESTRUCT);

  // 6. Population & troop cargo additions
  initial_mass = ship.mass();
  ship.add_popn(25, 2.0);
  test::expect_eq(ship.popn(), 75);
  test::expect_eq(ship.mass(), initial_mass + 50.0);

  initial_mass = ship.mass();
  ship.add_troops(10, 2.0);
  test::expect_eq(ship.troops(), 30);
  test::expect_eq(ship.mass(), initial_mass + 20.0);
}

void test_do_repair() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // 1. Probe with max_crew = 0 (verifies division-by-zero fix, maxrep = 0)
  shipnum_t probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                           .owned_by(races.empire)
                           .in_star_orbit(1)
                           .with_damage(50)
                           .with_resource(100)
                           .build();

  ctx.em.mutate_ship(probe_id, [&](Ship& probe) {
    do_repair(probe, ctx.em);
    test::expect_eq(probe.damage(), 50);
    test::expect_eq(probe.resource(), 100);
  });

  // 2. Manned ship with crew repairs damage and consumes resources
  shipnum_t shuttle_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                             .owned_by(races.empire)
                             .in_star_orbit(1)
                             .with_crew(10, 1)
                             .with_resource(100)
                             .with_damage(50)
                             .build();

  ctx.em.mutate_ship(shuttle_id, [&](Ship& shuttle) {
    do_repair(shuttle, ctx.em);
    test::expect_lt(shuttle.damage(), 50);
    test::expect_lt(shuttle.resource(), 100);
  });

  // 3. Ship docked with a space station repairs for free (0 cost) even with 0
  // resources and 0 crew!
  shipnum_t station_id = TestShipBuilder(ctx.em, ShipType::STYPE_STATION)
                             .owned_by(races.empire)
                             .in_star_orbit(1)
                             .build();

  shipnum_t docked_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                 .owned_by(races.empire)
                                 .in_star_orbit(1)
                                 .docked_to(station_id)
                                 .with_damage(40)
                                 .with_resource(0)
                                 .build();

  ctx.em.mutate_ship(docked_ship_id, [&](Ship& ship) {
    do_repair(ship, ctx.em);
    test::expect_lt(ship.damage(), 40);
    test::expect_eq(ship.resource(), 0);  // Free repairs from space station!
  });

  // 4. Space station itself repairs for free
  ctx.em.mutate_ship(station_id, [](Ship& s) { s.admin_override_damage(30); });
  ctx.em.mutate_ship(station_id, [&](Ship& station) {
    do_repair(station, ctx.em);
    test::expect_lt(station.damage(), 30);
  });

  // 5. Berthed ship repairing damage propagates resource mass delta to carrier,
  // and berthed irradiated ship losing crew in doship() propagates crew mass
  // delta to carrier
  shipnum_t carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                             .owned_by(races.empire)
                             .in_star_orbit(1)
                             .with_max_hangar(200)
                             .build();
  shipnum_t berthed_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                             .owned_by(races.empire)
                             .in_star_orbit(1)
                             .with_crew(10, 0)
                             .with_resource(100)
                             .with_damage(50)
                             .build();
  test::expect_true(ctx.em.dock_carrier(berthed_id, carrier_id).has_value());
  const double carrier_before_rep = ctx.em.peek_ship(carrier_id)->mass();
  const double child_before_rep = ctx.em.peek_ship(berthed_id)->mass();
  ctx.em.mutate_ship(berthed_id, [&](Ship& s) { do_repair(s, ctx.em); });
  const double rep_delta =
      ctx.em.peek_ship(berthed_id)->mass() - child_before_rep;
  test::expect_lt(rep_delta, 0.0);
  expect_near(ctx.em.peek_ship(carrier_id)->mass(),
              carrier_before_rep + rep_delta);

  seed_rand(1);
  ctx.em.mutate_ship(berthed_id, [](Ship& s) {
    s.admin_override_damage(0);
    s.apply_radiation(50);
  });
  const double carrier_before_rad = ctx.em.peek_ship(carrier_id)->mass();
  const double child_before_rad = ctx.em.peek_ship(berthed_id)->mass();
  TurnStats rad_stats{};
  ctx.em.mutate_ship(berthed_id, [&](Ship& s) {
    doship(s, /*update=*/true, ctx.em, rad_stats);
  });
  const double rad_delta =
      ctx.em.peek_ship(berthed_id)->mass() - child_before_rad;
  test::expect_lt(rad_delta, 0.0);
  expect_near(ctx.em.peek_ship(carrier_id)->mass(),
              carrier_before_rad + rad_delta);
}

void test_process_ship_radiation() {
  seed_rand(42);

  // 1. Ship with 0 rad is mobile (returns true)
  auto clean_ship = TestShipBuilder(ShipType::STYPE_CRUISER)
                        .with_max_crew(200)
                        .with_crew(100, 50)
                        .with_radiation(0)
                        .build_in_memory();
  test::expect_true(clean_ship->process_radiation(true));
  test::expect_eq(clean_ship->popn(), 100);

  // 2. Ship with radiation on update pass decays crew and repairs rad
  auto rad_ship = TestShipBuilder(ShipType::STYPE_CRUISER)
                      .with_max_crew(200)
                      .with_crew(100, 50)
                      .with_radiation(20)
                      .build_in_memory();
  rad_ship->process_radiation(true);
  test::expect_le(rad_ship->popn(), 100);
  test::expect_le(rad_ship->troops(), 50);
  test::expect_le(rad_ship->rad(), 20);
}

void test_process_ship_supernova() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{1});
  RaceRepository(store).save(race);

  Star star{1, "NovaStar"};
  star.set_nova_stage(2);
  StarRepository(store).save(star);
  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, 2}};
  PlanetRepository(store).save(planet);
  ServerState state{.segments = 1};

  // 1. Surviving ship
  auto ship_handle = TestShipBuilder(em, ShipType::STYPE_BATTLE)
                         .owned_by(1)
                         .with_armor(2)
                         .with_damage(10)
                         .with_alive(true)
                         .build_handle();
  Ship& ship = *ship_handle;

  bool survived = process_ship_supernova(ship, star, state, em);
  test::expect_true(survived);
  test::expect_gt(ship.damage(), 10);
  test::expect_eq(ship.alive(), 1);

  // 2. Ship destroyed by supernova (damage >= 100)
  ship.admin_override_damage(98);
  survived = process_ship_supernova(ship, star, state, em);
  test::expect_false(survived);
  test::expect_eq(ship.alive(), 0);
}

void test_sync_factory_technology() {
  Race race = createTestRace(player_t{1});
  race.set_tech(150.0);

  // 1. Offline factory updates tech
  auto offline_factory = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{1}, Race::leader_id});
  offline_factory->set_tech(50.0);
  offline_factory->power_off();
  offline_factory->sync_factory_technology(race);
  test::expect_eq(offline_factory->tech(), 150.0);

  // 2. Online factory preserves tech
  auto online_factory = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{1}, Race::leader_id});
  online_factory->set_tech(50.0);
  online_factory->power_on();
  online_factory->sync_factory_technology(race);
  test::expect_eq(online_factory->tech(), 50.0);
}

void test_exploration_domain_methods() {
  // Ship capability
  auto probe =
      TestShipBuilder(ShipType::OTYPE_PROBE).with_crew(0, 0).build_in_memory();
  test::expect_true(probe->is_exploration_capable());

  auto manned = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                    .with_crew(5, 0)
                    .build_in_memory();
  test::expect_true(manned->is_exploration_capable());

  auto uncrewed =
      TestShipBuilder(ShipType::STYPE_CARGO).with_crew(0, 0).build_in_memory();
  test::expect_false(uncrewed->is_exploration_capable());

  // Planet exploration
  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, 2}};
  test::expect_false(planet.is_explored_by(player_t{1}));
  planet.mark_explored_by(player_t{1});
  test::expect_true(planet.is_explored_by(player_t{1}));
}

void test_update_ship_inhabited_and_exploration() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{1});
  Race race2 = createTestRace(player_t{2});
  RaceRepository(store).save(race);
  RaceRepository(store).save(race2);

  Star star = createTestStar(starnum_t{1});
  star.set_planet_name(2, "Planet2");
  StarRepository(store).save(star);

  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, 2}};
  PlanetRepository(store).save(planet);

  // 1. Probe in star orbit explores star
  auto probe_handle = TestShipBuilder(em, ShipType::OTYPE_PROBE)
                          .owned_by(1)
                          .with_crew(0, 1)
                          .in_star_orbit(1)
                          .with_alive(true)
                          .build_handle();
  update_ship_inhabited_and_exploration(*probe_handle, em);
  const auto& star_after_probe = *em.peek_star(starnum_t{1});
  test::expect_true(star_after_probe.is_inhabited_by(player_t{1}));
  test::expect_true(star_after_probe.is_explored_by(player_t{1}));

  // 2. Manned ship in planet orbit explores star & planet
  auto manned_handle = TestShipBuilder(em, ShipType::STYPE_SHUTTLE)
                           .owned_by(1)
                           .with_crew(10, 1)
                           .in_planet_orbit(1, 1)
                           .with_alive(true)
                           .build_handle();
  update_ship_inhabited_and_exploration(*manned_handle, em);
  const auto& planet_after_manned =
      *em.peek_planet(starnum_t{1}, planetnum_t{1});
  test::expect_true(planet_after_manned.is_explored_by(player_t{1}));

  // 3. Uncrewed cargo ship does not explore
  Planet planet2{PlanetId{1, 2}, PlanetType::EARTH, Coordinates{2, 2}};
  PlanetRepository(store).save(planet2);

  auto cargo_handle = TestShipBuilder(em, ShipType::STYPE_CARGO)
                          .owned_by(2)
                          .with_crew(0, 1)
                          .in_planet_orbit(1, 2)
                          .with_alive(true)
                          .build_handle();
  update_ship_inhabited_and_exploration(*cargo_handle, em);
  const auto& planet2_after = *em.peek_planet(starnum_t{1}, planetnum_t{2});
  test::expect_false(planet2_after.is_explored_by(player_t{2}));
}

void test_synchronize_docked_carrier_ownership() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race1 = createTestRace(player_t{1});
  Race race2 = createTestRace(player_t{2});
  RaceRepository(store).save(race1);
  RaceRepository(store).save(race2);

  Star star = createTestStar(starnum_t{1});
  StarRepository(store).save(star);
  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, 2}};
  PlanetRepository(store).save(planet);

  // Carrier owned by Player 1
  auto carrier_handle = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                            .owned_by(1)
                            .with_alive(true)
                            .build_handle();

  // Docked fighter initially owned by Player 2
  auto fighter_handle = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                            .owned_by(2)
                            .docked_to(carrier_handle->number())
                            .with_alive(true)
                            .build_handle();
  Ship& fighter = *fighter_handle;

  synchronize_docked_carrier_ownership(fighter, em);
  test::expect_eq(fighter.owner(), player_t{1});
}

void test_accumulate_ship_power_stats() {
  TestContext ctx;
  const auto races = ctx.with_races();
  TurnStats stats{};

  // 1. Star-orbiting ship during update pass
  auto star_ship = TestShipBuilder(ShipType::STYPE_BATTLE)
                       .owned_by(1)
                       .in_star_orbit(1)
                       .with_fuel(25.0)
                       .with_destruct(5)
                       .with_resource(50)
                       .with_crew(10, 4)
                       .build_in_memory();

  accumulate_ship_power_stats(*star_ship, ctx.em, stats, true);
  test::expect_eq(stats.power_stats(player_t{1}).ships_owned(), 1U);
  test::expect_eq(stats.power_stats(player_t{1}).fuel(), 25);
  test::expect_eq(stats.power_stats(player_t{1}).destruct(), 5);
  test::expect_eq(stats.power_stats(player_t{1}).resource(), 50);
  test::expect_eq(stats.power_stats(player_t{1}).popn(), 10);
  test::expect_eq(stats.power_stats(player_t{1}).troops(), 4);
  test::expect_eq(stats.star_player_stats(1, player_t{1}).num_ships, 1U);
  test::expect_eq(stats.star_player_stats(1, player_t{1}).popn, 10);

  // 2. Deep space ship in LEVEL_UNIV (and craft berthed inside a deep-space
  // carrier with storbits == 0) does not increment star-level census or index
  // star 0
  auto univ_ship = TestShipBuilder(ShipType::STYPE_EXPLORER)
                       .owned_by(1)
                       .in_deep_space()
                       .with_max_crew(20)
                       .with_crew(20, 0)
                       .build_in_memory();

  accumulate_ship_power_stats(*univ_ship, ctx.em, stats, false);
  const auto deep_carrier = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                .owned_by(races.nomad)
                                .in_deep_space()
                                .with_max_hangar(50)
                                .build();
  const auto deep_fighter = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                .owned_by(races.nomad)
                                .in_deep_space()
                                .with_crew(2, 0)
                                .build();
  test::expect_true(
      ctx.em.dock_carrier(deep_fighter, deep_carrier).has_value());
  accumulate_ship_power_stats(*ctx.em.peek_ship(deep_fighter), ctx.em, stats,
                              true);
  test::expect_true(ctx.em.mutate_ship(
      deep_fighter, [&](Ship& f) { return evaluate_ship_hazards(f, ctx.em); }));
  test::expect_eq(stats.star_player_stats(1, player_t{1}).num_ships, 1U);
  test::expect_eq(stats.star_player_stats(1, player_t{1}).popn, 10);
}

void test_special_subsystems_extended() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);
  TurnStats stats{};

  Race race = createTestRace(player_t{1});
  race.set_temp(50);
  race.set_condition(AtmosphereConditions::OXYGEN, 80);
  RaceRepository(store).save(race);

  Star star = createTestStar(starnum_t{1});
  StarRepository(store).save(star);

  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, 2}};
  planet.set_rtemp(10);
  planet.set_condition(AtmosphereConditions::OXYGEN, 10);
  PlanetRepository(store).save(planet);

  // 1. Habitat with 0 max_crew does not divide by zero
  auto hab_handle = TestShipBuilder(em, ShipType::STYPE_HABITAT)
                        .owned_by(1)
                        .with_fuel(100.0)
                        .with_max_crew(0)
                        .with_alive(true)
                        .with_on(true)
                        .build_handle();
  do_habitat(*hab_handle, em);
  test::expect_eq(hab_handle->resource(), 0);

  // 2. Weapon plant with 0 max_crew does not divide by zero
  auto wplant_handle = TestShipBuilder(em, ShipType::OTYPE_WPLANT)
                           .owned_by(1)
                           .with_fuel(100.0)
                           .with_max_crew(0)
                           .with_resource(100)
                           .with_alive(true)
                           .with_on(true)
                           .build_handle();
  const resource_t produced = do_weapon_plant(*wplant_handle, em);
  test::expect_eq(produced, 0);

  // 3. Space mirror destroys target ship when damage exceeds 100
  seed_rand(42);
  auto target_handle = TestShipBuilder(em, ShipType::STYPE_SHUTTLE)
                           .owned_by(1)
                           .with_size(10)
                           .in_star_orbit(1)
                           .with_damage(99)
                           .with_alive(true)
                           .build_handle();

  auto mirror_handle = TestShipBuilder(em, ShipType::STYPE_MIRROR)
                           .owned_by(1)
                           .in_star_orbit(1)
                           .with_alive(true)
                           .build_handle();
  auto* mirror_ship = mirror_handle->as<SpaceMirrorShip>();
  mirror_ship->aim_at_ship(target_handle->number());
  mirror_ship->set_intensity(100);

  em.purge_all_telegrams();
  do_mirror(*mirror_ship, em, stats);
  const auto* target_after = em.peek_ship(target_handle->number());
  // Destroyed ship is killed via kill_ship
  test::expect_true(target_after == nullptr || target_after->alive() == 0);
  const auto self_telegrams = em.get_telegrams(1, 1);
  test::expect_eq(self_telegrams.size(), 1U);
  test::expect_contains(self_telegrams[0].message, "aimed at");
}

void test_prepare_ship_for_flight() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // 1. Dead ship returns false
  auto dead_ship = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                       .owned_by(races.empire)
                       .with_alive(false)
                       .build_in_memory();
  test::expect_false(dead_ship->prepare_for_flight(true));

  // 2. Unowned autonomous VN stays alive and returns true (no owner==0 kill)
  auto unowned_vn = TestShipBuilder(ShipType::OTYPE_VN)
                        .unowned()
                        .with_alive(true)
                        .build_in_memory();
  test::expect_true(unowned_vn->prepare_for_flight(true));
  test::expect_true(unowned_vn->alive());

  // 3. Derelict uncrewed manned ship gets redirected to LEVEL_UNIV
  shipnum_t derelict_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                              .owned_by(races.empire)
                              .in_star_orbit(1)
                              .with_crew(0, 1)
                              .build();
  ctx.em.mutate_ship(derelict_id, [&](Ship& s) {
    s.set_ship_destination(derelict_id);
    test::expect_true(s.prepare_for_flight(true));
    test::expect_true(s.destination() == ShipDestination{NoDestination{}});
  });

  // 4. Docked uncrewed manned ship is NOT redirected to LEVEL_UNIV
  shipnum_t station_id = TestShipBuilder(ctx.em, ShipType::STYPE_STATION)
                             .owned_by(races.empire)
                             .in_star_orbit(1)
                             .build();
  shipnum_t docked_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                            .owned_by(races.empire)
                            .in_star_orbit(1)
                            .with_crew(0, 0)
                            .build();
  test::expect_true(ctx.em.moor_ships(docked_id, station_id).has_value());
  ctx.em.mutate_ship(docked_id, [&](Ship& s) {
    test::expect_true(s.prepare_for_flight(true));
    test::expect_true(s.location() ==
                      ShipLocation{Moored{.frame = InStar{starnum_t{1}},
                                          .partner = station_id}});
    test::expect_true(s.destination() == ShipDestination{NoDestination{}});
  });
}

void test_evaluate_ship_hazards() {
  TestContext ctx;
  const auto races = ctx.with_races();

  const auto& state = *ctx.em.peek_server_state();
  test::expect_ge(state.segments, 1);

  // 1. Deep space ship (LEVEL_UNIV) bypasses supernova hazards
  shipnum_t deep_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                          .owned_by(races.empire)
                          .build();
  ctx.em.mutate_ship(deep_id, [&](Ship& s) {
    s.enter_deep_space();
    test::expect_true(evaluate_ship_hazards(s, ctx.em));
  });

  // 2. Star with nova_stage == 0 causes no damage
  shipnum_t calm_star_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                 .owned_by(races.empire)
                                 .in_star_orbit(1)
                                 .build();
  ctx.em.mutate_ship(calm_star_ship, [&](Ship& s) {
    test::expect_true(evaluate_ship_hazards(s, ctx.em));
    test::expect_eq(s.damage(), 0);
  });

  // 3. Star with nova_stage > 0 damages ship; survives if damage < 100
  ctx.em.mutate_star(1, [](Star& star) { star.set_nova_stage(4); });
  shipnum_t armored_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                               .owned_by(races.empire)
                               .in_star_orbit(1)
                               .with_armor(5)
                               .build();
  ctx.em.mutate_ship(armored_ship, [&](Ship& s) {
    test::expect_true(evaluate_ship_hazards(s, ctx.em));
    test::expect_gt(s.damage(), 0);
    test::expect_lt(s.damage(), 100);
  });

  // 4. Unarmored ship taking fatal damage (nova_stage high) is destroyed
  ctx.em.mutate_star(1, [](Star& star) { star.set_nova_stage(25); });
  shipnum_t doomed_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                              .owned_by(races.empire)
                              .in_star_orbit(1)
                              .with_armor(0)
                              .with_damage(95)
                              .build();
  ctx.em.mutate_ship(doomed_ship, [&](Ship& s) {
    test::expect_false(evaluate_ship_hazards(s, ctx.em));
    test::expect_false(s.alive());
  });
}

void test_dispatch_ship_subsystems() {
  TestContext ctx;
  const auto races = ctx.with_races();
  TurnStats stats{};

  // 1. Segment pass (update == false) skips update-only subsystems (e.g. OAP)
  shipnum_t oap_id = TestShipBuilder(ctx.em, ShipType::STYPE_OAP)
                         .owned_by(races.empire)
                         .in_planet_orbit(1, 1)
                         .build();
  ctx.em.mutate_ship(oap_id, [&](Ship& s) {
    dispatch_ship_subsystems(s, false, ctx.em, stats);
    test::expect_false(stats.is_intimidated(PlanetId{1, 1}));
  });

  // 2. Update pass (update == true) executes update-only subsystems
  ctx.em.mutate_ship(oap_id, [&](Ship& s) {
    dispatch_ship_subsystems(s, true, ctx.em, stats);
    test::expect_true(stats.is_intimidated(PlanetId{1, 1}));
  });
}

void test_doship_pipeline_types() {
  TestContext ctx;
  const auto races = ctx.with_races();
  TurnStats stats{};

  // Exercise different ship types through the full doship pipeline:
  // Shuttle, Station, Canister, Habitat, Pod
  shipnum_t shuttle_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                             .owned_by(races.empire)
                             .in_star_orbit(1)
                             .build();
  ctx.em.mutate_ship(shuttle_id, [&](Ship& s) {
    doship(s, true, ctx.em, stats);
    test::expect_true(s.alive());
    test::expect_true(s.active());
  });

  shipnum_t station_id = TestShipBuilder(ctx.em, ShipType::STYPE_STATION)
                             .owned_by(races.empire)
                             .in_star_orbit(1)
                             .build();
  ctx.em.mutate_ship(station_id, [&](Ship& s) {
    doship(s, true, ctx.em, stats);
    test::expect_true(s.alive());
  });

  shipnum_t canist_id = TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
                            .owned_by(races.empire)
                            .in_planet_orbit(1, 1)
                            .build();
  ctx.em.mutate_ship(canist_id, [&](Ship& s) {
    doship(s, true, ctx.em, stats);
    test::expect_true(s.alive());
  });

  shipnum_t habitat_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                             .owned_by(races.empire)
                             .in_star_orbit(1)
                             .with_crew(100, 1)
                             .with_fuel(50.0)
                             .with_on(true)
                             .build();
  ctx.em.mutate_ship(habitat_id, [&](Ship& s) {
    doship(s, true, ctx.em, stats);
    test::expect_true(s.alive());
  });

  shipnum_t pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                         .owned_by(races.empire)
                         .in_star_orbit(1)
                         .with_pod(10, 1)
                         .build();
  ctx.em.mutate_ship(pod_id, [&](Ship& s) {
    doship(s, true, ctx.em, stats);
    test::expect_true(s.alive());
  });
}

void test_doship_mcdc_branches() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t p1 = races.empire;
  const player_t p2 = races.newcomer;
  ctx.em.mutate_race(p1, [](Race& r) { r.appoint_governor(2); });
  TurnStats stats{};

  // 1. do_repair partial repair, zero-yield conservation, and zero-damage guard
  shipnum_t carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                             .owned_by(p1)
                             .in_star_orbit(2)
                             .build();
  shipnum_t battleship_id = TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
                                .owned_by(p1)
                                .in_star_orbit(2)
                                .docked_to(carrier_id)
                                .with_crew(200, 0)
                                .with_max_crew(200)
                                .with_resource(10)
                                .with_damage(50)
                                .build();
  ctx.em.mutate_ship(battleship_id, [&](Ship& s) {
    do_repair(s, ctx.em);
    test::expect_eq(s.resource(), 0);
    test::expect_lt(s.damage(), 50);

    // Zero-yield repair (drep == 0) preserves remaining resources
    s.admin_override_resource(1);
    const damage_t dmg_before = s.damage();
    do_repair(s, ctx.em);
    test::expect_eq(s.resource(), 1);
    test::expect_eq(s.damage(), dmg_before);

    // Undamaged ship preserves resources
    s.admin_override_damage(0);
    do_repair(s, ctx.em);
    test::expect_eq(s.resource(), 1);
  });

  // Offline, friendly, and mutually allied PDNs neither block bombardment nor
  // intercept friendly/allied missiles
  const shipnum_t pdn_check_id =
      TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
          .owned_by(p2)
          .landed_on(2, 2, {0, 0})
          .with_on(false)
          .build();
  const shipnum_t friendly_missile =
      TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
          .owned_by(p2)
          .in_planet_orbit(2, 2)
          .targeting_planet(2, 2)
          .build();
  test::expect_false(has_planet_defense(ctx.em, PlanetId{2, 2}, p1));
  ctx.em.mutate_ship(pdn_check_id, [](Ship& s) { s.power_on(); });
  test::expect_true(has_planet_defense(ctx.em, PlanetId{2, 2}, p1));
  ctx.em.mutate_ship(friendly_missile, [&](Ship& m) {
    test::expect_false(intercept_missile_by_pdn(m, ctx.em));
  });
  ctx.em.mutate_race(p1, [&](Race& r) { r.declare_alliance_with(p2); });
  ctx.em.mutate_race(p2, [&](Race& r) { r.declare_alliance_with(p1); });
  test::expect_false(has_planet_defense(ctx.em, PlanetId{2, 2}, p1));
  ctx.em.mutate_ship(pdn_check_id, [&](Ship& s) { ctx.em.destroy_ship(s); });
  ctx.em.mutate_ship(friendly_missile,
                     [&](Ship& s) { ctx.em.destroy_ship(s); });
  ctx.em.mutate_race(p1, [&](Race& r) { r.rescind_alliance_with(p2); });
  ctx.em.mutate_race(p2, [&](Race& r) { r.rescind_alliance_with(p1); });

  // 2. do_ap out-of-fuel notification, offline/unlanded guards, and non-god
  // do_god guard
  shipnum_t ap_id = TestShipBuilder(ctx.em, ShipType::OTYPE_AP)
                        .owned_by(p1)
                        .landed_on(2, 2, {0, 0})
                        .with_fuel(1.0)
                        .with_crew(5, 0)
                        .with_resource(0)
                        .with_on(true)
                        .build();
  ctx.em.mutate_ship(ap_id, [&](Ship& s) {
    do_god(s, ctx.em);
    test::expect_eq(s.resource(), 0);
    do_ap(s, ctx.em);
    test::expect_true(s.notified());
    test::expect_false(s.on());
    // Offline landed AP (Landed, on = F)
    do_ap(s, ctx.em);
    // Unlanded AP (not Landed)
    s.enter_planet_orbit(PlanetId{2, 2});
    do_ap(s, ctx.em);
  });

  // 3. do_pod in deep space (LEVEL_UNIV) is a no-op
  shipnum_t deep_pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                              .owned_by(p1)
                              .with_pod(0, 0)
                              .build();
  ctx.em.mutate_as<SporePodShip>(deep_pod_id, [&](SporePodShip& pod) {
    pod.enter_deep_space();
    do_pod(pod, ctx.em);
    test::expect_true(pod.alive());
  });

  // 4. do_mirror MC/DC branches (planet orbit, deep space, target states,
  // governor mismatch)
  shipnum_t target_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                            .owned_by(p1, 2)
                            .in_planet_orbit(2, 2)
                            .with_size(10)
                            .build();
  shipnum_t mirror_id = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                            .owned_by(p1, 1)
                            .in_planet_orbit(2, 2)
                            .with_aim(AimedAtData::at_ship(target_id, 50))
                            .build();
  ctx.em.mutate_as<SpaceMirrorShip>(mirror_id, [&](SpaceMirrorShip& mirror) {
    // Target in planet orbit, same owner but different governor
    do_mirror(mirror, ctx.em, stats);

    // Target in different star system
    ctx.em.mutate_ship(target_id, [](Ship& t) { t.enter_star_orbit(1); });
    do_mirror(mirror, ctx.em, stats);

    // Target in deep space
    ctx.em.mutate_ship(target_id, [](Ship& t) { t.enter_deep_space(); });
    do_mirror(mirror, ctx.em, stats);

    // Mirror aimed at different star
    mirror.aim_at_star(1);
    do_mirror(mirror, ctx.em, stats);

    // Mirror in deep space
    mirror.enter_deep_space();
    do_mirror(mirror, ctx.em, stats);
  });

  // 5. dispatch_ship_subsystems bombard & repair_capacity MC/DC vectors
  ctx.em.mutate_ship(carrier_id, [&](Ship& s) {
    s.enter_planet_orbit(PlanetId{1, 1});
    s.set_bombard(false);
    dispatch_ship_subsystems(s, false, ctx.em, stats);

    s.set_bombard(true);
    s.set_star_destination(1);  // StarDestination, not PlanetDestination
    dispatch_ship_subsystems(s, false, ctx.em, stats);

    s.set_planet_destination(
        PlanetId{2, 1});  // destination star != orbited star
    dispatch_ship_subsystems(s, false, ctx.em, stats);

    s.set_planet_destination(
        PlanetId{1, 2});  // destination planet != orbited planet
    dispatch_ship_subsystems(s, false, ctx.em, stats);

    s.enter_star_orbit(1);  // InStar, not OrbitingPlanet
    dispatch_ship_subsystems(s, false, ctx.em, stats);
    s.clear_destination();
  });

  // Damaged offline factory has damage() > 0 && repair_capacity() == 0
  shipnum_t factory_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                             .owned_by(p1)
                             .in_star_orbit(2)
                             .with_damage(48)
                             .with_on(false)
                             .build();
  ctx.em.mutate_ship(factory_id, [&](Ship& f) {
    dispatch_ship_subsystems(f, false, ctx.em, stats);
    test::expect_eq(f.damage(), 48);
  });

  // 6. domissile and doabm MC/DC guards (offline, docked, retaliate=0,
  // destruct=0, mine threat, one-way alliance)
  shipnum_t m_guard_id = TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
                             .owned_by(p2)
                             .in_planet_orbit(2, 2)
                             .with_destruct(10)
                             .with_on(false)
                             .build();
  ctx.em.mutate_ship(m_guard_id, [&](Ship& m) {
    m.mark_destroyed();
    domissile(m, ctx.em);
    m.admin_override_alive(true);
    domissile(m, ctx.em);  // !on
    m.power_on();
    m.place_on_planet(PlanetId{2, 2}, {0, 0});
    domissile(m, ctx.em);  // Not Spaceborne
    m.enter_planet_orbit(PlanetId{2, 2});
  });

  TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
      .owned_by(p2)
      .in_planet_orbit(2, 2)
      .with_size(1)
      .build();
  // One-way alliance: p1 allies with p2, but p2 does NOT ally with p1
  ctx.em.mutate_race(p1, [&](Race& r) { r.declare_alliance_with(p2); });

  shipnum_t abm_id = TestShipBuilder(ctx.em, ShipType::OTYPE_ABM)
                         .owned_by(p1)
                         .landed_on(2, 2, {0, 0})
                         .with_crew(10, 1)
                         .with_max_crew(10)
                         .with_guns(guntype_t::HEAVY, 5, ActiveBattery::PRIMARY)
                         .with_destruct(10)
                         .with_retaliate(5)
                         .with_on(false)
                         .build();
  ctx.em.mutate_ship(abm_id, [&](Ship& abm) {
    abm.mark_destroyed();
    doabm(abm, ctx.em);
    abm.admin_override_alive(true);
    doabm(abm, ctx.em);  // !on
    abm.power_on();
    abm.set_retaliate(0);
    doabm(abm, ctx.em);  // !retaliate
    abm.set_retaliate(5);
    abm.consume_destruct(10);
    doabm(abm, ctx.em);  // !destruct
    abm.add_destruct(10);
    doabm(abm, ctx.em);  // Fires at mine and m_guard_id under one-way alliance
    test::expect_lt(abm.destruct(), 10);
  });

  // 7. Bug #4 regression test: Expendable probe lost in deep space out-of-fuel
  // during moveship must not increment power stats
  shipnum_t doomed_probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                                  .owned_by(p2)
                                  .in_deep_space({500.0, 500.0})
                                  .with_fuel(0.0)
                                  .with_speed(9)
                                  .build();
  TurnStats hazard_stats{};
  {
    auto barrier = ctx.em.create_deletion_barrier();
    ctx.em.mutate_ship(doomed_probe_id, [&](Ship& probe) {
      probe.set_star_destination(1);
      doship(probe, /*update=*/true, ctx.em, hazard_stats);
      test::expect_false(probe.alive());
    });
  }
  test::expect_eq(hazard_stats.power_stats(p2).ships_owned(), 0U);

  // Environmental (destroyer == std::nullopt) kill_ship on crewed ship and
  // unattributed VN
  shipnum_t env_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                           .owned_by(p1)
                           .in_star_orbit(2)
                           .build();
  shipnum_t env_vn = TestShipBuilder(ctx.em, ShipType::OTYPE_VN)
                         .owned_by(p1)
                         .in_star_orbit(2)
                         .build();
  {
    auto barrier = ctx.em.create_deletion_barrier();
    ctx.em.mutate_ship(env_ship,
                       [&](Ship& s) { kill_ship(ctx.em, std::nullopt, s); });
    ctx.em.mutate_ship(env_vn,
                       [&](Ship& s) { kill_ship(ctx.em, std::nullopt, s); });
  }

  // 8. Online Habitat FactoryShip retains its expanded hangar size across
  // doship() and subsequent domass() passes
  const shipnum_t fac_hab_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                   .owned_by(p1)
                                   .in_star_orbit(2)
                                   .with_max_hangar(200)
                                   .build();
  auto hab_fac = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                     .owned_by(p1)
                     .with_on(true)
                     .build_handle();
  auto* fac_ptr = hab_fac->as<FactoryShip>();
  fac_ptr->configure_blueprint(ShipType::STYPE_BATTLE, nullptr, "Dreadnought");
  hab_fac->dock_into_carrier(fac_hab_id);
  const ship_size_t expected_hab_size = fac_ptr->online_habitat_size();
  hab_fac->set_size(expected_hab_size);
  const shipnum_t hab_fac_id = hab_fac->number();
  hab_fac.save();

  TurnStats fac_stats{};
  ctx.em.mutate_ship(fac_hab_id, [&](Ship& h) { domass(h, ctx.em); });
  test::expect_eq(ctx.em.peek_ship(fac_hab_id)->hangar(), expected_hab_size);
  ctx.em.mutate_ship(hab_fac_id, [&](Ship& f) {
    doship(f, /*update=*/true, ctx.em, fac_stats);
  });
  test::expect_eq(ctx.em.peek_ship(hab_fac_id)->size(), expected_hab_size);
  ctx.em.mutate_ship(fac_hab_id, [&](Ship& h) { domass(h, ctx.em); });
  test::expect_eq(ctx.em.peek_ship(fac_hab_id)->hangar(), expected_hab_size);
}

}  // namespace

int main() {
  std::println(std::cout, "Running doship unit tests...\n");

  std::println(std::cout, "  Testing domass and doown... ");
  test_domass_and_doown();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_habitat... ");
  test_do_habitat();
  test_do_habitat_zero_rate_and_offline();
  test_do_habitat_capacity_capped();
  test_do_habitat_nested_weapon_plant();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_weapon_plant... ");
  test_do_weapon_plant();
  test_do_weapon_plant_zero_rate_and_shortages();
  test_do_weapon_plant_tech_capping_and_consumption();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_meta_infect... ");
  test_do_meta_infect();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing intercept_missile_by_pdn... ");
  test_intercept_missile_by_pdn();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing execute_missile_planet_strike... ");
  test_execute_missile_planet_strike();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing execute_missile_ship_strike... ");
  test_execute_missile_ship_strike();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing domissile integration... ");
  test_domissile_integration();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing check_mine_proximity_trigger... ");
  test_check_mine_proximity_trigger();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing detonate_mine_against_ships... ");
  test_detonate_mine_against_ships();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing detonate_mine_against_planet... ");
  test_detonate_mine_against_planet();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing domine trigger and detonation... ");
  test_domine_trigger_and_detonation();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing doabm intercept... ");
  test_doabm_intercept();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_oap intimidation... ");
  test_do_oap();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_ap and do_god... ");
  test_do_ap_and_god();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_pod... ");
  test_do_pod();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_mirror... ");
  test_do_mirror();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing ship domain operations... ");
  test_ship_domain_operations();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_repair... ");
  test_do_repair();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_ship_radiation... ");
  test_process_ship_radiation();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_ship_supernova... ");
  test_process_ship_supernova();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing sync_factory_technology... ");
  test_sync_factory_technology();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing exploration domain methods... ");
  test_exploration_domain_methods();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing update_ship_inhabited_and_exploration... ");
  test_update_ship_inhabited_and_exploration();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing synchronize_docked_carrier_ownership... ");
  test_synchronize_docked_carrier_ownership();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing accumulate_ship_power_stats... ");
  test_accumulate_ship_power_stats();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing special subsystems extended... ");
  test_special_subsystems_extended();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing prepare_ship_for_flight... ");
  test_prepare_ship_for_flight();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing evaluate_ship_hazards... ");
  test_evaluate_ship_hazards();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing dispatch_ship_subsystems... ");
  test_dispatch_ship_subsystems();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing doship pipeline across ship types... ");
  test_doship_pipeline_types();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing doship MC/DC branches... ");
  test_doship_mcdc_branches();
  std::println(std::cout, "PASS");

  std::println(std::cout, "All doship tests passed!");
  return 0;
}
