// SPDX-License-Identifier: Apache-2.0

/// \file doplanet_test.cc
/// \brief Unit tests for doplanet turn loop, ground ship movement,
/// terraforming, resource recovery, and exploration island discovery.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import gb.turn;
import test;
import std;

namespace {

Race createTestRace(player_t playernum = player_t{2}) {
  Race race = make_test_race({
      .player = playernum,
      .metabolism = 1.0,
      .birthrate = 0.1,
      .adventurism = 0.5,
      .number_sexes = 2,
      .fertilize = 10,
      .likesbest = SectorType::SEC_LAND,
  });
  for (SectorType st : all_sector_types) {
    race.set_like(st, 0.8);
  }
  race.set_like(SectorType::SEC_PLATED, 1.0);
  return race;
}

Planet createTestPlanet(Coordinates dimensions = Coordinates{10, 10}) {
  Planet planet(PlanetId{1, 1}, PlanetType::EARTH, dimensions);
  planet.free_slaves();
  planet.set_toxic(0);
  planet.set_rtemp(50);
  planet.set_temp(50);
  for (player_t p : all_players()) {
    auto& col = planet.ensure_colony(p);
    col.set_tax(10);
    col.set_mob_set(0);
    col.drain_stockpile();
    col.set_autorep(0);
  }
  return planet;
}

Star createTestStar() {
  Star star{1, "TestStar"};
  star.set_stability(50);
  star.set_nova_stage(0);
  star.set_temperature(100);
  star.set_planet_name(1, "TestPlanet");
  return star;
}

void test_moveship_onplanet() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);

  auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_TERRA)
                         .owned_by(2)
                         .landed_on(star.star_id(), 1, {5, 5})
                         .with_special(TerraformData{.index = 0})
                         .with_alive(true)
                         .with_active(true)
                         .build_handle();
  Ship& ship = *ship_handle;
  ship.set_shipclass("2222");

  // Test get_ground_order
  auto order0 = get_ground_order(ship, 0);
  test::expect_true(order0.has_value());
  test::expect_eq(*order0, '2');

  auto order_oob = get_ground_order(ship, 10);
  test::expect_false(order_oob.has_value());
  test::expect_eq(order_oob.error(), GroundMovementError::InvalidIndex);

  // Move once: y should increase from 5 to 6
  auto move1 = advance_ground_vehicle(ship, planet, em);
  test::expect_true(move1.has_value());
  test::expect_eq(move1->y, 6);
  test::expect_eq(ship.land_coords().y, 6);
  test::expect_eq(ship.shipclass()[0], '2');

  // Test non-terraform ship error
  auto non_terra_handle = TestShipBuilder(em, ShipType::OTYPE_CANIST)
                              .owned_by(2)
                              .landed_on(star.star_id(), 1, {5, 5})
                              .with_alive(true)
                              .with_active(true)
                              .build_handle();
  Ship& non_terra = *non_terra_handle;
  auto non_terra_order = get_ground_order(non_terra, 0);
  test::expect_false(non_terra_order.has_value());
  test::expect_eq(non_terra_order.error(),
                  GroundMovementError::NotTerraformVehicle);
  auto non_terra_move = advance_ground_vehicle(non_terra, planet, em);
  test::expect_false(non_terra_move.has_value());
  test::expect_eq(non_terra_move.error(),
                  GroundMovementError::NotTerraformVehicle);
  test::expect_eq(non_terra.on(), 0);

  // Test stopped ground ship ('s')
  auto stopped_handle = TestShipBuilder(em, ShipType::OTYPE_TERRA)
                            .owned_by(2)
                            .landed_on(star.star_id(), 1, {5, 5})
                            .with_special(TerraformData{.index = 0})
                            .with_alive(true)
                            .with_active(true)
                            .build_handle();
  Ship& stopped_ship = *stopped_handle;
  stopped_ship.set_shipclass("s");
  stopped_ship.power_on();
  auto stopped_order = get_ground_order(stopped_ship, 0);
  test::expect_false(stopped_order.has_value());
  test::expect_eq(stopped_order.error(), GroundMovementError::Stopped);
  auto stopped_move = advance_ground_vehicle(stopped_ship, planet, em);
  test::expect_false(stopped_move.has_value());
  test::expect_eq(stopped_move.error(), GroundMovementError::Stopped);
  test::expect_eq(stopped_ship.on(), 0);

  // Test polar bouncing at south pole (y >= Maxy -> bounce y -= 2, flip order)
  auto bounce_handle = TestShipBuilder(em, ShipType::OTYPE_TERRA)
                           .owned_by(2)
                           .landed_on(star.star_id(), 1, {5, 9})
                           .with_special(TerraformData{.index = 0})
                           .with_alive(true)
                           .with_active(true)
                           .build_handle();
  Ship& bounce_ship = *bounce_handle;
  bounce_ship.set_shipclass("2");  // Single move south from y=9 on 10-high
                                   // planet -> y=10 >= 10 -> bounce to 8
  auto bounce_move = advance_ground_vehicle(bounce_ship, planet, em);
  test::expect_true(bounce_move.has_value());
  test::expect_eq(bounce_move->y, 8);
  test::expect_eq(bounce_ship.shipclass()[0], '8');  // '2' flipped to '8'

  // Test out-of-orders notification on multi-step orders
  auto ooo_handle = TestShipBuilder(em, ShipType::OTYPE_TERRA)
                        .owned_by(2)
                        .landed_on(star.star_id(), 1, {5, 5})
                        .with_special(TerraformData{.index = 0})
                        .with_alive(true)
                        .with_active(true)
                        .build_handle();
  Ship& ooo_ship = *ooo_handle;
  ooo_ship.set_shipclass("88");
  test::expect_eq(ooo_ship.notified(), 0);
  auto ooo_move = advance_ground_vehicle(ooo_ship, planet, em);
  test::expect_true(ooo_move.has_value());
  // Test polar bouncing at north pole (y < 0 -> bounce y = 1, flip order '8' ->
  // '2')
  auto nb_handle = TestShipBuilder(em, ShipType::OTYPE_TERRA)
                       .owned_by(2)
                       .landed_on(star.star_id(), 1, {5, 0})
                       .with_special(TerraformData{.index = 0})
                       .with_alive(true)
                       .with_active(true)
                       .build_handle();
  Ship& nb_ship = *nb_handle;
  nb_ship.set_shipclass("8");
  auto nb_move = advance_ground_vehicle(nb_ship, planet, em);
  test::expect_true(nb_move.has_value());
  test::expect_eq(nb_move->y, 1);
  test::expect_eq(nb_ship.shipclass()[0], '2');

  // Test cycling order ('c') resetting index
  auto cycle_handle = TestShipBuilder(em, ShipType::OTYPE_TERRA)
                          .owned_by(2)
                          .landed_on(star.star_id(), 1, {5, 5})
                          .with_special(TerraformData{.index = 1})
                          .with_alive(true)
                          .with_active(true)
                          .build_handle();
  Ship& cycle_ship = *cycle_handle;
  cycle_ship.set_shipclass("2c");
  auto cycle_move = advance_ground_vehicle(cycle_ship, planet, em);
  test::expect_true(cycle_move.has_value());
  test::expect_eq(cycle_move->y, 6);
  auto* terra_cycle = cycle_ship.as<TerraformerShip>();
  test::expect_eq(terra_cycle->index(), 1);

  // Test cycling orders with empty cycle ("c") turning off ship
  auto empty_cycle_handle = TestShipBuilder(em, ShipType::OTYPE_TERRA)
                                .owned_by(2)
                                .landed_on(star.star_id(), 1, {5, 5})
                                .with_special(TerraformData{.index = 0})
                                .with_alive(true)
                                .with_active(true)
                                .build_handle();
  Ship& ec_ship = *empty_cycle_handle;
  ec_ship.set_shipclass("c");
  ec_ship.power_on();
  auto ec_move = advance_ground_vehicle(ec_ship, planet, em);
  test::expect_false(ec_move.has_value());
  test::expect_eq(ec_move.error(), GroundMovementError::EmptyOrders);
  test::expect_eq(ec_ship.on(), 0);
}

void test_reflect_polar_order() {
  test::expect_eq(reflect_polar_order('1'), '7');
  test::expect_eq(reflect_polar_order('2'), '8');
  test::expect_eq(reflect_polar_order('3'), '9');
  test::expect_eq(reflect_polar_order('7'), '1');
  test::expect_eq(reflect_polar_order('8'), '2');
  test::expect_eq(reflect_polar_order('9'), '3');

  test::expect_eq(reflect_polar_order('4'), '4');
  test::expect_eq(reflect_polar_order('6'), '6');
  test::expect_eq(reflect_polar_order('5'), '5');
  test::expect_eq(reflect_polar_order('c'), 'c');
  test::expect_eq(reflect_polar_order('s'), 's');
  test::expect_eq(reflect_polar_order('x'), 'x');
}

void test_calculate_ground_step() {
  Planet planet = createTestPlanet({10, 10});

  // 1. Regular interior movement (no bounce)
  auto r_south = calculate_ground_step(planet, '2', {5, 5});
  test::expect_eq(r_south.destination, (Coordinates{5, 6}));
  test::expect_false(r_south.bounced);

  auto r_east = calculate_ground_step(planet, '6', {5, 5});
  test::expect_eq(r_east.destination, (Coordinates{6, 5}));
  test::expect_false(r_east.bounced);

  auto r_west = calculate_ground_step(planet, '4', {5, 5});
  test::expect_eq(r_west.destination, (Coordinates{4, 5}));
  test::expect_false(r_west.bounced);

  auto r_north = calculate_ground_step(planet, '8', {5, 5});
  test::expect_eq(r_north.destination, (Coordinates{5, 4}));
  test::expect_false(r_north.bounced);

  auto r_diag = calculate_ground_step(planet, '3', {5, 5});
  test::expect_eq(r_diag.destination, (Coordinates{6, 6}));
  test::expect_false(r_diag.bounced);

  // 2. South pole boundary bounce (y >= dimensions.y)
  auto r_sp_straight = calculate_ground_step(planet, '2', {5, 9});
  test::expect_eq(r_sp_straight.destination, (Coordinates{5, 8}));
  test::expect_true(r_sp_straight.bounced);

  auto r_sp_diag_sw = calculate_ground_step(planet, '1', {5, 9});
  test::expect_eq(r_sp_diag_sw.destination, (Coordinates{4, 8}));
  test::expect_true(r_sp_diag_sw.bounced);

  auto r_sp_diag_se = calculate_ground_step(planet, '3', {5, 9});
  test::expect_eq(r_sp_diag_se.destination, (Coordinates{6, 8}));
  test::expect_true(r_sp_diag_se.bounced);

  // 3. North pole boundary bounce (y < 0)
  auto r_np_straight = calculate_ground_step(planet, '8', {5, 0});
  test::expect_eq(r_np_straight.destination, (Coordinates{5, 1}));
  test::expect_true(r_np_straight.bounced);

  auto r_np_diag_nw = calculate_ground_step(planet, '7', {5, 0});
  test::expect_eq(r_np_diag_nw.destination, (Coordinates{4, 1}));
  test::expect_true(r_np_diag_nw.bounced);

  auto r_np_diag_ne = calculate_ground_step(planet, '9', {5, 0});
  test::expect_eq(r_np_diag_ne.destination, (Coordinates{6, 1}));
  test::expect_true(r_np_diag_ne.bounced);

  // 4. Toroidal X-wrapping combined with polar bounce
  auto r_wrap_np = calculate_ground_step(planet, '7', {0, 0});
  test::expect_eq(r_wrap_np.destination, (Coordinates{9, 1}));
  test::expect_true(r_wrap_np.bounced);

  auto r_wrap_sp = calculate_ground_step(planet, '3', {9, 9});
  test::expect_eq(r_wrap_sp.destination, (Coordinates{0, 8}));
  test::expect_true(r_wrap_sp.bounced);

  // 5. 1x1 planet: single-cell boundary clamp
  Planet p1x1 = createTestPlanet({1, 1});
  auto r_1x1_vert = calculate_ground_step(p1x1, '2', {0, 0});
  test::expect_eq(r_1x1_vert.destination, (Coordinates{0, 0}));
  test::expect_true(r_1x1_vert.bounced);

  auto r_1x1_horiz = calculate_ground_step(p1x1, '6', {0, 0});
  test::expect_eq(r_1x1_horiz.destination, (Coordinates{0, 0}));
  test::expect_false(r_1x1_horiz.bounced);

  // 6. 1-high ring (Nx1, e.g. 4x1)
  Planet p4x1 = createTestPlanet({4, 1});
  auto r_4x1_horiz = calculate_ground_step(p4x1, '6', {0, 0});
  test::expect_eq(r_4x1_horiz.destination, (Coordinates{1, 0}));
  test::expect_false(r_4x1_horiz.bounced);

  auto r_4x1_vert = calculate_ground_step(p4x1, '8', {0, 0});
  test::expect_eq(r_4x1_vert.destination, (Coordinates{0, 0}));
  test::expect_true(r_4x1_vert.bounced);

  // 7. 2-high planet (5x2): alternating bounce rows
  Planet p5x2 = createTestPlanet({5, 2});
  auto r_2h_north = calculate_ground_step(p5x2, '8', {2, 0});
  test::expect_eq(r_2h_north.destination, (Coordinates{2, 1}));
  test::expect_true(r_2h_north.bounced);

  auto r_2h_south = calculate_ground_step(p5x2, '2', {2, 1});
  test::expect_eq(r_2h_south.destination, (Coordinates{2, 0}));
  test::expect_true(r_2h_south.bounced);
}

void test_execute_terraforming() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  race.set_likesbest(SectorType::SEC_LAND);
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);
  SectorMap smap(planet);

  auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_TERRA)
                         .owned_by(2)
                         .with_fuel(100.0)
                         .landed_on(star.star_id(), 1, {2, 2})
                         .with_crew(100, 0)
                         .with_max_crew(100)
                         .with_special(TerraformData{.index = 0})
                         .with_alive(true)
                         .with_active(true)
                         .with_on(true)
                         .build_handle();
  Ship& ship = *ship_handle;
  ship.set_shipclass("2222");  // Moves south: (2, 2) -> (2, 3)

  // 1. Target sector already optimal (likesbest)
  ship.set_land_coords({2, 2});
  ship.as<TerraformerShip>()->set_index(0);
  smap.get(Coordinates{2, 3}).set_condition(SectorType::SEC_LAND);
  auto res_optimal = execute_terraforming(ship, planet, smap, em);
  test::expect_false(res_optimal.has_value());
  test::expect_eq(res_optimal.error(), GroundActionError::SectorAlreadyOptimal);

  // 2. Target sector is gas (incompatible)
  ship.set_land_coords({2, 2});
  ship.as<TerraformerShip>()->set_index(0);
  smap.get(Coordinates{2, 3}).set_condition(SectorType::SEC_GAS);
  auto res_gas = execute_terraforming(ship, planet, smap, em);
  test::expect_false(res_gas.has_value());
  test::expect_eq(res_gas.error(), GroundActionError::IncompatibleSector);

  // 3. Successful terraforming
  ship.set_land_coords({2, 2});
  ship.as<TerraformerShip>()->set_index(0);
  smap.get(Coordinates{2, 3}).set_condition(SectorType::SEC_DESERT);
  double initial_fuel = ship.fuel();
  auto res_success = execute_terraforming(ship, planet, smap, em);
  test::expect_true(res_success.has_value());
  test::expect_true(*res_success);
  test::expect_eq(smap.get(Coordinates{2, 3}).get_condition(),
                  SectorType::SEC_LAND);
  test::expect_eq(ship.fuel(), initial_fuel - FUEL_COST_TERRA);

  // 3b. Successful terraforming at toxic<100 (until toxicity increments) and
  // at toxic=100 dropping fuel below FUEL_COST_TERRA
  planet.set_toxic(0);
  for (int i = 0; i < 20 && planet.toxic() == 0; ++i) {
    ship.set_land_coords({2, 2});
    ship.as<TerraformerShip>()->set_index(0);
    smap.get(Coordinates{2, 3}).set_condition(SectorType::SEC_DESERT);
    ship.add_fuel(static_cast<double>(FUEL_COST_TERRA));
    auto res_tox = execute_terraforming(ship, planet, smap, em);
    test::expect_true(res_tox.has_value() && *res_tox);
  }
  test::expect_gt(planet.toxic().value(), 0);

  planet.set_toxic(100);
  for (bool already_notified : {false, true}) {
    ship.set_land_coords({2, 2});
    ship.as<TerraformerShip>()->set_index(0);
    smap.get(Coordinates{2, 3}).set_condition(SectorType::SEC_DESERT);
    ship.consume_fuel(ship.fuel());
    ship.add_fuel(static_cast<double>(FUEL_COST_TERRA));
    ship.set_notified(already_notified);
    auto res_exact = execute_terraforming(ship, planet, smap, em);
    test::expect_true(res_exact.has_value() && *res_exact);
    test::expect_true(ship.notified());
  }

  // 3c. Fuel within FUEL_EPSILON of FUEL_COST_TERRA still succeeds, and zero
  // max_crew_capacity safely computes 0% chance without division by zero
  ship.set_land_coords({2, 2});
  ship.as<TerraformerShip>()->set_index(0);
  smap.get(Coordinates{2, 3}).set_condition(SectorType::SEC_DESERT);
  ship.admin_override_fuel(FUEL_COST_TERRA - Ship::FUEL_EPSILON * 0.5);
  auto res_eps = execute_terraforming(ship, planet, smap, em);
  test::expect_true(res_eps.has_value() && *res_eps);
  test::expect_eq(ship.fuel(), 0.0);

  ship.set_land_coords({2, 2});
  ship.as<TerraformerShip>()->set_index(0);
  smap.get(Coordinates{2, 3}).set_condition(SectorType::SEC_DESERT);
  ship.admin_override_fuel(FUEL_COST_TERRA);
  ship.set_max_crew(0);
  auto res_zero_max_crew = execute_terraforming(ship, planet, smap, em);
  test::expect_true(res_zero_max_crew.has_value() && !*res_zero_max_crew);
  ship.set_max_crew(100);

  // 4. Insufficient fuel
  ship.consume_fuel(ship.fuel());
  ship.set_notified(false);
  auto res_fuel = execute_terraforming(ship, planet, smap, em);
  test::expect_false(res_fuel.has_value());
  test::expect_eq(res_fuel.error(), GroundActionError::InsufficientFuel);
  test::expect_eq(ship.notified(), 1);

  // 5. Not switched on
  ship.power_off();
  auto res_off = execute_terraforming(ship, planet, smap, em);
  test::expect_false(res_off.has_value());
  test::expect_eq(res_off.error(), GroundActionError::NotSwitchedOn);
}

void test_execute_plowing() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  race.set_like(SectorType::SEC_LAND, 1.0);
  race.set_like(SectorType::SEC_WASTED, 0.0);
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);
  SectorMap smap(planet);

  auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_PLOW)
                         .owned_by(2)
                         .with_fuel(50.0)
                         .with_max_fuel(100.0)
                         .landed_on(star.star_id(), 1, {1, 1})
                         .with_crew(100, 0)
                         .with_max_crew(100)
                         .with_special(TerraformData{.index = 0})
                         .with_alive(true)
                         .with_active(true)
                         .with_on(true)
                         .build_handle();
  Ship& ship = *ship_handle;
  ship.set_shipclass("2222");  // Moves south: (1, 1) -> (1, 2)

  // 1. Target sector condition not liked
  ship.set_land_coords({1, 1});
  ship.as<TerraformerShip>()->set_index(0);
  smap.get(Coordinates{1, 2}).set_condition(SectorType::SEC_WASTED);
  smap.get(Coordinates{1, 2}).set_fert(50);
  auto res_incompat = execute_plowing(ship, planet, smap, em);
  test::expect_false(res_incompat.has_value());
  test::expect_eq(res_incompat.error(), GroundActionError::IncompatibleSector);

  // 2. Target sector already at 100% fertility
  ship.set_land_coords({1, 1});
  ship.as<TerraformerShip>()->set_index(0);
  smap.get(Coordinates{1, 2}).set_condition(SectorType::SEC_LAND);
  smap.get(Coordinates{1, 2}).set_fert(100);
  auto res_optimal = execute_plowing(ship, planet, smap, em);
  test::expect_false(res_optimal.has_value());
  test::expect_eq(res_optimal.error(), GroundActionError::SectorAlreadyOptimal);

  // 3. Successful plowing
  ship.set_land_coords({1, 1});
  ship.as<TerraformerShip>()->set_index(0);
  smap.get(Coordinates{1, 2}).set_fert(60);
  double initial_fuel = ship.fuel();
  auto res_success = execute_plowing(ship, planet, smap, em);
  test::expect_true(res_success.has_value());
  test::expect_gt(*res_success, 0);
  test::expect_gt(smap.get(Coordinates{1, 2}).get_fert(), 60U);
  test::expect_eq(ship.fuel(), initial_fuel - FUEL_COST_PLOW);

  // 3b. Fuel within FUEL_EPSILON of FUEL_COST_PLOW still succeeds
  ship.set_land_coords({1, 1});
  ship.as<TerraformerShip>()->set_index(0);
  smap.get(Coordinates{1, 2}).set_fert(10);
  ship.admin_override_fuel(FUEL_COST_PLOW - Ship::FUEL_EPSILON * 0.5);
  auto res_plow_eps = execute_plowing(ship, planet, smap, em);
  test::expect_true(res_plow_eps.has_value());
  test::expect_eq(ship.fuel(), 0.0);

  // 4. Insufficient fuel
  ship.consume_fuel(ship.fuel());
  ship.set_notified(false);
  auto res_fuel = execute_plowing(ship, planet, smap, em);
  test::expect_false(res_fuel.has_value());
  test::expect_eq(res_fuel.error(), GroundActionError::InsufficientFuel);
  test::expect_eq(ship.notified(), 1);

  // 5. Not switched on
  ship.power_off();
  auto res_off = execute_plowing(ship, planet, smap, em);
  test::expect_false(res_off.has_value());
  test::expect_eq(res_off.error(), GroundActionError::NotSwitchedOn);

  // 6. Not landed
  ship.power_on();
  ship.add_fuel(50.0);
  ship.launch_to_orbit();
  auto res_not_landed = execute_plowing(ship, planet, smap, em);
  test::expect_false(res_not_landed.has_value());
  test::expect_eq(res_not_landed.error(), GroundActionError::NotLanded);

  // 7. Movement failed (e.g. vehicle stopped)
  ship.land_on_planet({1, 1});
  ship.set_shipclass("s");
  ship.as<TerraformerShip>()->set_index(0);
  auto res_move_fail = execute_plowing(ship, planet, smap, em);
  test::expect_false(res_move_fail.has_value());
  test::expect_eq(res_move_fail.error(), GroundActionError::MovementFailed);

  // 8. Damage and crew scaling
  ship.power_on();
  ship.set_shipclass("2222");
  ship.as<TerraformerShip>()->set_index(0);
  ship.set_land_coords({1, 1});
  ship.admin_override_damage(50);  // 50% hull efficiency
  ship.admin_override_popn(50);    // 50% crew ratio
  smap.get(Coordinates{1, 2}).set_condition(SectorType::SEC_LAND);
  smap.get(Coordinates{1, 2}).set_fert(40);
  auto res_scale = execute_plowing(ship, planet, smap, em);
  test::expect_true(res_scale.has_value());
  test::expect_gt(smap.get(Coordinates{1, 2}).get_fert(), 40U);
}

void test_process_plow_turn() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);
  SectorMap smap(planet);
  smap.get(Coordinates{1, 1}).set_condition(SectorType::SEC_LAND);
  smap.get(Coordinates{1, 2}).set_condition(SectorType::SEC_LAND);
  smap.get(Coordinates{1, 2}).set_fert(40);

  auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_PLOW)
                         .owned_by(2)
                         .with_fuel(50.0)
                         .with_max_fuel(100.0)
                         .landed_on(1, 1, {1, 1})
                         .with_crew(100, 0)
                         .with_max_crew(100)
                         .with_special(TerraformData{.index = 0})
                         .with_alive(true)
                         .with_active(true)
                         .with_on(true)
                         .build_handle();
  Ship& ship = *ship_handle;
  ship.set_shipclass("2222");

  // 1. Successful plow turn
  process_plow_turn(em, ship, planet, smap);
  test::expect_eq(ship.land_coords().y, 2);
  test::expect_gt(smap.get(Coordinates{1, 2}).get_fert(), 40U);
  test::expect_eq(ship.fuel(), 50.0 - FUEL_COST_PLOW);

  // 2. Not landed telegram
  ship.launch_to_orbit();
  process_plow_turn(em, ship, planet, smap);
  auto tele_landed = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_landed.empty());
  test::expect_true(tele_landed.back().message.contains("is not landed"));

  // 3. Not switched on telegram
  ship.land_on_planet({1, 2});
  ship.power_off();
  process_plow_turn(em, ship, planet, smap);
  auto tele_on = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_on.empty());
  test::expect_true(tele_on.back().message.contains("is not switched on"));

  // 4. Uncrewed plow returns NoCrew without burning fuel or moving
  ship.power_on();
  ship.admin_override_popn(0);
  const double fuel_before = ship.fuel();
  process_plow_turn(em, ship, planet, smap);
  test::expect_eq(ship.fuel(), fuel_before);
  test::expect_true(em.get_telegrams(player_t{2}, governor_t{1})
                        .back()
                        .message.contains("does not have workers aboard"));
}

void test_upgrade_sector_dome() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);
  SectorMap smap(planet);

  auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_DOME)
                         .owned_by(2)
                         .landed_on(1, 1, {2, 2})
                         .with_resource(50)
                         .with_crew(100, 0)
                         .with_max_crew(100)
                         .with_alive(true)
                         .with_active(true)
                         .with_on(true)
                         .build_handle();
  Ship& ship = *ship_handle;

  // 1. Sector already optimal (100% efficiency)
  smap.get(Coordinates{2, 2}).set_efficiency_bounded(100);
  auto res_optimal = upgrade_sector_dome(em, ship, smap);
  test::expect_false(res_optimal.has_value());
  test::expect_eq(res_optimal.error(), GroundActionError::SectorAlreadyOptimal);

  // 2. Successful dome upgrade
  smap.get(Coordinates{2, 2}).set_efficiency_bounded(40);
  auto res_success = upgrade_sector_dome(em, ship, smap);
  test::expect_true(res_success.has_value());
  test::expect_gt(*res_success, 0);
  test::expect_gt(smap.get(Coordinates{2, 2}).get_eff(), 40);
  test::expect_eq(ship.resource(), 50 - RES_COST_DOME);

  // 3. Insufficient resources
  ship.admin_override_resource(0);
  auto res_res = upgrade_sector_dome(em, ship, smap);
  test::expect_false(res_res.has_value());
  test::expect_eq(res_res.error(), GroundActionError::InsufficientResources);

  // 4. Not switched on
  ship.power_off();
  auto res_off = upgrade_sector_dome(em, ship, smap);
  test::expect_false(res_off.has_value());
  test::expect_eq(res_off.error(), GroundActionError::NotSwitchedOn);

  // 5. Not landed
  ship.power_on();
  ship.admin_override_resource(50);
  ship.launch_to_orbit();
  auto res_not_landed = upgrade_sector_dome(em, ship, smap);
  test::expect_false(res_not_landed.has_value());
  test::expect_eq(res_not_landed.error(), GroundActionError::NotLanded);

  // 6. Efficiency capped at 100
  ship.land_on_planet({2, 2});
  smap.get(Coordinates{2, 2}).set_efficiency_bounded(98);
  auto res_cap = upgrade_sector_dome(em, ship, smap);
  test::expect_true(res_cap.has_value());
  test::expect_eq(smap.get(Coordinates{2, 2}).get_eff(), 100);

  // 7. Damage and crew scaling
  ship.admin_override_damage(50);  // 50% hull efficiency
  ship.admin_override_popn(50);    // 50% crew ratio
  smap.get(Coordinates{2, 2}).set_efficiency_bounded(20);
  auto res_scale = upgrade_sector_dome(em, ship, smap);
  test::expect_true(res_scale.has_value());
  test::expect_gt(smap.get(Coordinates{2, 2}).get_eff(), 20);
}

void test_process_dome_turn() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);
  SectorMap smap(planet);
  smap.get(Coordinates{2, 2}).set_efficiency_bounded(50);

  auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_DOME)
                         .owned_by(2)
                         .landed_on(1, 1, {2, 2})
                         .with_resource(50)
                         .with_crew(100, 0)
                         .with_max_crew(100)
                         .with_alive(true)
                         .with_active(true)
                         .with_on(true)
                         .build_handle();
  Ship& ship = *ship_handle;

  // 1. Successful dome turn
  process_dome_turn(em, ship, smap);
  test::expect_gt(smap.get(Coordinates{2, 2}).get_eff(), 50);
  test::expect_eq(ship.resource(), 50 - RES_COST_DOME);

  // 2. Insufficient resources telegram
  ship.admin_override_resource(0);
  process_dome_turn(em, ship, smap);
  auto tele_res = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_res.empty());
  test::expect_true(
      tele_res.back().message.contains("does not have enough resources"));

  // 3. Not landed telegram
  ship.admin_override_resource(50);
  ship.launch_to_orbit();
  process_dome_turn(em, ship, smap);
  auto tele_landed = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_landed.empty());
  test::expect_true(tele_landed.back().message.contains("is not landed"));

  // 4. Not switched on telegram
  ship.land_on_planet({2, 2});
  ship.power_off();
  process_dome_turn(em, ship, smap);
  auto tele_on = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_on.empty());
  test::expect_true(tele_on.back().message.contains("is not switched on"));

  // 5. Uncrewed dome returns NoCrew without burning resources
  ship.power_on();
  ship.admin_override_popn(0);
  ship.admin_override_resource(50);
  process_dome_turn(em, ship, smap);
  test::expect_eq(ship.resource(), 50);
  test::expect_true(em.get_telegrams(player_t{2}, governor_t{1})
                        .back()
                        .message.contains("does not have workers aboard"));
}

void test_strip_mine_quarry() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  race.set_metabolism(1.0);
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);
  SectorMap smap(planet);

  auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_QUARRY)
                         .owned_by(2)
                         .with_fuel(50.0)
                         .with_max_fuel(100.0)
                         .landed_on(1, 1, {3, 3})
                         .with_crew(100, 0)
                         .with_max_crew(100)
                         .with_alive(true)
                         .with_active(true)
                         .with_on(true)
                         .build_handle();
  Ship& ship = *ship_handle;

  smap.get(Coordinates{3, 3}).set_condition(SectorType::SEC_PLATED);
  smap.get(Coordinates{3, 3}).set_efficiency_bounded(100);
  smap.get(Coordinates{3, 3}).set_mobilization(40);
  smap.get(Coordinates{3, 3}).set_owner(2);
  smap.get(Coordinates{3, 3}).set_popn_exact(25);
  smap.get(Coordinates{3, 3}).set_fert(50);

  TurnStats stats;

  // 1. Successful quarry mining devastates sector (clears eff/mob/owner so
  // update_efficiency does not re-plate it)
  auto res_success = strip_mine_quarry(ship, planet, smap, em, stats);
  test::expect_true(res_success.has_value());
  test::expect_gt(*res_success, 0);
  test::expect_eq(smap.get(Coordinates{3, 3}).get_condition(),
                  SectorType::SEC_WASTED);
  test::expect_eq(smap.get(Coordinates{3, 3}).get_eff(), 0);
  test::expect_eq(smap.get(Coordinates{3, 3}).get_mobilization(), 0);
  test::expect_false(smap.get(Coordinates{3, 3}).is_owned());
  test::expect_gt(stats.production(player_t{2}).resources, 0);
  test::expect_eq(ship.fuel(), 50.0 - FUEL_COST_QUARRY);

  // 2. Insufficient fuel
  ship.consume_fuel(ship.fuel());
  ship.set_notified(false);
  auto res_fuel = strip_mine_quarry(ship, planet, smap, em, stats);
  test::expect_false(res_fuel.has_value());
  test::expect_eq(res_fuel.error(), GroundActionError::InsufficientFuel);
  test::expect_eq(ship.notified(), 1);
  test::expect_eq(ship.on(), 0);

  // 3. Not switched on
  ship.power_off();
  auto res_off = strip_mine_quarry(ship, planet, smap, em, stats);
  test::expect_false(res_off.has_value());
  test::expect_eq(res_off.error(), GroundActionError::NotSwitchedOn);

  // 4. Not landed
  ship.power_on();
  ship.add_fuel(50.0);
  ship.launch_to_orbit();
  auto res_not_landed = strip_mine_quarry(ship, planet, smap, em, stats);
  test::expect_false(res_not_landed.has_value());
  test::expect_eq(res_not_landed.error(), GroundActionError::NotLanded);

  // 5. No crew aboard
  ship.land_on_planet({3, 3});
  ship.admin_override_popn(0);
  auto res_no_crew = strip_mine_quarry(ship, planet, smap, em, stats);
  test::expect_false(res_no_crew.has_value());
  test::expect_eq(res_no_crew.error(), GroundActionError::NoCrew);

  // 6. Fertility depletion clamping to 0
  ship.admin_override_popn(100);
  smap.get(Coordinates{3, 3}).set_fert(1);
  auto res_deplete = strip_mine_quarry(ship, planet, smap, em, stats);
  test::expect_true(res_deplete.has_value());
  test::expect_eq(smap.get(Coordinates{3, 3}).get_fert(), 0U);
}

void test_process_quarry_turn() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  race.set_metabolism(1.0);
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);
  SectorMap smap(planet);
  smap.get(Coordinates{3, 3}).set_condition(SectorType::SEC_LAND);
  smap.get(Coordinates{3, 3}).set_fert(50);

  auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_QUARRY)
                         .owned_by(2)
                         .with_fuel(50.0)
                         .with_max_fuel(100.0)
                         .landed_on(1, 1, {3, 3})
                         .with_crew(100, 0)
                         .with_max_crew(100)
                         .with_alive(true)
                         .with_active(true)
                         .with_on(true)
                         .build_handle();
  Ship& ship = *ship_handle;
  TurnStats stats;

  // 1. Successful quarry turn
  process_quarry_turn(em, ship, planet, smap, stats);
  test::expect_eq(smap.get(Coordinates{3, 3}).get_condition(),
                  SectorType::SEC_WASTED);
  test::expect_gt(stats.production(player_t{2}).resources, 0);
  test::expect_eq(ship.fuel(), 50.0 - FUEL_COST_QUARRY);

  // 2. Not switched on telegram
  ship.power_off();
  process_quarry_turn(em, ship, planet, smap, stats);
  auto tele_on = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_on.empty());
  test::expect_true(tele_on.back().message.contains("is not switched on"));

  // 3. Not landed telegram
  ship.power_on();
  ship.launch_to_orbit();
  process_quarry_turn(em, ship, planet, smap, stats);
  auto tele_landed = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_landed.empty());
  test::expect_true(tele_landed.back().message.contains("is not landed"));

  // 4. No crew telegram
  ship.land_on_planet({3, 3});
  ship.admin_override_popn(0);
  process_quarry_turn(em, ship, planet, smap, stats);
  auto tele_crew = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_crew.empty());
  test::expect_true(
      tele_crew.back().message.contains("does not have workers aboard"));
}

void test_process_weapon_plant_turn() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  race.set_tech(50.0);
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);

  auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_WPLANT)
                         .owned_by(2)
                         .with_fuel(50.0)
                         .with_max_fuel(100.0)
                         .landed_on(1, 1, {0, 0})
                         .with_resource(50)
                         .with_max_resource(100)
                         .with_crew(100, 0)
                         .with_max_crew(100)
                         .with_alive(true)
                         .with_active(true)
                         .with_on(true)
                         .build_handle();
  Ship& ship = *ship_handle;
  TurnStats stats;

  // 1. Successful weapon plant turn
  process_weapon_plant_turn(em, ship, stats);
  test::expect_gt(stats.production(player_t{2}).destruct, 0);

  // 2. Not landed telegram
  ship.launch_to_orbit();
  process_weapon_plant_turn(em, ship, stats);
  auto tele_landed = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_landed.empty());
  test::expect_true(tele_landed.back().message.contains("is not landed"));

  // 3. Insufficient resources telegram
  ship.land_on_planet({0, 0});
  ship.admin_override_resource(0);
  process_weapon_plant_turn(em, ship, stats);
  auto tele_res = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_res.empty());
  test::expect_true(
      tele_res.back().message.contains("does not have enough resources"));

  // 4. Insufficient fuel telegram
  ship.admin_override_resource(50);
  ship.consume_fuel(ship.fuel());
  process_weapon_plant_turn(em, ship, stats);
  auto tele_fuel = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(tele_fuel.empty());
  test::expect_true(
      tele_fuel.back().message.contains("does not have enough fuel"));

  // 5. Fuel within FUEL_EPSILON of FUEL_COST_WPLANT still manufactures destruct
  const auto destruct_before_eps = stats.production(player_t{2}).destruct;
  ship.admin_override_fuel(FUEL_COST_WPLANT - Ship::FUEL_EPSILON * 0.5);
  process_weapon_plant_turn(em, ship, stats);
  test::expect_eq(stats.production(player_t{2}).destruct,
                  destruct_before_eps + 1);
  test::expect_eq(ship.fuel(), 0.0);
}

void test_execute_berserker_bombardment() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  // Attacker (Race 2, at war with Race 3)
  Race race2 = createTestRace(player_t{2});
  race2.declare_war_on(player_t{3});
  Race race3 = createTestRace(player_t{3});
  RaceRepository races(store);
  races.save(race2);
  races.save(race3);

  // Initialize Universe with VN hitlist for Player 3
  Universe udata{};
  udata.set_vn_hits(3, 5);  // Player 3 hitlist entry = 5
  UniverseRepository univ_repo(store);
  univ_repo.save(udata);

  // Star system with 2 planets and Planet 1 with enemy population
  TestStarBuilder(em, db, "Sol", 1)
      .with_planet_names({"Planet0", "Planet1"})
      .build();
  TestPlanetBuilder(em, db, 1, PlanetType::EARTH, Coordinates{10, 10}, 1)
      .named("Planet0")
      .with_temperature(50)
      .with_colony(3, 100, Coordinates{5, 5})
      .build();
  TestPlanetBuilder(em, db, 1, PlanetType::EARTH, Coordinates{10, 10}, 2)
      .named("Planet1")
      .with_temperature(50)
      .build();

  // Berserker ship in orbit
  auto ship_handle =
      TestShipBuilder(em, ShipType::OTYPE_BERS)
          .owned_by(2)
          .with_destruct(100)
          .with_special(
              MindData{.progenitor = player_t{2}, .who_killed = player_t{3}})
          .in_planet_orbit(1, 1)
          .targeting_planet(1, 1)
          .with_active(true)
          .with_alive(true)
          .with_on(true)
          .with_guns(guntype_t::HEAVY, 10, ActiveBattery::PRIMARY)
          .build_handle();
  Ship& ship = *ship_handle;
  ship.set_bombard(true);

  em.mutate_planet(1, 1, [&](Planet& planet) {
    // 1. Landed ship fails preconditions
    ship.land_on_planet({0, 0});
    test::expect_false(execute_berserker_bombardment(em, ship, planet));
    ship.launch_to_orbit();
    ship.set_planet_destination(PlanetId{1, 1});

    // 2. Successful bombardment decrements VN hits
    test::expect_true(execute_berserker_bombardment(em, ship, planet));
    const auto* universe_after = em.peek_universe();
    test::expect_eq(universe_after->vn_hits(3), 4U);

    // 3. No remaining targets on planet causes ship to pick a new destination
    // Clear remaining defenders
    em.mutate_sectormap(planet.star_id(), planet.planet_order(),
                        [](SectorMap& smap) {
                          smap.get(Coordinates{5, 5}).set_popn_exact(0);
                          smap.get(Coordinates{5, 5}).set_owner(0);
                        });
    test::expect_false(execute_berserker_bombardment(em, ship, planet));
    test::expect_eq(
        test::require_value(destination_planet(ship.destination())).star(),
        starnum_t{1});

    // 4. Unowned Berserker bombards without an owner race, decrements VN hits,
    // and emits no owner telegram to Player 1 or 2
    em.mutate_sectormap(planet.star_id(), planet.planet_order(),
                        [](SectorMap& smap) {
                          auto& sect = smap.get(Coordinates{2, 2});
                          sect.set_condition(SectorType::SEC_LAND);
                          sect.colonize(player_t{3}, 100);
                        });
    em.purge_all_telegrams();
    auto unowned_bers =
        TestShipBuilder(em, ShipType::OTYPE_BERS)
            .unowned()
            .with_destruct(100)
            .with_special(
                MindData{.progenitor = player_t{3}, .who_killed = player_t{3}})
            .in_planet_orbit(1, 1)
            .targeting_planet(1, 1)
            .with_active(true)
            .with_alive(true)
            .with_on(true)
            .with_guns(guntype_t::HEAVY, 10, ActiveBattery::PRIMARY)
            .build_handle();
    unowned_bers->set_bombard(true);
    test::expect_true(execute_berserker_bombardment(em, *unowned_bers, planet));
    test::expect_eq(em.peek_universe()->vn_hits(3), 3U);
    test::expect_false(em.has_telegrams(player_t{1}, governor_t{1}));
    test::expect_false(em.has_telegrams(player_t{2}, governor_t{1}));
  });
}

void test_refuel_gasgiant_orbiters() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  star.set_planet_name(2, "Earth2");
  StarRepository stars(store);
  stars.save(star);

  Planet gas_giant(PlanetId{1, 1}, PlanetType::GASGIANT, Coordinates{0, 0});
  Planet earth(PlanetId{1, 2}, PlanetType::EARTH, Coordinates{0, 0});
  PlanetRepository planets(store);
  planets.save(gas_giant);
  planets.save(earth);

  auto tanker_handle = TestShipBuilder(em, ShipType::STYPE_TANKER)
                           .owned_by(2)
                           .with_fuel(50.0)
                           .with_max_fuel(500.0)
                           .in_planet_orbit(1, 1)
                           .targeting_planet(1, 1)
                           .with_active(true)
                           .with_alive(true)
                           .with_on(true)
                           .build_handle();
  Ship& ship = *tanker_handle;

  // 1. Not a gas giant: 0 fuel added
  test::expect_eq(ship.refuel_from_gas_giant(earth), 0.0);
  test::expect_eq(ship.fuel(), 50.0);

  // 2. Landed ship on gas giant: 0 fuel added
  ship.land_on_planet({0, 0});
  test::expect_eq(ship.refuel_from_gas_giant(gas_giant), 0.0);
  test::expect_eq(ship.fuel(), 50.0);
  ship.launch_to_orbit();

  // 3. Tanker in orbit around gas giant: FUEL_GAS_ADD_TANKER added
  double added_tanker = ship.refuel_from_gas_giant(gas_giant);
  test::expect_eq(added_tanker, FUEL_GAS_ADD_TANKER);
  test::expect_eq(ship.fuel(), 50.0 + FUEL_GAS_ADD_TANKER);

  // 4. Habitat in orbit around gas giant: FUEL_GAS_ADD_HABITAT added
  auto hab_handle = TestShipBuilder(em, ShipType::STYPE_HABITAT)
                        .owned_by(2)
                        .with_fuel(50.0)
                        .with_max_fuel(500.0)
                        .in_planet_orbit(1, 1)
                        .targeting_planet(1, 1)
                        .with_active(true)
                        .with_alive(true)
                        .with_on(true)
                        .build_handle();
  double added_hab = hab_handle->refuel_from_gas_giant(gas_giant);
  test::expect_eq(added_hab, FUEL_GAS_ADD_HABITAT);
  test::expect_eq(hab_handle->fuel(), 50.0 + FUEL_GAS_ADD_HABITAT);

  // 5. Standard ship in orbit around gas giant: FUEL_GAS_ADD added
  auto pod_handle = TestShipBuilder(em, ShipType::STYPE_POD)
                        .owned_by(2)
                        .with_fuel(50.0)
                        .with_max_fuel(500.0)
                        .in_planet_orbit(1, 1)
                        .targeting_planet(1, 1)
                        .with_active(true)
                        .with_alive(true)
                        .with_on(true)
                        .build_handle();
  double added_pod = pod_handle->refuel_from_gas_giant(gas_giant);
  test::expect_eq(added_pod, FUEL_GAS_ADD);
  test::expect_eq(pod_handle->fuel(), 50.0 + FUEL_GAS_ADD);

  // 6. Capacity clamping near max_fuel
  pod_handle->consume_fuel(added_pod);
  pod_handle->add_fuel(445.0);
  double added_clamp = pod_handle->refuel_from_gas_giant(gas_giant);
  test::expect_eq(added_clamp, 5.0);
  test::expect_eq(pod_handle->fuel(), 500.0);
}

void test_process_planetary_ships() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  race.set_like(SectorType::SEC_LAND, 1.0);
  race.set_like(SectorType::SEC_WASTED, 0.0);
  RaceRepository race_repo(store);
  race_repo.save(race);

  Star star = createTestStar();
  StarRepository star_repo(store);
  star_repo.save(star);

  Planet planet = createTestPlanet();
  planet.set_type(PlanetType::GASGIANT);
  PlanetRepository planet_repo(store);
  planet_repo.save(planet);

  SectorMap smap(planet);
  smap.get(Coordinates{1, 1}).set_condition(SectorType::SEC_WASTED);
  smap.get(Coordinates{1, 2}).set_condition(SectorType::SEC_LAND);
  smap.get(Coordinates{1, 2}).set_fert(50);

  TurnStats stats{};

  // 1. Dead plow ship (should be skipped)
  shipnum_t dead_plow_id = TestShipBuilder(em, ShipType::OTYPE_PLOW)
                               .owned_by(2)
                               .landed_on(star.star_id(), 1, {0, 0})
                               .with_active(true)
                               .with_alive(true)
                               .with_on(true)
                               .build();
  em.mutate_ship(dead_plow_id, [&](Ship& s) { em.destroy_ship(s); });

  // 2. Active Landed Plow on (1, 1) moving South to (1, 2)
  auto plow_handle = TestShipBuilder(em, ShipType::OTYPE_PLOW)
                         .owned_by(2)
                         .with_fuel(50.0)
                         .with_max_fuel(100.0)
                         .landed_on(star.star_id(), 1, {1, 1})
                         .with_crew(100, 0)
                         .with_max_crew(100)
                         .with_special(TerraformData{.index = 0})
                         .with_alive(true)
                         .with_active(true)
                         .with_on(true)
                         .build_handle();
  plow_handle->set_shipclass("2222");

  // 3. Orbiting Tanker (should receive gas giant fuel)
  auto tanker_handle = TestShipBuilder(em, ShipType::STYPE_TANKER)
                           .owned_by(2)
                           .with_fuel(50.0)
                           .with_max_fuel(500.0)
                           .in_planet_orbit(star.star_id(), 1)
                           .targeting_planet(star.star_id(), 1)
                           .with_alive(true)
                           .with_active(true)
                           .with_on(true)
                           .build_handle();

  PlanetTurn turn{em, star, planet, smap, stats};
  process_planetary_ships(turn);

  // Verify tanker refueled
  const auto* t_after = em.peek_ship(tanker_handle->number());
  test::expect_eq(t_after->fuel(), 50.0 + FUEL_GAS_ADD_TANKER);

  // Verify plow moved and plowed (1, 2)
  const auto* p_after = em.peek_ship(plow_handle->number());
  test::expect_eq(p_after->land_coords().x, 1);
  test::expect_eq(p_after->land_coords().y, 2);
  test::expect_gt(smap.get(Coordinates{1, 2}).get_fert(), 50U);
}

void test_do_recover() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race r2 = createTestRace(player_t{2});
  Race r3 = createTestRace(player_t{3});
  Race r4 = createTestRace(player_t{4});
  r2.declare_alliance_with(player_t{3});
  r3.declare_alliance_with(player_t{2});

  RaceRepository races(store);
  races.save(r2);
  races.save(r3);
  races.save(r4);

  Star star = createTestStar();
  Planet planet = createTestPlanet();

  planet.ensure_colony(4).deposit_stockpile({.resources = 100, .destruct = 50});

  planet.admin_override_colony_demographics(player_t{2}, {.numsectsowned = 5});
  planet.admin_override_colony_demographics(player_t{3}, {.numsectsowned = 5});

  SectorMap smap(planet);
  TurnStats stats{};
  PlanetTurn turn{em, star, planet, smap, stats};
  do_recover(turn);

  test::expect_eq(planet.colony(2).commodity(CommodType::RESOURCE) +
                      planet.colony(3).commodity(CommodType::RESOURCE),
                  100);
  test::expect_eq(planet.colony(2).commodity(CommodType::DESTRUCT) +
                      planet.colony(3).commodity(CommodType::DESTRUCT),
                  50);
  test::expect_eq(planet.colony(4).commodity(CommodType::RESOURCE), 0);
  test::expect_eq(planet.colony(4).commodity(CommodType::DESTRUCT), 0);
}

void test_doplanet_full_cycle() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap initial_smap(planet);
  for (int y = 0; y < 10; y++) {
    for (int x = 0; x < 10; x++) {
      auto& s = initial_smap.get(Coordinates{x, y});
      s.set_coords({x, y});
      s.set_owner(2);
      s.set_popn_exact(100);
      s.set_efficiency_bounded(50);
      s.set_fert(50);
      s.set_resource(10);
      s.set_condition(SectorType::SEC_LAND);
    }
  }
  SectorRepository sectors(db);
  sectors.save_map(initial_smap);

  TurnStats stats{};
  stats.set_compat(player_t{2}, 1.0);

  doplanet(em, star, planet, stats);

  test::expect_gt(planet.popn(), 0);
  test::expect_eq(planet.sectors_owned_by(player_t{2}), 100);
}

void test_doplanet_revolt_and_orphaned_quarry_sync() {
  seed_rand(7);
  TestContext ctx;
  const auto races = ctx.with_races();

  // Enslave Planet (1, 1) to Newcomer with 1 tiny mobilized sector vs Empire's
  // large slave population (guaranteed slave revolt wiping Newcomer's sector),
  // plus a landed Nomad Quarry with 0 owned sectors on Planet (1, 1).
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    for (Sector& s : smap) {
      s.set_owner(0);
      s.clear_popn();
      s.clear_troops();
      s.set_condition(SectorType::SEC_LAND);
      s.set_fert(100);
      s.set_efficiency_bounded(50);
      s.set_resource(50);
    }
    auto& master_sect = smap.get({0, 0});
    master_sect.colonize(races.newcomer, 1);
    master_sect.set_mobilization(80);
    auto& slave_sect = smap.get({1, 0});
    slave_sect.colonize(races.empire, 5000);
  });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.set_toxic(0);
    p.set_expltimer(5);
    p.enslave_to(races.newcomer);
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
    p.remove_colony(races.nomad);
  });
  TestShipBuilder(ctx.em, ShipType::OTYPE_QUARRY)
      .owned_by(races.nomad)
      .landed_on(1, 1, {2, 0})
      .with_crew(ship_template(ShipType::OTYPE_QUARRY).max_crew, 0)
      .with_fuel(50.0)
      .with_on(true)
      .build();

  TurnStats stats{};
  const auto& star = *ctx.em.peek_star(1);
  ctx.em.mutate_planet(1, 1,
                       [&](Planet& p) { doplanet(ctx.em, star, p, stats); });

  const auto& post = *ctx.em.peek_planet(1, 1);
  test::expect_false(post.is_enslaved());
  test::expect_eq(post.sectors_owned_by(races.newcomer), 0);
  // Post-revolt mobilization and census reflect the wiped-out master sector
  test::expect_eq(post.colony(races.newcomer).mob_points(), 0U);
  test::expect_eq(post.colony(races.newcomer).combat_readiness(), 0U);
  test::expect_eq(post.colony(races.newcomer).guns(), 0);
  test::expect_eq(stats.power_stats(races.newcomer).popn(), 0);
  test::expect_eq(stats.star_player_stats(starnum_t{1}, races.newcomer).popn,
                  0);
  // Orphaned Nomad Quarry output was deposited despite 0 owned sectors
  test::expect_gt(post.colony(races.nomad).commodity(CommodType::RESOURCE), 0);
  test::expect_eq(stats.power_stats(races.nomad).planets_owned(), 0);
}

void test_exploration_island_discovery() {
  seed_rand(123);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  race.set_likesbest(SectorType::SEC_LAND);
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  planet.set_expltimer(0);  // Trigger exploration check this cycle
  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap initial_smap(planet);
  for (int y = 0; y < 10; y++) {
    for (int x = 0; x < 10; x++) {
      auto& s = initial_smap.get(Coordinates{x, y});
      s.set_coords({x, y});
      s.set_owner(0);
      s.clear_popn();
      s.set_condition(SectorType::SEC_SEA);
    }
  }

  // Player 2 owns one sector at (0, 0)
  auto& s_owned = initial_smap.get(Coordinates{0, 0});
  s_owned.set_owner(2);
  s_owned.set_popn_exact(100);
  s_owned.set_fert(100);
  s_owned.set_condition(SectorType::SEC_LAND);

  // Set up multiple vacant eligible candidate island sectors that have been
  // explored by player 2
  for (int x = 1; x <= 4; ++x) {
    auto& cand = initial_smap.get(Coordinates{x, 0});
    cand.set_condition(SectorType::SEC_LAND);
  }

  SectorRepository sectors(db);
  sectors.save_map(initial_smap);

  TurnStats stats{};
  stats.set_compat(player_t{2}, 1.0);

  doplanet(em, star, planet, stats);

  // Verify that an island was claimed (stats.Claims == true)
  test::expect_true(stats.Claims);
  test::expect_eq(stats.tot_captured, 1);

  // Verify that EXACTLY 1 additional sector was claimed (1 owned + 1 new island
  // = 2 total), proving that iteration stopped after claiming the first island
  test::expect_eq(planet.sectors_owned_by(player_t{2}), 2);
}

void test_64bit_production_and_stockpiles() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{2});
  race.set_metabolism(500.0);
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  planet.admin_override_colony_demographics(2, {.numsectsowned = 5});
  auto& col = planet.ensure_colony(2);
  col.deposit_stockpile({
      .resources = 100'000,
      .destruct = 300'000,
      .fuel = 200'000,
      .crystals = 400'000,
  });

  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap smap(planet);
  for (int y = 0; y < 10; ++y) {
    for (int x = 0; x < 10; ++x) {
      auto& sect = smap.get(Coordinates{x, y});
      sect.set_coords({x, y});
      if (y == 0 && x < 5) {
        sect.set_owner(2);
        sect.set_popn_exact(100);
        sect.set_efficiency_bounded(100);
        sect.set_resource(100'000);
        sect.set_condition(SectorType::SEC_LAND);
      } else {
        sect.set_owner(0);
        sect.clear_popn();
        sect.set_condition(SectorType::SEC_SEA);
      }
    }
  }
  SectorRepository sectors(db);
  sectors.save_map(smap);

  TurnStats stats{};
  stats.set_compat(player_t{2}, 1.0);

  doplanet(em, star, planet, stats);

  // Verify production recorded as 64-bit resource_t (> 65,535) without 16-bit
  // overflow
  test::expect_gt(
      planet.colony(player_t{2}).last_production().commodities.resources,
      65'535);
  test::expect_gt(planet.colony(player_t{2}).last_production().commodities.fuel,
                  65'535);

  // Verify stockpiles accumulated as 64-bit resource_t without overflow
  const Stockpile stock = planet.colony(2).stockpile();
  test::expect_gt(stock.resources, 165'535);
  test::expect_gt(stock.fuel, 265'535);
  test::expect_eq(stock.destruct, 300'000);
  test::expect_eq(stock.crystals, 400'000);
}

void test_turnstats_playervector_accumulation() {
  TurnStats stats{};

  // Verify initial zero-initialization across TurnStats accumulators
  test::expect_eq(stats.production(player_t{2}).resources, 0);
  test::expect_eq(stats.production(player_t{2}).fuel, 0);
  test::expect_eq(stats.production(player_t{2}).destruct, 0);
  test::expect_eq(stats.production(player_t{2}).crystals, 0);
  test::expect_eq(stats.power_stats(player_t{2}).popn(), 0U);
  test::expect_eq(stats.star_player_stats(1, player_t{2}).popn, 0);
  test::expect_eq(stats.star_player_stats(1, player_t{2}).num_ships, 0U);

  // Mutate player stats using strongly-typed player_t keys
  stats.record_production(player_t{2},
                          Stockpile{.resources = 5000, .fuel = 2500});
  stats.mutable_power_stats(player_t{2}).set_popn(10000);
  stats.add_star_popn(1, player_t{2}, 8000);
  stats.add_star_ships(1, player_t{2}, 12);

  test::expect_eq(stats.production(player_t{2}).resources, 5000);
  test::expect_eq(stats.production(player_t{2}).fuel, 2500);
  test::expect_eq(stats.power_stats(player_t{2}).popn(), 10000U);
  test::expect_eq(stats.star_player_stats(1, player_t{2}).popn, 8000);
  test::expect_eq(stats.star_player_stats(1, player_t{2}).num_ships, 12U);

  // Verify bounds safety on 0
  test::expect_throws<std::out_of_range>(
      [&]() { (void)stats.production(player_t{0}); });
  test::expect_throws<std::out_of_range>(
      [&]() { (void)stats.power_stats(player_t{0}); });
}

void test_process_planet_climate() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const Star& star = *ctx.em.peek_star(1);

  // 1. Space mirror delta composes commutatively with atmospheric canister
  // delta without mirror clobbering (+150 mirror + +10 greenhouse = +160)
  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.set_temp(20);
    planet.set_rtemp(20);
    planet.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);

    TurnStats stats{};
    stats.set_temp_add(PlanetId{1, 1}, 150);

    SectorMap smap(planet);
    PlanetTurn turn{ctx.em, star, planet, smap, stats};
    process_planet_climate(turn);
    test::expect_eq(stats.temp_add(PlanetId{1, 1}), 160);
    test::expect_ge(planet.temp(), 175);
    test::expect_le(planet.temp(), 185);
    test::expect_eq(planet.atmospheric_effects().size(), 1U);
    test::expect_eq(planet.atmospheric_effects()[0].age, 1);
  });

  // 2. Expiring dust & greenhouse effects notify colony owners (not
  // uncolonized races) and retire from Planet::atmospheric_effects
  Planet p_exp{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
  p_exp.admin_override_colony_demographics(races.empire, {.numsectsowned = 1});
  p_exp.add_atmospheric_effect(AtmosphericEffectKind::Dust);
  p_exp.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
  for (int i = 0; i < DISSIPATE - 1; ++i) {
    (void)p_exp.tick_atmospheric_effects();
  }
  TurnStats exp_stats{};
  SectorMap exp_smap(p_exp);
  PlanetTurn exp_turn{ctx.em, star, p_exp, exp_smap, exp_stats};
  process_planet_climate(exp_turn);
  test::expect_true(p_exp.atmospheric_effects().empty());
  test::expect_eq(exp_stats.temp_add(PlanetId{1, 1}), 0);

  const auto empire_tels =
      ctx.em.get_telegrams(races.empire, star.governor(races.empire));
  test::expect_true(std::ranges::any_of(empire_tels, [](const auto& t) {
    return t.message.contains("dust") && t.message.contains("/Sol/Earth");
  }));
  test::expect_true(std::ranges::any_of(empire_tels, [](const auto& t) {
    return t.message.contains("Greenhouse") && t.message.contains("/Sol/Earth");
  }));
  test::expect_true(
      ctx.em.get_telegrams(races.nomad, star.governor(races.nomad)).empty());

  // 3. Uncolonized planet still ticks and retires atmospheric effects
  ctx.em.mutate_planet(1, 2, [&](Planet& mars) {
    mars.add_atmospheric_effect(AtmosphericEffectKind::Dust);
    TurnStats mars_stats{};
    doplanet(ctx.em, star, mars, mars_stats);
    test::expect_eq(mars.atmospheric_effects().size(), 1U);
    test::expect_eq(mars.atmospheric_effects()[0].age, 1);
    test::expect_eq(mars_stats.temp_add(PlanetId{1, 2}), -10);
  });
}

void test_process_toxic_environmental_damage() {
  Planet planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10});

  SectorMap smap(planet);
  for (int y = 0; y < planet.dimensions().y; ++y) {
    for (int x = 0; x < planet.dimensions().x; ++x) {
      auto& sect = smap.get(Coordinates{x, y});
      sect.set_coords(Coordinates{x, y});
      sect.colonize(player_t{2}, 10);
      sect.set_condition(SectorType::SEC_LAND);
      sect.set_type(SectorType::SEC_LAND);
      sect.set_fert(80);
      sect.set_resource(50);
    }
  }
  planet.sync_demographics(smap);
  test::expect_eq(planet.popn(), 1000);
  test::expect_eq(planet.sectors_owned_by(player_t{2}), 100);
  test::expect_eq(planet.total_resources(), 5000);

  // 1. Below or at toxic threshold (ENVIR_DAMAGE_TOX = 70) -> no damage
  planet.set_toxic(ENVIR_DAMAGE_TOX);
  auto safe_res = planet.process_toxic_environmental_damage(smap);
  test::expect_false(safe_res.has_value());
  test::expect_eq(planet.popn(), 1000);

  // 2. Above toxic threshold -> sector devastated and planet demographics
  // synchronized immediately
  planet.set_toxic(ENVIR_DAMAGE_TOX + 1);
  auto damage_res = planet.process_toxic_environmental_damage(smap);
  test::expect_true(damage_res.has_value());
  if (damage_res.has_value()) {
    test::expect_true(smap.in_bounds(*damage_res));
    const auto& devastated_sector = smap.get(*damage_res);
    test::expect_eq(devastated_sector.get_condition(), SectorType::SEC_WASTED);
  }
  test::expect_eq(planet.popn(), 990);
  test::expect_eq(planet.sectors_owned_by(player_t{2}), 99);
  test::expect_eq(planet.total_resources(), 5000);
}

void test_process_supernova_sector_devastation() {
  Planet planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10});

  SectorMap smap(planet);
  for (int y = 0; y < planet.dimensions().y; ++y) {
    for (int x = 0; x < planet.dimensions().x; ++x) {
      auto& sect = smap.get(Coordinates{x, y});
      sect.set_coords(Coordinates{x, y});
      sect.set_condition(SectorType::SEC_LAND);
      sect.set_type(SectorType::SEC_LAND);
      sect.set_fert(80);
      sect.set_resource(50);
    }
  }

  auto& inhabited = smap.get(Coordinates{2, 3});
  inhabited.colonize(player_t{2}, 1000);
  inhabited.set_troops(200);

  // 1. Star NOT in supernova (nova_stage = 0) -> no devastation
  Star normal_star{1};
  normal_star.set_nova_stage(0);
  test::expect_false(smap.process_supernova_devastation(normal_star));
  test::expect_eq(inhabited.get_popn(), 1000);

  // 2. Active radiation stage (nova_stage = 5) -> casualties, mineral deposits,
  // fertility loss
  Star active_star{1};
  active_star.set_nova_stage(5);
  test::expect_true(smap.process_supernova_devastation(active_star));
  test::expect_lt(inhabited.get_popn(), 1000);
  test::expect_gt(inhabited.get_resource(), 50);
  test::expect_lt(inhabited.get_fert(), 80);

  // 3. Terminal explosion (nova_stage = 14) -> total incineration and cleared
  // ownership
  Star terminal_star{1};
  terminal_star.set_nova_stage(14);
  test::expect_true(smap.process_supernova_devastation(terminal_star));
  test::expect_eq(inhabited.get_popn(), 0);
  test::expect_eq(inhabited.get_owner(), player_t{0});
  test::expect_eq(inhabited.get_troops(), 0);
}

void test_build_automated_waste_can() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  planet.set_toxic(80);
  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap smap(planet);
  for (int y = 0; y < planet.dimensions().y; ++y) {
    for (int x = 0; x < planet.dimensions().x; ++x) {
      auto& sect = smap.get(Coordinates{x, y});
      sect.set_coords(Coordinates{x, y});
      sect.set_condition(SectorType::SEC_LAND);
    }
  }

  Race race = createTestRace(player_t{2});
  RaceRepository races(store);
  races.save(race);

  // 1. No threshold set -> returns nullopt, toxicity unmodified
  auto& col = planet.ensure_colony(race.player_id());
  col.set_tox_thresh(std::nullopt);
  col.drain_stockpile();
  col.deposit(CommodType::RESOURCE, 1000);
  auto res1 = build_automated_waste_can(em, star, planet, smap, race);
  test::expect_false(res1.has_value());
  test::expect_eq(planet.toxic(), 80);

  // 2. Threshold higher than toxicity (90 > 80) -> returns nullopt
  col.set_tox_thresh(90);
  auto res2 = build_automated_waste_can(em, star, planet, smap, race);
  test::expect_false(res2.has_value());
  test::expect_eq(planet.toxic(), 80);

  // 3. Threshold met (50 <= 80), but insufficient resources (cost - 1) ->
  // returns nullopt without deducting resources or toxicity
  const resource_t toxwc_cost = Shipcost(ShipType::OTYPE_TOXWC, race);
  test::expect_gt(toxwc_cost, resource_t{0});
  col.set_tox_thresh(50);
  col.drain_stockpile();
  col.deposit(CommodType::RESOURCE, toxwc_cost - 1);
  auto res3 = build_automated_waste_can(em, star, planet, smap, race);
  test::expect_false(res3.has_value());
  test::expect_eq(planet.toxic(), 80);
  test::expect_eq(col.commodity(CommodType::RESOURCE), toxwc_cost - 1);

  // 4. Threshold met and resources available -> deducts Shipcost, builds toxic
  // waste can holding min(TOXMAX, 80) = 20 with canonical speed, tech, & class
  col.drain_stockpile();
  col.deposit(CommodType::RESOURCE, 1000);
  const auto res4 = test::require_value(
      build_automated_waste_can(em, star, planet, smap, race));
  test::expect_eq(planet.toxic(), 80 - TOXMAX);
  test::expect_eq(col.commodity(CommodType::RESOURCE), 1000 - toxwc_cost);

  const auto* ship = em.peek_ship(res4);
  test::expect_true(ship != nullptr);
  test::expect_eq(ship->type(), ShipType::OTYPE_TOXWC);
  test::expect_eq(ship->owner(), player_t{2});
  test::expect_eq(ship->governor(), star.governor(player_t{2}));
  test::expect_eq(ship->speed(),
                  ship_template(ShipType::OTYPE_TOXWC).base_speed);
  test::expect_eq(ship->tech(), race.tech());
  test::expect_eq(ship->shipclass(), "Standard");
  test::expect_eq(ship->build_cost(), toxwc_cost);
  test::expect_true(std::holds_alternative<Landed>(ship->location()));
  test::expect_false(std::holds_alternative<Spaceborne>(ship->location()));
  test::expect_true(smap.in_bounds(ship->land_coords()));
  test::expect_eq(ship->as<ToxicWasteShip>()->toxic_level(),
                  static_cast<unsigned char>(TOXMAX));
  test::expect_eq(ship->coordinates(), planet.absolute_coordinates(star));

  // 5. Partial extraction (toxicity < TOXMAX)
  planet.set_toxic(15);
  col.set_tox_thresh(10);
  col.drain_stockpile();
  col.deposit(CommodType::RESOURCE, 1000);
  const auto res5 = test::require_value(
      build_automated_waste_can(em, star, planet, smap, race));
  test::expect_eq(planet.toxic(), 0);
  const auto* ship5 = em.peek_ship(res5);
  test::expect_true(ship5 != nullptr);
  test::expect_eq(ship5->as<ToxicWasteShip>()->toxic_level(), 15);

  // 6. Exact threshold boundary (toxicity == tox_thresh)
  planet.set_toxic(25);
  col.set_tox_thresh(25);
  col.drain_stockpile();
  col.deposit(CommodType::RESOURCE, 1000);
  auto res6 = build_automated_waste_can(em, star, planet, smap, race);
  test::expect_true(res6.has_value());
  test::expect_eq(planet.toxic(), 5);
}

void test_check_mutual_alliances() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);
  RaceRepository races(store);

  Race r2 = createTestRace(player_t{2});
  Race r3 = createTestRace(player_t{3});
  Race r4 = createTestRace(player_t{4});

  // Base state: no alliances set
  races.save(r2);
  races.save(r3);
  races.save(r4);

  // 1. Empty player list -> true (trivially allied)
  test::expect_true(check_mutual_alliances(em, {}));

  // 2. Single player list -> true (single conqueror)
  std::vector<player_t> single_player = {player_t{2}};
  test::expect_true(check_mutual_alliances(em, single_player));

  // 3. Two unallied players -> false
  std::vector<player_t> pair = {player_t{2}, player_t{3}};
  test::expect_false(check_mutual_alliances(em, pair));

  // 4. One-way alliance: 2 allies 3, but 3 does not ally 2 -> false
  em.mutate_race(player_t{2},
                 [](Race& r) { r.declare_alliance_with(player_t{3}); });
  test::expect_false(check_mutual_alliances(em, pair));

  // 5. Mutual alliance: 2 allies 3, 3 allies 2 -> true
  em.mutate_race(player_t{3},
                 [](Race& r) { r.declare_alliance_with(player_t{2}); });
  test::expect_true(check_mutual_alliances(em, pair));

  // 6. Three players: 2-3 allied, 3-4 allied, but 2-4 unallied -> false
  em.mutate_race(player_t{3},
                 [](Race& r) { r.declare_alliance_with(player_t{4}); });
  em.mutate_race(player_t{4},
                 [](Race& r) { r.declare_alliance_with(player_t{3}); });
  std::vector<player_t> trio = {player_t{2}, player_t{3}, player_t{4}};
  test::expect_false(check_mutual_alliances(em, trio));

  // 7. Three players: complete mutual alliance triangle (2-3, 3-4, 2-4) -> true
  em.mutate_race(player_t{2},
                 [](Race& r) { r.declare_alliance_with(player_t{4}); });
  em.mutate_race(player_t{4},
                 [](Race& r) { r.declare_alliance_with(player_t{2}); });
  test::expect_true(check_mutual_alliances(em, trio));

  // 8. Non-existent player ID (unallied -> false)
  std::vector<player_t> invalid_pair = {player_t{2}, player_t{6}};
  test::expect_false(check_mutual_alliances(em, invalid_pair));

  // 9. Allied with non-existent player -> throws EntityNotFoundError when
  // loading missing race
  em.mutate_race(player_t{2},
                 [](Race& r) { r.declare_alliance_with(player_t{6}); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { (void)check_mutual_alliances(em, invalid_pair); });
}

void test_calculate_plunder_distribution() {
  // 1. Error case: No conquerors
  {
    Stockpile loot{
        .resources = 100, .destruct = 50, .fuel = 20, .crystals = 10};
    auto res = calculate_plunder_distribution(loot, {});
    test::expect_false(res.has_value());
    test::expect_eq(res.error(), PlunderError::NoConquerors);
  }

  // 2. Error case: Empty loot
  {
    std::vector<player_t> conquerors = {player_t{2}, player_t{3}};
    auto res = calculate_plunder_distribution(Stockpile{}, conquerors);
    test::expect_false(res.has_value());
    test::expect_eq(res.error(), PlunderError::EmptyLoot);
  }

  // 3. Single conqueror receives 100% of the loot
  {
    Stockpile loot{
        .resources = 150, .destruct = 75, .fuel = 300, .crystals = 42};
    std::vector<player_t> conquerors = {player_t{3}};
    auto res = calculate_plunder_distribution(loot, conquerors);
    test::expect_true(res.has_value());
    test::expect_eq(res->shares.size(), 1UL);
    test::expect_eq(res->shares[0].player, player_t{3});
    test::expect_eq(res->shares[0].share, loot);
    test::expect_eq(res->total_loot, loot);
  }

  // 4. Two conquerors: even split & conservation
  {
    Stockpile loot{
        .resources = 100, .destruct = 60, .fuel = 40, .crystals = 20};
    std::vector<player_t> conquerors = {player_t{2}, player_t{3}};
    auto res = calculate_plunder_distribution(loot, conquerors);
    test::expect_true(res.has_value());
    test::expect_eq(res->shares.size(), 2UL);
    test::expect_eq(res->shares[0].player, player_t{2});
    test::expect_eq(res->shares[1].player, player_t{3});

    // Invariant: sum of all shares matches total_loot exactly
    Stockpile sum = res->shares[0].share;
    sum += res->shares[1].share;
    test::expect_eq(sum, loot);
  }

  // 5. Three conquerors: odd division and remainder conservation
  {
    Stockpile loot{.resources = 100, .destruct = 50, .fuel = 7, .crystals = 1};
    std::vector<player_t> conquerors = {player_t{2}, player_t{3}, player_t{4}};
    auto res = calculate_plunder_distribution(loot, conquerors);
    test::expect_true(res.has_value());
    test::expect_eq(res->shares.size(), 3UL);

    Stockpile sum{};
    for (const auto& share : res->shares) {
      sum += share.share;
    }
    test::expect_eq(sum, loot);
    test::expect_eq(sum.resources, 100U);
    test::expect_eq(sum.destruct, 50U);
    test::expect_eq(sum.fuel, 7U);
    test::expect_eq(sum.crystals, 1U);
  }
}

void test_recover_conquered_stockpiles() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race r1 = createTestRace(player_t{1});
  r1.set_role(RaceRole::God);
  Race r2 = createTestRace(player_t{2});
  Race r3 = createTestRace(player_t{3});
  Race r4 = createTestRace(player_t{4});

  RaceRepository races(store);
  races.save(r1);
  races.save(r2);
  races.save(r3);
  races.save(r4);

  Star star = createTestStar();
  Planet planet = createTestPlanet();

  // 1. No conquerors -> returns nullopt, defeated stockpiles untouched
  planet.ensure_colony(4).deposit_stockpile(
      Stockpile{.resources = 100, .destruct = 50, .fuel = 20, .crystals = 5});
  auto report1 = recover_conquered_stockpiles(em, star, planet);
  test::expect_false(report1.has_value());
  test::expect_eq(planet.colony(4).commodity(CommodType::RESOURCE), 100U);

  // 2. Conqueror present, but unallied with another conqueror -> returns
  // nullopt
  planet.admin_override_colony_demographics(player_t{2}, {.numsectsowned = 5});
  planet.admin_override_colony_demographics(player_t{3}, {.numsectsowned = 5});
  auto report2 = recover_conquered_stockpiles(em, star, planet);
  test::expect_false(report2.has_value());
  test::expect_eq(planet.colony(4).commodity(CommodType::RESOURCE), 100U);

  // 3. Mutual alliance established -> plunder distributed, defeated player
  // drained
  em.mutate_race(player_t{2},
                 [](Race& r) { r.declare_alliance_with(player_t{3}); });
  em.mutate_race(player_t{3},
                 [](Race& r) { r.declare_alliance_with(player_t{2}); });

  const auto rep =
      test::require_value(recover_conquered_stockpiles(em, star, planet));
  test::expect_eq(rep.recipients.size(), 2UL);
  test::expect_eq(rep.allocated_shares.size(), 2UL);
  test::expect_eq(rep.total_stolen.resources, 100U);
  test::expect_eq(rep.total_stolen.destruct, 50U);
  test::expect_eq(rep.total_stolen.fuel, 20U);
  test::expect_eq(rep.total_stolen.crystals, 5U);

  // Conquerors received their shares
  const Stockpile s2 = planet.colony(2).stockpile();
  const Stockpile s3 = planet.colony(3).stockpile();
  test::expect_eq(s2.resources + s3.resources, 100U);
  test::expect_eq(s2.destruct + s3.destruct, 50U);
  test::expect_eq(s2.fuel + s3.fuel, 20U);
  test::expect_eq(s2.crystals + s3.crystals, 5U);

  // Defeated player's stockpiles drained
  test::expect_true(planet.colony(4).stockpile().empty());

  // 4. RaceRole::God without sectors is no longer exempt from stockpile
  // recovery
  {
    Planet god_planet = createTestPlanet();
    god_planet.ensure_colony(1).deposit_stockpile(Stockpile{
        .resources = 500, .destruct = 500, .fuel = 500, .crystals = 500});
    god_planet.admin_override_colony_demographics(player_t{2},
                                                  {.numsectsowned = 5});

    const auto god_report =
        test::require_value(recover_conquered_stockpiles(em, star, god_planet));
    test::expect_eq(god_report.total_stolen.resources, 500U);
    test::expect_true(god_planet.colony(1).stockpile().empty());
    test::expect_eq(god_planet.colony(2).commodity(CommodType::RESOURCE), 500U);
  }
}

void test_format_recovery_report() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race r2 = createTestRace(player_t{2});
  r2.set_name("Humanoid");
  Race r3 = createTestRace(player_t{3});
  r3.set_name("Klingon");

  RaceRepository races(store);
  races.save(r2);
  races.save(r3);

  // 1. Empty report -> empty lines vector
  RecoveryReport empty_rep{};
  test::expect_true(format_recovery_report(empty_rep, em).empty());

  // 2. Full report -> correct ASCII header, body, and summary lines
  RecoveryReport report{
      .star_id = starnum_t{1},
      .star_name = "Sol",
      .planet_name = "Earth",
      .planet_num = planetnum_t{1},
      .recipients = {player_t{2}, player_t{3}},
      .allocated_shares =
          {
              PlayerLootShare{.player = player_t{2},
                              .share = Stockpile{.resources = 60,
                                                 .destruct = 30,
                                                 .fuel = 10,
                                                 .crystals = 3}},
              PlayerLootShare{.player = player_t{3},
                              .share = Stockpile{.resources = 40,
                                                 .destruct = 20,
                                                 .fuel = 10,
                                                 .crystals = 2}},
          },
      .total_stolen =
          Stockpile{
              .resources = 100, .destruct = 50, .fuel = 20, .crystals = 5},
  };

  const auto output = format_recovery_report(report, em);
  test::expect_false(output.empty());
  test::expect_true(output.contains("Recovery Report: Planet /Sol/Earth\n"));
  test::expect_true(output.contains("res"));
  test::expect_true(output.contains("destr"));
  test::expect_true(output.contains("fuel"));
  test::expect_true(output.contains("xtal"));
  test::expect_true(output.contains("Humanoid"));
  test::expect_true(output.contains("Klingon"));
  test::expect_true(output.contains("Total:"));
  test::expect_true(output.contains("60"));
  test::expect_true(output.contains("40"));
  test::expect_true(output.contains("100"));
}

void test_planet_exploration_context() {
  Planet planet = createTestPlanet({5, 3});
  PlanetExplorationContext ctx(planet);
  test::expect_eq(ctx.dimensions(), (Coordinates{5, 3}));

  // Initially all sectors are unexplored (0)
  test::expect_false(ctx.all_explored());
  test::expect_false(ctx.all_explored(player_t{2}));
  for (int y = 0; y < 3; ++y) {
    for (int x = 0; x < 5; ++x) {
      test::expect_false(ctx.is_explored(Coordinates{x, y}));
      test::expect_false(ctx.is_explored(Coordinates{x, y}, player_t{2}));
    }
  }

  // Set explored for player 2
  ctx.set_explored(Coordinates{2, 1}, player_t{2});
  test::expect_true(ctx.is_explored(Coordinates{2, 1}));
  test::expect_true(ctx.is_explored(Coordinates{2, 1}, player_t{2}));
  test::expect_false(ctx.is_explored(Coordinates{2, 1}, player_t{3}));
  test::expect_false(ctx.all_explored());
  test::expect_false(ctx.all_explored(player_t{2}));

  // explore_sector on an already-explored sector propagates to adjacent
  // neighbors:
  Sector s_at_2_1{};
  s_at_2_1.set_coords(Coordinates{2, 1});
  ctx.explore_sector(planet, s_at_2_1, player_t{2});
  test::expect_true(ctx.is_explored(Coordinates{1, 1}, player_t{2}));
  test::expect_true(ctx.is_explored(Coordinates{3, 1}, player_t{2}));
  test::expect_true(ctx.is_explored(Coordinates{2, 0}, player_t{2}));
  test::expect_true(ctx.is_explored(Coordinates{2, 2}, player_t{2}));
  test::expect_true(ctx.is_explored(Coordinates{1, 0}, player_t{2}));
  test::expect_true(ctx.is_explored(Coordinates{3, 0}, player_t{2}));
  test::expect_true(ctx.is_explored(Coordinates{1, 2}, player_t{2}));
  test::expect_true(ctx.is_explored(Coordinates{3, 2}, player_t{2}));

  // Toroidal boundary propagation in X:
  // Set (0, 0) explored, then propagate for player 3 wrapping left to (4, 0)
  // and down to (0, 1)
  ctx.set_explored(Coordinates{0, 0}, player_t{3});
  Sector s_at_0_0{};
  s_at_0_0.set_coords(Coordinates{0, 0});
  ctx.explore_sector(planet, s_at_0_0, player_t{3});
  test::expect_true(ctx.is_explored(Coordinates{4, 0}, player_t{3}));
  test::expect_true(ctx.is_explored(Coordinates{1, 0}, player_t{3}));
  test::expect_true(ctx.is_explored(Coordinates{0, 1}, player_t{3}));

  // Explore by sector ownership when unpopulated
  Sector s_owned{};
  s_owned.set_coords(Coordinates{4, 2});
  s_owned.set_owner(4);
  test::expect_false(ctx.is_explored(Coordinates{4, 2}, player_t{4}));
  ctx.explore_sector(planet, s_owned, player_t{4});
  test::expect_true(ctx.is_explored(Coordinates{4, 2}, player_t{4}));

  // Filling all remaining cells for player 2 makes all_explored(p2) true
  for (int y = 0; y < 3; ++y) {
    for (int x = 0; x < 5; ++x) {
      ctx.set_explored(Coordinates{x, y}, player_t{2});
    }
  }
  test::expect_true(ctx.all_explored(player_t{2}));
}

void test_planet_exploration_spatial_edge_cases() {
  // 1. 1x1 grid: degenerate single-sector planet
  Planet p1x1 = createTestPlanet({1, 1});
  PlanetExplorationContext ctx1x1(p1x1);
  test::expect_eq(ctx1x1.dimensions(), (Coordinates{1, 1}));
  test::expect_false(ctx1x1.all_explored(player_t{2}));

  Sector s1x1{};
  s1x1.set_coords({0, 0});
  s1x1.set_owner(2);
  ctx1x1.explore_sector(p1x1, s1x1, player_t{2});
  test::expect_true(ctx1x1.is_explored({0, 0}, player_t{2}));
  test::expect_true(ctx1x1.all_explored(player_t{2}));
  // Re-exploration on 1x1 keeps {0, 0} explored safely
  ctx1x1.explore_sector(p1x1, s1x1, player_t{2});
  test::expect_true(ctx1x1.is_explored({0, 0}, player_t{2}));

  // 2. 1xN grid (1x4): vertical column with polar boundaries
  Planet p1x4 = createTestPlanet({1, 4});
  PlanetExplorationContext ctx1x4(p1x4);
  Sector s_north{};
  s_north.set_coords({0, 0});
  ctx1x4.set_explored({0, 0}, player_t{2});
  ctx1x4.explore_sector(p1x4, s_north, player_t{2});
  // North pole only propagates south to (0, 1), wrapping in X stays at x=0
  test::expect_true(ctx1x4.is_explored({0, 1}, player_t{2}));
  test::expect_false(ctx1x4.is_explored({0, 2}, player_t{2}));
  test::expect_false(ctx1x4.is_explored({0, 3}, player_t{2}));

  Sector s_south{};
  s_south.set_coords({0, 3});
  ctx1x4.set_explored({0, 3}, player_t{3});
  ctx1x4.explore_sector(p1x4, s_south, player_t{3});
  // South pole only propagates north to (0, 2)
  test::expect_true(ctx1x4.is_explored({0, 2}, player_t{3}));
  test::expect_false(ctx1x4.is_explored({0, 1}, player_t{3}));
  test::expect_false(ctx1x4.is_explored({0, 0}, player_t{3}));

  // 3. Nx1 grid (4x1): horizontal ring with toroidal wrapping and no vertical
  // neighbors
  Planet p4x1 = createTestPlanet({4, 1});
  PlanetExplorationContext ctx4x1(p4x1);
  Sector s_ring{};
  s_ring.set_coords({0, 0});
  ctx4x1.set_explored({0, 0}, player_t{2});
  ctx4x1.explore_sector(p4x1, s_ring, player_t{2});
  // Toroidal wrap left to (3, 0) and right to (1, 0)
  test::expect_true(ctx4x1.is_explored({3, 0}, player_t{2}));
  test::expect_true(ctx4x1.is_explored({1, 0}, player_t{2}));
  test::expect_false(ctx4x1.is_explored({2, 0}, player_t{2}));

  // 4. Polar borders on general grid: north pole and south pole bounds
  Planet p5x5 = createTestPlanet({5, 5});
  PlanetExplorationContext ctx5x5(p5x5);
  Sector s_np{};
  s_np.set_coords({2, 0});
  ctx5x5.set_explored({2, 0}, player_t{2});
  ctx5x5.explore_sector(p5x5, s_np, player_t{2});
  for (int x = 0; x < 5; ++x) {
    // Cannot leak beyond north pole (y < 0)
    test::expect_false(ctx5x5.in_bounds({x, -1}));
  }

  Sector s_sp{};
  s_sp.set_coords({2, 4});
  ctx5x5.set_explored({2, 4}, player_t{2});
  ctx5x5.explore_sector(p5x5, s_sp, player_t{2});
  for (int x = 0; x < 5; ++x) {
    // Cannot leak beyond south pole (y >= 5)
    test::expect_false(ctx5x5.in_bounds({x, 5}));
  }

  // 5. Multi-player independent bitmaps
  Planet p_multi = createTestPlanet({3, 3});
  PlanetExplorationContext ctx_multi(p_multi);
  ctx_multi.set_explored({1, 1}, player_t{2});
  ctx_multi.set_explored({1, 1}, player_t{3});
  test::expect_true(ctx_multi.is_explored({1, 1}));
  test::expect_true(ctx_multi.is_explored({1, 1}, player_t{2}));
  test::expect_true(ctx_multi.is_explored({1, 1}, player_t{3}));
  test::expect_false(ctx_multi.is_explored({1, 1}, player_t{4}));

  ctx_multi.clear_explored({1, 1}, player_t{2});
  test::expect_false(ctx_multi.is_explored({1, 1}, player_t{2}));
  test::expect_true(ctx_multi.is_explored({1, 1}, player_t{3}));
  test::expect_true(
      ctx_multi.is_explored({1, 1}));  // still explored by player 3
}

void test_process_island_exploration() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race2 = createTestRace(2);
  race2.set_name("Human");
  race2.set_likesbest(SectorType::SEC_LAND);
  race2.set_number_sexes(2);
  RaceRepository races(store);
  races.save(race2);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  planet.set_expltimer(3);
  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap smap(planet);
  for (int y = 0; y < 5; ++y) {
    for (int x = 0; x < 5; ++x) {
      auto& s = smap.get(Coordinates{x, y});
      s.set_coords(Coordinates{x, y});
      s.set_owner(0);
      s.clear_popn();
      s.set_condition(SectorType::SEC_SEA);
    }
  }

  // Player 2 owns (0, 0)
  auto& s00 = smap.get(Coordinates{0, 0});
  s00.set_owner(2);
  s00.set_popn_exact(100);
  s00.set_condition(SectorType::SEC_LAND);
  planet.sync_demographics(smap);

  // Neighbor (1, 0) is land matching race2.likesbest
  auto& s10 = smap.get(Coordinates{1, 0});
  s10.set_condition(SectorType::SEC_LAND);

  TurnStats stats{};

  // 1. Timer countdown test (expltimer = 3 -> 2, no exploration)
  PlanetTurn turn{em, star, planet, smap, stats};
  auto disc1 = process_island_exploration(turn);
  test::expect_false(disc1.has_value());
  test::expect_eq(planet.expltimer(), 2);
  test::expect_false(stats.Claims);

  // 2. Nova stage test (nova_stage = 1, skips exploration even if expltimer =
  // 0)
  planet.set_expltimer(0);
  Star nova_star = star;
  nova_star.set_nova_stage(1);
  PlanetTurn nova_turn{em, nova_star, planet, smap, stats};
  auto disc2 = process_island_exploration(nova_turn);
  test::expect_false(disc2.has_value());
  test::expect_false(stats.Claims);

  // 3. Discovery test (expltimer = 0, normal star)
  planet.set_expltimer(0);
  auto disc3 = process_island_exploration(turn);
  test::expect_true(disc3.has_value());
  if (disc3.has_value()) {
    test::expect_eq(disc3->player, player_t{2});
    test::expect_true(stats.Claims);
    test::expect_eq(stats.tot_captured, 1);
    test::expect_eq(planet.expltimer(), 5);

    // Sector (1, 0) is now colonized by player 2 with population = number_sexes
    // (2), and planet demographics are synced immediately
    auto& s_discovered = smap.get(disc3->coords);
    test::expect_eq(s_discovered.get_owner(), player_t{2});
    test::expect_eq(s_discovered.get_popn(), 2);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 2);
    test::expect_eq(planet.popn(), 102);
  }
}

void test_process_enslavement_and_revolts() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race master_race = createTestRace(2);
  master_race.set_name("MasterRace");
  Race slave_race = createTestRace(3);
  slave_race.set_name("SlaveRace");
  RaceRepository races(store);
  races.save(master_race);
  races.save(slave_race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap smap(planet);
  for (int y = 0; y < 5; ++y) {
    for (int x = 0; x < 5; ++x) {
      auto& s = smap.get(Coordinates{x, y});
      s.set_coords(Coordinates{x, y});
      s.set_owner(0);
      s.clear_popn();
    }
  }

  // 1. Not enslaved: outcome is None
  planet.free_slaves();
  TurnStats stats1{};
  PlanetTurn turn1{em, star, planet, smap, stats1};
  auto res1 = process_enslavement_and_revolts(turn1);
  test::expect_eq(res1.outcome, EnslavementOutcome::None);

  // 2. Peaceful production diversion:
  // Planet is enslaved to Player 2. Master has ample population (10,000) so no
  // revolt triggers.
  planet.enslave_to(2);
  planet.admin_override_demographics({.popn = 10000});
  planet.admin_override_colony_demographics(player_t{2}, {.popn = 10000});
  planet.admin_override_colony_demographics(player_t{3}, {.numsectsowned = 5});
  planet.ensure_colony(2).deposit_stockpile(
      {.resources = 10, .destruct = 2, .fuel = 5});

  TurnStats stats2{};
  stats2.record_production(
      player_t{3}, Stockpile{.resources = 50, .destruct = 8, .fuel = 25});

  PlanetTurn turn2{em, star, planet, smap, stats2};
  auto res2 = process_enslavement_and_revolts(turn2);
  test::expect_eq(res2.outcome, EnslavementOutcome::ProductionDiverted);
  test::expect_eq(res2.master, player_t{2});
  const Stockpile master_stock = planet.colony(2).stockpile();
  test::expect_eq(master_stock.resources, 60);
  test::expect_eq(master_stock.fuel, 30);
  test::expect_eq(master_stock.destruct, 10);
  test::expect_eq(stats2.production(player_t{3}).resources, 0);
  test::expect_eq(stats2.production(player_t{3}).fuel, 0);
  test::expect_eq(stats2.production(player_t{3}).destruct, 0);
  test::expect_true(planet.is_enslaved());

  // 3. Unintimidated slave revolt (immediate, 100% master sector wipeout):
  // Master population drops below threshold (popn = 5 vs total popn = 500 /
  // 1000 = 0 -> 5 <= 0 is false, so use total popn = 5000 -> threshold = 5)
  seed_rand(12345);
  planet.enslave_to(2);
  auto& s_master = smap.get(Coordinates{0, 0});
  s_master.set_condition(SectorType::SEC_LAND);
  s_master.set_owner(2);
  s_master.set_popn_exact(5);
  for (int x = 1; x <= 4; ++x) {
    auto& s_slave = smap.get(Coordinates{x, 0});
    s_slave.set_condition(SectorType::SEC_LAND);
    s_slave.set_owner(3);
    s_slave.set_popn_exact(1250);
  }
  planet.sync_demographics(smap);

  TurnStats stats3{};
  stats3.set_intimidated(planet.id(), false);

  PlanetTurn turn3{em, star, planet, smap, stats3};
  auto res3 = process_enslavement_and_revolts(turn3);
  test::expect_eq(res3.outcome, EnslavementOutcome::SlaveRevolt);
  test::expect_eq(res3.master, player_t{2});
  test::expect_false(planet.is_enslaved());
  test::expect_eq(planet.slaved_to(), std::nullopt);
  test::expect_eq(planet.sectors_owned_by(player_t{2}), 0);
  test::expect_eq(planet.colony(player_t{2}).popn(), 0);

  // Verify telegram was pushed to BOTH slave player AND wiped-out former master
  auto master_telegrams = em.get_telegrams(player_t{2}, governor_t{1});
  test::expect_false(master_telegrams.empty());
  test::expect_true(master_telegrams[0].message.contains("SLAVE REVOLT"));
  auto telegrams = em.get_telegrams(player_t{3}, governor_t{1});
  test::expect_false(telegrams.empty());
  test::expect_true(telegrams[0].message.contains("SLAVE REVOLT"));

  // 4. Intimidated revolt suppression (50% chance OAP prevents uprising and
  // diverts tribute; 50% chance uprising still breaks out)
  int suppressed_count = 0;
  int revolted_count = 0;
  for (int trial = 0; trial < 40; ++trial) {
    planet.enslave_to(2);
    smap.get(Coordinates{0, 0}).set_condition(SectorType::SEC_LAND);
    smap.get(Coordinates{0, 0}).set_owner(2);
    smap.get(Coordinates{0, 0}).set_popn_exact(1);
    smap.get(Coordinates{1, 0}).set_condition(SectorType::SEC_LAND);
    smap.get(Coordinates{1, 0}).set_owner(3);
    smap.get(Coordinates{1, 0}).set_popn_exact(2000);
    planet.sync_demographics(smap);

    TurnStats trial_stats{};
    trial_stats.set_intimidated(planet.id(), true);
    trial_stats.record_production(player_t{3}, Stockpile{.resources = 10});
    const auto before_res = planet.colony(2).commodity(CommodType::RESOURCE);
    PlanetTurn trial_turn{em, star, planet, smap, trial_stats};
    const auto out = process_enslavement_and_revolts(trial_turn);
    if (out.outcome == EnslavementOutcome::ProductionDiverted) {
      ++suppressed_count;
      test::expect_true(planet.is_enslaved());
      test::expect_eq(planet.colony(2).commodity(CommodType::RESOURCE),
                      before_res + 10);
    } else {
      ++revolted_count;
      test::expect_false(planet.is_enslaved());
    }
  }
  test::expect_gt(suppressed_count, 5);
  test::expect_gt(revolted_count, 5);
}

void test_divert_slave_tribute() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race master_race = createTestRace(2);
  master_race.set_name("MasterRace");
  Race slave_race = createTestRace(3);
  slave_race.set_name("SlaveRace");
  RaceRepository races(store);
  races.save(master_race);
  races.save(slave_race);

  Planet planet = createTestPlanet();
  planet.ensure_colony(2).deposit_stockpile(
      {.resources = 100, .destruct = 10, .fuel = 50});
  planet.admin_override_colony_demographics(player_t{3}, {.numsectsowned = 3});

  TurnStats stats{};
  stats.record_production(
      player_t{3}, Stockpile{.resources = 30, .destruct = 5, .fuel = 15});

  divert_slave_tribute(em, planet, stats, player_t{2});

  const Stockpile trib_stock = planet.colony(2).stockpile();
  test::expect_eq(trib_stock.resources, 130);
  test::expect_eq(trib_stock.fuel, 65);
  test::expect_eq(trib_stock.destruct, 15);
  test::expect_eq(stats.production(player_t{3}).resources, 0);
  test::expect_eq(stats.production(player_t{3}).fuel, 0);
  test::expect_eq(stats.production(player_t{3}).destruct, 0);

  // Zero tribute must not insert an empty colony record for an absent master
  planet.remove_colony(2);
  divert_slave_tribute(em, planet, stats, player_t{2});
  test::expect_false(planet.has_colony(2));
}

void test_notify_slave_revolt() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race master_race = createTestRace(2);
  master_race.set_name("MasterRace");
  Race slave_race = createTestRace(3);
  slave_race.set_name("SlaveRace");
  RaceRepository races(store);
  races.save(master_race);
  races.save(slave_race);

  Star star = createTestStar();
  Planet planet = createTestPlanet();
  planet.admin_override_colony_demographics(player_t{3}, {.numsectsowned = 1});

  notify_slave_revolt(em, star, planet, player_t{2});

  // Verify telegram was pushed to player 3
  auto telegrams = em.get_telegrams(player_t{3}, governor_t{1});
  test::expect_false(telegrams.empty());
  test::expect_true(telegrams[0].message.contains("SLAVE REVOLT"));
}

void test_execute_slave_revolt() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race master_race = createTestRace(2);
  master_race.set_name("MasterRace");
  Race slave_race = createTestRace(3);
  slave_race.set_name("SlaveRace");
  RaceRepository races(store);
  races.save(master_race);
  races.save(slave_race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  // 1. Unintimidated slave revolt (popn < 1000 -> 0 collateral draws, 100%
  // master sector destruction, slave sectors spared, post-revolt census synced)
  {
    Planet planet = createTestPlanet(Coordinates{5, 5});
    planet.enslave_to(2);

    SectorMap smap(planet);
    int idx = 0;
    for (Sector& s : smap) {
      s.set_condition(SectorType::SEC_LAND);
      if (idx < 5) {
        s.set_owner(2);
        s.set_popn_exact(10);
      } else if (idx < 10) {
        s.set_owner(3);
        s.set_popn_exact(100);
      } else {
        s.set_owner(0);
        s.clear_popn();
      }
      ++idx;
    }
    planet.sync_demographics(
        smap);  // popn = 550 (< 1000 -> 0 collateral draws)

    auto res =
        execute_slave_revolt(em, star, planet, smap, /*intimidated=*/false);
    test::expect_eq(res.outcome, EnslavementOutcome::SlaveRevolt);
    test::expect_eq(res.master, player_t{2});
    test::expect_eq(res.collateral_devastated_count, 0);
    test::expect_eq(res.master_devastated_count, 5);
    test::expect_false(planet.is_enslaved());
    test::expect_eq(planet.slaved_to(), std::nullopt);
    test::expect_eq(planet.popn(), 500);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 0);
    test::expect_eq(planet.colony(player_t{2}).popn(), 0);
    test::expect_eq(planet.sectors_owned_by(player_t{3}), 5);
    test::expect_eq(planet.colony(player_t{3}).popn(), 500);

    auto tele2 = em.get_telegrams(player_t{2}, governor_t{1});
    test::expect_false(tele2.empty());
    test::expect_true(tele2.back().message.contains("SLAVE REVOLT"));

    auto tele3 = em.get_telegrams(player_t{3}, governor_t{1});
    test::expect_false(tele3.empty());
    test::expect_true(tele3.back().message.contains("SLAVE REVOLT"));
  }

  // 2. Collateral + intimidated slave revolt:
  // Collateral draws = popn / 1000, and orbital OAP intimidation gives each
  // remaining master sector a 50% chance of surviving instead of 100% wipeout.
  {
    seed_rand(42);
    Planet planet = createTestPlanet(Coordinates{5, 5});
    planet.remove_colony(3);
    planet.enslave_to(2);

    SectorMap smap(planet);
    for (Sector& s : smap) {
      s.set_condition(SectorType::SEC_LAND);
      s.set_owner(2);
      s.set_popn_exact(200);
    }
    planet.sync_demographics(smap);  // popn = 5000 -> 5 collateral draws

    auto res =
        execute_slave_revolt(em, star, planet, smap, /*intimidated=*/true);
    test::expect_eq(res.outcome, EnslavementOutcome::SlaveRevolt);
    test::expect_eq(res.master, player_t{2});
    test::expect_gt(res.collateral_devastated_count, 0);
    test::expect_gt(res.master_devastated_count, 0);
    test::expect_gt(planet.sectors_owned_by(player_t{2}), 0);
    test::expect_eq(planet.popn(), planet.colony(player_t{2}).popn());
    test::expect_false(planet.is_enslaved());
    test::expect_eq(planet.slaved_to(), std::nullopt);
    // notify_slave_revolt must not insert colony entries for uninvolved races
    test::expect_false(planet.has_colony(3));
  }
}

void test_recalculate_census() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race2 = createTestRace(2);
  race2.set_name("Player2Race");
  Race race3 = createTestRace(3);
  race3.set_name("Player3Race");
  RaceRepository races(store);
  races.save(race2);
  races.save(race3);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  planet.set_dimensions(Coordinates{2, 2});
  planet.set_toxic(10);
  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap smap(planet);
  // (0,0): unowned sector with resources
  auto& s00 = smap.get(Coordinates{0, 0});
  s00.set_owner(0);
  s00.clear_popn();
  s00.clear_troops();
  s00.set_resource(50);

  // (0,1): owned by player 2
  auto& s01 = smap.get(Coordinates{0, 1});
  s01.set_owner(2);
  s01.set_popn_exact(100);
  s01.set_troops(20);
  s01.set_efficiency_bounded(80);
  s01.set_mobilization(50);
  s01.set_resource(25);
  s01.set_fert(10);
  s01.set_condition(SectorType::SEC_LAND);

  // (1,0): owned by player 2
  auto& s10 = smap.get(Coordinates{1, 0});
  s10.set_owner(2);
  s10.set_popn_exact(200);
  s10.set_troops(30);
  s10.set_efficiency_bounded(90);
  s10.set_mobilization(60);
  s10.set_resource(15);
  s10.set_fert(15);
  s10.set_condition(SectorType::SEC_LAND);

  // (1,1): owned by player 3
  auto& s11 = smap.get(Coordinates{1, 1});
  s11.set_owner(3);
  s11.set_popn_exact(300);
  s11.set_troops(40);
  s11.set_efficiency_bounded(70);
  s11.set_mobilization(40);
  s11.set_resource(10);
  s11.set_fert(20);
  s11.set_condition(SectorType::SEC_LAND);

  TurnStats stats{};
  stats.set_compat(player_t{2}, 100.0);
  stats.set_compat(player_t{3}, 80.0);

  PlanetTurn turn{em, star, planet, smap, stats};
  recalculate_census(turn);

  test::expect_eq(planet.total_resources(), 100);
  test::expect_eq(planet.popn(), 600);
  test::expect_eq(planet.troops(), 90);

  test::expect_eq(planet.sectors_owned_by(player_t{2}), 2);
  test::expect_eq(planet.colony(player_t{2}).popn(), 300);
  test::expect_eq(planet.colony(player_t{2}).troops(), 50);

  test::expect_eq(planet.sectors_owned_by(player_t{3}), 1);
  test::expect_eq(planet.colony(player_t{3}).popn(), 300);
  test::expect_eq(planet.colony(player_t{3}).troops(), 40);

  test::expect_eq(stats.power_stats(player_t{2}).popn(), 300);
  test::expect_eq(stats.power_stats(player_t{2}).troops(), 50);

  test::expect_eq(stats.power_stats(player_t{3}).popn(), 300);
  test::expect_eq(stats.power_stats(player_t{3}).troops(), 40);

  test::expect_eq(stats.star_player_stats(star.star_id(), player_t{2}).popn,
                  300);
  test::expect_eq(stats.star_player_stats(star.star_id(), player_t{3}).popn,
                  300);
  test::expect_true(planet.maxpopn() > 0);
}

void test_update_planet_toxicity() {
  Planet planet = createTestPlanet();
  planet.set_toxic(10);
  planet.admin_override_demographics({.popn = 250, .maxpopn = 100});

  planet.update_toxicity();
  // 10 + (250 / 100) = 12
  test::expect_eq(planet.toxic(), 12);

  // Severe overpopulation clamping to 100
  planet.set_toxic(90);
  planet.admin_override_demographics({.popn = 2000, .maxpopn = 100});
  planet.update_toxicity();
  test::expect_eq(planet.toxic(), 100);

  // Zero maxpopn edge case - no division by zero
  planet.set_toxic(15);
  planet.admin_override_demographics({.popn = 50, .maxpopn = 0});
  planet.update_toxicity();
  test::expect_eq(planet.toxic(), 15);
}

void test_process_planet_economy() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race2 = createTestRace(2);
  race2.set_name("Player2Race");
  Race race3 = createTestRace(3);
  race3.set_name("Player3Race");
  Race race4 = createTestRace(4);
  race4.set_name("Player4Race");
  RaceRepository races(store);
  races.save(race2);
  races.save(race3);
  races.save(race4);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  planet.set_dimensions(Coordinates{2, 2});
  planet.set_toxic(5);
  planet.set_maxpopn(100);
  planet.remove_colony(3);
  planet.remove_colony(4);
  auto& econ_col = planet.ensure_colony(2);
  econ_col.set_tax(10);
  econ_col.set_tech_invest(10);
  econ_col.deposit_stockpile(
      {.resources = 100, .destruct = 20, .fuel = 50, .crystals = 5});

  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap smap(planet);
  smap.get({0, 0}).colonize(player_t{2}, 100);
  smap.get({0, 0}).set_mobilization(20);
  smap.get({0, 1}).colonize(player_t{2}, 100);
  smap.get({0, 1}).set_mobilization(30);

  TurnStats stats{};
  stats.record_production(
      player_t{2},
      Stockpile{.resources = 15, .destruct = 10, .fuel = 25, .crystals = 2});
  // Orphaned Quarry / Weapons Plant output for Player 3 (0 owned sectors)
  stats.record_production(player_t{3},
                          Stockpile{.resources = 7, .destruct = 3});

  PlanetTurn turn{em, star, planet, smap, stats};
  process_planet_economy(turn);

  // Stockpiles increased by production deposits; mobilization computed from
  // live sectors (20 + 30 = 50 across 2 sectors -> 25% readiness)
  const Stockpile econ_stock = planet.colony(2).stockpile();
  test::expect_eq(econ_stock.fuel, 75);
  test::expect_eq(econ_stock.resources, 115);
  test::expect_eq(econ_stock.destruct, 30);
  test::expect_eq(econ_stock.crystals, 7);
  test::expect_eq(planet.colony(2).mob_points(), 50U);
  test::expect_eq(planet.colony(2).combat_readiness(), 25U);
  test::expect_eq(planet.colony(2).guns(), planet_guns(50));

  // Toxicity updated: 5 + (200 / 100) = 7
  test::expect_eq(planet.toxic(), 7);

  // Power metrics accumulated
  test::expect_eq(stats.power_stats(player_t{2}).resource(), 115);
  test::expect_eq(stats.power_stats(player_t{2}).fuel(), 75);
  test::expect_eq(stats.power_stats(player_t{2}).destruct(), 30);
  test::expect_eq(stats.power_stats(player_t{2}).planets_owned(), 1);

  // Player 3 receives orphaned production without owning sectors or taxing;
  // Player 4 with 0 sectors and no production does not get a colony entry
  test::expect_eq(planet.colony(3).commodity(CommodType::RESOURCE), 7);
  test::expect_eq(planet.colony(3).commodity(CommodType::DESTRUCT), 3);
  test::expect_eq(stats.power_stats(player_t{3}).resource(), 7);
  test::expect_eq(stats.power_stats(player_t{3}).destruct(), 3);
  test::expect_eq(stats.power_stats(player_t{3}).planets_owned(), 0);
  test::expect_false(planet.has_colony(4));
}

void test_process_planet_economy_automated_waste_can() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(2);
  race.set_name("WorkerRace");
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  planet.set_dimensions(Coordinates{2, 2});
  planet.set_toxic(50);
  planet.set_maxpopn(1000);
  auto& wc_col = planet.ensure_colony(2);
  wc_col.set_tox_thresh(40);
  wc_col.deposit(CommodType::RESOURCE, 500);

  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap smap(planet);
  for (int y = 0; y < 2; ++y) {
    for (int x = 0; x < 2; ++x) {
      smap.get(Coordinates{x, y}).set_coords(Coordinates{x, y});
    }
  }
  smap.get({0, 0}).colonize(player_t{2}, 100);

  TurnStats stats{};
  PlanetTurn turn{em, star, planet, smap, stats};
  process_planet_economy(turn);

  // Toxicity reduced by TOXMAX (20): 50 - 20 = 30, and Shipcost(OTYPE_TOXWC)
  // deducted from planetary resources (500 - 10 = 490).
  // Then update_planet_toxicity adds popn / maxpopn = 100 / 1000 = 0 ->
  // stays 30.
  const resource_t toxwc_cost = Shipcost(ShipType::OTYPE_TOXWC, race);
  test::expect_eq(planet.toxic(), 30);
  test::expect_eq(planet.colony(2).commodity(CommodType::RESOURCE),
                  500 - toxwc_cost);
  test::expect_eq(stats.power_stats(player_t{2}).resource(), 500 - toxwc_cost);
}

void test_reset_planet_turn_state() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race2 = createTestRace(2);
  race2.set_name("Player2Race");
  Race race3 = createTestRace(3);
  race3.set_name("Player3Race");
  RaceRepository races(store);
  races.save(race2);
  races.save(race3);

  Planet planet = createTestPlanet();
  planet.admin_override_demographics({
      .popn = 250,
      .troops = 50,
      .maxpopn = 500,
      .total_resources = 100,
  });
  planet.admin_override_colony_demographics(
      player_t{2}, {.popn = 200, .troops = 30, .numsectsowned = 5});
  planet.ensure_colony(player_t{2}).add_estimated_capacity(50.0);

  TurnStats stats{};
  stats.Claims = true;
  stats.tot_captured = 4;
  stats.record_production(player_t{2}, Stockpile{.resources = 20, .fuel = 10});

  reset_planet_turn_state(em, planet, stats);

  test::expect_false(stats.Claims);
  test::expect_eq(stats.tot_captured, 0U);
  test::expect_eq(planet.maxpopn(), 0);
  test::expect_eq(planet.popn(), 0);
  test::expect_eq(planet.troops(), 0);
  test::expect_eq(planet.total_resources(), 0);

  test::expect_eq(planet.sectors_owned_by(player_t{2}), 0);
  test::expect_eq(planet.colony(player_t{2}).popn(), 0);
  test::expect_eq(planet.colony(player_t{2}).troops(), 0);
  test::expect_eq(
      planet.colony(player_t{2}).last_production().estimated_capacity, 0.0);
  test::expect_eq(stats.production(player_t{2}).fuel, 0);
  test::expect_eq(stats.production(player_t{2}).resources, 0);
  test::expect_true(stats.compat(player_t{2}) > 0.0);
}

void test_process_planet_production() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(2);
  race.set_name("ProdRace");
  race.set_likesbest(SectorType::SEC_LAND);
  race.set_like(SectorType::SEC_LAND, 1.0);
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  planet.set_dimensions(Coordinates{2, 2});
  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap smap(planet);
  auto& s00 = smap.get(Coordinates{0, 0});
  s00.set_owner(2);
  s00.set_popn_exact(100);
  s00.set_efficiency_bounded(100);
  s00.set_condition(SectorType::SEC_LAND);
  s00.set_resource(50);
  s00.set_fert(20);

  TurnStats stats{};
  stats.set_compat(player_t{2}, 100.0);

  PlanetTurn turn{em, star, planet, smap, stats};
  process_planet_production(turn);
  test::expect_gt(stats.production(player_t{2}).resources, 0);
}

void test_send_planet_turn_telegrams() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(2);
  race.set_name("TelegRace");
  RaceRepository races(store);
  races.save(race);

  Star star = createTestStar();
  star.set_nova_stage(2);
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet();
  planet.set_rtemp(200);
  planet.set_temp(250);
  planet.enslave_to(3);
  planet.ensure_colony(player_t{2}).set_autorep(2);

  TurnStats stats{};
  stats.record_production(
      player_t{2},
      Stockpile{.resources = 40, .destruct = 10, .fuel = 20, .crystals = 3});
  stats.set_temp_add(planet.id(), 50);
  stats.tot_captured = 3;

  SectorMap smap(planet);
  PlanetTurn turn{em, star, planet, smap, stats};
  send_planet_turn_telegrams(turn, Coordinates{1, 1});

  test::expect_eq(planet.colony(player_t{2}).autorep(), 1);
  auto telegrams = em.get_telegrams(2, 1);
  test::expect_eq(telegrams.size(), 1);
  test::expect_true(
      telegrams[0].message.contains("Total      Prod: 40r 20f 10d"));
  test::expect_true(telegrams[0].message.contains("3 crystals found"));
  test::expect_true(
      telegrams[0].message.contains("Environmental damage on sector 1,1"));
  test::expect_true(telegrams[0].message.contains("Temp: 200 to 250"));
  test::expect_true(telegrams[0].message.contains("3 sectors captured"));
  test::expect_true(telegrams[0].message.contains("Stage 2 nova"));
  test::expect_true(telegrams[0].message.contains("ENSLAVED to player 3"));
}

void test_send_planet_turn_telegrams_nova() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race2 = createTestRace(2);
  race2.set_name("Colonist2");
  Race race3 = createTestRace(3);
  race3.set_name("Uninhabited3");
  RaceRepository races(store);
  races.save(race2);
  races.save(race3);

  Star star = createTestStar();
  star.set_nova_stage(1);
  StarRepository stars(store);
  stars.save(star);

  // 1. Earth planet in Stage 1 nova -> "Seas and rivers are boiling!"
  {
    Planet planet = createTestPlanet();
    planet.set_type(PlanetType::EARTH);
    planet.admin_override_colony_demographics(player_t{2},
                                              {.numsectsowned = 5});
    planet.admin_override_colony_demographics(player_t{3},
                                              {.numsectsowned = 0});

    TurnStats stats{};
    SectorMap smap(planet);
    PlanetTurn turn{em, star, planet, smap, stats};
    send_planet_turn_telegrams(turn, std::nullopt);

    auto tele2 = em.get_telegrams(player_t{2}, governor_t{1});
    test::expect_false(tele2.empty());
    test::expect_true(tele2.back().message.contains("BULLETIN from /"));
    test::expect_true(
        tele2.back().message.contains("Seas and rivers are boiling!"));
    test::expect_true(tele2.back().message.contains(
        "This planet must be evacuated immediately!"));
    test::expect_false(tele2.back().message.contains('~'));

    // Race 3 has 0 sectors owned -> no telegram received
    auto tele3 = em.get_telegrams(player_t{3}, governor_t{1});
    test::expect_true(tele3.empty());
  }

  // 2. Water and Forest planet types also include "Seas and rivers are
  // boiling!"
  {
    Planet planet_water = createTestPlanet();
    planet_water.set_type(PlanetType::WATER);
    planet_water.admin_override_colony_demographics(player_t{2},
                                                    {.numsectsowned = 3});

    TurnStats stats{};
    SectorMap smap_water(planet_water);
    PlanetTurn turn_water{em, star, planet_water, smap_water, stats};
    send_planet_turn_telegrams(turn_water, std::nullopt);

    auto tele = em.get_telegrams(player_t{2}, governor_t{1});
    test::expect_true(
        tele.back().message.contains("Seas and rivers are boiling!"));

    Planet planet_forest = createTestPlanet();
    planet_forest.set_type(PlanetType::FOREST);
    planet_forest.admin_override_colony_demographics(player_t{2},
                                                     {.numsectsowned = 3});

    SectorMap smap_forest(planet_forest);
    PlanetTurn turn_forest{em, star, planet_forest, smap_forest, stats};
    send_planet_turn_telegrams(turn_forest, std::nullopt);
    auto tele_f = em.get_telegrams(player_t{2}, governor_t{1});
    test::expect_true(
        tele_f.back().message.contains("Seas and rivers are boiling!"));
  }

  // 3. Desert planet in Stage 1 nova -> no "Seas and rivers are boiling!"
  {
    Planet planet_desert = createTestPlanet();
    planet_desert.set_type(PlanetType::DESERT);
    planet_desert.admin_override_colony_demographics(player_t{2},
                                                     {.numsectsowned = 5});

    TurnStats stats{};
    SectorMap smap_desert(planet_desert);
    PlanetTurn turn_desert{em, star, planet_desert, smap_desert, stats};
    send_planet_turn_telegrams(turn_desert, std::nullopt);

    auto tele = em.get_telegrams(player_t{2}, governor_t{1});
    test::expect_true(tele.back().message.contains("BULLETIN from /"));
    test::expect_false(
        tele.back().message.contains("Seas and rivers are boiling!"));
    test::expect_true(tele.back().message.contains(
        "This planet must be evacuated immediately!"));
  }
}

void test_planet_turn_simulation_defaults() {
  TurnStats stats{};
  test::expect_eq(stats.temp_add(PlanetId{1, 1}), 0);
  test::expect_false(stats.is_intimidated(PlanetId{1, 1}));

  stats.set_temp_add(PlanetId{1, 1}, -25);
  stats.set_intimidated(PlanetId{1, 1}, true);

  test::expect_eq(stats.temp_add(PlanetId{1, 1}), -25);
  test::expect_true(stats.is_intimidated(PlanetId{1, 1}));
}

void test_moveplanet_and_ground_mcdc() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // 1. advance_ground_vehicle empty orders, invalid index, and 'c' -> 's'
  shipnum_t terra_id = TestShipBuilder(ctx.em, ShipType::OTYPE_TERRA)
                           .owned_by(races.nomad)
                           .landed_on(1, 1, {2, 2})
                           .with_special(TerraformData{.index = 0})
                           .with_on(true)
                           .build();
  const auto& planet = *ctx.em.peek_planet(1, 1);

  ctx.em.mutate_ship(terra_id, [&](Ship& s) {
    s.set_shipclass("");
    auto res_empty = advance_ground_vehicle(s, planet, ctx.em);
    test::expect_false(res_empty.has_value());
    test::expect_eq(res_empty.error(), GroundMovementError::EmptyOrders);

    s.power_on();
    s.set_shipclass("2");
    s.as<TerraformerShip>()->set_index(5);
    auto res_idx = advance_ground_vehicle(s, planet, ctx.em);
    test::expect_false(res_idx.has_value());
    test::expect_eq(res_idx.error(), GroundMovementError::InvalidIndex);

    s.power_on();
    s.set_shipclass("sc");
    s.as<TerraformerShip>()->set_index(1);
    auto res_stop_cycle = advance_ground_vehicle(s, planet, ctx.em);
    test::expect_false(res_stop_cycle.has_value());
    test::expect_eq(res_stop_cycle.error(), GroundMovementError::Stopped);

    // Exhausted orders when not yet notified emits clean telegram without '%'
    s.power_on();
    s.set_notified(false);
    s.set_shipclass("24");
    s.as<TerraformerShip>()->set_index(0);
    test::expect_true(advance_ground_vehicle(s, planet, ctx.em).has_value());
    const auto teles =
        ctx.em.get_telegrams(test::require_value(s.owner()), s.governor());
    test::expect_false(teles.empty());
    test::expect_contains(teles.back().message, "is out of orders at");
    test::expect_false(teles.back().message.contains('%'));

    // Exhausted orders when already notified
    s.power_on();
    s.set_notified(true);
    s.set_shipclass("24");
    s.as<TerraformerShip>()->set_index(0);
    test::expect_true(advance_ground_vehicle(s, planet, ctx.em).has_value());
  });

  // Walking ground vehicle syncs berthed descendant land coordinates
  ctx.em.mutate_ship(terra_id, [](Ship& s) {
    s.admin_override_max_hangar(10);
    s.place_on_planet(PlanetId{1, 1}, {2, 2});
    s.power_on();
    s.set_shipclass("66");
    s.as<TerraformerShip>()->set_index(0);
  });
  const shipnum_t passenger_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                                     .owned_by(races.nomad)
                                     .landed_on(1, 1, {2, 2})
                                     .build();
  test::expect_true(ctx.em.dock_carrier(passenger_id, terra_id).has_value());
  ctx.em.mutate_ship(terra_id, [&](Ship& s) {
    auto moved = advance_ground_vehicle(s, planet, ctx.em);
    test::expect_true(moved.has_value());
    test::expect_eq(s.land_coords(), Coordinates{3, 2});
  });
  test::expect_eq(ctx.em.peek_ship(passenger_id)->land_coords(),
                  Coordinates{3, 2});
  ctx.em.mutate_ship(passenger_id, [&](Ship& s) { ctx.em.destroy_ship(s); });

  // 2. execute_terraforming NotLanded, NoCrew, MovementFailed, toxic=100, and
  // post-terraform low fuel notifications
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
      ctx.em.mutate_ship(terra_id, [&](Ship& s) {
        s.power_on();
        s.add_fuel(50.0);
        s.launch_to_orbit();
        test::expect_eq(execute_terraforming(s, p, smap, ctx.em).error(),
                        GroundActionError::NotLanded);

        s.place_on_planet(PlanetId{1, 1}, {2, 2});
        s.admin_override_popn(0);
        test::expect_eq(execute_terraforming(s, p, smap, ctx.em).error(),
                        GroundActionError::NoCrew);

        s.admin_override_popn(10);
        s.set_shipclass("s");
        s.as<TerraformerShip>()->set_index(0);
        test::expect_eq(execute_terraforming(s, p, smap, ctx.em).error(),
                        GroundActionError::MovementFailed);
      });
    });
  });

  // 3. process_planetary_ships OTYPE_BERS branches & non-Info player stats
  shipnum_t bers_id = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                          .owned_by(races.nomad)
                          .in_planet_orbit(1, 1)
                          .with_destruct(0)
                          .build();
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
      TurnStats stats{};
      PlanetTurn turn{ctx.em, *ctx.em.peek_star(1), p, smap, stats};
      // destruct == 0 -> planet_doVN
      process_planetary_ships(turn);

      // destruct > 0, bombard == false -> planet_doVN
      ctx.em.mutate_ship(bers_id, [](Ship& b) {
        b.add_destruct(10);
        b.set_bombard(false);
      });
      process_planetary_ships(turn);

      // destruct > 0, bombard == true, not targeting orbited planet ->
      // execute_berserker_bombardment returns false
      ctx.em.mutate_ship(bers_id, [](Ship& b) {
        b.set_bombard(true);
        b.set_star_destination(2);
      });
      process_planetary_ships(turn);

      // landed Berserker with destruct > 0 and bombard == true -> planet_doVN
      ctx.em.mutate_ship(
          bers_id, [](Ship& b) { b.place_on_planet(PlanetId{1, 1}, {0, 0}); });
      process_planetary_ships(turn);

      // process_planet_economy & send_planet_turn_telegrams when !has_colony(2)
      // with orphaned production deposits resources without phantom mob points
      stats.record_production(2, Stockpile{.resources = 5});
      p.remove_colony(2);
      send_planet_turn_telegrams(turn, std::nullopt);
      p.remove_colony(2);
      process_planet_economy(turn);
      test::expect_eq(p.colony(2).commodity(CommodType::RESOURCE), 5);
      test::expect_eq(p.colony(2).mob_points(), 0U);

      p.set_expltimer(0);
      p.admin_override_colony_demographics(races.nomad, {.numsectsowned = 1});
      smap.get({0, 0}).set_owner(0);
      test::expect_false(process_island_exploration(turn).has_value());
    });
  });

  // 4. moveplanet updates orbital position + orbiting ship and guards invalid
  // radius/gravity
  shipnum_t orbiter_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
          .owned_by(races.nomad)
          .in_planet_orbit(1, 1, SystemCoordinates{100.0, 0.0})
          .build();
  ctx.em.mutate_star(1, [](Star& st) { st.set_gravity(10.0); });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.set_system_coordinates({100.0, 0.0});
    moveplanet(ctx.em, *ctx.em.peek_star(1), p);
    test::expect_ne(p.system_coordinates().y, 0.0);
    const auto expected_coords = p.absolute_coordinates(*ctx.em.peek_star(1));
    test::expect_lt(ctx.em.peek_ship(orbiter_id)
                        ->coordinates()
                        .distance_to(expected_coords),
                    1e-9);

    ctx.em.mutate_star(1, [](Star& st) { st.set_gravity(0.0); });
    test::expect_throws<std::domain_error>(
        [&]() { moveplanet(ctx.em, *ctx.em.peek_star(1), p); });

    p.set_system_coordinates({0.0, 0.0});
    test::expect_throws<std::domain_error>(
        [&]() { moveplanet(ctx.em, *ctx.em.peek_star(1), p); });
  });
}

}  // namespace

int main() {
  std::println(std::cout, "Running doplanet unit tests...\n");

  std::println(std::cout, "  Testing moveship_onplanet... ");
  test_moveship_onplanet();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing reflect_polar_order... ");
  test_reflect_polar_order();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing calculate_ground_step... ");
  test_calculate_ground_step();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing execute_terraforming... ");
  test_execute_terraforming();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing execute_plowing... ");
  test_execute_plowing();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_plow_turn... ");
  test_process_plow_turn();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing upgrade_sector_dome... ");
  test_upgrade_sector_dome();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_dome_turn... ");
  test_process_dome_turn();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing strip_mine_quarry... ");
  test_strip_mine_quarry();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_quarry_turn... ");
  test_process_quarry_turn();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_weapon_plant_turn... ");
  test_process_weapon_plant_turn();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing execute_berserker_bombardment... ");
  test_execute_berserker_bombardment();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing refuel_gasgiant_orbiters... ");
  test_refuel_gasgiant_orbiters();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_planetary_ships... ");
  test_process_planetary_ships();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_planet_climate... ");
  test_process_planet_climate();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_toxic_environmental_damage... ");
  test_process_toxic_environmental_damage();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_supernova_sector_devastation... ");
  test_process_supernova_sector_devastation();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing build_automated_waste_can... ");
  test_build_automated_waste_can();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing check_mutual_alliances... ");
  test_check_mutual_alliances();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing calculate_plunder_distribution... ");
  test_calculate_plunder_distribution();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing recover_conquered_stockpiles... ");
  test_recover_conquered_stockpiles();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing format_recovery_report... ");
  test_format_recovery_report();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing PlanetExplorationContext... ");
  test_planet_exploration_context();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing PlanetExplorationContext spatial edge cases... ");
  test_planet_exploration_spatial_edge_cases();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_island_exploration... ");
  test_process_island_exploration();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_enslavement_and_revolts... ");
  test_process_enslavement_and_revolts();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing divert_slave_tribute... ");
  test_divert_slave_tribute();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing notify_slave_revolt... ");
  test_notify_slave_revolt();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing execute_slave_revolt... ");
  test_execute_slave_revolt();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing recalculate_census... ");
  test_recalculate_census();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing update_planet_toxicity... ");
  test_update_planet_toxicity();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_planet_economy... ");
  test_process_planet_economy();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing process_planet_economy_automated_waste_can... ");
  test_process_planet_economy_automated_waste_can();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing reset_planet_turn_state... ");
  test_reset_planet_turn_state();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_planet_production... ");
  test_process_planet_production();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing send_planet_turn_telegrams... ");
  test_send_planet_turn_telegrams();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing send_planet_turn_telegrams_nova... ");
  test_send_planet_turn_telegrams_nova();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_recover... ");
  test_do_recover();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing doplanet full cycle... ");
  test_doplanet_full_cycle();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing doplanet revolt and orphaned quarry sync... ");
  test_doplanet_revolt_and_orphaned_quarry_sync();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing exploration island discovery... ");
  test_exploration_island_discovery();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing 64-bit production and stockpiles... ");
  test_64bit_production_and_stockpiles();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing TurnStats accumulation... ");
  test_turnstats_playervector_accumulation();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing planet turn simulation defaults and types... ");
  test_planet_turn_simulation_defaults();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing moveplanet and ground MC/DC branches... ");
  test_moveplanet_and_ground_mcdc();
  std::println(std::cout, "PASS");

  static_assert(std::is_aggregate_v<PlanetTurn>);
  static_assert(!std::is_default_constructible_v<PlanetTurn>);
  static_assert(!std::is_copy_assignable_v<PlanetTurn>);
  static_assert(
      std::is_const_v<
          std::remove_reference_t<decltype(std::declval<PlanetTurn>().star)>>);

  std::println(std::cout, "All doplanet tests passed!");
  return 0;
}
