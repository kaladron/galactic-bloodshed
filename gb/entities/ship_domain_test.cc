// SPDX-License-Identifier: Apache-2.0

/// \file ship_domain_test.cc
/// \brief Unit tests for Ship domain methods, bounded setters, and consumption
/// invariants.

import gb.entities;
import gb.log;
import gb.presentation.navigation;
import gb.services;
import std;
import test;

namespace {

void expect_near(double actual, double expected, double eps = 1e-5) {
  test::expect_true(std::abs(actual - expected) <= eps,
                    std::format("Expected {} to be near {}, difference is {}",
                                actual, expected, std::abs(actual - expected)));
}

void test_hull_efficiency() {
  std::println(std::cout, "Testing Ship::hull_efficiency()...");
  auto ship_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  Ship& ship = *ship_ptr;

  ship.admin_override_damage(0);
  expect_near(ship.hull_efficiency(), 1.0);

  ship.admin_override_damage(25);
  expect_near(ship.hull_efficiency(), 0.75);

  ship.admin_override_damage(50);
  expect_near(ship.hull_efficiency(), 0.50);

  ship.admin_override_damage(100);
  expect_near(ship.hull_efficiency(), 0.0);

  // Clamped bounds
  ship.admin_override_damage(150);
  test::expect_eq(ship.damage(), 100);
  expect_near(ship.hull_efficiency(), 0.0);
}

void test_laser_overload_thresholds() {
  std::println(std::cout, "Testing Ship::max_safe_laser_strength() and "
                          "laser_explosion_threshold()...");
  auto ship_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  Ship& ship = *ship_ptr;
  ship.set_tech(100.0);

  ship.admin_override_damage(0);
  test::expect_eq(ship.max_safe_laser_strength(), 25);
  test::expect_eq(ship.laser_explosion_threshold(), 50);

  ship.admin_override_damage(25);
  test::expect_eq(ship.max_safe_laser_strength(), 18);
  test::expect_eq(ship.laser_explosion_threshold(), 37);

  ship.admin_override_damage(100);
  test::expect_eq(ship.max_safe_laser_strength(), 0);
  test::expect_eq(ship.laser_explosion_threshold(), 0);

  // Zero technology yields zero safe threshold; negative/NaN fail hydration
  ship.set_tech(0.0);
  ship.admin_override_damage(0);
  test::expect_eq(ship.max_safe_laser_strength(), 0);
  test::expect_eq(ship.laser_explosion_threshold(), 0);
  test::expect_throws<std::invalid_argument>([]() {
    (void)ShipPersistence::from_struct(ship_struct{
        .owner = player_t{2}, .tech = -40.0, .type = ShipType::STYPE_CRUISER});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)ShipPersistence::from_struct(ship_struct{
        .owner = player_t{2},
        .tech = std::numeric_limits<double>::quiet_NaN(),
        .type = ShipType::STYPE_CRUISER,
    });
  });

  ship.admin_override_damage(0);
  ship.set_tech(1e20);
  test::expect_eq(ship.max_safe_laser_strength(),
                  std::numeric_limits<weapon_power_t>::max());
  test::expect_eq(ship.laser_explosion_threshold(),
                  std::numeric_limits<weapon_power_t>::max());

  // gun_range scales continuously with tech and clamps non-positive/NaN/+inf
  expect_near(gun_range(0.0), 0.5 * std::log10(2.0) * SYSTEMSIZE);
  expect_near(gun_range(98.0), SYSTEMSIZE);
  test::expect_gt(gun_range(0.5), gun_range(0.0));
  test::expect_lt(gun_range(0.5), gun_range(1.0));
  expect_near(gun_range(-10.0), gun_range(0.0));
  expect_near(gun_range(std::numeric_limits<double>::quiet_NaN()),
              gun_range(0.0));
  test::expect_true(
      std::isfinite(gun_range(std::numeric_limits<double>::infinity())));
}

void test_crew_ratio() {
  std::println(std::cout, "Testing Ship::crew_ratio()...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_CRUISER)
                      .owned_by(2)
                      .with_max_crew(100)
                      .with_crew(0, 0)
                      .build_in_memory();
  Ship& ship = *ship_ptr;

  expect_near(ship.crew_ratio(), 0.0);

  ship.add_popn(50, 1.0);
  expect_near(ship.crew_ratio(), 0.5);

  ship.add_popn(50, 1.0);
  expect_near(ship.crew_ratio(), 1.0);

  // Zero-capacity ship returns 0.0 without division by zero
  auto zero_ship = ShipFactory::create_from_template(
      ShipType::OTYPE_PROBE, Recipient{player_t{2}, Race::leader_id});
  expect_near(zero_ship->crew_ratio(), 0.0);
}

void test_fuel_predicates() {
  std::println(std::cout, "Testing Ship fuel predicates...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                      .owned_by(2)
                      .with_max_fuel(200.0)
                      .with_fuel(0.0)
                      .build_in_memory();
  Ship& ship = *ship_ptr;

  test::expect_false(ship.has_fuel());
  test::expect_false(ship.is_fully_fueled());

  // Negligible residual fuel below epsilon
  ship.admin_override_fuel(Ship::FUEL_EPSILON * 0.5);
  test::expect_false(ship.has_fuel());
  test::expect_false(ship.is_fully_fueled());

  // Normal fuel level
  ship.admin_override_fuel(100.0);
  test::expect_true(ship.has_fuel());
  test::expect_false(ship.is_fully_fueled());

  // Full fuel within epsilon
  ship.admin_override_fuel(200.0);
  test::expect_true(ship.has_fuel());
  test::expect_true(ship.is_fully_fueled());

  ship.admin_override_fuel(200.0 - Ship::FUEL_EPSILON * 0.5);
  test::expect_true(ship.is_fully_fueled());

  // Cost-parameterized has_fuel(cost): non-positive, exact, within epsilon,
  // insufficient, and NaN
  ship.admin_override_fuel(3.0 - Ship::FUEL_EPSILON * 0.5);
  test::expect_true(ship.has_fuel(0.0));
  test::expect_true(ship.has_fuel(-1.0));
  test::expect_true(ship.has_fuel(3.0));
  test::expect_false(ship.has_fuel(3.0 + Ship::FUEL_EPSILON));
  test::expect_false(ship.has_fuel(std::numeric_limits<double>::quiet_NaN()));
}

void test_available_resource_capacity() {
  std::println(std::cout, "Testing Ship::available_resource_capacity()...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_CARGO)
                      .owned_by(2)
                      .with_max_resource(500)
                      .with_resource(0)
                      .build_in_memory();
  Ship& ship = *ship_ptr;

  test::expect_eq(ship.available_resource_capacity(), 500);

  ship.add_resource(200);
  test::expect_eq(ship.available_resource_capacity(), 300);

  ship.add_resource(300);
  test::expect_eq(ship.available_resource_capacity(), 0);

  // If resource exceeds capacity (via external cargo strapping), returns 0
  // rather than negative
  auto shuttle_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                         .owned_by(2)
                         .in_star_orbit(1)
                         .with_max_resource(500)
                         .with_resource(0)
                         .build_in_memory();
  shuttle_ptr->add_resource(600);
  test::expect_eq(shuttle_ptr->resource(), 600);
  test::expect_eq(shuttle_ptr->available_resource_capacity(), 0);
}

void test_admin_overrides() {
  std::println(std::cout, "Testing Ship admin overrides and clear_crew...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_CRUISER)
                      .owned_by(2)
                      .with_max_crew(50)
                      .with_max_resource(200)
                      .with_max_destruct(100)
                      .with_destruct(0)
                      .with_max_fuel(150.0)
                      .with_fuel(0.0)
                      .build_in_memory();
  Ship& ship = *ship_ptr;

  // admin_override_damage
  ship.admin_override_damage(40);
  test::expect_eq(ship.damage(), 40);
  ship.admin_override_damage(120);
  test::expect_eq(ship.damage(), 100);

  // admin_override_fuel (with mass synchronization)
  const double base_mass = ship.base_mass();
  ship.admin_override_fuel(75.0);
  expect_near(ship.fuel(), 75.0);
  expect_near(ship.mass(), base_mass + 75.0 * MASS_FUEL);
  ship.admin_override_fuel(250.0);
  expect_near(ship.fuel(), 150.0);
  expect_near(ship.mass(), base_mass + 150.0 * MASS_FUEL);
  ship.admin_override_fuel(-10.0);
  expect_near(ship.fuel(), 0.0);
  expect_near(ship.mass(), base_mass);

  // admin_override_resource (with mass synchronization)
  ship.admin_override_resource(120);
  test::expect_eq(ship.resource(), 120);
  expect_near(ship.mass(), base_mass + 120 * MASS_RESOURCE);
  ship.admin_override_resource(350);
  test::expect_eq(ship.resource(), 200);
  expect_near(ship.mass(), base_mass + 200 * MASS_RESOURCE);
  ship.admin_override_resource(-20);
  test::expect_eq(ship.resource(), 0);
  expect_near(ship.mass(), base_mass);

  // admin_override_destruct (with mass synchronization)
  ship.admin_override_destruct(60);
  test::expect_eq(ship.destruct(), 60);
  expect_near(ship.mass(), base_mass + 60 * MASS_DESTRUCT);
  ship.admin_override_destruct(180);
  test::expect_eq(ship.destruct(), 100);
  expect_near(ship.mass(), base_mass + 100 * MASS_DESTRUCT);
  ship.admin_override_destruct(-10);
  test::expect_eq(ship.destruct(), 0);
  expect_near(ship.mass(), base_mass);

  // admin_override_crystals
  ship.admin_override_crystals(50);
  test::expect_eq(ship.crystals(), 50);
  ship.admin_override_crystals(200);
  test::expect_eq(ship.crystals(), 127);
  ship.admin_override_crystals(-10);
  test::expect_eq(ship.crystals(), 0);

  // admin_override_max_fuel
  ship.admin_override_max_fuel(500.0);
  expect_near(ship.max_fuel_capacity(), 500.0);
  ship.admin_override_max_fuel(-50.0);
  expect_near(ship.max_fuel_capacity(), 0.0);

  // clear_crew (surrender / capture across heterogeneous crew races)
  ship.add_popn(30, 2.0);
  ship.add_troops(20, 0.5);
  test::expect_eq(ship.popn(), 30);
  test::expect_eq(ship.troops(), 20);
  expect_near(ship.crew_mass(), 70.0);
  const double crew_mass = ship.mass();
  ship.clear_crew();
  test::expect_eq(ship.popn(), 0);
  test::expect_eq(ship.troops(), 0);
  expect_near(ship.crew_mass(), 0.0);
  expect_near(ship.mass(), crew_mass - 70.0);

  // admin_destroy
  ship.admin_destroy();
  test::expect_false(ship.alive());
  test::expect_false(ship.active());
  test::expect_eq(ship.damage(), 100);
}

void test_fuel_consumption() {
  std::println(std::cout, "Testing Ship fuel consumption methods...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                      .owned_by(2)
                      .with_max_fuel(100.0)
                      .with_fuel(50.0)
                      .build_in_memory();
  Ship& ship = *ship_ptr;
  const double initial_mass = ship.mass();

  // try_consume_fuel with non-positive cost
  test::expect_true(ship.try_consume_fuel(0.0));
  test::expect_true(ship.try_consume_fuel(-5.0));
  expect_near(ship.fuel(), 50.0);
  expect_near(ship.mass(), initial_mass);

  // try_consume_fuel success
  test::expect_true(ship.try_consume_fuel(20.0));
  expect_near(ship.fuel(), 30.0);
  expect_near(ship.mass(), initial_mass - 20.0 * MASS_FUEL);

  // try_consume_fuel failure (insufficient fuel)
  test::expect_false(ship.try_consume_fuel(40.0));
  expect_near(ship.fuel(), 30.0);

  // try_consume_fuel with floating point epsilon (fuel is 30.0, cost
  // is 30.00005)
  test::expect_true(ship.try_consume_fuel(30.00005));
  expect_near(ship.fuel(), 0.0);

  // consume_up_to_fuel
  ship.admin_override_fuel(40.0);
  const double base_mass = ship.mass();
  expect_near(ship.consume_up_to_fuel(0.0), 0.0);
  expect_near(ship.consume_up_to_fuel(15.0), 15.0);
  expect_near(ship.fuel(), 25.0);
  expect_near(ship.mass(), base_mass - 15.0 * MASS_FUEL);

  // consume_up_to_fuel exceeding available fuel
  expect_near(ship.consume_up_to_fuel(100.0), 25.0);
  expect_near(ship.fuel(), 0.0);
}

void test_resource_consumption() {
  std::println(std::cout, "Testing Ship resource consumption methods...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_CARGO)
                      .owned_by(2)
                      .with_max_resource(300)
                      .with_resource(150)
                      .build_in_memory();
  Ship& ship = *ship_ptr;
  const double initial_mass = ship.mass();

  // try_consume_resource
  test::expect_true(ship.try_consume_resource(0));
  test::expect_true(ship.try_consume_resource(-10));
  test::expect_eq(ship.resource(), 150);

  test::expect_true(ship.try_consume_resource(50));
  test::expect_eq(ship.resource(), 100);
  expect_near(ship.mass(), initial_mass - 50.0 * MASS_RESOURCE);

  test::expect_false(ship.try_consume_resource(120));
  test::expect_eq(ship.resource(), 100);

  // consume_up_to_resource
  test::expect_eq(ship.consume_up_to_resource(40), 40);
  test::expect_eq(ship.resource(), 60);

  test::expect_eq(ship.consume_up_to_resource(100), 60);
  test::expect_eq(ship.resource(), 0);
}

void test_destruct_consumption() {
  std::println(std::cout, "Testing Ship destruct consumption methods...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_DREADNT)
                      .owned_by(2)
                      .with_max_destruct(100000)
                      .with_destruct(70000)
                      .build_in_memory();
  Ship& ship = *ship_ptr;
  const double initial_mass = ship.mass();

  // try_consume_destruct with value > 65535 to verify no 16-bit truncation
  test::expect_true(ship.try_consume_destruct(0));
  test::expect_true(ship.try_consume_destruct(66000));
  test::expect_eq(ship.destruct(), 4000);
  expect_near(ship.mass(), initial_mass - 66000.0 * MASS_DESTRUCT);

  test::expect_false(ship.try_consume_destruct(5000));
  test::expect_eq(ship.destruct(), 4000);

  // consume_up_to_destruct
  test::expect_eq(ship.consume_up_to_destruct(10000), 4000);
  test::expect_eq(ship.destruct(), 0);
}

void test_clamped_add_and_consume() {
  std::println(std::cout, "Testing Ship clamped add_* and consume_*...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_CRUISER)
                      .owned_by(2)
                      .with_max_crew(100)
                      .with_crew(40, 10)
                      .with_max_resource(200)
                      .with_resource(50)
                      .with_max_destruct(80000)
                      .with_destruct(10)
                      .with_max_fuel(100.0)
                      .with_fuel(20.0)
                      .with_damage(90)
                      .build_in_memory();
  Ship& ship = *ship_ptr;
  ship.sync_crew_mass(2.0);

  // apply_damage overflow safety and clamping
  const auto d_res1 = ship.apply_damage(20);
  test::expect_eq(d_res1.damage_applied, 10u);
  test::expect_eq(ship.damage(), 100);
  const auto d_res2 = ship.apply_damage(std::numeric_limits<int>::max());
  test::expect_eq(d_res2.damage_applied, 0u);
  test::expect_eq(ship.damage(), 100);

  // add_fuel clamping to max capacity
  const double mass_before_fuel = ship.mass();
  ship.add_fuel(120.0);  // Can only take 80.0
  expect_near(ship.fuel(), 100.0);
  expect_near(ship.mass(), mass_before_fuel + 80.0 * MASS_FUEL);

  // consume_fuel clamping to 0
  const double mass_before_consume = ship.mass();
  ship.consume_fuel(150.0);  // Has only 100.0
  expect_near(ship.fuel(), 0.0);
  expect_near(ship.mass(), mass_before_consume - 100.0 * MASS_FUEL);

  // add_resource clamping to max capacity
  const double mass_before_res = ship.mass();
  ship.add_resource(300);  // Max 200, currently 50, takes 150
  test::expect_eq(ship.resource(), 200);
  expect_near(ship.mass(), mass_before_res + 150.0 * MASS_RESOURCE);

  // consume_resource clamping to 0
  const double mass_before_res_consume = ship.mass();
  ship.consume_resource(300);
  test::expect_eq(ship.resource(), 0);
  expect_near(ship.mass(), mass_before_res_consume - 200.0 * MASS_RESOURCE);

  // add_destruct clamping with 32-bit/64-bit value > 65535
  const double mass_before_des = ship.mass();
  ship.add_destruct(70000);
  test::expect_eq(ship.destruct(), 70010);
  expect_near(ship.mass(), mass_before_des + 70000.0 * MASS_DESTRUCT);

  // add_popn clamping to available joint crew capacity
  const double mass_before_popn = ship.mass();
  ship.add_popn(30, 2.0);  // Available 50 (100 - (40+10)), takes 30
  test::expect_eq(ship.popn(), 70);
  expect_near(ship.mass(), mass_before_popn + 30.0 * 2.0);

  // add_troops clamping to remaining joint crew capacity
  const double mass_before_troops = ship.mass();
  ship.add_troops(50, 2.0);  // Available 20 (100 - (70+10)), takes 20
  test::expect_eq(ship.troops(), 30);
  expect_near(ship.mass(), mass_before_troops + 20.0 * 2.0);

  // Further additions rejected when joint capacity is reached
  const double mass_full = ship.mass();
  ship.add_popn(10, 2.0);  // Available 0, takes 0
  test::expect_eq(ship.popn(), 70);
  expect_near(ship.mass(), mass_full);

  // apply_casualties deducting crew and troops and updating mass
  const double mass_before_cas = ship.mass();
  auto cas = ship.apply_casualties(20, 10, 2.0);
  test::expect_eq(cas.crew, 20);
  test::expect_eq(cas.troops, 10);
  test::expect_eq(ship.popn(), 50);
  test::expect_eq(ship.troops(), 20);
  expect_near(ship.mass(), mass_before_cas - 30.0 * 2.0);

  // remove_popn clamping to 0
  const double mass_before_rem_popn = ship.mass();
  ship.remove_popn(150, 2.0);  // Currently 50, removes all 50
  test::expect_eq(ship.popn(), 0);
  expect_near(ship.mass(), mass_before_rem_popn - 50.0 * 2.0);

  // remove_troops clamping to 0
  const double mass_before_rem_troops = ship.mass();
  ship.remove_troops(150, 2.0);  // Currently 20, removes all 20
  test::expect_eq(ship.troops(), 0);
  expect_near(ship.mass(), mass_before_rem_troops - 20.0 * 2.0);
}

void test_dynamic_base_mass() {
  std::println(std::cout, "Testing Ship::base_mass() dynamic calculation...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_CRUISER)
                      .owned_by(2)
                      .with_armor(5)
                      .with_size(50)
                      .with_guns(guntype_t::MEDIUM, 4)
                      .with_secondary_guns(guntype_t::LIGHT, 2)
                      .with_max_hangar(10)
                      .build_in_memory();
  Ship& ship = *ship_ptr;

  // body = max(0, 50 - 10) = 40
  test::expect_eq(ship.shipbody(), 40u);
  test::expect_eq(ship.hangar_space(), 10u);

  // expected = 1.0 + 1.0 * 5 + 0.2 * 40 + 0.1 * 10 + 0.2 * 4 * 2 + 0.2 * 2 * 1
  //          = 1.0 + 5.0 + 8.0 + 1.0 + 1.6 + 0.4 = 17.0
  expect_near(ship.base_mass(), 17.0);

  // Dynamically reacts to structural changes without manual base_mass
  // assignment
  ship.set_armor(10);  // +5.0 mass
  expect_near(ship.base_mass(), 22.0);

  // Underflow protection: max_hangar > size clamps to 0
  ship.admin_override_max_hangar(100);
  test::expect_eq(ship.shipbody(), 0u);

  // FactoryShip stores manufactured blueprint in SpecialData without altering
  // the factory's own physical hull attributes.
  auto default_fac_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{2}, Race::leader_id});
  auto& default_fac = *default_fac_ptr->as<FactoryShip>();
  test::expect_false(default_fac.has_design());
  default_fac.set_blueprint_build_type(ShipType::STYPE_POD);
  test::expect_false(default_fac.has_design());

  auto fac_ship = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{2}, Race::leader_id});
  auto cruiser_ref = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  test::expect_true(cruiser_ref->as<FactoryShip>() == nullptr);
  const Ship& const_fac_ref = *fac_ship;
  test::expect_true(const_fac_ref.as<FactoryShip>() != nullptr);
  auto* fac = fac_ship->as<FactoryShip>();
  test::expect_true(fac != nullptr);

  const ship_size_t own_size = fac->size();
  const double own_mass = fac->base_mass();
  const population_t own_crew = fac->max_crew();
  const hangar_t own_hangar = fac->max_hangar();

  // configure_blueprint with nullptr race, undiscovered race, discovered race,
  // Deity race, and non-hyperdrive/mount/laser hull (OTYPE_TERRA / OTYPE_PLOW).
  fac->configure_blueprint(ShipType::STYPE_CARRIER, nullptr, "mod 7");
  test::expect_true(fac->has_design());
  test::expect_eq(fac->size(), own_size);
  expect_near(fac->base_mass(), own_mass);
  test::expect_eq(fac->max_crew(), own_crew);
  test::expect_eq(fac->max_hangar(), own_hangar);
  test::expect_false(fac->mount());
  test::expect_false(fac->laser());
  test::expect_false(fac->hyper_drive().has);
  test::expect_true(fac->blueprint().mount);
  test::expect_true(fac->blueprint().has_hyperdrive);
  test::expect_true(fac->blueprint().laser);
  test::expect_eq(fac->blueprint().max_hangar, 200u);

  Race undisc{};
  fac->configure_blueprint(ShipType::STYPE_CRUISER, &undisc, "mod 7");
  test::expect_false(fac->blueprint().mount);
  test::expect_false(fac->blueprint().has_hyperdrive);
  test::expect_false(fac->blueprint().laser);
  test::expect_gt(fac->blueprint().build_cost, 0);

  Race disc{};
  disc.set_discoveries({.hyperdrive = true, .laser = true, .crystal = true});
  fac->configure_blueprint(ShipType::STYPE_CRUISER, &disc, "mod 7");
  test::expect_true(fac->blueprint().mount);
  test::expect_true(fac->blueprint().has_hyperdrive);
  test::expect_true(fac->blueprint().laser);
  auto proto_cruiser = fac->instantiate_blueprint();
  test::expect_eq(proto_cruiser->shipclass(), "mod 7");
  test::expect_eq(proto_cruiser->guns(), ActiveBattery::PRIMARY);
  test::expect_eq(fac->blueprint_size(), proto_cruiser->size());

  // Secondary-only battery, standard-cost Deity blueprint, and
  // is_player_buildable template flags
  static_assert(!ship_template(ShipType::OTYPE_BERS).is_player_buildable);
  static_assert(!ship_template(ShipType::OTYPE_BERSCTLC).is_player_buildable);
  static_assert(!ship_template(ShipType::OTYPE_BERSCTLC).is_programmed);
  static_assert(!ship_template(ShipType::OTYPE_AUTOFAC).is_player_buildable);
  static_assert(!ship_template(ShipType::OTYPE_AUTOFAC).is_programmed);
  static_assert(ship_template(ShipType::STYPE_CRUISER).is_player_buildable);
  static_assert(ship_template(ShipType::OTYPE_VN).is_player_buildable);
  fac->set_blueprint_primary_battery(GunBattery{});
  auto proto_sec = fac->instantiate_blueprint();
  test::expect_eq(proto_sec->guns(), ActiveBattery::SECONDARY);
  Race deity{};
  deity.set_player_id(1);
  deity.set_role(RaceRole::God);
  fac->configure_blueprint(ShipType::OTYPE_TERRA, &deity, "mod 7");
  test::expect_gt(fac->blueprint().build_cost, 0);
  auto god_cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{1}, Race::leader_id});
  god_cruiser->install_crystal_mount();
  god_cruiser->initialize_constructed_state(deity, Race::leader_id, 10.0, 5);
  expect_near(god_cruiser->fuel(), 10.0);
  test::expect_eq(god_cruiser->popn(), 5);
  test::expect_eq(god_cruiser->resource(), 0);
  test::expect_eq(god_cruiser->destruct(), 0);
  test::expect_false(god_cruiser->mounted());
  test::expect_eq(god_cruiser->damage(),
                  ship_template(ShipType::STYPE_CRUISER).base_damage.value());
  test::expect_eq(fac->instantiate_blueprint()->guns(), ActiveBattery::NONE);
  test::expect_true(fac->instantiate_blueprint()->shipclass().empty());
  fac->configure_blueprint(ShipType::OTYPE_PLOW, &disc, "mod 7");
  test::expect_true(fac->instantiate_blueprint()->shipclass().empty());
}

void test_gun_caliber_domain() {
  std::println(std::cout, "Testing guntype_t and gun_caliber()...");

  test::expect_eq(gun_caliber(guntype_t::NONE), 0);
  test::expect_eq(gun_caliber(guntype_t::LIGHT), 1);
  test::expect_eq(gun_caliber(guntype_t::MEDIUM), 2);
  test::expect_eq(gun_caliber(guntype_t::HEAVY), 3);

  test::expect_eq(caliber_char(guntype_t::NONE), ' ');
  test::expect_eq(caliber_char(guntype_t::LIGHT), 'L');
  test::expect_eq(caliber_char(guntype_t::MEDIUM), 'M');
  test::expect_eq(caliber_char(guntype_t::HEAVY), 'H');
}

void test_gun_battery_invariants_and_operations() {
  std::println(std::cout,
               "Testing GunBattery value object invariants and operations...");

  // Default value object
  GunBattery empty;
  test::expect_eq(empty.count(), 0u);
  test::expect_eq(empty.caliber(), guntype_t::NONE);
  test::expect_true(empty.is_empty());
  test::expect_false(empty.has_guns());
  test::expect_eq(empty.caliber_multiplier(), 0u);
  expect_near(empty.mass_contribution(), 0.0);

  // Normalization via factory
  auto valid = GunBattery::create(10, guntype_t::HEAVY);
  test::expect_eq(valid.count(), 10u);
  test::expect_eq(valid.caliber(), guntype_t::HEAVY);
  test::expect_true(valid.has_guns());
  test::expect_false(valid.is_empty());
  test::expect_eq(valid.caliber_multiplier(), 3u);
  expect_near(valid.mass_contribution(), 30.0);

  auto zero_count = GunBattery::create(0, guntype_t::HEAVY);
  test::expect_eq(zero_count.count(), 0u);
  test::expect_eq(zero_count.caliber(), guntype_t::NONE);
  test::expect_true(zero_count.is_empty());

  auto none_caliber = GunBattery::create(10, guntype_t::NONE);
  test::expect_eq(none_caliber.count(), 0u);
  test::expect_eq(none_caliber.caliber(), guntype_t::NONE);
  test::expect_true(none_caliber.is_empty());

  // Damage operations returning actual guns destroyed
  test::expect_eq(valid.damage(3), 3u);
  test::expect_eq(valid.count(), 7u);
  test::expect_eq(valid.caliber(), guntype_t::HEAVY);

  // Partial damage destroying remainder
  test::expect_eq(valid.damage(7), 7u);
  test::expect_eq(valid.count(), 0u);
  test::expect_eq(valid.caliber(), guntype_t::NONE);
  test::expect_true(valid.is_empty());

  // Overkill damage: reports actual clamped destroyed count
  auto overkill = GunBattery::create(5, guntype_t::MEDIUM);
  test::expect_eq(overkill.damage(10), 5u);
  test::expect_eq(overkill.count(), 0u);
  test::expect_eq(overkill.caliber(), guntype_t::NONE);
  test::expect_eq(overkill.damage(3), 0u);

  // Ship battery encapsulation and atomic setters
  auto ship_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  Ship& ship = *ship_ptr;
  ship.set_primary_battery(6, guntype_t::MEDIUM);
  test::expect_eq(ship.primary_battery().count(), 6u);
  test::expect_eq(ship.primary_battery().caliber(), guntype_t::MEDIUM);
  test::expect_true(ship.primary_battery().has_guns());

  ship.set_secondary_battery(4, guntype_t::LIGHT);
  test::expect_eq(ship.secondary_battery().count(), 4u);
  test::expect_eq(ship.secondary_battery().caliber(), guntype_t::LIGHT);
  test::expect_true(ship.secondary_battery().has_guns());
  ship.recalculate_hull_stats();
  const ship_size_t armed_size = ship.size();

  // Zero-hit gun damage leaves size untouched; actual gun loss resyncs size
  test::expect_eq(ship.damage_primary_guns(0), 0u);
  test::expect_eq(ship.size(), armed_size);
  test::expect_eq(ship.damage_primary_guns(2), 2u);
  test::expect_eq(ship.primary_battery().count(), 4u);
  test::expect_eq(ship.primary_battery().caliber(), guntype_t::MEDIUM);
  test::expect_eq(ship.size(), ship.calculate_size());

  test::expect_eq(ship.damage_primary_guns(10), 4u);  // clamped to 4 remaining
  test::expect_eq(ship.primary_battery().count(), 0u);
  test::expect_eq(ship.primary_battery().caliber(), guntype_t::NONE);
  test::expect_false(ship.primary_battery().has_guns());
  test::expect_eq(ship.size(), ship.calculate_size());

  const ship_size_t before_sec_loss = ship.size();
  test::expect_eq(ship.damage_secondary_guns(0), 0u);
  test::expect_eq(ship.size(), before_sec_loss);
  test::expect_eq(ship.damage_secondary_guns(4), 4u);
  test::expect_eq(ship.secondary_battery().count(), 0u);
  test::expect_eq(ship.secondary_battery().caliber(), guntype_t::NONE);
  test::expect_false(ship.secondary_battery().has_guns());
  test::expect_eq(ship.size(), ship.calculate_size());
  test::expect_lt(ship.size(), armed_size);

  // Heavy battery loss immediately shrinks stored hull size (SIZE_GUNS = 0.1)
  ship.set_primary_battery(20, guntype_t::HEAVY);
  ship.set_secondary_battery(20, guntype_t::MEDIUM);
  ship.recalculate_hull_stats();
  const ship_size_t heavy_size = ship.size();
  test::expect_eq(ship.damage_primary_guns(10), 10u);
  test::expect_eq(ship.size(), heavy_size - 1);
  test::expect_eq(ship.damage_secondary_guns(10), 10u);
  test::expect_eq(ship.size(), heavy_size - 2);
}

void test_active_gun_battery_and_formatting() {
  // 1. GunBattery to_string formatting
  test::expect_eq(GunBattery{}.to_string(), "0 ");
  test::expect_eq(GunBattery::create(10, guntype_t::LIGHT).to_string(), "10L");
  test::expect_eq(GunBattery::create(5, guntype_t::MEDIUM).to_string(), "5M");
  test::expect_eq(GunBattery::create(2, guntype_t::HEAVY).to_string(), "2H");

  // 2. Active battery selection on Ship
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_BATTLE)
                      .owned_by(2)
                      .with_guns(guntype_t::NONE, 0, ActiveBattery::NONE)
                      .with_secondary_guns(guntype_t::NONE, 0)
                      .build_in_memory();
  Ship& ship = *ship_ptr;
  test::expect_eq(ship.active_gun_battery(), nullptr);
  test::expect_eq(ship.active_gun_caliber(), guntype_t::NONE);
  test::expect_eq(ship.active_guns(), 0u);
  test::expect_eq(ship.battery_summary(), "0 /0 ");

  // Cannot select PRIMARY/SECONDARY without mounted guns
  test::expect_false(ship.set_active_battery(PRIMARY));
  test::expect_eq(ship.active_battery(), ActiveBattery::NONE);
  test::expect_false(ship.set_active_battery(SECONDARY));
  test::expect_eq(ship.active_battery(), ActiveBattery::NONE);

  // Mount primary guns and activate PRIMARY battery
  ship.set_primary_battery(8, guntype_t::MEDIUM);
  test::expect_true(ship.set_active_battery(PRIMARY));
  test::expect_ne(ship.active_gun_battery(), nullptr);
  test::expect_eq(ship.active_gun_battery()->count(), 8u);
  test::expect_eq(ship.active_gun_battery()->caliber(), guntype_t::MEDIUM);
  test::expect_eq(ship.active_gun_caliber(), guntype_t::MEDIUM);
  test::expect_eq(ship.active_guns(), 8u);
  test::expect_eq(ship.battery_summary(), "8M/0 ");

  // Destroy primary guns while PRIMARY is selected; active_gun_battery returns
  // nullptr cleanly, then remount
  test::expect_eq(ship.damage_primary_guns(8), 8u);
  test::expect_eq(ship.active_gun_battery(), nullptr);
  test::expect_eq(ship.active_gun_caliber(), guntype_t::NONE);
  test::expect_eq(ship.active_guns(), 0u);
  ship.set_primary_battery(8, guntype_t::MEDIUM);

  // Mount secondary guns and activate SECONDARY battery
  ship.set_secondary_battery(4, guntype_t::LIGHT);
  test::expect_true(ship.set_active_battery(SECONDARY));
  test::expect_ne(ship.active_gun_battery(), nullptr);
  test::expect_eq(ship.active_gun_battery()->count(), 4u);
  test::expect_eq(ship.active_gun_battery()->caliber(), guntype_t::LIGHT);
  test::expect_eq(ship.active_gun_caliber(), guntype_t::LIGHT);
  test::expect_eq(ship.active_guns(), 4u);
  test::expect_eq(ship.battery_summary(), "8M/4L");

  // Destroy secondary guns; active battery returns nullptr safely
  test::expect_eq(ship.damage_secondary_guns(4), 4u);
  test::expect_eq(ship.active_gun_battery(), nullptr);
  test::expect_eq(ship.active_gun_caliber(), guntype_t::NONE);
  test::expect_eq(ship.active_guns(), 0u);
  test::expect_eq(ship.battery_summary(), "8M/0 ");

  // Switch back to PRIMARY with surviving guns
  test::expect_true(ship.set_active_battery(PRIMARY));
  test::expect_ne(ship.active_gun_battery(), nullptr);
  test::expect_eq(ship.active_guns(), 8u);
  test::expect_eq(ship.active_gun_caliber(), guntype_t::MEDIUM);

  // 3. Combat retaliation integration with active battery
  ship.admin_override_popn(100);
  ship.admin_override_destruct(50);
  ship.set_retaliate(10);
  test::expect_eq(ship.retal_strength(), 8u);  // limited by 8 primary guns

  ship.set_retaliate(5);
  test::expect_eq(ship.retal_strength(), 5u);  // limited by salvo order

  test::expect_true(ship.set_active_battery(ActiveBattery::NONE));
  test::expect_eq(ship.retal_strength(), 0u);  // offline weapons

  // 4. 64-bit crew and destruct counts (2^32) saturate weapon_power_t instead
  // of wrapping to 0
  test::expect_true(ship.set_active_battery(PRIMARY));
  ship.set_max_crew(4'294'967'296LL);
  ship.admin_override_popn(4'294'967'296LL);
  ship.set_max_destruct(4'294'967'296LL);
  ship.admin_override_destruct(4'294'967'296LL);
  ship.set_retaliate(8);
  test::expect_eq(ship.destruct_power(),
                  std::numeric_limits<weapon_power_t>::max());
  test::expect_eq(ship.retal_strength(), 8u);
}

void test_ship_continuous_coordinates() {
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                      .owned_by(2)
                      .with_coordinates(UniverseCoordinates(-450.0, 1200.0))
                      .build_in_memory();
  Ship& ship = *ship_ptr;

  test::expect_eq(ship.coordinates(), UniverseCoordinates(-450.0, 1200.0));
  ship.set_coordinates(UniverseCoordinates(300.0, -800.0));
  test::expect_eq(ship.coordinates(), UniverseCoordinates(300.0, -800.0));
  test::expect_eq(ship.coordinates().x, 300.0);
  test::expect_eq(ship.coordinates().y, -800.0);
}

void test_crystals_domain() {
  auto ship_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  Ship& ship = *ship_ptr;

  test::expect_eq(ship.crystals(), 0);
  test::expect_eq(ship.max_crystals_capacity(), 127);

  // admin_override_crystals with clamping
  ship.admin_override_crystals(50);
  test::expect_eq(ship.crystals(), 50);
  ship.admin_override_crystals(200);
  test::expect_eq(ship.crystals(), 127);

  // consume_crystals
  ship.admin_override_crystals(10);
  auto consumed = ship.consume_crystals(4);
  test::expect_eq(consumed, 4);
  test::expect_eq(ship.crystals(), 6);

  // consume more than available clamps to available
  consumed = ship.consume_crystals(20);
  test::expect_eq(consumed, 6);
  test::expect_eq(ship.crystals(), 0);

  // negative or zero consume is no-op
  consumed = ship.consume_crystals(-5);
  test::expect_eq(consumed, 0);
  test::expect_eq(ship.crystals(), 0);

  // add_crystals
  ship.add_crystals(15);
  test::expect_eq(ship.crystals(), 15);

  // add_crystals clamps at max capacity
  ship.add_crystals(200);
  test::expect_eq(ship.crystals(), 127);

  // add_crystals with negative delegates to consume
  ship.add_crystals(-27);
  test::expect_eq(ship.crystals(), 100);
}

void test_decomposed_ship_mass() {
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_CRUISER)
                      .owned_by(2)
                      .with_max_fuel(500.0)
                      .with_fuel(200.0)
                      .with_armor(10)
                      .with_size(100)
                      .with_destruct(5)
                      .with_resource(50)
                      .with_crew(20, 10)
                      .build_in_memory();
  Ship& ship = *ship_ptr;
  ship.sync_crew_mass(1.5);
  ship.adjust_carried_mass(25.0);

  // local_mass = base_mass() + cargo_mass() + crew_mass()
  const double expected_cargo =
      200.0 * MASS_FUEL + 50.0 * MASS_RESOURCE + 5.0 * MASS_DESTRUCT;
  expect_near(ship.cargo_mass(), expected_cargo);
  expect_near(ship.crew_mass(), 30.0 * 1.5);
  expect_near(ship.carried_mass(), 25.0);
  const double expected_local = ship.base_mass() + expected_cargo + 30.0 * 1.5;
  expect_near(ship.local_mass(), expected_local);
  expect_near(ship.mass(), expected_local + 25.0);

  // Armor upgrades dynamically reflect in mass() without a cached total
  const double prev_mass = ship.mass();
  ship.set_armor(20);
  expect_near(ship.mass(), prev_mass + 10 * MASS_ARMOR);

  // Hydration rejects negative or non-finite crew_mass / carried_mass
  test::expect_throws<std::invalid_argument>([]() {
    (void)ShipPersistence::from_struct(ship_struct{
        .owner = player_t{2},
        .crew_mass = -1.0,
        .type = ShipType::STYPE_SHUTTLE,
    });
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)ShipPersistence::from_struct(ship_struct{
        .owner = player_t{2},
        .carried_mass = -1.0,
        .type = ShipType::STYPE_SHUTTLE,
    });
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)ShipPersistence::from_struct(ship_struct{
        .owner = player_t{2},
        .crew_mass = std::numeric_limits<double>::quiet_NaN(),
        .type = ShipType::STYPE_SHUTTLE,
    });
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)ShipPersistence::from_struct(ship_struct{
        .owner = player_t{2},
        .carried_mass = std::numeric_limits<double>::infinity(),
        .type = ShipType::STYPE_SHUTTLE,
    });
  });

  ship.sync_crew_mass(-1.0);
  expect_near(ship.crew_mass(), 0.0);
  ship.sync_crew_mass(std::numeric_limits<double>::quiet_NaN());
  expect_near(ship.crew_mass(), 0.0);
  ship.sync_carried_hangar(2, 12.0);
  expect_near(ship.carried_mass(), 12.0);
  ship.sync_carried_hangar(0, -5.0);
  expect_near(ship.carried_mass(), 0.0);
  ship.adjust_carried_mass(std::numeric_limits<double>::quiet_NaN());
  expect_near(ship.carried_mass(), 0.0);
  ship_struct max_crew_raw{};
  max_crew_raw.owner = player_t{2};
  max_crew_raw.type = ShipType::STYPE_SHUTTLE;
  max_crew_raw.max_crew = std::numeric_limits<population_t>::max();
  max_crew_raw.popn = std::numeric_limits<population_t>::max();
  max_crew_raw.troops = std::numeric_limits<population_t>::max();
  auto max_crew_ship = ShipPersistence::from_struct(max_crew_raw);
  max_crew_ship->sync_crew_mass(1.0);
  test::expect_gt(
      max_crew_ship->crew_mass(),
      static_cast<double>(std::numeric_limits<population_t>::max()));
}

void test_simulated_ship() {
  std::println(std::cout, "Testing SimulatedShip...");
  auto base_ship_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                           .numbered(42)
                           .owned_by(2)
                           .with_max_fuel(200.0)
                           .with_fuel(50.0)
                           .build_in_memory();
  Ship& base_ship = *base_ship_ptr;
  test::expect_false(base_ship.is_simulation());
  test::expect_eq(base_ship.number(), 42);

  SimulatedShip sim{base_ship};
  test::expect_true(sim.is_simulation());
  test::expect_eq(sim.number(), 0);  // Identity neutralized

  // Test set_simulated_fuel and dynamic mass update
  sim.set_simulated_fuel(120.0);
  expect_near(sim.fuel(), 120.0);
  expect_near(sim.mass(), sim.local_mass());

  // Clamping to max capacity
  sim.set_simulated_fuel(500.0);
  expect_near(sim.fuel(), 200.0);
}

void test_ship_joint_crew_capacity() {
  std::println(std::cout,
               "Testing Ship joint crew capacity and casualty operations...");
  auto ship_ptr = TestShipBuilder(ShipType::STYPE_CRUISER)
                      .owned_by(2)
                      .with_max_crew(60)
                      .build_in_memory();
  Ship& ship = *ship_ptr;
  const double base = ship.mass();

  test::expect_eq(ship.available_crew_capacity(), 60);

  // Add 40 civilian crew with race_mass = 1.5
  ship.add_popn(40, 1.5);
  test::expect_eq(ship.popn(), 40);
  test::expect_eq(ship.troops(), 0);
  test::expect_eq(ship.available_crew_capacity(), 20);
  expect_near(ship.mass(), base + 40 * 1.5);

  // Add 30 troops - only 20 berths remaining
  ship.add_troops(30, 1.5);
  test::expect_eq(ship.popn(), 40);
  test::expect_eq(ship.troops(), 20);
  test::expect_eq(ship.available_crew_capacity(), 0);
  expect_near(ship.mass(), base + 60 * 1.5);

  // Further additions fail gracefully when full
  ship.add_popn(10, 1.5);
  test::expect_eq(ship.popn(), 40);
  ship.add_troops(10, 1.5);
  test::expect_eq(ship.troops(), 20);

  // Negative delta delegates to remove_*
  ship.add_popn(-10, 1.5);
  test::expect_eq(ship.popn(), 30);
  test::expect_eq(ship.available_crew_capacity(), 10);
  expect_near(ship.mass(), base + 50 * 1.5);

  // Apply casualties
  auto cas = ship.apply_casualties(15, 10, 1.5);
  test::expect_eq(cas.crew, 15);
  test::expect_eq(cas.troops, 10);
  test::expect_eq(ship.popn(), 15);
  test::expect_eq(ship.troops(), 10);
  test::expect_eq(ship.available_crew_capacity(), 35);
  expect_near(ship.mass(), base + 25 * 1.5);

  // Over-casualties clamped to current counts
  cas = ship.apply_casualties(50, 50, 1.5);
  test::expect_eq(cas.crew, 15);
  test::expect_eq(cas.troops, 10);
  test::expect_eq(ship.popn(), 0);
  test::expect_eq(ship.troops(), 0);
  test::expect_eq(ship.available_crew_capacity(), 60);
  expect_near(ship.mass(), base);
}

void test_damage_and_radiation_subsystem() {
  std::println(std::cout, "Testing Ship damage and radiation subsystem...");
  auto ship_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  Ship& ship = *ship_ptr;

  // 1. apply_damage returns DamageResult
  auto res = ship.apply_damage(30);
  test::expect_eq(res.damage_applied, 30u);
  test::expect_eq(res.new_damage, 30u);
  test::expect_false(res.destroyed);
  test::expect_eq(ship.damage(), 30u);

  // Incremental damage
  res = ship.apply_damage(20);
  test::expect_eq(res.damage_applied, 20u);
  test::expect_eq(res.new_damage, 50u);
  test::expect_false(res.destroyed);
  test::expect_eq(ship.damage(), 50u);

  // Lethal damage exactly reaching 100
  res = ship.apply_damage(50);
  test::expect_eq(res.damage_applied, 50u);
  test::expect_eq(res.new_damage, 100u);
  test::expect_true(res.destroyed);
  test::expect_eq(ship.damage(), 100u);

  // Damage to already destroyed ship
  res = ship.apply_damage(20);
  test::expect_eq(res.damage_applied, 0u);
  test::expect_eq(res.new_damage, 100u);
  test::expect_true(res.destroyed);
  test::expect_eq(ship.damage(), 100u);

  // 2. repair_damage with bounds safety
  ship.repair_damage(40);
  test::expect_eq(ship.damage(), 60u);

  // Over-repair clamped to 0 without underflow
  ship.repair_damage(100);
  test::expect_eq(ship.damage(), 0u);

  // Signed negative repair is ignored (does not wrap around to full heal)
  ship.admin_override_damage(50);
  ship.repair_damage(-20);
  test::expect_eq(ship.damage(), 50u);

  // 3. Signed negative apply_damage is ignored (does not wrap to instant
  // destruction)
  res = ship.apply_damage(-15);
  test::expect_eq(res.damage_applied, 0u);
  test::expect_eq(res.new_damage, 50u);
  test::expect_false(res.destroyed);
  test::expect_eq(ship.damage(), 50u);

  // 4. Overkill damage clamped to 100 without overflow
  res = ship.apply_damage(std::numeric_limits<int>::max());
  test::expect_eq(res.damage_applied, 50u);
  test::expect_eq(res.new_damage, 100u);
  test::expect_true(res.destroyed);

  // 5. Floating point overload and silent saturation without invariant warnings
  std::ostringstream damage_logs;
  {
    GB::log::ScopedSink sink{damage_logs};
    ship.admin_override_damage(-25);
    test::expect_eq(ship.damage(), 0);
    ship.admin_override_damage(150);
    test::expect_eq(ship.damage(), 100);
    ship.repair_damage(std::numeric_limits<int>::max());
    test::expect_eq(ship.damage(), 0);

    ship.admin_override_damage(10);
    res = ship.apply_damage(15.4);
    test::expect_eq(res.damage_applied, 15u);
    test::expect_eq(res.new_damage, 25u);

    res = ship.apply_damage(std::numeric_limits<double>::quiet_NaN());
    test::expect_eq(res.damage_applied, 0);
    test::expect_eq(res.new_damage, 25);

    res = ship.apply_damage(250.0);
    test::expect_eq(res.damage_applied, 75);
    test::expect_eq(res.new_damage, 100);
    test::expect_true(res.destroyed);
  }
  test::expect_eq(damage_logs.str(), "");

  // 6. apply_radiation peak-dose semantics & silent saturation
  std::ostringstream rad_logs;
  {
    GB::log::ScopedSink sink{rad_logs};
    ship.apply_radiation(30);
    test::expect_eq(ship.rad(), 30);

    // Lower dosage does not reduce radiation
    ship.apply_radiation(20);
    test::expect_eq(ship.rad(), 30);

    // Higher dosage sets new peak
    ship.apply_radiation(75);
    test::expect_eq(ship.rad(), 75);

    // Clamped at 100% silently via radiation_t::clamped
    ship.apply_radiation(radiation_t::clamped(150));
    test::expect_eq(ship.rad(), 100);

    // 7. repair_radiation bounds safety
    ship.repair_radiation(60);
    test::expect_eq(ship.rad(), 40);
    ship.repair_radiation(15);
    test::expect_eq(ship.rad(), 25);

    // Over-repair clamped to 0 without underflow
    ship.repair_radiation(std::numeric_limits<int>::max());
    test::expect_eq(ship.rad(), 0);

    // Signed negative repair does not mutate
    ship.apply_radiation(20);
    ship.repair_radiation(-10);
    test::expect_eq(ship.rad(), 20);

    // 8. Admin overrides with signedness protection
    ship.admin_override_damage(-10);
    test::expect_eq(ship.damage(), 0);
    ship.admin_override_damage(150);
    test::expect_eq(ship.damage(), 100);

    ship.admin_override_radiation(-10);
    test::expect_eq(ship.rad(), 0);
    ship.admin_override_radiation(150);
    test::expect_eq(ship.rad(), 100);
  }
  test::expect_eq(rad_logs.str(), "");

  // Direct out-of-range radiation_t construction fails fast; clamped()
  // preserves peak-dose semantics without logging
  std::ostringstream rad_violation_logs;
  {
    GB::log::ScopedSink sink{rad_violation_logs};
    ship.admin_override_radiation(40);
    test::expect_throws<std::out_of_range>([&] { ship.apply_radiation(-10); });
    test::expect_throws<std::out_of_range>([&] { ship.apply_radiation(150); });
    test::expect_eq(ship.rad(), 40);
    ship.apply_radiation(radiation_t::clamped(-10));
    test::expect_eq(ship.rad(), 40);
    ship.apply_radiation(radiation_t::clamped(150));
    test::expect_eq(ship.rad(), 100);
  }
  test::expect_eq(rad_violation_logs.str(), "");
}

void test_ship_location_transitions() {
  std::println(std::cout,
               "Testing Ship ShipLocation transitions and invariants...");
  auto ship_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  Ship& ship = *ship_ptr;

  // Default initial state is Spaceborne
  test::expect_true(std::holds_alternative<Spaceborne>(ship.location()));
  test::expect_false(std::holds_alternative<Landed>(ship.location()));
  test::expect_false(ship.carrier_id().has_value());
  test::expect_false(ship.moored_ship_id().has_value());
  test::expect_false(ship.docked_host_id().has_value());
  test::expect_eq(ship.orbited_planet_id(), std::nullopt);

  // Transition to Landed
  const PlanetId home_planet{starnum_t{2}, planetnum_t{3}};
  ship.place_on_planet(home_planet, Coordinates{0, 0});
  test::expect_false(std::holds_alternative<Spaceborne>(ship.location()));
  test::expect_true(std::holds_alternative<Landed>(ship.location()));
  test::expect_true(unberthed_frame(ship.location()) ==
                    OrbitalFrame{OrbitingPlanet{home_planet}});
  test::expect_true(ship.destination() == ShipDestination{NoDestination{}});
  test::expect_eq(ship.orbited_planet_id(), home_planet);
  test::expect_false(ship.carrier_id().has_value());
  test::expect_false(ship.moored_ship_id().has_value());
  test::expect_false(ship.docked_host_id().has_value());

  // Transition to Berthed in carrier
  const shipnum_t carrier_no{42};
  ship.dock_into_carrier(carrier_no);
  test::expect_true(std::holds_alternative<Berthed>(ship.location()));
  test::expect_false(std::holds_alternative<Spaceborne>(ship.location()));
  test::expect_false(std::holds_alternative<Landed>(ship.location()));
  test::expect_eq(test::require_value(ship.carrier_id()), carrier_no);
  test::expect_false(ship.moored_ship_id().has_value());
  test::expect_eq(test::require_value(ship.docked_host_id()), carrier_no);
  test::expect_true(ship.location() == ShipLocation{Berthed{carrier_no}});
  test::expect_true(ship.destination() == ShipDestination{NoDestination{}});

  // Berthed ships carry no cached orbit; implicit launch scopes reject them,
  // while undock_into_frame() takes an explicit enclosing frame.
  test::expect_eq(ship.orbited_star(), std::nullopt);
  test::expect_eq(ship.orbited_planet(), std::nullopt);
  test::expect_throws<std::logic_error>(
      [&] { ship.launch_to_orbit(ScopeLevel::LEVEL_STAR); });
  test::expect_throws<std::logic_error>(
      [&] { ship.launch_to_orbit(ScopeLevel::LEVEL_PLAN); });
  ship.undock_into_frame(InStar{home_planet.star()});
  test::expect_true(std::holds_alternative<Spaceborne>(ship.location()));
  test::expect_false(std::holds_alternative<Landed>(ship.location()));
  test::expect_false(ship.carrier_id().has_value());
  test::expect_false(ship.docked_host_id().has_value());
  test::expect_true(ship.destination() == ShipDestination{NoDestination{}});
  test::expect_true(ship.location() ==
                    ShipLocation{Spaceborne{InStar{home_planet.star()}}});
  test::expect_eq(ship.orbited_planet_id(), std::nullopt);

  // Re-land and launch to planet orbit (default level)
  ship.enter_planet_orbit(PlanetId{home_planet.star(), home_planet.planet()});
  test::expect_eq(ship.orbited_planet_id(), home_planet);
  ship.set_land_coords(Coordinates{8, 8});
  ship.land_on_planet(Coordinates{0, 0});
  test::expect_true(std::holds_alternative<Landed>(ship.location()));
  test::expect_eq(ship.land_coords(), Coordinates(0, 0));
  ship.launch_to_orbit();
  test::expect_true(std::holds_alternative<Spaceborne>(ship.location()));
  test::expect_true(ship.location() ==
                    ShipLocation{Spaceborne{OrbitingPlanet{home_planet}}});
  test::expect_eq(ship.orbited_planet_id(), home_planet);

  // Transition to Moored with another spaceborne ship (ship-to-ship mooring)
  const shipnum_t other_ship_no{99};
  ship.set_number(shipnum_t{7});
  auto partner_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  Ship& partner = *partner_ptr;
  partner.set_number(other_ship_no);
  partner.enter_planet_orbit(
      PlanetId{home_planet.star(), home_planet.planet()});
  ship.moor_together(partner);
  test::expect_true(std::holds_alternative<Moored>(ship.location()));
  test::expect_false(std::holds_alternative<Landed>(ship.location()));
  test::expect_false(std::holds_alternative<Spaceborne>(ship.location()));
  // Orbital frame is preserved while moored
  test::expect_true(
      ship.location() ==
      ShipLocation{Moored{OrbitingPlanet{home_planet}, other_ship_no}});
  test::expect_eq(ship.orbited_planet_id(), home_planet);
  test::expect_true(ship.destination() == ShipDestination{NoDestination{}});
  // Not in a carrier hangar:
  test::expect_false(ship.carrier_id().has_value());
  test::expect_eq(test::require_value(ship.moored_ship_id()), other_ship_no);
  test::expect_eq(test::require_value(ship.docked_host_id()), other_ship_no);

  // Unilateral exits from Moored throw without mutating location or coords;
  // clear_destination() / NoDestination remain Moored no-ops.
  const ShipLocation moored_loc{
      Moored{OrbitingPlanet{home_planet}, other_ship_no}};
  const UniverseCoordinates moored_coords{12.0, 34.0};
  ship.set_coordinates(moored_coords);
  auto landed_carrier = ShipFactory::create_from_template(
      ShipType::STYPE_CARRIER, Recipient{player_t{2}, Race::leader_id});
  landed_carrier->set_number(carrier_no);
  landed_carrier->set_coordinates({99.0, 88.0});
  landed_carrier->place_on_planet(home_planet, Coordinates{1, 2});
  test::expect_throws<std::logic_error>([&] { ship.enter_deep_space(); });
  test::expect_throws<std::logic_error>([&] { ship.enter_star_orbit(); });
  test::expect_throws<std::logic_error>(
      [&] { ship.enter_star_orbit(home_planet.star()); });
  test::expect_throws<std::logic_error>(
      [&] { ship.enter_planet_orbit(home_planet.planet()); });
  test::expect_throws<std::logic_error>([&] {
    ship.enter_planet_orbit(PlanetId{home_planet.star(), home_planet.planet()});
  });
  test::expect_throws<std::logic_error>(
      [&] { ship.land_on_planet(Coordinates{0, 0}); });
  test::expect_throws<std::logic_error>(
      [&] { ship.place_on_planet(home_planet, Coordinates{0, 0}); });
  test::expect_throws<std::logic_error>(
      [&] { ship.land_on_planet(*landed_carrier); });
  test::expect_throws<std::logic_error>(
      [&] { ship.dock_into_carrier(carrier_no); });
  test::expect_throws<std::logic_error>(
      [&] { ship.dock_into_carrier(*landed_carrier); });
  test::expect_throws<std::logic_error>(
      [&] { ship.undock_into_frame(DeepSpace{}); });
  test::expect_throws<std::logic_error>(
      [&] { ship.launch_to_orbit(ScopeLevel::LEVEL_UNIV); });
  test::expect_throws<std::logic_error>(
      [&] { ship.launch_from_carrier_to_orbit(*landed_carrier); });
  test::expect_throws<std::logic_error>(
      [&] { ship.set_star_destination(home_planet.star()); });
  test::expect_throws<std::logic_error>([&] {
    ship.set_planet_destination(
        PlanetId{home_planet.star(), home_planet.planet()});
  });
  test::expect_throws<std::logic_error>(
      [&] { ship.set_ship_destination(carrier_no); });
  ship.clear_destination();
  ship.set_destination(NoDestination{});
  test::expect_true(ship.location() == moored_loc);
  test::expect_eq(ship.coordinates(), moored_coords);

  // unmoor_together rejects self, zero/duplicate IDs, non-moored, and
  // non-reciprocal or mismatched-frame pairs without mutating either ship.
  auto unnumbered = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  auto dup_id = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  dup_id->set_number(ship.number());
  test::expect_throws<std::logic_error>([&] { ship.unmoor_together(ship); });
  test::expect_throws<std::invalid_argument>(
      [&] { ship.unmoor_together(*unnumbered); });
  test::expect_throws<std::invalid_argument>(
      [&] { unnumbered->unmoor_together(ship); });
  test::expect_throws<std::logic_error>([&] { ship.unmoor_together(*dup_id); });
  test::expect_throws<std::logic_error>(
      [&] { ship.unmoor_together(*landed_carrier); });
  test::expect_throws<std::logic_error>(
      [&] { landed_carrier->unmoor_together(ship); });
  ship_struct wrong_partner_raw = ShipPersistence::to_struct(partner);
  wrong_partner_raw.location =
      Moored{OrbitingPlanet{home_planet}, shipnum_t{123}};
  auto wrong_partner =
      ShipPersistence::from_struct(std::move(wrong_partner_raw));
  test::expect_throws<std::logic_error>(
      [&] { ship.unmoor_together(*wrong_partner); });
  test::expect_throws<std::logic_error>(
      [&] { wrong_partner->unmoor_together(ship); });
  ship_struct wrong_frame_raw = ShipPersistence::to_struct(partner);
  wrong_frame_raw.location = Moored{DeepSpace{}, ship.number()};
  auto wrong_frame = ShipPersistence::from_struct(std::move(wrong_frame_raw));
  test::expect_throws<std::logic_error>(
      [&] { ship.unmoor_together(*wrong_frame); });
  test::expect_true(ship.location() == moored_loc);
  test::expect_eq(partner.moored_ship_id(), ship.number());

  // SimulatedShip can release its detached mooring without a partner reference.
  SimulatedShip sim_moored{ship};
  sim_moored.release_simulated_mooring();
  test::expect_true(sim_moored.location() ==
                    ShipLocation{Spaceborne{OrbitingPlanet{home_planet}}});
  test::expect_throws<std::logic_error>(
      [&] { sim_moored.release_simulated_mooring(); });

  // Symmetrically unmoor the pair back to their shared orbital frame.
  ship.unmoor_together(partner);
  test::expect_true(std::holds_alternative<Spaceborne>(ship.location()));
  test::expect_false(std::holds_alternative<Landed>(ship.location()));
  test::expect_true(ship.location() ==
                    ShipLocation{Spaceborne{OrbitingPlanet{home_planet}}});
  test::expect_true(partner.location() ==
                    ShipLocation{Spaceborne{OrbitingPlanet{home_planet}}});
  test::expect_eq(ship.orbited_planet_id(), home_planet);
  test::expect_false(ship.docked_host_id().has_value());
  test::expect_true(ship.destination() == ShipDestination{NoDestination{}});
  test::expect_false(ship.moored_ship_id().has_value());

  // Invalid spatial transitions fail fast before mutating Ship::location()
  test::expect_true(std::holds_alternative<Spaceborne>(ship.location()));
  test::expect_true(ship.location() ==
                    ShipLocation{Spaceborne{OrbitingPlanet{home_planet}}});
  test::expect_throws<std::invalid_argument>([&] {
    ship.place_on_planet(PlanetId{starnum_t{0}, home_planet.planet()},
                         Coordinates{0, 0});
  });
  test::expect_throws<std::invalid_argument>(
      [&] { ship.enter_star_orbit(starnum_t{0}); });
  test::expect_throws<std::invalid_argument>(
      [&] { ship.dock_into_carrier(shipnum_t{0}); });
  test::expect_throws<std::invalid_argument>(
      [&] { ship.launch_to_orbit(ScopeLevel::LEVEL_SHIP); });
  test::expect_throws<std::invalid_argument>(
      [&] { ship.launch_to_orbit(static_cast<ScopeLevel>(99)); });
  test::expect_true(ship.location() ==
                    ShipLocation{Spaceborne{OrbitingPlanet{home_planet}}});

  // Preconditions requiring an enclosing star/planet or unberthed state
  ship.enter_deep_space();
  test::expect_true(ship.location() == ShipLocation{Spaceborne{DeepSpace{}}});
  test::expect_throws<std::logic_error>([&] { ship.enter_star_orbit(); });
  test::expect_throws<std::logic_error>(
      [&] { ship.land_on_planet(Coordinates{0, 0}); });
  test::expect_throws<std::logic_error>(
      [&] { ship.launch_to_orbit(ScopeLevel::LEVEL_STAR); });
  test::expect_throws<std::logic_error>(
      [&] { ship.launch_to_orbit(ScopeLevel::LEVEL_PLAN); });
  auto deep_carrier = ShipFactory::create_from_template(
      ShipType::STYPE_CARRIER, Recipient{player_t{2}, Race::leader_id});
  test::expect_throws<std::logic_error>(
      [&] { ship.land_on_planet(*deep_carrier); });

  ship.set_land_coords(Coordinates{9, 9});
  ship.place_on_planet(home_planet, Coordinates{4, 5});
  test::expect_true(
      ship.location() ==
      ShipLocation{Landed{.planet = home_planet, .sector = Coordinates{4, 5}}});
  test::expect_throws<std::logic_error>([&] { ship.moor_together(partner); });
  ship.dock_into_carrier(carrier_no);
  test::expect_true(ship.location() == ShipLocation{Berthed{carrier_no}});
  test::expect_throws<std::logic_error>([&] { ship.moor_together(partner); });
  test::expect_throws<std::logic_error>([&] { partner.moor_together(ship); });

  // ShipPersistence round-trips all four ShipLocation alternatives
  const auto check_round_trip = [&](const ShipLocation& expected) {
    test::expect_true(ship.location() == expected);
    const auto reloaded =
        ShipPersistence::from_struct(ShipPersistence::to_struct(ship));
    test::expect_true(reloaded->location() == expected);
  };
  check_round_trip(Berthed{carrier_no});
  ship.enter_deep_space();
  check_round_trip(Spaceborne{DeepSpace{}});
  test::expect_throws<std::logic_error>([&] { ship.moor_together(ship); });
  test::expect_throws<std::logic_error>([&] { ship.moor_together(partner); });
  test::expect_throws<std::invalid_argument>(
      [&] { ship.moor_together(*deep_carrier); });
  test::expect_throws<std::invalid_argument>(
      [&] { deep_carrier->moor_together(ship); });
  []<typename S = Ship, typename SS = ship_struct> {
    static_assert(!requires(const SS& s) { s.destination; });
    static_assert(!requires(const SS& s) { s.navigate; });
    static_assert(!requires(S& a, shipnum_t id) { a.dock_with_ship(id); });
    static_assert(!requires(S& a) { a.undock_from_ship(); });
    static_assert(!requires(S& a) { a.detach_simulated_mooring(); });
    static_assert(!requires(S& a) { a.release_simulated_mooring(); });
    static_assert(!requires(S& a) { a.land_on_planet(); });
    static_assert(
        !requires(S& a) { a.land_on_planet(starnum_t{1}, planetnum_t{1}); });
    static_assert(!requires(S& a) {
      a.land_on_planet(starnum_t{1}, planetnum_t{1}, Coordinates{0, 0});
    });
    static_assert(!requires(S& a, S& b) { a.dock_with_ship(b); });
    static_assert(!requires(S& a, OrbitalFrame f, shipnum_t id) {
      a.dock_with_ship(f, id);
    });
    static_assert(!requires(const S& a) { a.dock_state(); });
    static_assert(!requires(const S& a) { a.whatorbits(); });
    static_assert(
        !requires(S& a, const S& b) { a.sync_followed_ship_orbit(b); });
    static_assert(!requires(S& a, OrbitalFrame f, UniverseCoordinates c,
                            Coordinates s) { a.sync_carrier_orbit(f, c, s); });
    static_assert(!requires(const S& a) { a.whatdest(); });
    static_assert(!requires(const S& a) { a.destshipno(); });
    static_assert(!requires(const S& a) { a.deststar(); });
    static_assert(!requires(const S& a) { a.destpnum(); });
    static_assert(!requires(const S& a) { a.destination_star(); });
    static_assert(!requires(const S& a) { a.destination_planet(); });
    static_assert(!requires(S& a) {
      a.set_destination(ScopeLevel::LEVEL_STAR, starnum_t{1}, planetnum_t{0});
    });
    static_assert(!requires(S& a) {
      a.set_destination(ScopeLevel::LEVEL_SHIP, starnum_t{0}, planetnum_t{0},
                        std::optional<shipnum_t>{1});
    });
  }();
  []<typename R = ship_struct> {
    static_assert(!requires(const R& r) { r.whatorbits; });
    static_assert(!requires(const R& r) { r.whatdest; });
    static_assert(!requires(const R& r) { r.deststar; });
    static_assert(!requires(const R& r) { r.destpnum; });
    static_assert(!requires(const R& r) { r.destshipno; });
    static_assert(!requires(const R& r) { r.dock_state; });
    static_assert(!requires(const R& r) { r.storbits; });
    static_assert(!requires(const R& r) { r.pnumorbits; });
  }();
  []<typename S = Ship> {
    static_assert(!requires(const S& s) { s.storbits(); });
    static_assert(!requires(const S& s) { s.pnumorbits(); });
    static_assert(!requires(S& s) { s.set_owner(player_t{2}); });
  }();
  static_assert(noexcept(ship.commander()));
  static_assert(std::same_as<decltype(LaunchShipResult::observers),
                             std::vector<Recipient>>);
  static_assert(std::same_as<decltype(LandShipResult::observers),
                             std::vector<Recipient>>);
  static_assert(std::same_as<decltype(WalkResult::move_observers),
                             std::vector<Recipient>>);
  {
    auto cmd_ship = ShipFactory::create_from_template(
        ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
    test::expect_eq(cmd_ship->commander(),
                    (Recipient{player_t{2}, Race::leader_id}));
    test::expect_true(cmd_ship->set_governor(governor_t{4}));
    test::expect_eq(cmd_ship->commander(),
                    (Recipient{player_t{2}, governor_t{4}}));
    cmd_ship->set_commander(Recipient{player_t{3}, governor_t{4}});
    test::expect_eq(cmd_ship->commander(),
                    (Recipient{player_t{3}, governor_t{4}}));
    test::expect_true(cmd_ship->is_owned_by(player_t{3}));
    test::expect_false(cmd_ship->is_owned_by(player_t{2}));
    test::expect_false(cmd_ship->is_owned_by(player_t{0}));

    auto peer_ship = ShipFactory::create_from_template(
        ShipType::STYPE_SHUTTLE, Recipient{player_t{3}, Race::leader_id});
    auto other_ship = ShipFactory::create_from_template(
        ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
    auto unowned_a = ShipFactory::create_autonomous(ShipType::OTYPE_VN);
    auto unowned_b = ShipFactory::create_autonomous(ShipType::OTYPE_BERS);
    test::expect_eq(unowned_a->owner(), std::nullopt);
    test::expect_eq(unowned_a->commander(), std::nullopt);
    test::expect_eq(cmd_ship->require_owner("test_op"),
                    test::require_value(cmd_ship->owner()));
    test::expect_eq(cmd_ship->require_commander("test_op"),
                    test::require_value(cmd_ship->commander()));
    test::expect_throws<std::logic_error>(
        [&]() { (void)unowned_a->require_owner("test_op"); });
    test::expect_throws<std::logic_error>(
        [&]() { (void)unowned_a->require_commander("test_op"); });
    test::expect_throws<std::logic_error>(
        [&]() { (void)unowned_a->set_governor(governor_t{2}); });
    test::expect_throws<std::invalid_argument>([]() {
      (void)ShipFactory::create_autonomous(ShipType::STYPE_CRUISER);
    });
    test::expect_eq(std::format("{}", *unowned_a),
                    "v0 V.Neumann Machine [auto]");
    unowned_a->set_name("");
    test::expect_eq(std::format("{}", *unowned_a), "v0 [auto]");
    test::expect_true(same_owner(*cmd_ship, *peer_ship));
    test::expect_false(same_owner(*cmd_ship, *other_ship));
    test::expect_false(same_owner(*cmd_ship, *unowned_a));
    test::expect_false(same_owner(*unowned_a, *unowned_b));
    test::expect_false(unowned_a->is_owned_by(player_t{0}));

    static_assert(is_autonomous_ship_type(ShipType::OTYPE_VN));
    static_assert(is_autonomous_ship_type(ShipType::OTYPE_BERS));
    static_assert(!is_autonomous_ship_type(ShipType::STYPE_CRUISER));
    static_assert(!is_autonomous_ship_type(ShipType::STYPE_POD));
    static_assert(!is_autonomous_ship_type(ShipType::OTYPE_BERSCTLC));
  }
  deep_carrier->set_number(ship.number());
  test::expect_throws<std::logic_error>(
      [&] { ship.moor_together(*deep_carrier); });
  ship.enter_star_orbit(home_planet.star());
  check_round_trip(Spaceborne{InStar{home_planet.star()}});
  partner.enter_star_orbit(home_planet.star());
  ship.moor_together(partner);
  test::expect_throws<std::logic_error>([&] { ship.moor_together(partner); });
  check_round_trip(Moored{InStar{home_planet.star()}, other_ship_no});
  ship.unmoor_together(partner);
  ship.place_on_planet(home_planet, Coordinates{4, 5});
  check_round_trip(Landed{.planet = home_planet, .sector = Coordinates{4, 5}});
  ship.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
  check_round_trip(Spaceborne{OrbitingPlanet{home_planet}});
  ship.set_star_destination(starnum_t{2});
  check_round_trip(Spaceborne{.frame = OrbitingPlanet{home_planet},
                              .order = StarDestination{starnum_t{2}}});
  test::expect_true(ship.set_navigation_course(bearing_t{90}, 3));
  check_round_trip(Spaceborne{
      .frame = OrbitingPlanet{home_planet},
      .order = NavigateCourse{.bearing = bearing_t{90}, .turns = 3}});
  ship.clear_navigation();

  // Verify overloaded visitor helper across all ShipLocation alternatives
  const int visited = std::visit(overloaded{
                                     [](const Spaceborne&) { return 1; },
                                     [](const Moored&) { return 2; },
                                     [](const Landed&) { return 3; },
                                     [](const Berthed&) { return 4; },
                                 },
                                 ship.location());
  test::expect_eq(visited, 1);
  static_assert(!std::default_initializable<OrbitingPlanet>);
  static_assert(!std::default_initializable<Landed>);
  static_assert(!std::default_initializable<PlanetDestination>);

  // ShipDestination helpers, validation, and ship_struct round-trip
  const auto check_dest_round_trip = [&](const ShipDestination& expected) {
    test::expect_true(ship.destination() == expected);
    const ship_struct raw = ShipPersistence::to_struct(ship);
    const auto reloaded = ShipPersistence::from_struct(raw);
    test::expect_true(reloaded->destination() == expected);
  };
  test::expect_eq(destination_scope(NoDestination{}), ScopeLevel::LEVEL_UNIV);
  test::expect_eq(destination_scope(StarDestination{starnum_t{2}}),
                  ScopeLevel::LEVEL_STAR);
  test::expect_eq(destination_scope(PlanetDestination{home_planet}),
                  ScopeLevel::LEVEL_PLAN);
  test::expect_eq(destination_scope(ShipTarget{other_ship_no}),
                  ScopeLevel::LEVEL_SHIP);
  test::expect_eq(destination_star(NoDestination{}), std::nullopt);
  test::expect_eq(destination_star(StarDestination{starnum_t{2}}),
                  std::optional<starnum_t>{2});
  test::expect_eq(destination_star(PlanetDestination{home_planet}),
                  std::optional<starnum_t>{home_planet.star()});
  test::expect_eq(destination_star(ShipTarget{other_ship_no}), std::nullopt);
  test::expect_eq(destination_planet(NoDestination{}), std::nullopt);
  test::expect_eq(destination_planet(PlanetDestination{home_planet}),
                  std::optional<PlanetId>{home_planet});
  test::expect_eq(destination_ship(NoDestination{}), std::nullopt);
  test::expect_eq(destination_ship(ShipTarget{other_ship_no}),
                  std::optional<shipnum_t>{other_ship_no});

  ship.install_hyperdrive();
  ship.set_destination(StarDestination{starnum_t{2}});
  check_dest_round_trip(StarDestination{starnum_t{2}});
  test::expect_true(ship.engage_hyperdrive());
  ship.set_destination(PlanetDestination{home_planet});
  check_dest_round_trip(PlanetDestination{home_planet});
  test::expect_true(ship.hyper_drive().on);
  ship.set_destination(ShipTarget{other_ship_no});
  check_dest_round_trip(ShipTarget{other_ship_no});
  test::expect_false(ship.hyper_drive().on);
  ship.set_destination(StarDestination{starnum_t{2}});
  test::expect_true(ship.engage_hyperdrive());
  ship.set_destination(NoDestination{});
  check_dest_round_trip(NoDestination{});
  test::expect_false(ship.hyper_drive().on);

  // Invalid target IDs throw before unmooring a moored ship
  ship.enter_star_orbit(home_planet.star());
  partner.enter_star_orbit(home_planet.star());
  ship.moor_together(partner);
  test::expect_true(ship.destination() == ShipDestination{NoDestination{}});
  test::expect_throws<std::invalid_argument>(
      [&] { ship.set_star_destination(starnum_t{0}); });
  test::expect_throws<std::invalid_argument>([&] {
    ship.set_planet_destination(PlanetId{starnum_t{0}, planetnum_t{1}});
  });
  test::expect_throws<std::invalid_argument>([&] {
    ship.set_planet_destination(PlanetId{starnum_t{1}, planetnum_t{0}});
  });
  test::expect_throws<std::invalid_argument>(
      [&] { ship.set_ship_destination(shipnum_t{0}); });
  test::expect_true(std::holds_alternative<Moored>(ship.location()));
  ship.unmoor_together(partner);

  // Landed and Berthed ships carry NoDestination, keep clear_destination() /
  // NoDestination as no-ops, and reject non-empty destination writes.
  ship.place_on_planet(home_planet, Coordinates{4, 5});
  check_dest_round_trip(NoDestination{});
  test::expect_throws<std::logic_error>(
      [&] { ship.set_star_destination(starnum_t{2}); });
  ship.clear_destination();
  ship.set_destination(NoDestination{});
  test::expect_true(std::holds_alternative<Landed>(ship.location()));
  test::expect_true(ship.destination() == ShipDestination{NoDestination{}});
  test::expect_false(ship.has_destination());
  test::expect_false(ship.has_celestial_destination());
  partner.set_star_destination(starnum_t{3});
  ship.dock_into_carrier(partner);
  test::expect_throws<std::logic_error>([&] {
    ship.set_planet_destination(
        PlanetId{home_planet.star(), home_planet.planet()});
  });
  ship.clear_destination();
  ship.set_destination(NoDestination{});
  check_dest_round_trip(NoDestination{});
  test::expect_false(ship.has_destination());
  test::expect_false(ship.has_celestial_destination());
  const ship_struct berthed_raw = ShipPersistence::to_struct(ship);
  test::expect_true(std::holds_alternative<Berthed>(berthed_raw.location));
}

void test_carrier_craft_loading_and_unloading() {
  std::println(std::cout,
               "Testing Carrier craft loading and unloading encapsulation...");
  auto carrier_ptr = TestShipBuilder(ShipType::STYPE_CARRIER)
                         .owned_by(2)
                         .with_hangar(0)
                         .with_max_hangar(100)
                         .build_in_memory();
  Ship& carrier = *carrier_ptr;
  const double carrier_base = carrier.mass();

  auto child_ptr = TestShipBuilder(ShipType::STYPE_FIGHTER)
                       .owned_by(2)
                       .with_size(10)
                       .build_in_memory();
  Ship& child = *child_ptr;
  const double child_mass = child.mass();

  // Load craft into carrier
  carrier.load_docked_craft(child);
  test::expect_eq(carrier.hangar(), 10);
  expect_near(carrier.mass(), carrier_base + child_mass);

  // Load second craft using size & mass directly
  carrier.load_docked_craft(15, 75.0);
  test::expect_eq(carrier.hangar(), 25);
  expect_near(carrier.mass(), carrier_base + child_mass + 75.0);

  // Unload second craft
  carrier.unload_docked_craft(15, 75.0);
  test::expect_eq(carrier.hangar(), 10);
  expect_near(carrier.mass(), carrier_base + child_mass);

  // Unload child craft
  carrier.unload_docked_craft(child);
  test::expect_eq(carrier.hangar(), 0);
  expect_near(carrier.mass(), carrier_base);

  // Underflow safety: unloading more mass than carried clamps cleanly to
  // local_mass()
  carrier.unload_docked_craft(20, carrier.mass() + 100.0);
  test::expect_eq(carrier.hangar(), 0);
  expect_near(carrier.mass(), carrier_base);
}

void test_ship_cargo_transfer() {
  std::println(std::cout, "Testing Ship::transfer_cargo_to()...");

  // Test char_to_ship_cargo and char_to_commod_type mapping
  test::expect_eq(char_to_ship_cargo('r'), ShipCargoType::Resource);
  test::expect_eq(char_to_ship_cargo('d'), ShipCargoType::Destruct);
  test::expect_eq(char_to_ship_cargo('f'), ShipCargoType::Fuel);
  test::expect_eq(char_to_ship_cargo('x'), ShipCargoType::Crystal);
  test::expect_eq(char_to_ship_cargo('&'), std::nullopt);
  test::expect_eq(char_to_ship_cargo('c'), ShipCargoType::Crew);
  test::expect_eq(char_to_ship_cargo('m'), ShipCargoType::Troops);
  test::expect_eq(char_to_ship_cargo('z'), std::nullopt);

  test::expect_eq(char_to_commod_type('r'), CommodType::RESOURCE);
  test::expect_eq(char_to_commod_type('d'), CommodType::DESTRUCT);
  test::expect_eq(char_to_commod_type('f'), CommodType::FUEL);
  test::expect_eq(char_to_commod_type('x'), CommodType::CRYSTAL);
  test::expect_eq(char_to_commod_type('&'), std::nullopt);
  test::expect_eq(char_to_commod_type('c'), std::nullopt);
  test::expect_eq(char_to_commod_type('z'), std::nullopt);

  // Set up source and destination ships
  auto src_ptr = TestShipBuilder(ShipType::STYPE_CARGO)
                     .owned_by(2)
                     .with_max_crew(100)
                     .with_crew(50, 20)
                     .with_max_resource(500)
                     .with_resource(200)
                     .with_max_destruct(200)
                     .with_destruct(80)
                     .with_max_fuel(300.0)
                     .with_fuel(150.0)
                     .with_crystals(30)
                     .build_in_memory();
  Ship& src = *src_ptr;

  auto dst_ptr = TestShipBuilder(ShipType::STYPE_CARGO)
                     .owned_by(2)
                     .with_max_crew(100)
                     .with_crew(10, 5)
                     .with_max_resource(500)
                     .with_resource(100)
                     .with_max_destruct(200)
                     .with_destruct(20)
                     .with_max_fuel(300.0)
                     .with_fuel(50.0)
                     .with_crystals(10)
                     .build_in_memory();
  Ship& dst = *dst_ptr;

  const double initial_aggregate_mass = src.mass() + dst.mass();

  // 1. Transfer Resource
  auto transferred = src.transfer_cargo_to(dst, ShipCargoType::Resource, 50);
  test::expect_eq(transferred, 50);
  test::expect_eq(src.resource(), 150);
  test::expect_eq(dst.resource(), 150);
  expect_near(src.mass() + dst.mass(), initial_aggregate_mass);

  // 2. Transfer Destruct
  transferred = src.transfer_cargo_to(dst, ShipCargoType::Destruct, 30);
  test::expect_eq(transferred, 30);
  test::expect_eq(src.destruct(), 50);
  test::expect_eq(dst.destruct(), 50);
  expect_near(src.mass() + dst.mass(), initial_aggregate_mass);

  // 3. Transfer Fuel
  transferred = src.transfer_cargo_to(dst, ShipCargoType::Fuel, 40);
  test::expect_eq(transferred, 40);
  expect_near(src.fuel(), 110.0);
  expect_near(dst.fuel(), 90.0);
  expect_near(src.mass() + dst.mass(), initial_aggregate_mass);

  // 4. Transfer Crystal
  transferred = src.transfer_cargo_to(dst, ShipCargoType::Crystal, 5);
  test::expect_eq(transferred, 5);
  test::expect_eq(src.crystals(), 25);
  test::expect_eq(dst.crystals(), 15);
  expect_near(src.mass() + dst.mass(), initial_aggregate_mass);

  // 5. Transfer Crew
  transferred = src.transfer_cargo_to(dst, ShipCargoType::Crew, 15, 2.0);
  test::expect_eq(transferred, 15);
  test::expect_eq(src.popn(), 35);
  test::expect_eq(dst.popn(), 25);
  expect_near(src.mass() + dst.mass(), initial_aggregate_mass);

  // 6. Transfer Troops
  transferred = src.transfer_cargo_to(dst, ShipCargoType::Troops, 10, 2.0);
  test::expect_eq(transferred, 10);
  test::expect_eq(src.troops(), 10);
  test::expect_eq(dst.troops(), 15);
  expect_near(src.mass() + dst.mass(), initial_aggregate_mass);

  // 7. Capacity clamping: destination capacity limit
  // dst has max_resource=500, currently 150 -> capacity is 350
  // src has resource=150 -> transfer request of 200 should be clamped to 150
  transferred = src.transfer_cargo_to(dst, ShipCargoType::Resource, 200);
  test::expect_eq(transferred, 150);
  test::expect_eq(src.resource(), 0);
  test::expect_eq(dst.resource(), 300);

  // 8. Source exhaustion: transferring when source has 0 returns 0
  transferred = src.transfer_cargo_to(dst, ShipCargoType::Resource, 50);
  test::expect_eq(transferred, 0);

  // 9. Negative or zero amount returns 0
  transferred = dst.transfer_cargo_to(src, ShipCargoType::Resource, 0);
  test::expect_eq(transferred, 0);
  transferred = dst.transfer_cargo_to(src, ShipCargoType::Resource, -10);
  test::expect_eq(transferred, 0);

  // 10. Destination capacity clamping
  dst.consume_resource(dst.resource());  // reset dst to 0
  dst.add_resource(480);                 // dst has 480 / 500 (20 remaining)
  src.add_resource(50);                  // src has 50
  transferred = src.transfer_cargo_to(dst, ShipCargoType::Resource, 50);
  test::expect_eq(transferred, 20);
  test::expect_eq(src.resource(), 30);
  test::expect_eq(dst.resource(), 500);
}

void test_ship_moor_together_and_commandability() {
  std::println(
      std::cout,
      "Testing Ship::moor_together() and commandability predicates...");
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t owner = races.empire;
  const player_t foreign = races.newcomer;
  ctx.em.mutate_race(owner, [](Race& r) {
    r.appoint_governor(2);
    r.appoint_governor(3);
  });

  shipnum_t s1_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                        .owned_by(owner, 2)
                        .in_star_orbit(1)
                        .build();
  shipnum_t s2_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                        .owned_by(owner, 1)
                        .in_star_orbit(1)
                        .build();

  // Symmetric mooring via moor_together
  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    ctx.em.mutate_ship(s2_id, [&](Ship& s2) { s1.moor_together(s2); });
  });

  const auto* s1_peek = ctx.em.peek_ship(s1_id);
  const auto* s2_peek = ctx.em.peek_ship(s2_id);
  test::expect_true(std::holds_alternative<Moored>(s1_peek->location()));
  test::expect_true(std::holds_alternative<Moored>(s2_peek->location()));
  test::expect_eq(s1_peek->moored_ship_id(), s2_id);
  test::expect_eq(s2_peek->moored_ship_id(), s1_id);

  // Authorization checks: leader (governor 1) or matching governor (2)
  test::expect_true(s1_peek->is_authorized_for(1));
  test::expect_true(s1_peek->is_authorized_for(2));
  test::expect_false(s1_peek->is_authorized_for(3));

  // Commandability checks
  test::expect_true(s1_peek->is_commandable_by(owner, 1));
  test::expect_true(s1_peek->is_commandable_by(owner, 2));
  test::expect_false(s1_peek->is_commandable_by(foreign, 1));
  test::expect_false(s1_peek->is_commandable_by(owner, 3));

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, owner, governor_t{2});
  ctx.setup_game_obj(g, owner, 2);
  test::expect_true(g.check_commandable(*s1_peek));

  // Unauthorized governor (3) fails check_commandable and receives diagnostic
  // in g.out (not a rolled-back telegram)
  ctx.setup_game_obj(g, owner, 3);
  g.out.str("");
  test::expect_false(g.check_commandable(*s1_peek));
  test::expect_contains(g.out.str(), "You don't own ship #");
  test::expect_true(ctx.em.get_telegrams(owner, 3).empty());

  // Wrong player fails check_commandable and receives diagnostic in g.out
  ctx.setup_game_obj(g, foreign, 1);
  g.out.str("");
  test::expect_false(g.check_commandable(*s1_peek));
  test::expect_contains(g.out.str(), "You don't own ship #");
  test::expect_true(ctx.em.get_telegrams(foreign, 1).empty());

  // Irradiated inactive ship fails check_commandable
  ctx.em.mutate_ship(s1_id, [](Ship& s1) {
    s1.set_active(false);
    s1.apply_radiation(100);
  });
  ctx.setup_game_obj(g, owner, 1);
  g.out.str("");
  test::expect_false(g.check_commandable(*ctx.em.peek_ship(s1_id)));
  test::expect_true(g.out.str().find("irradiated") != std::string::npos);

  // Destroyed ship fails check_commandable
  auto dead_s1 = TestShipBuilder(ShipType::STYPE_CRUISER)
                     .numbered(s1_id)
                     .owned_by(owner)
                     .with_alive(false)
                     .build_in_memory();
  g.out.str("");
  test::expect_false(g.check_commandable(*dead_s1));
  test::expect_true(g.out.str().find("destroyed") != std::string::npos);
}

void test_mirror_aim_and_formatting_helpers() {
  std::println(std::cout,
               "Testing SpaceMirrorShip aim_direction and location helpers...");
  TestContext ctx;
  ctx.with_galaxy();
  ctx.em.create_race(make_test_race({.player = 2}));

  const auto mirror_id = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                             .owned_by(2)
                             .named("SolarMirror")
                             .in_star_orbit(1)
                             .build();
  const auto target_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                                  .owned_by(2)
                                  .named("TargetCraft")
                                  .in_planet_orbit(1, 1)
                                  .build();
  const auto child_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                 .owned_by(2)
                                 .named("Parasite")
                                 .build();
  ctx.em.mutate_ship(child_ship_id, [&](Ship& child) {
    child.dock_into_carrier(target_ship_id);
  });

  // Verify std::formatter<Ship> inserts a space before non-empty ship names
  // and omits the extra space when unnamed
  test::expect_eq(std::format("{}", *ctx.em.peek_ship(mirror_id)),
                  std::format("M{} SolarMirror [2]", mirror_id));
  auto named_green = TestShipBuilder(ShipType::OTYPE_GREEN)
                         .numbered(15)
                         .owned_by(2, 1)
                         .named("Greenhouse Gases")
                         .build_in_memory();
  test::expect_eq(std::format("{}", *named_green), "h15 Greenhouse Gases [2]");
  auto unnamed_green = TestShipBuilder(ShipType::OTYPE_GREEN)
                           .numbered(16)
                           .owned_by(2, 1)
                           .named("")
                           .build_in_memory();
  test::expect_eq(std::format("{}", *unnamed_green), "h16 [2]");

  // Test location display helpers across all ScopeLevels
  test::expect_contains(dispshiploc_brief(ctx.em, *ctx.em.peek_ship(mirror_id)),
                        "/Sol");
  test::expect_eq(dispshiploc(ctx.em, *ctx.em.peek_ship(mirror_id)), "/Sol");
  test::expect_eq(prin_ship_orbits(ctx.em, *ctx.em.peek_ship(mirror_id)),
                  "/Sol");

  test::expect_contains(
      dispshiploc_brief(ctx.em, *ctx.em.peek_ship(target_ship_id)),
      "/Sol/Eart");
  test::expect_eq(dispshiploc(ctx.em, *ctx.em.peek_ship(target_ship_id)),
                  "/Sol/Earth");
  test::expect_eq(prin_ship_orbits(ctx.em, *ctx.em.peek_ship(target_ship_id)),
                  "/Sol/Earth");
  test::expect_eq(prin_ship_orbits(ctx.em, *ctx.em.peek_ship(child_ship_id)),
                  "/Sol/Earth");
  test::expect_eq(dispshiploc_brief(ctx.em, *ctx.em.peek_ship(child_ship_id)),
                  std::format("#{}", target_ship_id));
  test::expect_eq(dispshiploc(ctx.em, *ctx.em.peek_ship(child_ship_id)),
                  std::format("#{}", target_ship_id));

  ctx.em.mutate_ship(mirror_id, [](Ship& m) {
    m.enter_deep_space();
    m.set_coordinates({0.0, 0.0});
    m.set_star_destination(2);
  });
  test::expect_eq(dispshiploc_brief(ctx.em, *ctx.em.peek_ship(mirror_id)), "/");
  test::expect_eq(dispshiploc(ctx.em, *ctx.em.peek_ship(mirror_id)), "/");
  test::expect_contains(prin_ship_orbits(ctx.em, *ctx.em.peek_ship(mirror_id)),
                        "/(");
  test::expect_eq(format_ship_dest(ctx.em, *ctx.em.peek_ship(mirror_id)),
                  "/Vega");

  // Test SpaceMirrorShip::aim_direction and EntityManager mirror resolution
  // across octants
  ctx.em.mutate_ship(mirror_id, [&](Ship& m) {
    auto* mirror = m.as<SpaceMirrorShip>();
    test::expect_ne(mirror, nullptr);

    // Unaimed (LEVEL_UNIV)
    mirror->clear_aim();
    test::expect_eq(mirror->aimed_level(), ScopeLevel::LEVEL_UNIV);
    test::expect_eq(mirror->aimed_star(), std::nullopt);
    test::expect_eq(mirror->aimed_planet(), std::nullopt);
    test::expect_eq(mirror->aimed_ship(), std::nullopt);
    test::expect_false(
        ctx.em.resolve_mirror_target_coordinates(*mirror).has_value());
    test::expect_eq(ctx.em.resolve_mirror_aim_direction(*mirror),
                    compass_octant_t{0});

    // Aimed at star 1 and planet (1,1)
    mirror->aim_at_star(1);
    test::expect_eq(mirror->aimed_level(), ScopeLevel::LEVEL_STAR);
    test::expect_eq(mirror->aimed_star(), starnum_t{1});
    test::expect_eq(mirror->aimed_planet(), std::nullopt);
    test::expect_eq(mirror->aimed_ship(), std::nullopt);
    test::expect_true(
        ctx.em.resolve_mirror_target_coordinates(*mirror).has_value());
    mirror->aim_at_planet(PlanetId{1, 1});
    test::expect_eq(mirror->aimed_level(), ScopeLevel::LEVEL_PLAN);
    test::expect_eq(mirror->aimed_star(), starnum_t{1});
    test::expect_eq(mirror->aimed_planet(), planetnum_t{1});
    test::expect_eq(mirror->aimed_ship(), std::nullopt);
    test::expect_true(
        ctx.em.resolve_mirror_target_coordinates(*mirror).has_value());

    // Aimed at target_ship_id across all 8 compass headings and axes
    mirror->aim_at_ship(target_ship_id);
    test::expect_eq(mirror->aimed_level(), ScopeLevel::LEVEL_SHIP);
    test::expect_eq(mirror->aimed_star(), std::nullopt);
    test::expect_eq(mirror->aimed_planet(), std::nullopt);
    test::expect_eq(mirror->aimed_ship(), target_ship_id);
    const auto check_heading = [&](double tx, double ty) {
      ctx.em.mutate_ship(target_ship_id, [&](Ship& t) {
        t.set_coordinates(UniverseCoordinates{tx, ty});
      });
      return ctx.em.resolve_mirror_aim_direction(*mirror);
    };

    static_assert(
        std::same_as<decltype(check_heading(0.0, 0.0)), compass_octant_t>);
    test::expect_eq(check_heading(0.0, 0.0), 0);    // Coincident zero vector
    test::expect_eq(check_heading(0.0, -10.0), 0);  // North (xt == x, yt < y)
    test::expect_eq(check_heading(0.0, 10.0), 4);   // South (xt == x, yt > y)
    test::expect_eq(check_heading(10.0, 0.0), 2);   // East  (yt == y, xt > x)
    test::expect_eq(check_heading(-10.0, 0.0), 6);  // West  (yt == y, xt < x)
    test::expect_eq(check_heading(1.0, 10.0), 4);   // Positive dy, steep +x
    test::expect_eq(check_heading(-1.0, 10.0), 4);  // Positive dy, steep -x
    test::expect_eq(check_heading(10.0, 10.0), 3);  // SE (slope = 1.0)
    test::expect_eq(check_heading(10.0, 1.0), 2);   // E-SE (0 < slope < 0.414)
    test::expect_eq(check_heading(-10.0, 1.0),
                    6);  // W-SW (-0.414 < slope < 0)
    test::expect_eq(check_heading(-10.0, 10.0), 5);  // SW (slope = -1.0)
    test::expect_eq(check_heading(1.0, -10.0), 0);   // Negative dy, steep +x
    test::expect_eq(check_heading(-1.0, -10.0), 0);  // Negative dy, steep -x
    test::expect_eq(check_heading(-10.0, -10.0),
                    7);  // NW (slope = 1.0, yt < y)
    test::expect_eq(check_heading(-10.0, -1.0),
                    6);  // W-NW (0 < slope < 0.414)
    test::expect_eq(check_heading(10.0, -1.0),
                    2);  // E-NE (-0.414 < slope < 0)
    test::expect_eq(check_heading(10.0, -10.0),
                    1);  // NE (slope = -1.0, yt < y)
  });

  // Verify destroy_ship clears any SpaceMirrorShip aimed at the destroyed ship
  // to maintain foreign key referential integrity
  ctx.em.mutate_ship(target_ship_id, [&](Ship& t) { ctx.em.destroy_ship(t); });
  const auto* mirror_after_kill =
      ctx.em.peek_ship(mirror_id)->as<SpaceMirrorShip>();
  test::expect_eq(mirror_after_kill->aimed_level(), ScopeLevel::LEVEL_UNIV);
  test::expect_false(
      ctx.em.resolve_mirror_target_coordinates(*mirror_after_kill).has_value());
}

void test_blueprint_complexity_defense_and_capture() {
  std::println(std::cout, "Testing set_factory_blueprint, complexity, "
                          "getdefense, capture_stuff...");
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t mortal = races.empire;
  const player_t foreign = races.newcomer;
  ctx.em.mutate_race(foreign, [](Race& r) { r.appoint_governor(2); });

  // Blueprint and constructed state initialization for VN, Berserker, Mine,
  // Transdev, and specialty ships
  const auto* race1 = ctx.em.peek_race(mortal);
  auto cruiser_ship = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{mortal, Race::leader_id});
  test::expect_eq(cruiser_ship->build_type(), ShipType::STYPE_CRUISER);
  test::expect_true(cruiser_ship->calculate_size() > 0);
  test::expect_true(cost(*cruiser_ship) > 0.0);
  expect_near(complexity(*cruiser_ship), complexity(ShipType::STYPE_CRUISER));

  // Upgraded and downgraded stats in complexity()
  cruiser_ship->set_armor(cruiser_ship->armor() + 10);
  cruiser_ship->set_max_speed(1);
  test::expect_true(complexity(*cruiser_ship) > 0.0);

  for (const auto stype :
       {ShipType::OTYPE_VN, ShipType::OTYPE_BERS, ShipType::STYPE_MIRROR,
        ShipType::STYPE_POD, ShipType::OTYPE_CANIST, ShipType::STYPE_MISSILE,
        ShipType::STYPE_MINE, ShipType::OTYPE_TERRA, ShipType::OTYPE_TRANSDEV,
        ShipType::OTYPE_TOXWC}) {
    auto special_ptr = ShipFactory::create_from_template(
        stype, Recipient{mortal, Race::leader_id});
    Ship& special = *special_ptr;
    special.initialize_constructed_state(*race1, 1, 10.0, 5);
    test::expect_true(special.alive());

    const Ship& const_special = special;
    const auto persisted_special = ShipPersistence::to_struct(const_special);
    if (stype == ShipType::OTYPE_VN || stype == ShipType::OTYPE_BERS) {
      const auto* auto_ship = const_special.as<AutonomousShip>();
      test::expect_true(auto_ship != nullptr);
      test::expect_eq(auto_ship->progenitor(), mortal);
      test::expect_eq(auto_ship->generation(), 1u);
      test::expect_true(auto_ship->is_busy());
      test::expect_true(
          std::holds_alternative<MindData>(persisted_special.special));
    } else if (stype == ShipType::STYPE_POD) {
      test::expect_true(
          std::holds_alternative<PodData>(persisted_special.special));
    } else if (stype == ShipType::OTYPE_CANIST) {
      test::expect_true(
          std::holds_alternative<std::monostate>(persisted_special.special));
    } else if (stype == ShipType::STYPE_MISSILE) {
      test::expect_true(
          std::holds_alternative<ImpactData>(persisted_special.special));
    } else if (stype == ShipType::STYPE_MINE) {
      test::expect_true(
          std::holds_alternative<TriggerData>(persisted_special.special));
      test::expect_eq(const_special.as<MineShip>()->trigger_radius(), 100);
    } else if (stype == ShipType::OTYPE_TERRA) {
      test::expect_true(
          std::holds_alternative<TerraformData>(persisted_special.special));
    } else if (stype == ShipType::OTYPE_TRANSDEV) {
      test::expect_true(
          std::holds_alternative<TransportData>(persisted_special.special));
    } else if (stype == ShipType::OTYPE_TOXWC) {
      test::expect_true(
          std::holds_alternative<WasteData>(persisted_special.special));
    }
  }

  // Verify exhaustive SpecialData, unmodified complexity == base_tech, and
  // base_mass invariants across all 46 ship templates
  for (const auto& tmpl : ship_templates) {
    auto tmpl_ship = ShipFactory::create_from_template(
        tmpl.type, Recipient{player_t{2}, Race::leader_id});
    test::expect_true(tmpl_ship != nullptr);
    const auto tmpl_data = ShipPersistence::to_struct(*tmpl_ship);
    test::expect_true(
        holds_expected_special_data(tmpl.type, tmpl_data.special));
    expect_near(complexity(*tmpl_ship), tmpl.base_tech);
    expect_near(tmpl_ship->complexity(), tmpl.base_tech);
    test::expect_true(tmpl_data.base_mass > 0.0);
    if (tmpl.has_secondary()) {
      test::expect_eq(tmpl_ship->secondary_battery().count(), tmpl.max_guns);
    }
  }

  // configure_blueprint resets cew_range, preserves Factory hull size, and
  // gates mount/hyperdrive/cloak/laser on template capability and Race tech
  auto fac = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{2}, Race::leader_id});
  auto* fac_typed = fac->as<FactoryShip>();
  const ship_size_t fac_hull_size = fac->size();
  fac_typed->configure_blueprint(ShipType::STYPE_BATTLE, race1);
  fac_typed->set_blueprint_cew(10, 200);
  fac_typed->configure_blueprint(ShipType::STYPE_EXPLORER, race1);
  test::expect_eq(fac_typed->blueprint().cew, 0);
  test::expect_eq(fac_typed->blueprint().cew_range, 0);
  test::expect_eq(fac->size(), fac_hull_size);

  fac_typed->configure_blueprint(ShipType::STYPE_CRUISER, nullptr);
  test::expect_true(fac_typed->blueprint().mount);
  test::expect_true(fac_typed->blueprint().has_hyperdrive);
  test::expect_true(fac_typed->blueprint().laser);
  Race undisc{};
  fac_typed->configure_blueprint(ShipType::STYPE_CRUISER, &undisc);
  test::expect_false(fac_typed->blueprint().mount);
  test::expect_false(fac_typed->blueprint().has_hyperdrive);
  test::expect_false(fac_typed->blueprint().laser);
  Race disc{};
  disc.set_discoveries({.hyperdrive = true, .laser = true, .crystal = true});
  fac_typed->configure_blueprint(ShipType::STYPE_CRUISER, &disc);
  test::expect_true(fac_typed->blueprint().mount);
  test::expect_true(fac_typed->blueprint().has_hyperdrive);
  test::expect_true(fac_typed->blueprint().laser);

  // GunBattery count > 0 with NONE caliber normalizes on construction
  GunBattery raw_none{2, guntype_t::NONE};
  test::expect_false(raw_none.has_guns());
  test::expect_eq(raw_none.count(), 0);
  raw_none.set(2, guntype_t::NONE);
  test::expect_eq(raw_none.count(), 0);

  // admin_override_fuel/resource/destruct preserve carried hangar craft mass
  auto carrier_tmpl = ShipFactory::create_from_template(
      ShipType::STYPE_CARRIER, Recipient{player_t{2}, Race::leader_id});
  auto child_tmpl = ShipFactory::create_from_template(
      ShipType::STYPE_FIGHTER, Recipient{player_t{2}, Race::leader_id});
  carrier_tmpl->load_docked_craft(*child_tmpl);
  const double expected_carried = child_tmpl->mass();
  carrier_tmpl->admin_override_fuel(50.0);
  carrier_tmpl->admin_override_resource(10);
  carrier_tmpl->admin_override_destruct(5);
  expect_near(carrier_tmpl->mass(),
              carrier_tmpl->local_mass() + expected_carried);
  const auto cruiser_tmpl = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  test::expect_true(std::holds_alternative<std::monostate>(
      ShipPersistence::to_struct(*cruiser_tmpl).special));

  // roll_landing_crash() fuel and damage checks
  auto crash_ship_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                            .owned_by(2)
                            .with_fuel(5.0)
                            .with_damage(100)
                            .build_in_memory();
  Ship& crash_ship = *crash_ship_ptr;
  test::expect_true(std::get<0>(crash_ship.roll_landing_crash(10.0)));
  test::expect_true(std::get<0>(crash_ship.roll_landing_crash(1.0)));
  crash_ship.admin_override_damage(0);
  test::expect_false(std::get<0>(crash_ship.roll_landing_crash(1.0)));

  // getdefense() spaceborne vs landed
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(mortal, 1)
                              .in_planet_orbit(1, 1)
                              .build();
  test::expect_eq(getdefense(ctx.em, *ctx.em.peek_ship(carrier_id)), 0);
  ctx.em.mutate_ship(carrier_id, [](Ship& c) { c.land_on_planet({0, 0}); });
  test::expect_true(getdefense(ctx.em, *ctx.em.peek_ship(carrier_id)) >= 0);

  // capture_stuff() and doown() recursive capture of 2-level nested craft
  const auto shuttle_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                              .owned_by(foreign, 2)
                              .build();
  const auto f1_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                         .owned_by(foreign, 2)
                         .build();
  ctx.em.mutate_ship(shuttle_id,
                     [&](Ship& s) { s.dock_into_carrier(carrier_id); });
  ctx.em.mutate_ship(f1_id, [&](Ship& f) { f.dock_into_carrier(shuttle_id); });

  const auto captured_rep =
      capture_stuff(ctx.em, *ctx.em.peek_ship(carrier_id));
  test::expect_eq(captured_rep.captured_ships.size(), 2u);
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->owner(), mortal);
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->governor(), governor_t{1});
  test::expect_eq(ctx.em.peek_ship(f1_id)->owner(), mortal);
  test::expect_eq(ctx.em.peek_ship(f1_id)->governor(), governor_t{1});
  test::expect_contains(
      GB::presentation::render_captured_ships_report(captured_rep),
      "CAPTURED!");
  test::expect_contains(GB::presentation::render_for_mode(
                            GB::presentation::UiMode::JSON, captured_rep),
                        R"("type":"message")");
  test::expect_contains(GB::presentation::render_for_mode(
                            GB::presentation::UiMode::JSON, captured_rep),
                        "CAPTURED!");

  // Also verify 2-level nested doown()
  ctx.em.mutate_ship(shuttle_id, [&](Ship& s) {
    s.set_commander(Recipient{foreign, governor_t{2}});
  });
  ctx.em.mutate_ship(f1_id, [&](Ship& f) {
    f.set_commander(Recipient{foreign, governor_t{2}});
  });
  ctx.em.mutate_ship(carrier_id, [&](Ship& c) { doown(c, ctx.em); });
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->owner(), mortal);
  test::expect_eq(ctx.em.peek_ship(f1_id)->owner(), mortal);
}

void test_moveship_and_followable() {
  std::println(std::cout,
               "Testing moveship pipeline, followable, and do_merchant...");
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t mortal = races.empire;
  const player_t foreign = races.newcomer;

  const auto star0_coords = ctx.em.peek_star(1)->coordinates();
  const auto p0_coords =
      ctx.em.peek_planet(1, 1)->absolute_coordinates(*ctx.em.peek_star(1));

  // 1. followable() checks: alive, active, carrier-docked, same owner, allied,
  // range
  const auto s1_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                         .owned_by(mortal, 1)
                         .in_star_orbit(1)
                         .with_crew(50, 0)
                         .with_fuel(500.0)
                         .with_speed(9)
                         .with_tech(100.0)
                         .build();
  const auto s2_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                         .owned_by(foreign, 1)
                         .in_star_orbit(1)
                         .with_crew(50, 0)
                         .with_fuel(500.0)
                         .with_speed(9)
                         .build();

  test::expect_true(
      followable(ctx.em, *ctx.em.peek_ship(s1_id), *ctx.em.peek_ship(s2_id)));

  // Far away foreign non-allied ship is NOT followable, unless allied or same
  // owner
  ctx.em.mutate_ship(
      s2_id, [](Ship& s2) { s2.set_coordinates({999999.0, 999999.0}); });
  test::expect_false(
      followable(ctx.em, *ctx.em.peek_ship(s1_id), *ctx.em.peek_ship(s2_id)));

  ctx.em.mutate_race(foreign,
                     [&](Race& r2) { r2.declare_alliance_with(mortal); });
  test::expect_true(
      followable(ctx.em, *ctx.em.peek_ship(s1_id), *ctx.em.peek_ship(s2_id)));
  ctx.em.mutate_race(foreign,
                     [&](Race& r2) { r2.rescind_alliance_with(mortal); });

  SimulatedShip same_owner_s2{*ctx.em.peek_ship(s2_id)};
  same_owner_s2.set_commander(Recipient{mortal, Race::leader_id});
  test::expect_true(
      followable(ctx.em, *ctx.em.peek_ship(s1_id), same_owner_s2));

  // Inactive follower, carrier-docked target, or dead target is NOT followable
  ctx.em.mutate_ship(s2_id,
                     [&](Ship& s2) { s2.set_coordinates(star0_coords); });
  SimulatedShip inactive_s1{*ctx.em.peek_ship(s1_id)};
  inactive_s1.set_active(false);
  test::expect_false(followable(ctx.em, inactive_s1, *ctx.em.peek_ship(s2_id)));

  SimulatedShip carrier_docked_s2{*ctx.em.peek_ship(s2_id)};
  carrier_docked_s2.dock_into_carrier(s1_id);
  test::expect_false(
      followable(ctx.em, *ctx.em.peek_ship(s1_id), carrier_docked_s2));

  SimulatedShip dead_s2{*ctx.em.peek_ship(s2_id)};
  dead_s2.mark_destroyed();
  test::expect_false(followable(ctx.em, *ctx.em.peek_ship(s1_id), dead_s2));

  // 2. Hyperdrive charging (unmounted vs mounted), is_update=false, jump
  // insufficient fuel, jump arrival (mounted short vs long distance)
  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    s1.install_hyperdrive();
    s1.discharge_hyperdrive();
    s1.dismount_crystal();
    test::expect_true(s1.engage_hyperdrive());
    s1.set_star_destination(2);
    // Non-update segment does not charge or jump
    moveship(ctx.em, s1, false, false, false);
    test::expect_eq(s1.hyper_drive().charge, 0);

    moveship(ctx.em, s1, true, true, false);
    test::expect_eq(s1.hyper_drive().charge, 1);

    test::expect_true(s1.discharge_hyperdrive());
    s1.install_crystal_mount();
    s1.mount_crystal();
    moveship(ctx.em, s1, true, true, false);
    test::expect_eq(s1.hyper_drive().charge, HYPER_DRIVE_READY_CHARGE);

    // Insufficient fuel disables hyperdrive (with send_messages false and true)
    s1.admin_override_fuel(0.0);
    moveship(ctx.em, s1, true, false, false);
    test::expect_false(s1.hyper_drive().on);
    test::expect_true(s1.engage_hyperdrive());
    moveship(ctx.em, s1, true, true, false);
    test::expect_false(s1.hyper_drive().on);

    // Sufficient fuel executes hyperdrive jump to star 2 (mounted short dist)
    s1.admin_override_fuel(500.0);
    test::expect_true(s1.engage_hyperdrive());
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(
        s1.location() ==
        ShipLocation{Spaceborne{.frame = InStar{starnum_t{2}},
                                .order = StarDestination{starnum_t{2}}}});
    test::expect_eq(s1.orbited_star(), starnum_t{2});
    test::expect_false(s1.hyper_drive().on);

    // Mounted long-distance jump (dist > distfac) with send_messages=false,
    // and unmounted jump
    s1.set_coordinates({50000.0, 0.0});
    s1.admin_override_fuel(500.0);
    s1.set_star_destination(1);
    test::expect_true(s1.engage_hyperdrive());
    moveship(ctx.em, s1, true, false, false);
    test::expect_eq(s1.orbited_star(), starnum_t{1});

    s1.dismount_crystal();
    s1.admin_override_fuel(500.0);
    s1.set_star_destination(2);
    s1.charge_hyperdrive();
    test::expect_true(s1.engage_hyperdrive());
    moveship(ctx.em, s1, true, true, false);
    test::expect_eq(s1.orbited_star(), starnum_t{2});

    // Hyperdrive guard: without a celestial destination, moveship disables it
    // without jumping or consuming fuel; landed ships cannot engage hyperdrive
    s1.admin_override_fuel(s1.max_fuel_capacity());
    const double initial_fuel = s1.fuel();
    s1.clear_destination();
    s1.charge_hyperdrive();
    test::expect_true(s1.engage_hyperdrive());
    moveship(ctx.em, s1, true, true, false);
    test::expect_false(s1.hyper_drive().on);
    test::expect_eq(s1.fuel(), initial_fuel);

    s1.place_on_planet(PlanetId{1, 1}, {0, 0});
    s1.charge_hyperdrive();
    test::expect_false(s1.engage_hyperdrive());
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(std::holds_alternative<Landed>(s1.location()));
    test::expect_false(s1.hyper_drive().on);
    test::expect_eq(s1.fuel(), initial_fuel);
  });

  // 3. Sublight navigation step and orbit breaking (PLAN -> STAR -> UNIV) + OOF
  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    // can_ship_move_sublight guards: speed==0, docked, dead, no orders
    s1.enter_planet_orbit(PlanetId{1, 1});
    s1.set_speed(speed_t{0});
    moveship(ctx.em, s1, true, true, false);
    s1.set_speed(speed_t{9});
    s1.land_on_planet({0, 0});
    moveship(ctx.em, s1, true, true, false);
    s1.launch_to_orbit();
    s1.mark_destroyed();
    moveship(ctx.em, s1, true, true, false);
    s1.admin_override_alive(true);
    s1.clear_destination();
    s1.clear_navigation();
    moveship(ctx.em, s1, true, true, false);

    // Multi-turn navigate (turns > 1 stays active)
    s1.set_coordinates(p0_coords);
    s1.set_navigation_course(bearing_t{90}, 2);
    moveship(ctx.em, s1, true, true, false);
    test::expect_eq(s1.navigation_course(),
                    (NavigateCourse{.bearing = bearing_t{90}, .turns = 1}));

    s1.set_coordinates(p0_coords + SystemCoordinates{PLORBITSIZE + 5.0, 0.0});
    s1.set_navigation_course(bearing_t{90}, 1);
    moveship(ctx.em, s1, true, true, false);
    test::expect_eq(s1.navigation_course(), std::nullopt);
    test::expect_true(s1.location() ==
                      ShipLocation{Spaceborne{InStar{starnum_t{1}}}});

    // Sublight approach within same star orbit (dest.level == LEVEL_STAR,
    // storbits == dest.star)
    s1.set_coordinates(star0_coords +
                       SystemCoordinates{DIST_TO_LAND * 2.0, 0.0});
    s1.set_star_destination(1);
    moveship(ctx.em, s1, true, true, false);

    // Break star orbit into LEVEL_UNIV
    s1.set_coordinates(star0_coords +
                       SystemCoordinates{SYSTEMSIZE + 50.0, 0.0});
    s1.set_navigation_course(bearing_t{90}, 1);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(s1.location() == ShipLocation{Spaceborne{DeepSpace{}}});

    // Sublight approach from deep space toward star 1 (far and close)
    s1.set_coordinates(star0_coords +
                       SystemCoordinates{SYSTEMSIZE * 50.0, 0.0});
    s1.set_star_destination(1);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(
        s1.location() ==
        ShipLocation{Spaceborne{.frame = DeepSpace{},
                                .order = StarDestination{starnum_t{1}}}});

    s1.set_coordinates(star0_coords + SystemCoordinates{SYSTEMSIZE * 0.5, 0.0});
    s1.set_star_destination(1);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(s1.location() ==
                      ShipLocation{Spaceborne{InStar{starnum_t{1}}}});
    test::expect_eq(s1.orbited_star(), starnum_t{1});
  });

  // 4. Sublight arrival at planet (1,1) + automated merchant route execution
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.configure_route(mortal, 1,
                      {
                          .active = true,
                          .destination = PlanetTarget{2, 1},
                          .load = {.fuel = true,
                                   .destruct = true,
                                   .resources = true,
                                   .crystals = true},
                          .unload = {.fuel = false,
                                     .destruct = true,
                                     .resources = true,
                                     .crystals = true},
                          .landing_coords = {0, 0},
                      });
    // Crystals intentionally exceed max_crystals_capacity (127)
    auto& col = p.ensure_colony(mortal);
    col.drain_stockpile();
    col.deposit_stockpile(
        {.resources = 1000, .destruct = 1000, .fuel = 1000, .crystals = 500});
  });

  // Orbital-only hull (!can_land()) rejects merchant assignment and hydrated
  // legacy merchant values abort safely in orbit without landing
  const auto orb_carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                  .owned_by(mortal, 1)
                                  .in_star_orbit(1)
                                  .with_crew(20, 0)
                                  .with_fuel(500.0)
                                  .with_speed(4)
                                  .build();
  ctx.em.mutate_ship(orb_carrier_id, [&](Ship& carrier) {
    carrier.set_coordinates(p0_coords +
                            SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    carrier.set_planet_destination(PlanetId{1, 1});
    test::expect_false(carrier.set_merchant_route(1));
    test::expect_eq(carrier.merchant(), std::nullopt);
    moveship(ctx.em, carrier, true, true, false);
    test::expect_false(std::holds_alternative<Landed>(carrier.location()));
    test::expect_true(carrier.destination() ==
                      ShipDestination{NoDestination{}});
  });

  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    // Approach planet from star orbit outside PLORBITSIZE
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{PLORBITSIZE * 2.0, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    test::expect_true(s1.set_merchant_route(std::nullopt));
    s1.admin_override_fuel(500.0);
    moveship(ctx.em, s1, true, true, false);

    // Enter planet orbit outside DIST_TO_LAND ("arriving at")
    s1.enter_star_orbit(1);
    s1.set_coordinates(
        p0_coords + SystemCoordinates{(DIST_TO_LAND + PLORBITSIZE) * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(s1.location() ==
                      ShipLocation{Spaceborne{OrbitingPlanet{
                          PlanetId{starnum_t{1}, planetnum_t{1}}}}});

    // Approach planet while already in LEVEL_PLAN outside DIST_TO_LAND
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 2.0, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    moveship(ctx.em, s1, true, true, false);

    // Already at destination (truedist < DIST_TO_LAND in LEVEL_PLAN)
    s1.set_coordinates(p0_coords);
    s1.set_planet_destination(PlanetId{1, 1});
    moveship(ctx.em, s1, true, true, false);

    // Out-of-range channel rejects assignment; unconfigured channel aborts
    test::expect_false(s1.set_merchant_route(MAX_ROUTES + 1));
    test::expect_false(s1.set_merchant_route(0));
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    test::expect_true(s1.set_merchant_route(2));
    moveship(ctx.em, s1, true, true, false);
    test::expect_false(std::holds_alternative<Landed>(s1.location()));
    test::expect_true(s1.destination() == ShipDestination{NoDestination{}});

    ctx.em.mutate_planet(1, 1,
                         [&](Planet& p) { p.deactivate_route(mortal, 1); });
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    test::expect_true(s1.set_merchant_route(1));
    moveship(ctx.em, s1, true, true, false);
    test::expect_false(std::holds_alternative<Landed>(s1.location()));
    ctx.em.mutate_planet(1, 1, [&](Planet& p) { p.activate_route(mortal, 1); });

    // Low-fuel merchant (enough sublight cruise fuel at speed 1 across 4
    // segments, below landing threshold) aborts descent in orbit without
    // crash-landing
    const auto old_segments = ctx.em.peek_server_state()->segments;
    ctx.em.mutate_server_state([](ServerState& s) { s.segments = 4; });
    const auto old_speed = s1.speed();
    s1.set_speed(speed_t{1});
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    const double cruise_fuse =
        0.5 * s1.mass() * FUEL_USE /
        static_cast<double>(ctx.em.peek_server_state()->segments);
    const double land_fuel =
        s1.mass() * ctx.em.peek_planet(1, 1)->gravity() * LAND_GRAV_MASS_FACTOR;
    s1.admin_override_fuel(0.5 * (cruise_fuse + land_fuel));
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(s1.alive());
    test::expect_false(std::holds_alternative<Landed>(s1.location()));
    test::expect_true(s1.destination() == ShipDestination{NoDestination{}});
    s1.set_speed(old_speed);
    ctx.em.mutate_server_state(
        [&](ServerState& s) { s.segments = old_segments; });

    // Merchant route execution when arriving from star orbit (mounted vs
    // unmounted hyperdrive)
    s1.install_crystal_mount();
    s1.mount_crystal();
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    test::expect_true(s1.set_merchant_route(1));
    s1.admin_override_fuel(500.0);
    moveship(ctx.em, s1, true, true, false);
    // Merchant landed, loaded/unloaded, launched to orbit, and set jump orders
    test::expect_false(std::holds_alternative<Landed>(s1.location()));
    test::expect_eq(destination_star(s1.destination()),
                    std::optional<starnum_t>{2});
    test::expect_true(s1.hyper_drive().on);
    test::expect_eq(s1.hyper_drive().charge, HYPER_DRIVE_READY_CHARGE);
    s1.disengage_hyperdrive();

    s1.dismount_crystal();
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    s1.admin_override_fuel(500.0);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(s1.hyper_drive().on);
    test::expect_eq(s1.hyper_drive().charge, 0);
    s1.disengage_hyperdrive();
    s1.mount_crystal();

    // Merchant edge cases: unowned sector without hyperdrive, foreign sector,
    // active route without destination, unload fuel (not enough fuel to
    // launch), and same-system route
    ctx.em.mutate_sectormap(
        1, 1, [](SectorMap& smap) { smap.get({0, 0}).set_owner(0); });
    s1.destroy_hyperdrive();
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    s1.admin_override_fuel(500.0);
    moveship(ctx.em, s1, true, true, false);
    test::expect_false(s1.hyper_drive().on);
    s1.install_hyperdrive();

    ctx.em.mutate_sectormap(
        1, 1, [&](SectorMap& smap) { smap.get({0, 0}).set_owner(foreign); });
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    moveship(ctx.em, s1, true, true, false);
    test::expect_false(std::holds_alternative<Landed>(s1.location()));

    ctx.em.mutate_sectormap(
        1, 1, [&](SectorMap& smap) { smap.get({0, 0}).set_owner(mortal); });
    ctx.em.mutate_planet(1, 1, [&](Planet& p) {
      p.clear_route_destination(mortal, 1);
      p.set_route_load(mortal, 1, {});
      p.set_route_unload(mortal, 1, {});
    });
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    s1.admin_override_fuel(500.0);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(std::holds_alternative<Landed>(s1.location()));
    s1.launch_to_orbit(ScopeLevel::LEVEL_STAR);

    ctx.em.mutate_planet(1, 1, [&](Planet& p) {
      p.set_route_destination(mortal, 1, PlanetTarget{1, 1});
      p.set_route_unload(mortal, 1, {.fuel = true});
    });
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    s1.admin_override_fuel(50.0);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(std::holds_alternative<Landed>(s1.location()));

    // Refueled merchant on same-system route launches without hyperdrive
    ctx.em.mutate_planet(1, 1,
                         [&](Planet& p) { p.set_route_unload(mortal, 1, {}); });
    s1.admin_override_fuel(500.0);
    s1.launch_to_orbit(ScopeLevel::LEVEL_STAR);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_planet_destination(PlanetId{1, 1});
    moveship(ctx.em, s1, true, true, false);
    test::expect_false(std::holds_alternative<Landed>(s1.location()));
    test::expect_false(s1.hyper_drive().on);
    test::expect_true(s1.set_merchant_route(std::nullopt));
  });

  // 5. Sublight LEVEL_SHIP following (including same-system LEVEL_PLAN ->
  // LEVEL_STAR pursuit) and losing sight when out of range
  ctx.em.mutate_ship(s2_id, [&](Ship& s2) {
    s2.enter_star_orbit(1);
    s2.set_coordinates(p0_coords + SystemCoordinates{0.0, 30.0});
  });
  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    s1.disengage_hyperdrive();
    s1.enter_planet_orbit(PlanetId{1, 1});
    s1.set_coordinates(p0_coords);
    s1.set_ship_destination(s2_id);
    s1.admin_override_fuel(500.0);
    moveship(ctx.em, s1, true, true, false);
    // Flies directly south toward s2 (y > 0, x unchanged at 100.0) instead of
    // detouring west toward Star 1's center (0, 0)
    expect_near(s1.coordinates().x, p0_coords.x);
    test::expect_gt(s1.coordinates().y, 0.0);
    test::expect_true(s1.location() ==
                      ShipLocation{Spaceborne{.frame = InStar{starnum_t{1}},
                                              .order = ShipTarget{s2_id}}});
  });

  // Follow ship in planet orbit from star orbit (resolves to LEVEL_PLAN arrival
  // while destination() is ShipTarget), then follow within same planet orbit
  ctx.em.mutate_ship(s2_id, [&](Ship& s2) {
    s2.set_commander(Recipient{mortal, Race::leader_id});
    s2.enter_planet_orbit(PlanetId{1, 1});
    s2.set_coordinates(p0_coords);
  });
  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    s1.enter_star_orbit(1);
    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 0.5, 0.0});
    s1.set_ship_destination(s2_id);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(
        s1.location() ==
        ShipLocation{Spaceborne{
            .frame = OrbitingPlanet{PlanetId{starnum_t{1}, planetnum_t{1}}},
            .order = ShipTarget{s2_id}}});

    s1.set_coordinates(p0_coords + SystemCoordinates{DIST_TO_LAND * 2.0, 0.0});
    s1.set_ship_destination(s2_id);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(
        s1.location() ==
        ShipLocation{Spaceborne{
            .frame = OrbitingPlanet{PlanetId{starnum_t{1}, planetnum_t{1}}},
            .order = ShipTarget{s2_id}}});
  });

  // Cross-system pursuit where target is in LEVEL_STAR or LEVEL_PLAN of star 2
  const auto star2_coords = ctx.em.peek_star(2)->coordinates();
  ctx.em.mutate_ship(s2_id, [&](Ship& s2) {
    s2.set_commander(Recipient{mortal, Race::leader_id});
    s2.enter_star_orbit(2);
    s2.set_coordinates(star2_coords + SystemCoordinates{0.0, 200.0});
  });
  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    s1.enter_star_orbit(1);
    s1.set_coordinates(star2_coords + SystemCoordinates{-10.0, 0.0});
    s1.set_ship_destination(s2_id);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(s1.location() ==
                      ShipLocation{Spaceborne{.frame = InStar{starnum_t{2}},
                                              .order = ShipTarget{s2_id}}});
    test::expect_eq(s1.orbited_star(), starnum_t{2});
  });

  ctx.em.mutate_ship(s2_id, [&](Ship& s2) {
    s2.enter_planet_orbit(PlanetId{2, 1});
    s2.set_coordinates(star2_coords + SystemCoordinates{0.0, 200.0});
  });
  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    s1.enter_planet_orbit(PlanetId{1, 1});
    s1.set_coordinates(star2_coords + SystemCoordinates{-10.0, 0.0});
    s1.set_ship_destination(s2_id);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(s1.location() ==
                      ShipLocation{Spaceborne{.frame = InStar{starnum_t{2}},
                                              .order = ShipTarget{s2_id}}});
    test::expect_eq(s1.orbited_star(), starnum_t{2});
  });
  ctx.em.mutate_ship(s2_id, [&](Ship& s2) {
    s2.set_commander(Recipient{foreign, Race::leader_id});
  });

  // Move target ship out of range so follower loses sight
  ctx.em.mutate_ship(
      s2_id, [](Ship& s2) { s2.set_coordinates({999999.0, 999999.0}); });
  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(s1.destination() == ShipDestination{NoDestination{}});
  });

  // 6. Out-of-fuel handling (in star orbit vs deep space) + probe/VN/Berserker
  // exploration & message suppression
  ctx.em.mutate_ship(s1_id, [&](Ship& s1) {
    s1.set_build_cost(500);
    s1.admin_override_fuel(0.0);
    s1.enter_star_orbit(1);
    s1.set_star_destination(2);
    moveship(ctx.em, s1, true, true, false);

    s1.set_coordinates({50000.0, 50000.0});
    s1.enter_deep_space();
    s1.set_star_destination(1);
    moveship(ctx.em, s1, true, false, false);
    moveship(ctx.em, s1, true, true, false);
    test::expect_true(s1.alive());
  });

  const auto probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                            .owned_by(mortal, 1)
                            .with_fuel(100.0)
                            .with_speed(9)
                            .build();
  ctx.em.mutate_ship(probe_id, [&](Ship& probe) {
    // Crewless probe explores star 1 on arrival, then runs out of fuel in deep
    // space
    probe.enter_deep_space();
    probe.set_coordinates(star0_coords +
                          SystemCoordinates{SYSTEMSIZE * 0.5, 0.0});
    probe.set_star_destination(1);
    moveship(ctx.em, probe, true, true, false);
    test::expect_true(probe.location() ==
                      ShipLocation{Spaceborne{InStar{starnum_t{1}}}});

    probe.admin_override_fuel(0.0);
    probe.set_coordinates({50000.0, 50000.0});
    probe.enter_deep_space();
    probe.set_star_destination(1);
    moveship(ctx.em, probe, true, true, false);
    test::expect_false(probe.alive());
  });

  const auto vn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_VN)
                         .owned_by(mortal, 1)
                         .with_fuel(500.0)
                         .with_speed(9)
                         .build();
  ctx.em.mutate_ship(vn_id, [&](Ship& vn) {
    // Crewless VN neither explores nor sends arrival messages at star or planet
    vn.set_build_cost(100);
    vn.enter_deep_space();
    vn.set_coordinates(star0_coords + SystemCoordinates{SYSTEMSIZE * 0.5, 0.0});
    vn.set_star_destination(1);
    moveship(ctx.em, vn, true, true, false);
    test::expect_true(vn.location() ==
                      ShipLocation{Spaceborne{InStar{starnum_t{1}}}});

    vn.set_coordinates(
        p0_coords + SystemCoordinates{(DIST_TO_LAND + PLORBITSIZE) * 0.5, 0.0});
    vn.set_planet_destination(PlanetId{1, 1});
    moveship(ctx.em, vn, true, true, false);
    test::expect_true(vn.location() ==
                      ShipLocation{Spaceborne{OrbitingPlanet{
                          PlanetId{starnum_t{1}, planetnum_t{1}}}}});

    // High-cost VN and Berserker are still lost when out of fuel in deep space
    vn.admin_override_fuel(0.0);
    vn.enter_deep_space();
    vn.set_star_destination(1);
    moveship(ctx.em, vn, true, true, false);
    test::expect_false(vn.alive());
  });

  const auto bers_id = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                           .owned_by(mortal, 1)
                           .with_fuel(0.0)
                           .with_speed(9)
                           .build();
  ctx.em.mutate_ship(bers_id, [&](Ship& bers) {
    bers.set_build_cost(100);
    bers.enter_deep_space();
    bers.set_star_destination(1);
    moveship(ctx.em, bers, true, true, false);
    test::expect_false(bers.alive());
  });
}

void test_orbital_and_destination_transitions() {
  std::println(std::cout,
               "Testing Ship orbital and destination transition methods...");

  auto s_ptr = TestShipBuilder(ShipType::STYPE_CRUISER)
                   .numbered(10)
                   .owned_by(2)
                   .with_max_crew(10)
                   .with_crew(10, 0)
                   .build_in_memory();
  Ship& s = *s_ptr;

  // 1. Destination transitions from ShipTarget must replace the target cleanly
  s.set_ship_destination(42);
  test::expect_true(s.has_destination());
  test::expect_false(s.has_celestial_destination());
  test::expect_true(s.destination() == ShipDestination{ShipTarget{42}});

  s.set_star_destination(2);
  test::expect_true(s.has_destination());
  test::expect_true(s.has_celestial_destination());
  test::expect_true(s.destination() == ShipDestination{StarDestination{2}});

  s.set_ship_destination(42);
  s.set_planet_destination(PlanetId{3, 4});
  test::expect_true(s.has_destination());
  test::expect_true(s.has_celestial_destination());
  test::expect_true(s.destination() ==
                    ShipDestination{PlanetDestination{
                        PlanetId{starnum_t{3}, planetnum_t{4}}}});

  // Turning on hyperdrive jump, then clearing destination or setting ship
  // destination must automatically disable hyperdrive jump
  s.install_hyperdrive();
  test::expect_true(s.engage_hyperdrive());
  s.clear_destination();
  test::expect_false(s.has_destination());
  test::expect_false(s.has_celestial_destination());
  test::expect_false(s.hyper_drive().on);
  test::expect_true(s.destination() == ShipDestination{NoDestination{}});

  s.set_star_destination(5);
  test::expect_true(s.engage_hyperdrive());
  s.set_ship_destination(42);
  test::expect_false(s.hyper_drive().on);
  test::expect_true(s.destination() == ShipDestination{ShipTarget{42}});

  // Generic set_destination(ShipDestination) dispatches cleanly across variants
  s.set_destination(StarDestination{4});
  test::expect_true(s.destination() == ShipDestination{StarDestination{4}});
  test::expect_eq(destination_star(s.destination()),
                  std::optional<starnum_t>{4});
  test::expect_eq(destination_planet(s.destination()), std::nullopt);
  test::expect_eq(destination_ship(s.destination()), std::nullopt);

  s.set_destination(PlanetDestination{PlanetId{starnum_t{4}, planetnum_t{2}}});
  test::expect_true(s.destination() ==
                    ShipDestination{PlanetDestination{
                        PlanetId{starnum_t{4}, planetnum_t{2}}}});
  test::expect_eq(destination_star(s.destination()),
                  std::optional<starnum_t>{4});
  test::expect_eq(destination_planet(s.destination()),
                  std::optional{PlanetId{starnum_t{4}, planetnum_t{2}}});

  test::expect_true(s.engage_hyperdrive());
  s.set_destination(ShipTarget{shipnum_t{77}});
  test::expect_false(s.hyper_drive().on);
  test::expect_true(s.destination() ==
                    ShipDestination{ShipTarget{shipnum_t{77}}});
  test::expect_eq(destination_star(s.destination()), std::nullopt);
  test::expect_eq(destination_planet(s.destination()), std::nullopt);
  test::expect_eq(destination_ship(s.destination()),
                  std::optional<shipnum_t>{77});

  s.set_destination(NoDestination{});
  test::expect_true(s.destination() == ShipDestination{NoDestination{}});
  test::expect_eq(destination_star(s.destination()), std::nullopt);
  test::expect_eq(destination_planet(s.destination()), std::nullopt);
  test::expect_eq(destination_ship(s.destination()), std::nullopt);

  // 2. Orbital transitions and landing synchronization
  s.enter_planet_orbit(PlanetId{2, 3});
  test::expect_true(s.location() ==
                    ShipLocation{Spaceborne{OrbitingPlanet{
                        PlanetId{starnum_t{2}, planetnum_t{3}}}}});
  test::expect_eq(s.orbited_star(), starnum_t{2});
  test::expect_eq(s.orbited_planet(), planetnum_t{3});
  test::expect_eq(s.orbited_planet_id(),
                  PlanetId{starnum_t{2}, planetnum_t{3}});

  // Landing on a planet while chasing a ship or with hyperdrive engaged
  // clears destination and disables hyperdrive
  s.set_ship_destination(42);
  test::expect_true(s.engage_hyperdrive());
  s.land_on_planet({0, 0});
  test::expect_true(
      s.location() ==
      ShipLocation{Landed{.planet = PlanetId{starnum_t{2}, planetnum_t{3}},
                          .sector = Coordinates{0, 0}}});
  test::expect_false(s.hyper_drive().on);
  test::expect_true(s.destination() == ShipDestination{NoDestination{}});
  test::expect_false(s.docked_host_id().has_value());

  test::expect_false(s.engage_hyperdrive());
  test::expect_false(s.set_navigation_course(bearing_t{90}, 2));
  test::expect_true(s.set_navigation_course(bearing_t{90}, 0));
  s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
  test::expect_false(s.hyper_drive().on);
  test::expect_eq(s.navigation_course(), std::nullopt);
  test::expect_true(s.destination() == ShipDestination{NoDestination{}});
  test::expect_true(ShipPersistence::to_struct(s).location ==
                    ShipLocation{Spaceborne{OrbitingPlanet{
                        PlanetId{starnum_t{2}, planetnum_t{3}}}}});

  // Landing also clears an active navigation course
  test::expect_true(s.set_navigation_course(bearing_t{120}, 4));
  s.land_on_planet({1, 1});
  test::expect_eq(s.navigation_course(), std::nullopt);
  s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);

  // Spaceborne-to-spaceborne frame transitions preserve active flight orders
  s.set_star_destination(4);
  test::expect_true(s.engage_hyperdrive());
  s.enter_star_orbit(4);
  test::expect_true(
      s.location() ==
      ShipLocation{Spaceborne{.frame = InStar{starnum_t{4}},
                              .order = StarDestination{starnum_t{4}}}});
  test::expect_eq(s.orbited_star(), starnum_t{4});
  test::expect_eq(s.orbited_planet(), std::nullopt);
  test::expect_eq(s.orbited_planet_id(), std::nullopt);
  test::expect_true(s.destination() == ShipDestination{StarDestination{4}});
  test::expect_true(s.hyper_drive().on);
  test::expect_true(s.set_navigation_course(bearing_t{45}, 2));
  test::expect_true(s.destination() == ShipDestination{NoDestination{}});
  test::expect_false(s.hyper_drive().on);

  s.enter_planet_orbit(PlanetId{4, 2});
  test::expect_eq(s.navigation_course(),
                  (NavigateCourse{.bearing = bearing_t{45}, .turns = 2}));
  s.clear_navigation();
  s.enter_deep_space();
  test::expect_true(s.location() == ShipLocation{Spaceborne{DeepSpace{}}});
  test::expect_eq(s.orbited_star(), std::nullopt);
  test::expect_eq(s.orbited_planet(), std::nullopt);
  test::expect_eq(s.orbited_planet_id(), std::nullopt);
  test::expect_true(
      ShipFactory::create_from_template(ShipType::STYPE_SHUTTLE,
                                        Recipient{player_t{2}, Race::leader_id})
          ->alive());

  // 3. Carrier docking and launching (both to orbit and onto a landed planet)
  auto carrier_ptr =
      TestShipBuilder(ShipType::STYPE_CARRIER)
          .numbered(99)
          .owned_by(2)
          .in_planet_orbit(6, 2, UniverseCoordinates{123.0, 456.0})
          .build_in_memory();
  Ship& carrier = *carrier_ptr;

  test::expect_true(s.set_navigation_course(bearing_t{30}, 2));
  s.dock_into_carrier(carrier);
  test::expect_eq(s.navigation_course(), std::nullopt);
  test::expect_false(s.engage_hyperdrive());
  test::expect_false(s.set_navigation_course(bearing_t{30}, 2));
  s.launch_from_carrier_to_orbit(carrier);
  test::expect_true(s.engage_hyperdrive());
  s.dock_into_carrier(carrier);
  test::expect_false(s.hyper_drive().on);
  test::expect_true(s.location() == ShipLocation{Berthed{shipnum_t{99}}});
  test::expect_eq(s.carrier_id(), shipnum_t{99});
  test::expect_true(s.destination() == ShipDestination{NoDestination{}});
  test::expect_eq(s.orbited_star(), std::nullopt);
  test::expect_eq(s.orbited_planet(), std::nullopt);
  test::expect_eq(s.orbited_planet_id(), std::nullopt);

  // Carrier moves to star 7 before launching carried craft
  carrier.enter_star_orbit(7);
  carrier.set_coordinates({700.0, 800.0});
  s.launch_from_carrier_to_orbit(carrier);
  test::expect_true(s.location() ==
                    ShipLocation{Spaceborne{InStar{starnum_t{7}}}});
  test::expect_eq(s.orbited_star(), starnum_t{7});
  test::expect_eq(s.orbited_planet(), std::nullopt);
  test::expect_eq(s.orbited_planet_id(), std::nullopt);
  test::expect_true(s.destination() == ShipDestination{NoDestination{}});
  test::expect_false(s.docked_host_id().has_value());
  test::expect_true(std::holds_alternative<Spaceborne>(s.location()));
  test::expect_eq(s.coordinates().x, 700.0);
  test::expect_eq(s.coordinates().y, 800.0);

  // Spaceborne ship-to-ship mooring and undocking also disables hyperdrive
  s.set_number(shipnum_t{42});
  test::expect_true(s.set_navigation_course(bearing_t{60}, 2));
  s.moor_together(carrier);
  test::expect_eq(s.navigation_course(), std::nullopt);
  test::expect_false(s.engage_hyperdrive());
  test::expect_false(s.set_navigation_course(bearing_t{60}, 2));
  s.unmoor_together(carrier);
  test::expect_true(s.engage_hyperdrive());
  s.moor_together(carrier);
  test::expect_false(s.hyper_drive().on);
  test::expect_false(carrier.hyper_drive().on);
  test::expect_false(s.engage_hyperdrive());
  s.unmoor_together(carrier);
  test::expect_false(s.hyper_drive().on);

  // Undocking a berthed ship requires an explicit validated frame
  s.dock_into_carrier(carrier);
  test::expect_true(s.location() == ShipLocation{Berthed{shipnum_t{99}}});
  test::expect_eq(s.scope_move_distance(), 0.0);
  test::expect_throws<std::invalid_argument>([&] {
    InStar bad_star{starnum_t{1}};
    bad_star.star = starnum_t{0};
    s.undock_into_frame(bad_star);
  });
  auto nested_carrier = ShipFactory::create_from_template(
      ShipType::STYPE_CARRIER, Recipient{player_t{2}, Race::leader_id});
  nested_carrier->dock_into_carrier(shipnum_t{100});
  test::expect_throws<std::logic_error>(
      [&] { s.launch_from_carrier_to_orbit(*nested_carrier); });
  s.undock_into_frame(InStar{starnum_t{7}});
  test::expect_true(s.location() ==
                    ShipLocation{Spaceborne{InStar{starnum_t{7}}}});
  test::expect_eq(s.scope_move_distance(), 300.0);

  s.enter_deep_space();
  test::expect_eq(s.scope_move_distance(), 600.0);
  s.enter_planet_orbit(PlanetId{7, 1});
  test::expect_eq(s.scope_move_distance(), 50.0);
  s.set_max_speed(speed_t{9});
  s.set_speed(speed_t{0});
  test::expect_eq(s.speed_multiplier(), 0.0);
  s.set_speed(speed_t{2});
  test::expect_eq(s.speed_multiplier(), 1.26);
  s.set_speed(speed_t{9});
  test::expect_eq(s.speed_multiplier(), 1.97);
  s.set_speed(speed_t::clamped(99));
  test::expect_eq(s.speed(), speed_t{9});
  test::expect_eq(s.speed_multiplier(), 1.97);
  test::expect_true(s.sublight_move_factor(1) > 0.0);

  // Carrier lands on planet (7, 1) at sector (4, 5) and deploys carried craft
  carrier.set_coordinates({710.0, 810.0});
  carrier.place_on_planet(PlanetId{7, 1}, {4, 5});
  s.dock_into_carrier(carrier);
  s.land_on_planet(carrier);
  test::expect_true(std::holds_alternative<Landed>(s.location()));
  test::expect_false(s.hyper_drive().on);
  test::expect_true(
      s.location() ==
      ShipLocation{Landed{.planet = PlanetId{starnum_t{7}, planetnum_t{1}},
                          .sector = Coordinates{4, 5}}});
  test::expect_true(s.destination() == ShipDestination{NoDestination{}});
  test::expect_eq(s.orbited_star(), starnum_t{7});
  test::expect_eq(s.orbited_planet(), planetnum_t{1});
  test::expect_eq(s.orbited_planet_id(),
                  PlanetId{starnum_t{7}, planetnum_t{1}});
  test::expect_false(s.docked_host_id().has_value());
  test::expect_eq(s.land_coords().x, 4);
  test::expect_eq(s.land_coords().y, 5);
  test::expect_eq(s.coordinates().x, 710.0);
  test::expect_eq(s.coordinates().y, 810.0);
}

void test_subclass_special_data_clamping() {
  std::println(std::cout, "Testing Ship subclass special data clamping...");

  // 1. SpaceMirrorShip intensity clamped to [0, 100]
  auto mirror_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_MIRROR, Recipient{player_t{2}, Race::leader_id});
  auto& mirror = *mirror_ptr->as<SpaceMirrorShip>();
  mirror.set_intensity(150);
  test::expect_eq(mirror.intensity(), 100);
  mirror.set_intensity(-20);
  test::expect_eq(mirror.intensity(), 0);
  mirror.set_intensity(75);
  test::expect_eq(mirror.intensity(), 75);

  // 2. ToxicWasteShip toxic_level clamped to [0, 100]
  auto toxic_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_TOXWC, Recipient{player_t{2}, Race::leader_id});
  auto& toxic = *toxic_ptr->as<ToxicWasteShip>();
  toxic.set_toxic_level(120);
  test::expect_eq(toxic.toxic_level(), 100);
  toxic.set_toxic_level(-10);
  test::expect_eq(toxic.toxic_level(), 0);
  toxic.set_toxic_level(45);
  test::expect_eq(toxic.toxic_level(), 45);

  // 3. SporePodShip decay and temperature clamped to >= 0
  auto pod_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_POD, Recipient{player_t{2}, Race::leader_id});
  auto& pod = *pod_ptr->as<SporePodShip>();
  pod.set_decay(-5);
  test::expect_eq(pod.decay(), 0);
  pod.set_decay(8);
  test::expect_eq(pod.decay(), 8);
  pod.set_temperature(-3);
  test::expect_eq(pod.temperature(), 0);
  pod.set_temperature(12);
  test::expect_eq(pod.temperature(), 12);

  // 4. CanisterShip atmospheric_effect_kind and TerraformerShip index
  auto canister_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_CANIST, Recipient{player_t{2}, Race::leader_id});
  test::expect_ne(canister_ptr->as<CanisterShip>(), nullptr);
  test::expect_eq(
      canister_ptr->atmospheric_effect_kind(),
      std::optional<AtmosphericEffectKind>{AtmosphericEffectKind::Dust});

  auto green_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_GREEN, Recipient{player_t{2}, Race::leader_id});
  test::expect_eq(
      green_ptr->atmospheric_effect_kind(),
      std::optional<AtmosphericEffectKind>{AtmosphericEffectKind::Greenhouse});

  auto terra_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_TERRA, Recipient{player_t{2}, Race::leader_id});
  test::expect_eq(terra_ptr->atmospheric_effect_kind(), std::nullopt);
  auto& terra = *terra_ptr->as<TerraformerShip>();
  static_assert(std::unsigned_integral<decltype(terra.index())>,
                "TerraformerShip::index() must be unsigned");
  terra.set_index(3);
  test::expect_eq(terra.index(), 3zu);

  // 5. MineShip trigger radius clamped to >= 0
  auto mine_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_MINE, Recipient{player_t{2}, Race::leader_id});
  auto& mine = *mine_ptr->as<MineShip>();
  mine.set_trigger_radius(-15);
  test::expect_eq(mine.trigger_radius(), 0);
  mine.set_trigger_radius(25);
  test::expect_eq(mine.trigger_radius(), 25);

  // 6. gun_count_t boundary contract and GunBattery negative-count clamping
  static_assert(!std::is_convertible_v<gun_count_t, armor_t>);
  static_assert(!std::is_convertible_v<gun_count_t, hangar_t>);
  test::expect_eq(gun_count_t::try_from(-1), std::nullopt);
  test::expect_eq(gun_count_t::try_from(gun_count_t::max() + 1), std::nullopt);
  test::expect_eq(gun_count_t::try_from(0), std::optional<gun_count_t>{0});
  test::expect_eq(gun_count_t::try_from(gun_count_t::max()),
                  std::optional<gun_count_t>{gun_count_t::max()});
  test::expect_eq(gun_count_t::clamped(-5), gun_count_t{0});
  test::expect_eq(gun_count_t::clamped(gun_count_t::max() + 50),
                  gun_count_t::max());
  test::expect_throws<std::out_of_range>([] { (void)gun_count_t{-1}; });
  test::expect_throws<std::out_of_range>(
      [] { (void)gun_count_t{gun_count_t::max() + 1}; });

  auto neg_battery =
      GunBattery::create(gun_count_t::clamped(-5), guntype_t::LIGHT);
  test::expect_eq(neg_battery.count(), 0);
  test::expect_true(neg_battery.caliber() == guntype_t::NONE);

  auto battery = GunBattery::create(4, guntype_t::MEDIUM);
  test::expect_eq(battery.damage(gun_count_t::clamped(-3)), 0);
  test::expect_eq(battery.count(), 4);
  battery.set(gun_count_t::clamped(-2), guntype_t::HEAVY);
  test::expect_eq(battery.count(), 0);
  test::expect_true(battery.caliber() == guntype_t::NONE);

  // 7. Ship::can_fit_in_hangar and domain predicates
  auto carrier_ptr = TestShipBuilder(ShipType::STYPE_CARRIER)
                         .owned_by(2)
                         .with_guns(guntype_t::NONE, 0, ActiveBattery::NONE)
                         .with_secondary_guns(guntype_t::NONE, 0)
                         .with_max_hangar(20)
                         .with_hangar(5)
                         .build_in_memory();
  Ship& carrier = *carrier_ptr;
  test::expect_false(carrier.can_fit_in_hangar(-5));
  test::expect_true(carrier.can_fit_in_hangar(10));
  test::expect_false(carrier.can_fit_in_hangar(20));

  // Saturation regression: adding craft_size past hangar_t::max() must not
  // report a fit when max_hangar is itself at hangar_t::max().
  auto max_carrier = TestShipBuilder(ShipType::STYPE_CARRIER)
                         .owned_by(2)
                         .with_max_hangar(hangar_t::max())
                         .with_hangar(5000)
                         .build_in_memory();
  test::expect_true(max_carrier->can_fit_in_hangar(5000));
  test::expect_false(max_carrier->can_fit_in_hangar(5001));
  test::expect_false(max_carrier->can_fit_in_hangar(9000));
  test::expect_false(
      max_carrier->can_fit_in_hangar(std::numeric_limits<ship_size_t>::max()));

  auto fac_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{2}, Race::leader_id});
  auto& fac = *fac_ptr->as<FactoryShip>();
  test::expect_false(fac.has_design());
  fac.set_blueprint_build_type(ShipType::STYPE_POD);
  test::expect_false(fac.has_design());
  fac.set_blueprint_build_type(ShipType::STYPE_FIGHTER);
  test::expect_true(fac.has_design());

  carrier.install_laser();
  carrier.set_fire_laser(0);
  test::expect_true(carrier.current_caliber() == guntype_t::NONE);
  carrier.dock_into_carrier(99);
  test::expect_false(carrier.moored_ship_id().has_value());

  carrier.set_commander(Recipient{player_t{2}, governor_t{1}});
  carrier.mark_destroyed();
  carrier.set_active(true);
  test::expect_false(carrier.is_commandable_by(2, 1));
  carrier.admin_override_alive(true);
  carrier.set_active(false);
  test::expect_false(carrier.is_commandable_by(2, 1));

  auto bs = ShipFactory::create_from_template(
      ShipType::STYPE_DREADNT, Recipient{player_t{2}, Race::leader_id});
  test::expect_eq(bs->retal_strength(), 0);

  auto bers_ptr = TestShipBuilder(ShipType::OTYPE_BERS)
                      .unowned()
                      .with_guns(guntype_t::HEAVY, 2, ActiveBattery::PRIMARY)
                      .with_max_destruct(5)
                      .with_destruct(5)
                      .with_retaliate(5)
                      .build_in_memory();
  Ship& bers = *bers_ptr;
  test::expect_eq(bers.retal_strength(), 2);

  auto ftr_ptr = TestShipBuilder(ShipType::STYPE_FIGHTER)
                     .owned_by(2)
                     .with_guns(guntype_t::LIGHT, 2, ActiveBattery::PRIMARY)
                     .with_max_crew(2)
                     .with_crew(1, 0)
                     .with_max_destruct(5)
                     .with_destruct(5)
                     .with_retaliate(5)
                     .with_active(false)
                     .build_in_memory();
  Ship& ftr = *ftr_ptr;
  fac.admin_override_alive(true);
  test::expect_eq(fac.retal_strength(), 0);

  test::expect_false(ftr.is_laser_on());
  auto afv_ptr = TestShipBuilder(ShipType::OTYPE_AFV)
                     .owned_by(2)
                     .landed_on(1, 1, {0, 0})
                     .with_guns(guntype_t::LIGHT, 2, ActiveBattery::PRIMARY)
                     .with_crew(1, 0)
                     .with_destruct(5)
                     .with_retaliate(5)
                     .build_in_memory();
  Ship& afv = *afv_ptr;
  test::expect_eq(afv.retal_strength(), 2);
  test::expect_eq(ftr.retal_strength(), 2);
  test::expect_eq(ftr.check_retal_strength(), 0);
  ftr.set_active(true);
  ftr.mark_destroyed();
  test::expect_eq(ftr.check_retal_strength(), 0);
  ftr.admin_override_alive(true);
  ftr.install_laser();
  ftr.set_fire_laser(4);
  ftr.set_max_fuel(100);
  ftr.admin_override_fuel(50.0);
  test::expect_eq(ftr.check_retal_strength(), 4);
  ftr.consume_weapon_resources(2, false);
  ftr.set_fire_laser(0);
  ftr.consume_weapon_resources(2, true);
  ftr.consume_weapon_resources(1, false);

  auto ov_ptr = TestShipBuilder(ShipType::STYPE_CARGO)
                    .owned_by(2)
                    .with_max_resource(20)
                    .with_resource(0)
                    .with_max_fuel(20.0)
                    .with_fuel(0.0)
                    .with_max_crew(20)
                    .with_crew(0, 0)
                    .with_max_destruct(20)
                    .with_destruct(0)
                    .build_in_memory();
  Ship& ov = *ov_ptr;
  test::expect_false(ov.is_overloaded());
  ov.admin_override_resource(20);
  ov.set_max_resource(10);
  test::expect_true(ov.is_overloaded());
  ov.admin_override_resource(0);
  ov.admin_override_fuel(20.0);
  ov.set_max_fuel(10);
  test::expect_true(ov.is_overloaded());
  ov.admin_override_fuel(0.0);
  ov.add_popn(15, 1.0);
  ov.set_max_crew(10);
  test::expect_true(ov.is_overloaded());
  ov.add_popn(-15, 1.0);
  ov.admin_override_destruct(15);
  ov.set_max_destruct(10);
  test::expect_true(ov.is_overloaded());

  test::expect_true(ftr.can_navigate());
  test::expect_false(fac.can_navigate());
  test::expect_true(terra.can_navigate());
  auto vn_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_VN, Recipient{player_t{2}, Race::leader_id});
  auto& vn = *vn_ptr->as<VonNeumannShip>();
  test::expect_false(vn.can_navigate());
  auto bers_nav_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_BERS, Recipient{player_t{2}, Race::leader_id});
  test::expect_false(bers_nav_ptr->can_navigate());
  auto crippled_ftr = ShipFactory::create_from_template(
      ShipType::STYPE_FIGHTER, Recipient{player_t{2}, Race::leader_id});
  crippled_ftr->set_max_speed(0);
  test::expect_false(crippled_ftr->can_navigate());
  test::expect_false(ftr.can_aim());
  test::expect_true(mirror.can_aim());
  test::expect_false(vn.can_aim());
  test::expect_true(ftr.is_exploration_capable());
  test::expect_true(
      ShipFactory::create_from_template(ShipType::OTYPE_PROBE,
                                        Recipient{player_t{2}, Race::leader_id})
          ->is_exploration_capable());
  test::expect_false(
      ShipFactory::create_from_template(ShipType::STYPE_FIGHTER,
                                        Recipient{player_t{2}, Race::leader_id})
          ->is_exploration_capable());

  auto shuttle_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                         .owned_by(2)
                         .in_star_orbit(1)
                         .with_max_resource(10)
                         .with_resource(10)
                         .build_in_memory();
  Ship& shuttle = *shuttle_ptr;
  shuttle.add_resource(5);
  test::expect_eq(shuttle.resource(), 15);
  shuttle.dock_into_carrier(1);
  shuttle.add_resource(5);
  test::expect_eq(shuttle.resource(), 15);

  // Factory hull capacities remain fixed to OTYPE_FACTORY template regardless
  // of manufactured blueprint capacities
  auto fac_ship = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{2}, Race::leader_id});
  const auto& fac_tmpl = ship_template(ShipType::OTYPE_FACTORY);
  fac_ship->as<FactoryShip>()->configure_blueprint(ShipType::STYPE_FIGHTER);
  test::expect_eq(fac_ship->as<FactoryShip>()->blueprint().max_crew, 1);
  test::expect_eq(fac_ship->max_crew(), fac_tmpl.max_crew);
  test::expect_eq(fac_ship->max_crew_capacity(), fac_tmpl.max_crew);
  fac_ship->add_popn(15, 1.5);
  test::expect_eq(fac_ship->popn(), 15);
  fac_ship->as<FactoryShip>()->configure_blueprint(ShipType::STYPE_DREADNT);
  test::expect_eq(fac_ship->max_crew_capacity(), fac_tmpl.max_crew);
  test::expect_eq(fac_ship->max_resource_capacity(), fac_tmpl.max_resource);
  expect_near(fac_ship->max_fuel_capacity(), fac_tmpl.max_fuel);
  test::expect_eq(fac_ship->max_destruct_capacity(), fac_tmpl.max_destruct);
  test::expect_eq(fac_ship->max_hangar(), fac_tmpl.max_hangar);
  test::expect_false(fac_ship->can_fit_in_hangar(1));

  // Fractional destination fuel does not destroy transferred fuel
  auto src_tanker = ShipFactory::create_from_template(
      ShipType::STYPE_TANKER, Recipient{player_t{2}, Race::leader_id});
  auto dst_shuttle = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  src_tanker->admin_override_fuel(10.0);
  dst_shuttle->admin_override_fuel(dst_shuttle->max_fuel_capacity() - 0.4);
  const double total_fuel_before = src_tanker->fuel() + dst_shuttle->fuel();
  test::expect_eq(
      src_tanker->transfer_cargo_to(*dst_shuttle, ShipCargoType::Fuel, 5, 1.0),
      0);
  expect_near(src_tanker->fuel() + dst_shuttle->fuel(), total_fuel_before);

  // Radiation casualties conserve ship mass for non-unit race mass
  seed_rand(42);
  auto rad_cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  rad_cruiser->add_popn(40, 2.5);
  rad_cruiser->add_troops(10, 2.5);
  rad_cruiser->apply_radiation(50);
  test::expect_true(rad_cruiser->prepare_for_flight(true, 2.5) ||
                    !rad_cruiser->active());
  expect_near(rad_cruiser->crew_mass(),
              (static_cast<double>(rad_cruiser->popn()) +
               static_cast<double>(rad_cruiser->troops())) *
                  2.5);
  expect_near(rad_cruiser->mass(), rad_cruiser->local_mass());

  // Clamped speed, retaliate, battery collateral damage, and max_fuel override
  auto clamped_ptr = TestShipBuilder(ShipType::STYPE_CRUISER)
                         .owned_by(2)
                         .with_destruct(0)
                         .with_fuel(0.0)
                         .build_in_memory();
  Ship& clamped = *clamped_ptr;
  clamped.set_max_speed(speed_t{4});
  clamped.set_speed(speed_t{9});
  test::expect_eq(clamped.speed(), speed_t{4});
  clamped.set_max_speed(speed_t{2});
  test::expect_eq(clamped.speed(), speed_t{2});

  clamped.set_primary_battery(4, guntype_t::MEDIUM);
  clamped.set_secondary_battery(3, guntype_t::LIGHT);
  clamped.set_active_battery(ActiveBattery::PRIMARY);
  clamped.set_retaliate(10);
  test::expect_eq(clamped.retaliate(), 4);
  test::expect_eq(clamped.damage_primary_guns(2), 2);
  test::expect_eq(clamped.retaliate(), 2);
  clamped.set_active_battery(ActiveBattery::SECONDARY);
  clamped.set_retaliate(3);
  test::expect_eq(clamped.damage_secondary_guns(2), 2);
  test::expect_eq(clamped.retaliate(), 1);
  clamped.set_active_battery(ActiveBattery::NONE);
  clamped.set_retaliate(5);
  test::expect_eq(clamped.retaliate(), 0);

  clamped.admin_override_max_fuel(100.0);
  clamped.admin_override_fuel(80.0);
  clamped.admin_override_max_fuel(30.0);
  expect_near(clamped.fuel(), 30.0);
  expect_near(clamped.mass(), clamped.local_mass());
}

void test_ship_constructor_lockdown_and_polymorphic_clone() {
  static_assert(std::is_aggregate_v<ship_struct>);
  static_assert(!std::is_reference_v<decltype(std::declval<Ship&>().mass())>);
  static_assert(!std::is_default_constructible_v<Ship>);
  static_assert(!std::is_constructible_v<Ship, ship_struct>);
  static_assert(!std::is_copy_constructible_v<Ship>);
  static_assert(!std::is_copy_assignable_v<Ship>);
  static_assert(!std::is_move_constructible_v<Ship>);
  static_assert(!std::is_move_assignable_v<Ship>);

  static_assert(!std::is_default_constructible_v<FactoryShip>);
  static_assert(!std::is_constructible_v<FactoryShip, ship_struct>);
  static_assert(!std::is_copy_constructible_v<FactoryShip>);
  static_assert(!std::is_copy_assignable_v<FactoryShip>);
  static_assert(!std::is_move_constructible_v<FactoryShip>);
  static_assert(!std::is_move_assignable_v<FactoryShip>);

  static_assert(!std::is_default_constructible_v<VonNeumannShip>);
  static_assert(!std::is_constructible_v<VonNeumannShip, ship_struct>);
  static_assert(!std::is_default_constructible_v<BerserkerShip>);
  static_assert(!std::is_default_constructible_v<SpaceMirrorShip>);
  static_assert(!std::is_default_constructible_v<SporePodShip>);
  static_assert(!std::is_default_constructible_v<CanisterShip>);
  static_assert(!std::is_default_constructible_v<MissileShip>);
  static_assert(!std::is_default_constructible_v<MineShip>);
  static_assert(!std::is_default_constructible_v<TerraformerShip>);
  static_assert(!std::is_default_constructible_v<GroundPlowShip>);
  static_assert(!std::is_default_constructible_v<TransporterShip>);
  static_assert(!std::is_default_constructible_v<ToxicWasteShip>);

  static_assert(std::is_constructible_v<SimulatedShip, const Ship&>);
  static_assert(!std::is_default_constructible_v<SimulatedShip>);
  static_assert(!std::is_copy_constructible_v<SimulatedShip>);
  static_assert(!std::is_copy_assignable_v<SimulatedShip>);
  static_assert(!std::is_move_constructible_v<SimulatedShip>);
  static_assert(!std::is_move_assignable_v<SimulatedShip>);
  static_assert(!std::is_reference_v<decltype(std::declval<Ship&>().type())>);

  static_assert(std::is_aggregate_v<ship_struct>);
  static_assert(std::is_default_constructible_v<ship_struct>);
  static_assert(!std::is_default_constructible_v<InStar>);
  static_assert(!std::is_default_constructible_v<OrbitingPlanet>);
  static_assert(!std::is_default_constructible_v<Moored>);
  static_assert(!std::is_default_constructible_v<Landed>);
  static_assert(!std::is_default_constructible_v<Berthed>);
  static_assert(!std::is_default_constructible_v<StarDestination>);
  static_assert(!std::is_default_constructible_v<PlanetDestination>);
  static_assert(!std::is_default_constructible_v<ShipTarget>);
  static_assert(std::is_default_constructible_v<OrbitalFrame>);
  static_assert(std::is_default_constructible_v<FlightOrder>);
  static_assert(std::is_default_constructible_v<ShipLocation>);
  static_assert(!InStar::try_from(starnum_t{0}).has_value());
  static_assert(InStar::try_from(starnum_t{1}) == InStar{starnum_t{1}});
  static_assert(!Moored::try_from(DeepSpace{}, shipnum_t{0}).has_value());
  static_assert(Moored::try_from(DeepSpace{}, shipnum_t{2}) ==
                Moored{DeepSpace{}, shipnum_t{2}});
  static_assert(!Berthed::try_from(shipnum_t{0}).has_value());
  static_assert(Berthed::try_from(shipnum_t{3}) == Berthed{shipnum_t{3}});
  static_assert(!StarDestination::try_from(starnum_t{0}).has_value());
  static_assert(StarDestination::try_from(starnum_t{4}) ==
                StarDestination{starnum_t{4}});
  static_assert(!ShipTarget::try_from(shipnum_t{0}).has_value());
  static_assert(ShipTarget::try_from(shipnum_t{5}) == ShipTarget{shipnum_t{5}});
  []<typename T = Ship, typename Sim = SimulatedShip, typename F = ShipFactory,
     typename SP = ShipPersistence> {
    static_assert(!requires(const T& s) { s.to_struct(); });
    static_assert(!requires(const T& s) { s.get_struct(); });
    static_assert(!requires(ship_struct d) { F::create(d); });
    static_assert(!requires(const T& s) { T{s}; });
    static_assert(!requires(T& a, const T& b) { a = b; });
    static_assert(!requires(const Sim& s) { Sim{s}; });
    static_assert(!requires(Sim& a, const Sim& b) { a = b; });
    static_assert(!requires(const Sim& s) { SP::to_struct(s); });
    static_assert(!requires(Sim&& s) { SP::to_struct(std::move(s)); });
  }();

  // Polymorphic clone preserves dynamic FactoryShip vtable and blueprint
  auto fac = TestShipBuilder(ShipType::OTYPE_FACTORY)
                 .numbered(42)
                 .owned_by(2, 1)
                 .with_on(true)
                 .build_in_memory();
  fac->as<FactoryShip>()->configure_blueprint(ShipType::STYPE_CRUISER, nullptr,
                                              "Vanguard");
  auto* fac_ship = fac->as<FactoryShip>();
  const ship_size_t base_fac_size = fac->Ship::calculate_size();
  // Online on planet uses base hull size; offline in carrier uses base hull
  // size; online inside a Habitat uses online_habitat_size()
  fac->place_on_planet(PlanetId{1, 1}, {0, 0});
  test::expect_eq(fac->calculate_size(), base_fac_size);
  fac->dock_into_carrier(shipnum_t{99});
  fac->power_off();
  test::expect_eq(fac->calculate_size(), base_fac_size);
  fac->power_on();
  test::expect_eq(fac->calculate_size(), fac_ship->online_habitat_size());
  test::expect_gt(fac_ship->online_habitat_size(), base_fac_size);

  auto fac_clone = fac->clone();
  test::expect_ne(fac_clone->as<FactoryShip>(), nullptr);
  test::expect_eq(fac_clone->number(), shipnum_t{42});
  test::expect_eq(fac_clone->as<FactoryShip>()->blueprint().shipclass,
                  "Vanguard");
  test::expect_eq(fac_clone->effective_cost(), fac->effective_cost());

  // Ship::is_operational_starport() MC/DC: alive, damage, is_starport, and
  // ground-only landed requirement
  auto gov = TestShipBuilder(ShipType::OTYPE_GOV).owned_by(2).build_in_memory();
  test::expect_false(gov->is_operational_starport());
  gov->place_on_planet(PlanetId{1, 1}, {0, 0});
  test::expect_true(gov->is_operational_starport());
  gov->admin_override_damage(10);
  test::expect_false(gov->is_operational_starport());
  gov->admin_override_damage(0);
  gov->admin_destroy();
  test::expect_false(gov->is_operational_starport());
  auto hab =
      TestShipBuilder(ShipType::STYPE_HABITAT).owned_by(2).build_in_memory();
  test::expect_true(hab->is_operational_starport());
  test::expect_false(fac->is_operational_starport());

  // ShipTemplate::has_engines() and Ship::can_launch_into_space()
  test::expect_true(ship_template(ShipType::STYPE_SHUTTLE).has_engines());
  test::expect_true(ship_template(ShipType::OTYPE_CANIST).has_engines());
  test::expect_false(ship_template(ShipType::OTYPE_PLANDEF).has_engines());
  test::expect_false(ship_template(ShipType::OTYPE_AFV).has_engines());
  test::expect_true(hab->can_launch_into_space());
  test::expect_false(gov->can_launch_into_space());
  test::expect_false(fac->can_launch_into_space());

  // Ship::can_be_activated_in_hangar() (polymorphic: true only on FactoryShip)
  test::expect_true(fac->can_be_activated_in_hangar());
  test::expect_false(hab->can_be_activated_in_hangar());
  test::expect_false(gov->can_be_activated_in_hangar());

  // SimulatedShip::clone preserves simulation guard and source_ship_number
  SimulatedShip sim{*fac};
  auto sim_clone = sim.clone();
  test::expect_true(sim_clone->is_simulation());
  test::expect_eq(sim_clone->number(), shipnum_t{0});
  test::expect_eq(
      static_cast<const SimulatedShip&>(*sim_clone).source_ship_number(),
      shipnum_t{42});
  const Ship& sim_as_ship = sim;
  Ship& sim_as_mut_ship = sim;
  []<typename Sim = SimulatedShip> {
    static_assert(!requires(Sim& s) { s.template as<FactoryShip>(); });
    static_assert(!requires(const Sim& s) { s.template as<FactoryShip>(); });
  }();
  test::expect_throws<std::logic_error>(
      [&]() { (void)sim_as_mut_ship.as<FactoryShip>(); });
  test::expect_throws<std::logic_error>(
      [&]() { (void)sim_as_ship.as<FactoryShip>(); });
  test::expect_throws<std::logic_error>(
      [&]() { (void)sim_as_mut_ship.as<MineShip>(); });
  test::expect_throws<std::logic_error>(
      [&]() { (void)sim_as_ship.as<MineShip>(); });
  test::expect_throws<std::logic_error>(
      [&]() { (void)sim_clone->as<FactoryShip>(); });

  // Non-simulation Ship subclass whose dynamic type disagrees with ShipType
  // throws std::logic_error instead of performing an invalid static_cast.
  struct MismatchedShip final : Ship {
    MismatchedShip() : Ship(ship_struct{.type = ShipType::OTYPE_FACTORY}) {}
  };
  MismatchedShip mismatched{};
  const MismatchedShip& const_mismatched = mismatched;
  test::expect_eq(mismatched.as<MineShip>(), nullptr);
  test::expect_eq(const_mismatched.as<MineShip>(), nullptr);
  test::expect_throws<std::logic_error>(
      [&]() { (void)mismatched.as<FactoryShip>(); });
  test::expect_throws<std::logic_error>(
      [&]() { (void)const_mismatched.as<FactoryShip>(); });

  test::expect_throws<std::logic_error>(
      [&]() { (void)ShipPersistence::to_struct(sim_as_ship); });
  test::expect_throws<std::logic_error>(
      [&]() { (void)ShipPersistence::to_struct(*sim_clone); });
}

void test_ship_turn_mutators() {
  // 1. repair_hull(): guards, free/docked paths, paid/partial/zero-yield paths
  auto undamaged = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                       .owned_by(2)
                       .with_resource(20)
                       .with_damage(0)
                       .build_in_memory();
  test::expect_eq(undamaged->repair_hull(1, false), 0);
  test::expect_eq(undamaged->repair_hull(0, false), 0);
  undamaged->admin_override_damage(30);
  test::expect_eq(undamaged->repair_hull(0, false), 0);
  test::expect_eq(undamaged->damage(), 30);

  auto probe = TestShipBuilder(ShipType::OTYPE_PROBE)
                   .owned_by(2)
                   .with_damage(40)
                   .with_resource(50)
                   .build_in_memory();
  test::expect_eq(probe->repair_hull(1, false), 0);
  test::expect_eq(probe->resource(), 50);

  auto station = TestShipBuilder(ShipType::STYPE_STATION)
                     .owned_by(2)
                     .with_damage(40)
                     .with_resource(0)
                     .build_in_memory();
  test::expect_eq(station->repair_hull(1, false), 25);
  test::expect_eq(station->damage(), 15);
  test::expect_eq(station->resource(), 0);

  auto docked_shuttle = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                            .owned_by(2)
                            .with_damage(40)
                            .with_resource(0)
                            .with_crew(0, 0)
                            .build_in_memory();
  test::expect_eq(docked_shuttle->repair_hull(1, true), 25);
  test::expect_eq(docked_shuttle->damage(), 15);

  auto cruiser = TestShipBuilder(ShipType::STYPE_CRUISER)
                     .owned_by(2)
                     .with_damage(50)
                     .with_crew(20, 0)
                     .with_max_crew(20)
                     .with_resource(100)
                     .build_in_memory();
  const double cruiser_mass_before = cruiser->mass();
  const int repaired = cruiser->repair_hull(1, false);
  test::expect_gt(repaired, 0);
  test::expect_lt(cruiser->resource(), 100);
  expect_near(cruiser->mass(),
              cruiser_mass_before -
                  (100.0 - static_cast<double>(cruiser->resource())) *
                      MASS_RESOURCE);

  auto low_res_cruiser = TestShipBuilder(ShipType::STYPE_CRUISER)
                             .owned_by(2)
                             .with_damage(50)
                             .with_crew(20, 0)
                             .with_max_crew(20)
                             .with_resource(0)
                             .build_in_memory();
  test::expect_eq(low_res_cruiser->repair_hull(1, false), 0);
  test::expect_eq(low_res_cruiser->damage(), 50);
  low_res_cruiser->admin_override_resource(10);
  test::expect_gt(low_res_cruiser->repair_hull(1, false), 0);
  test::expect_eq(low_res_cruiser->resource(), 0);

  // 2. produce_ordnance(): edge guards, saturation, stochastic zero, and cap
  seed_rand(42);
  auto wplant = TestShipBuilder(ShipType::OTYPE_WPLANT)
                    .owned_by(2)
                    .with_crew(100, 0)
                    .with_max_crew(100)
                    .with_fuel(50.0)
                    .with_resource(50)
                    .build_in_memory();
  test::expect_eq(wplant->produce_ordnance(20.0, 0), 0);
  wplant->admin_override_damage(100);
  test::expect_eq(wplant->produce_ordnance(20.0, 10), 0);
  wplant->admin_override_damage(0);
  wplant->clear_crew();
  test::expect_eq(wplant->produce_ordnance(20.0, 10), 0);
  wplant->add_popn(100, 1.0);
  test::expect_eq(wplant->produce_ordnance(0.0, 10), 0);
  test::expect_eq(wplant->produce_ordnance(-5.0, 10), 0);

  // Extreme tech saturates max_by_tech cleanly; max_output bounds production
  const resource_t extreme_out = wplant->produce_ordnance(1e30, 3);
  test::expect_gt(extreme_out, 0);
  test::expect_le(extreme_out, 3);
  test::expect_eq(wplant->resource(), 50 - extreme_out * RES_COST_WPLANT);
  expect_near(wplant->fuel(),
              50.0 - static_cast<double>(extreme_out) * FUEL_COST_WPLANT);
  expect_near(wplant->mass(), wplant->local_mass());

  // Fractional expected batches can roll 0 and must conserve inputs
  auto weak_wplant = TestShipBuilder(ShipType::OTYPE_WPLANT)
                         .owned_by(2)
                         .with_crew(1, 0)
                         .with_max_crew(100)
                         .with_fuel(10.0)
                         .with_resource(10)
                         .with_damage(99)
                         .build_in_memory();
  bool saw_zero_roll = false;
  for (int i = 0; i < 64; ++i) {
    const resource_t res_before = weak_wplant->resource();
    const double fuel_before = weak_wplant->fuel();
    if (weak_wplant->produce_ordnance(20.0, 10) == 0) {
      test::expect_eq(weak_wplant->resource(), res_before);
      expect_near(weak_wplant->fuel(), fuel_before);
      saw_zero_roll = true;
      break;
    }
  }
  test::expect_true(saw_zero_roll);

  // 3. synthesize_habitat_resources(): offline, probe, 0-fuel, partial capacity
  auto hab = TestShipBuilder(ShipType::STYPE_HABITAT)
                 .owned_by(2)
                 .with_on(false)
                 .with_crew(1000, 0)
                 .with_max_crew(1000)
                 .with_fuel(100.0)
                 .with_max_resource(500)
                 .with_resource(498)
                 .build_in_memory();
  test::expect_eq(hab->synthesize_habitat_resources(), 0);
  test::expect_eq(probe->synthesize_habitat_resources(), 0);
  hab->power_on();
  hab->admin_override_fuel(0.0);
  test::expect_eq(hab->synthesize_habitat_resources(), 0);
  hab->admin_override_fuel(100.0);
  const double hab_mass_before = hab->mass();
  const resource_t synth = hab->synthesize_habitat_resources();
  test::expect_eq(synth, 2);
  test::expect_eq(hab->resource(), 500);
  expect_near(hab->fuel(), 100.0 - (2.0 / HABITAT_PROD_RATE));
  expect_near(hab->mass(), hab_mass_before + 2.0 * MASS_RESOURCE -
                               (2.0 / HABITAT_PROD_RATE) * MASS_FUEL);

  // 4. breed_crew(): guards, birthrate clamping, and mass conservation
  test::expect_eq(probe->breed_crew(0.5, 2.5), 0);
  hab->clear_crew();
  test::expect_eq(hab->breed_crew(0.5, 2.5), 0);
  hab->add_popn(950, 2.5);
  test::expect_eq(hab->breed_crew(0.0, 2.5), 0);
  test::expect_eq(hab->breed_crew(-0.5, 2.5), 0);
  test::expect_eq(
      hab->breed_crew(std::numeric_limits<double>::quiet_NaN(), 2.5), 0);
  const population_t bred = hab->breed_crew(0.5, 2.5);
  test::expect_gt(bred, 0);
  test::expect_le(hab->popn(), hab->max_crew_capacity());
  expect_near(hab->crew_mass(), static_cast<double>(hab->popn()) * 2.5);
  expect_near(hab->mass(), hab->local_mass());
}

void test_ship_order_hangar_and_aim_lockdown() {
  static_assert(
      !std::is_reference_v<decltype(std::declval<Ship&>().retaliate())>);
  static_assert(!std::is_reference_v<decltype(std::declval<Ship&>().speed())>);
  static_assert(
      !std::is_reference_v<decltype(std::declval<Ship&>().merchant())>);
  static_assert(!std::is_reference_v<decltype(std::declval<Ship&>().hangar())>);
  static_assert(
      !std::is_reference_v<decltype(std::declval<Ship&>().max_hangar())>);
  static_assert(
      !std::is_reference_v<decltype(std::declval<Ship&>().resource())>);
  static_assert(
      !std::is_reference_v<decltype(std::declval<Ship&>().destruct())>);
  static_assert(!std::is_reference_v<decltype(std::declval<Ship&>().popn())>);
  static_assert(!std::is_reference_v<decltype(std::declval<Ship&>().troops())>);

  // 1. merchant() std::optional validation & can_land() enforcement
  auto shuttle = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  test::expect_eq(shuttle->merchant(), std::nullopt);
  test::expect_false(shuttle->set_merchant_route(0));
  test::expect_false(shuttle->set_merchant_route(MAX_ROUTES + 1));
  test::expect_true(shuttle->set_merchant_route(2));
  test::expect_eq(shuttle->merchant(), std::optional<int>{2});
  test::expect_true(shuttle->set_merchant_route(std::nullopt));
  test::expect_eq(shuttle->merchant(), std::nullopt);

  auto carrier = ShipFactory::create_from_template(
      ShipType::STYPE_CARRIER, Recipient{player_t{2}, Race::leader_id});
  test::expect_false(carrier->set_merchant_route(1));
  test::expect_eq(carrier->merchant(), std::nullopt);

  // Corrupt stored merchant fields filter safely in merchant()
  auto corrupt_over = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  auto over_raw = ShipPersistence::to_struct(*corrupt_over);
  over_raw.merchant = MAX_ROUTES + 1;
  auto over_ship = ShipPersistence::from_struct(over_raw);
  test::expect_eq(over_ship->merchant(), std::nullopt);

  auto orb_raw = ShipPersistence::to_struct(*carrier);
  orb_raw.merchant = 1;
  auto orb_ship = ShipPersistence::from_struct(orb_raw);
  test::expect_eq(orb_ship->merchant(), std::nullopt);

  // 2. Hangar capacity & override clamping
  carrier->admin_override_max_hangar(20);
  carrier->admin_override_hangar(50);
  test::expect_eq(carrier->hangar(), hangar_t{20});
  carrier->adjust_hangar(-30);
  test::expect_eq(carrier->hangar(), hangar_t{0});
  carrier->adjust_hangar(12);
  test::expect_eq(carrier->hangar(), hangar_t{12});
  carrier->adjust_hangar(50);
  test::expect_eq(carrier->hangar(), hangar_t{20});
  carrier->admin_override_max_hangar(8);
  test::expect_eq(carrier->max_hangar(), hangar_t{8});
  test::expect_eq(carrier->hangar(), hangar_t{8});
  carrier->adjust_hangar(-3);
  test::expect_eq(carrier->hangar(), hangar_t{5});
  carrier->adjust_hangar(std::numeric_limits<ship_size_t>::min());
  test::expect_eq(carrier->hangar(), hangar_t{0});
  carrier->adjust_hangar(std::numeric_limits<ship_size_t>::max());
  test::expect_eq(carrier->hangar(), hangar_t{8});

  static_assert(!std::is_convertible_v<hangar_t, armor_t>);
  test::expect_eq(hangar_t::try_from(-1), std::nullopt);
  test::expect_eq(hangar_t::try_from(hangar_t::max() + 1), std::nullopt);
  test::expect_eq(hangar_t::try_from(0), std::optional<hangar_t>{0});
  test::expect_eq(hangar_t::try_from(hangar_t::max()),
                  std::optional<hangar_t>{hangar_t::max()});
  test::expect_eq(hangar_t::clamped(-5), hangar_t{0});
  test::expect_eq(hangar_t::clamped(hangar_t::max() + 50), hangar_t::max());
  test::expect_throws<std::out_of_range>([] { (void)hangar_t{-1}; });
  test::expect_throws<std::out_of_range>(
      [] { (void)hangar_t{hangar_t::max() + 1}; });

  // 3. can_aim() delegates cleanly to
  // ShipTypeTraits<SpaceMirrorShip>::matches()
  for (ShipType aim_type : {ShipType::STYPE_MIRROR, ShipType::OTYPE_STELE,
                            ShipType::OTYPE_GTELE, ShipType::OTYPE_TRACT}) {
    test::expect_true(ShipFactory::create_from_template(
                          aim_type, Recipient{player_t{2}, Race::leader_id})
                          ->can_aim());
  }
  test::expect_false(
      ShipFactory::create_from_template(ShipType::STYPE_CARRIER,
                                        Recipient{player_t{2}, Race::leader_id})
          ->can_aim());

  // 4. Crew overrides respect joint crew capacity & maintain crew_mass
  auto transport = TestShipBuilder(ShipType::STYPE_CRUISER)
                       .owned_by(2)
                       .with_max_crew(100)
                       .build_in_memory();
  transport->admin_override_crew(60, 40, 2.0);
  test::expect_eq(transport->popn(), 60u);
  test::expect_eq(transport->troops(), 40u);
  expect_near(transport->crew_mass(), 200.0);

  transport->admin_override_popn(90, 2.0);
  test::expect_eq(transport->popn(), 60u);
  transport->admin_override_troops(10, 2.0);
  test::expect_eq(transport->troops(), 10u);
  expect_near(transport->crew_mass(), 140.0);
  transport->admin_override_popn(-5, 2.0);
  test::expect_eq(transport->popn(), 0u);
  expect_near(transport->crew_mass(), 20.0);
  expect_near(transport->mass(), transport->local_mass());

  transport->set_max_crew(5);
  test::expect_eq(transport->available_crew(), 0);
  test::expect_eq(transport->available_mil(), 5);
  transport->admin_override_popn(10, 2.0);
  test::expect_eq(transport->popn(), 0u);
}

void test_ship_special_and_subclass_helpers() {
  static_assert(
      std::is_const_v<
          std::remove_reference_t<decltype(std::declval<Ship&>().special())>>);

  // 1. apply_supernova_damage(): guards, partial armor scaling, terminal kill
  auto cruiser = TestShipBuilder(ShipType::STYPE_CRUISER)
                     .owned_by(2)
                     .with_armor(4)
                     .with_damage(0)
                     .build_in_memory();
  const auto zero_stage = cruiser->apply_supernova_damage(0, 1);
  test::expect_eq(zero_stage.damage_applied, 0);
  test::expect_false(zero_stage.destroyed);
  test::expect_eq(cruiser->apply_supernova_damage(2, 0).damage_applied, 0);
  const auto partial_nova = cruiser->apply_supernova_damage(5, 1);
  test::expect_eq(partial_nova.damage_applied, 5);
  test::expect_false(partial_nova.destroyed);
  const auto lethal_nova = cruiser->apply_supernova_damage(1000, 1);
  test::expect_true(lethal_nova.destroyed);
  test::expect_true(cruiser->apply_supernova_damage(0, 1).destroyed);
  auto max_armor = TestShipBuilder(ShipType::STYPE_CRUISER)
                       .owned_by(2)
                       .with_armor(std::numeric_limits<armor_t>::max())
                       .with_damage(0)
                       .build_in_memory();
  test::expect_eq(max_armor->effective_armor(),
                  std::numeric_limits<armor_t>::max());
  test::expect_eq(max_armor->apply_supernova_damage(5, 1).damage_applied, 0);

  // 2. is_valid_capital_site(): landed, null carrier, habitat scopes, carrier
  auto gov = ShipFactory::create_from_template(
      ShipType::OTYPE_GOV, Recipient{player_t{2}, Race::leader_id});
  auto star_hab = ShipFactory::create_from_template(
      ShipType::STYPE_HABITAT, Recipient{player_t{2}, Race::leader_id});
  star_hab->set_number(10);
  star_hab->enter_star_orbit(1);
  auto plan_hab = ShipFactory::create_from_template(
      ShipType::STYPE_HABITAT, Recipient{player_t{2}, Race::leader_id});
  plan_hab->set_number(10);
  plan_hab->enter_planet_orbit(PlanetId{1, 1});
  auto deep_hab = ShipFactory::create_from_template(
      ShipType::STYPE_HABITAT, Recipient{player_t{2}, Race::leader_id});
  deep_hab->set_number(10);
  deep_hab->enter_deep_space();
  auto berthed_hab = ShipFactory::create_from_template(
      ShipType::STYPE_HABITAT, Recipient{player_t{2}, Race::leader_id});
  berthed_hab->set_number(10);
  berthed_hab->enter_star_orbit(1);
  berthed_hab->dock_into_carrier(20);
  auto carrier = ShipFactory::create_from_template(
      ShipType::STYPE_CARRIER, Recipient{player_t{2}, Race::leader_id});
  carrier->set_number(10);
  carrier->enter_planet_orbit(PlanetId{1, 1});
  auto wrong_hab = ShipFactory::create_from_template(
      ShipType::STYPE_HABITAT, Recipient{player_t{2}, Race::leader_id});
  wrong_hab->set_number(11);
  wrong_hab->enter_star_orbit(1);
  auto unnumbered_hab = ShipFactory::create_from_template(
      ShipType::STYPE_HABITAT, Recipient{player_t{2}, Race::leader_id});
  unnumbered_hab->enter_star_orbit(1);

  gov->place_on_planet(PlanetId{1, 1}, {2, 2});
  test::expect_true(gov->is_valid_capital_site(nullptr));
  gov->enter_star_orbit(1);
  test::expect_false(gov->is_valid_capital_site(nullptr));
  gov->dock_into_carrier(10);
  test::expect_false(gov->is_valid_capital_site(nullptr));
  test::expect_false(gov->is_valid_capital_site(carrier.get()));
  test::expect_false(gov->is_valid_capital_site(deep_hab.get()));
  test::expect_false(gov->is_valid_capital_site(berthed_hab.get()));
  test::expect_false(gov->is_valid_capital_site(wrong_hab.get()));
  test::expect_false(gov->is_valid_capital_site(unnumbered_hab.get()));
  test::expect_true(gov->is_valid_capital_site(star_hab.get()));
  test::expect_true(gov->is_valid_capital_site(plan_hab.get()));

  // 3. SporePodShip::warm() and tick_decay()
  seed_rand(42);
  auto pod_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_POD, Recipient{player_t{2}, Race::leader_id});
  auto& pod = *pod_ptr->as<SporePodShip>();
  pod.set_temperature(0);
  test::expect_true(pod.warm(100, 0));
  test::expect_eq(pod.temperature(), 0);
  test::expect_true(pod.warm(100, 1));
  test::expect_gt(pod.temperature(), 0);
  pod.set_temperature(POD_THRESHOLD);
  test::expect_false(pod.warm(100, 1));

  pod.set_decay(0);
  test::expect_true(pod.tick_decay(0));
  test::expect_eq(pod.decay(), 0);
  test::expect_true(pod.tick_decay(1));
  pod.set_decay(POD_DECAY);
  test::expect_false(pod.tick_decay(1));

  // 4. SpaceMirrorShip::strike_ship() and heat_planet_delta()
  auto mirror_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_MIRROR, Recipient{player_t{2}, Race::leader_id});
  auto& mirror = *mirror_ptr->as<SpaceMirrorShip>();
  mirror.set_intensity(100);
  mirror.set_coordinates({0.0, 0.0});
  auto target = TestShipBuilder(ShipType::STYPE_CRUISER)
                    .owned_by(2)
                    .with_damage(0)
                    .with_size(1)
                    .build_in_memory();
  target->admin_override_max_hangar(1);
  target->set_coordinates({0.0, 0.0});
  test::expect_le(mirror.strike_ship(*target).damage_applied, 100);
  test::expect_gt(mirror.heat_planet_delta({10.0, 0.0}), 0);
  test::expect_ge(mirror.heat_planet_delta({PLORBITSIZE * 2.0, 0.0}), 0);

  // 5. MissileShip::resolve_impact_coords() and
  // TerraformerShip::step_ground_order()
  Planet planet{PlanetId{1, 1}};
  planet.set_dimensions(Coordinates{10, 6});
  auto missile_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_MISSILE, Recipient{player_t{2}, Race::leader_id});
  auto& missile = *missile_ptr->as<MissileShip>();
  missile.set_impact_coords(Coordinates{12, 99});
  test::expect_eq(missile.resolve_impact_coords(planet),
                  (std::optional<Coordinates>{Coordinates{2, 5}}));
  missile.set_scatter();
  test::expect_eq(missile.resolve_impact_coords(planet), std::nullopt);

  auto terra_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_TERRA, Recipient{player_t{2}, Race::leader_id});
  auto& terra = *terra_ptr->as<TerraformerShip>();
  terra.place_on_planet(PlanetId{1, 1}, {2, 0});
  terra.set_shipclass("");
  test::expect_eq(terra.step_ground_order(planet).error(),
                  GroundMovementError::EmptyOrders);
  terra.set_shipclass("8");
  terra.set_index(5);
  test::expect_eq(terra.step_ground_order(planet).error(),
                  GroundMovementError::InvalidIndex);
  terra.set_index(0);
  terra.set_shipclass("8c");
  const auto step1 = terra.step_ground_order(planet);
  test::expect_true(step1.has_value());
  test::expect_true(step1->out_of_orders);
  test::expect_eq(terra.step_ground_order(planet)->destination.x, 2);
}

void test_gun_battery_and_navigation_lockdown() {
  static_assert(
      std::same_as<decltype(std::declval<Ship&>().navigation_course()),
                   std::optional<NavigateCourse>>);

  // GunBattery constructor normalizes all invalid combinations
  GunBattery zero_cal{0, guntype_t::HEAVY};
  test::expect_eq(zero_cal.count(), 0);
  test::expect_eq(zero_cal.caliber(), guntype_t::NONE);
  GunBattery valid{3, guntype_t::MEDIUM};
  test::expect_eq(valid.count(), 3);
  test::expect_eq(valid.caliber(), guntype_t::MEDIUM);

  []<typename N = NavigateCourse, typename P = ProtectData> {
    static_assert(!requires(const N& n) { n.speed; });
    static_assert(!requires(const N& n) { n.on; });
    static_assert(!requires(const P& p) { p.on; });
  }();

  // Ship navigation encapsulation: 0 turns clears, >0 turns clears destination
  // and hyperdrive, and non-empty destination clears navigation.
  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  cruiser->install_hyperdrive();
  cruiser->set_star_destination(2);
  test::expect_true(cruiser->engage_hyperdrive());
  test::expect_true(cruiser->set_navigation_course(bearing_t{90}, 2));
  test::expect_eq(cruiser->navigation_course(),
                  (NavigateCourse{.bearing = bearing_t{90}, .turns = 2}));
  test::expect_true(cruiser->destination() == ShipDestination{NoDestination{}});
  test::expect_false(cruiser->hyper_drive().on);

  cruiser->set_destination(NoDestination{});
  test::expect_eq(cruiser->navigation_course(),
                  (NavigateCourse{.bearing = bearing_t{90}, .turns = 2}));
  cruiser->set_star_destination(3);
  test::expect_eq(cruiser->navigation_course(), std::nullopt);
  test::expect_true(cruiser->set_navigation_course(bearing_t{90}, 2));

  cruiser->advance_navigation();
  test::expect_eq(cruiser->navigation_course(),
                  (NavigateCourse{.bearing = bearing_t{90}, .turns = 1}));

  cruiser->advance_navigation();
  test::expect_eq(cruiser->navigation_course(), std::nullopt);

  cruiser->set_navigation_course(bearing_t{180}, 3);
  cruiser->set_navigation_course(bearing_t{180}, 0);
  test::expect_eq(cruiser->navigation_course(), std::nullopt);
}

void test_ship_hyperdrive_lockdown() {
  static_assert(std::is_const_v<std::remove_reference_t<
                    decltype(std::declval<Ship&>().hyper_drive())>>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  // Cannot engage or charge without an installed hyperdrive
  test::expect_false(cruiser->engage_hyperdrive());
  cruiser->charge_hyperdrive();
  test::expect_false(cruiser->hyper_drive().has);
  test::expect_false(cruiser->hyper_drive().on);
  test::expect_eq(cruiser->hyper_drive().charge, 0);
  test::expect_false(cruiser->discharge_hyperdrive());

  // Install, incremental unmounted charge, cap clamping, mutual exclusion with
  // navigate
  cruiser->install_hyperdrive();
  cruiser->dismount_crystal();
  cruiser->charge_hyperdrive();
  test::expect_eq(cruiser->hyper_drive().charge, HYPER_DRIVE_READY_CHARGE);
  cruiser->charge_hyperdrive();  // already at READY -> stays clamped
  test::expect_eq(cruiser->hyper_drive().charge, HYPER_DRIVE_READY_CHARGE);

  cruiser->set_navigation_course(bearing_t{45}, 3);
  test::expect_eq(cruiser->navigation_course(),
                  (NavigateCourse{.bearing = bearing_t{45}, .turns = 3}));
  test::expect_true(cruiser->engage_hyperdrive());
  test::expect_eq(cruiser->navigation_course(), std::nullopt);
  test::expect_true(cruiser->hyper_drive().on);

  // Destroy clears has, on, and charge simultaneously
  cruiser->destroy_hyperdrive();
  test::expect_false(cruiser->hyper_drive().has);
  test::expect_false(cruiser->hyper_drive().on);
  test::expect_eq(cruiser->hyper_drive().charge, 0);
}

void test_ship_protect_lockdown() {
  static_assert(
      std::is_const_v<
          std::remove_reference_t<decltype(std::declval<Ship&>().protect())>>);

  auto escort = TestShipBuilder(ShipType::STYPE_CRUISER)
                    .numbered(5)
                    .owned_by(2)
                    .build_in_memory();
  test::expect_eq(escort->protect().ship, std::nullopt);

  // Reject invalid (<= 0) and self-protect targets
  test::expect_false(escort->set_protect_ship(shipnum_t{0}));
  test::expect_false(escort->set_protect_ship(shipnum_t{5}));
  test::expect_eq(escort->protect().ship, std::nullopt);

  // Assign escort target, toggle combat flags, and clear symmetrically
  test::expect_true(escort->set_protect_ship(shipnum_t{9}));
  test::expect_eq(escort->protect().ship, shipnum_t{9});

  escort->set_planet_defense(true);
  escort->set_evade(true);
  escort->set_auto_retaliate(true);
  test::expect_true(escort->protect().planet);
  test::expect_true(escort->protect().evade);
  test::expect_true(escort->protect().retaliate);

  escort->clear_protect_ship();
  test::expect_eq(escort->protect().ship, std::nullopt);
}

void test_ship_crystal_mount_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().mount())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().mounted())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  // Cannot mount crystal without an installed mount slot (mounted => mount)
  test::expect_false(cruiser->mount());
  test::expect_false(cruiser->mounted());
  test::expect_false(cruiser->mount_crystal());
  test::expect_false(cruiser->mounted());

  // Install crystal mount, mount crystal, and charge hyperdrive + laser
  cruiser->install_crystal_mount();
  test::expect_true(cruiser->mount());
  test::expect_true(cruiser->mount_crystal());
  test::expect_true(cruiser->mounted());
  cruiser->install_hyperdrive();
  cruiser->charge_hyperdrive();
  cruiser->install_laser();
  cruiser->set_fire_laser(5);

  // Dismount clears mounted, discharges hyperdrive, and deactivates laser
  const auto dismount_effect = cruiser->dismount_crystal();
  test::expect_false(cruiser->mounted());
  test::expect_true(cruiser->mount());
  test::expect_true(dismount_effect.hyperdrive_discharged);
  test::expect_true(dismount_effect.laser_deactivated);
  test::expect_eq(cruiser->hyper_drive().charge, 0);
  test::expect_eq(cruiser->fire_laser(), 0u);

  // Shatter on overload clears mounted and fire_laser without discharging hd
  test::expect_true(cruiser->mount_crystal());
  cruiser->charge_hyperdrive();
  cruiser->set_fire_laser(4);
  cruiser->shatter_crystal();
  test::expect_false(cruiser->mounted());
  test::expect_eq(cruiser->fire_laser(), 0u);
  test::expect_eq(cruiser->hyper_drive().charge, HYPER_DRIVE_READY_CHARGE);

  // Check remaining MC/DC branches of dismount_crystal (no laser / off laser)
  const auto no_laser_effect = cruiser->dismount_crystal();
  test::expect_true(no_laser_effect.hyperdrive_discharged);
  test::expect_false(no_laser_effect.laser_deactivated);
  cruiser->destroy_laser();
  const auto unequipped_effect = cruiser->dismount_crystal();
  test::expect_false(unequipped_effect.hyperdrive_discharged);
  test::expect_false(unequipped_effect.laser_deactivated);
}

void test_ship_directed_energy_and_cloak_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().cew())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().cew_range())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().cloak())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().laser())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().focus())>);
  static_assert(!std::is_lvalue_reference_v<
                decltype(std::declval<Ship&>().fire_laser())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});

  // Cannot arm laser or enable focus without an installed combat laser
  test::expect_false(cruiser->laser());
  test::expect_false(cruiser->set_fire_laser(10));
  test::expect_eq(cruiser->fire_laser(), 0);
  test::expect_false(cruiser->set_focus(true));
  test::expect_false(cruiser->focus());

  // Install laser, focus, arm (clamping negative power to 0), then destroy
  cruiser->install_laser();
  test::expect_true(cruiser->laser());
  test::expect_true(cruiser->set_focus(true));
  test::expect_true(cruiser->focus());
  test::expect_true(cruiser->set_fire_laser(-5));
  test::expect_eq(cruiser->fire_laser(), 0);
  test::expect_true(cruiser->set_fire_laser(12));
  test::expect_eq(cruiser->fire_laser(), 12);

  cruiser->destroy_laser();
  test::expect_false(cruiser->laser());
  test::expect_eq(cruiser->fire_laser(), 0);
  test::expect_false(cruiser->focus());

  // CewStrength / CewRange boundary contract (try_from, clamped, fail-fast)
  // and critical-hit destruction, plus cloak lifecycle
  static_assert(!std::is_convertible_v<CewStrength, CewRange>);
  static_assert(!std::is_convertible_v<CewRange, CewStrength>);
  test::expect_eq(CewStrength::try_from(-1), std::nullopt);
  test::expect_eq(CewStrength::try_from(CewStrength::max() + 1), std::nullopt);
  test::expect_eq(CewStrength::try_from(0), std::optional<CewStrength>{0});
  test::expect_eq(CewStrength::try_from(CewStrength::max()),
                  std::optional<CewStrength>{CewStrength::max()});
  test::expect_eq(CewRange::try_from(-1), std::nullopt);
  test::expect_eq(CewRange::try_from(CewRange::max() + 1), std::nullopt);
  test::expect_eq(CewRange::try_from(0), std::optional<CewRange>{0});
  test::expect_eq(CewRange::try_from(CewRange::max()),
                  std::optional<CewRange>{CewRange::max()});
  test::expect_throws<std::out_of_range>([] { (void)CewStrength{-3}; });
  test::expect_throws<std::out_of_range>([] { (void)CewRange{-10}; });
  test::expect_throws<std::out_of_range>([] { (void)CewStrength{50000}; });
  test::expect_throws<std::out_of_range>([] { (void)CewRange{50000}; });
  test::expect_throws<std::out_of_range>(
      [] { (void)CewStrength{std::numeric_limits<std::int32_t>::max()}; });
  test::expect_throws<std::out_of_range>(
      [] { (void)CewRange{std::numeric_limits<std::int32_t>::max()}; });

  cruiser->set_cew_strength(CewStrength::clamped(-3));
  cruiser->set_cew_range(CewRange::clamped(-10));
  test::expect_eq(cruiser->cew(), 0);
  test::expect_eq(cruiser->cew_range(), 0);
  cruiser->set_cew_strength(15);
  cruiser->set_cew_range(200);
  test::expect_eq(cruiser->cew(), 15);
  test::expect_eq(cruiser->cew_range(), 200);

  // Max CEW values must widen before multiplying, and saturate_trunc /
  // checked_trunc must handle NaN, Inf, and 2^63 cleanly.
  cruiser->set_cew_strength(CewStrength::clamped(50000));
  cruiser->set_cew_range(CewRange::clamped(50000));
  test::expect_eq(cruiser->cew(), CewStrength::max());
  test::expect_eq(cruiser->cew_range(), CewRange::max());
  test::expect_true(std::isfinite(raw_cost(*cruiser)));
  test::expect_gt(raw_cost(*cruiser), 300'000.0);
  test::expect_gt(cost(*cruiser), resource_t{300'000});

  const double prev_fuel = cruiser->fuel();
  cruiser->set_max_fuel(std::numeric_limits<double>::max());
  test::expect_eq(cost(*cruiser), std::numeric_limits<resource_t>::max());
  test::expect_eq(cruiser->available_fuel_capacity(),
                  std::numeric_limits<resource_t>::max());
  cruiser->add_fuel(std::numeric_limits<double>::max());
  test::expect_eq(cruiser->fuel_units(),
                  std::numeric_limits<resource_t>::max());
  test::expect_eq(cruiser->available_fuel_capacity(), 0);
  cruiser->consume_fuel(std::numeric_limits<double>::max());
  cruiser->add_fuel(12.9);
  test::expect_eq(cruiser->fuel_units(), 12);
  cruiser->set_max_fuel(0.0);
  test::expect_eq(cruiser->available_fuel_capacity(), 0);
  cruiser->consume_fuel(12.9);
  cruiser->set_max_fuel(ship_template(ShipType::STYPE_CRUISER).max_fuel);
  cruiser->add_fuel(prev_fuel);

  constexpr auto can_saturate = []<typename T>() consteval {
    return requires(double v) { saturate_trunc<T>(v); };
  };
  constexpr auto can_check = []<typename T>() consteval {
    return requires(double v) { checked_trunc<T>(v); };
  };
  static_assert(!can_saturate.operator()<bool>());
  static_assert(!can_check.operator()<char>());
  test::expect_eq(saturate_trunc<std::int32_t>(0.0), 0);
  test::expect_eq(saturate_trunc<std::int32_t>(-0.9), 0);
  test::expect_eq(checked_trunc<std::uint32_t>(-0.9), 0u);
  test::expect_eq(checked_trunc<std::int32_t>(2147483647.0),
                  std::numeric_limits<std::int32_t>::max());
  test::expect_eq(saturate_trunc<std::int32_t>(2147483648.0),
                  std::numeric_limits<std::int32_t>::max());
  test::expect_throws<std::out_of_range>(
      [] { (void)checked_trunc<std::int32_t>(2147483648.0); });
  test::expect_throws<std::out_of_range>(
      [] { (void)checked_trunc<std::uint32_t>(-1.0); });
  test::expect_eq(saturate_trunc<std::int64_t>(0x1p63),
                  std::numeric_limits<std::int64_t>::max());
  test::expect_throws<std::out_of_range>(
      [] { (void)checked_trunc<std::int64_t>(0x1p63); });
  const double below_i64_max = std::nextafter(0x1p63, 0.0);
  test::expect_eq(checked_trunc<std::int64_t>(below_i64_max),
                  static_cast<std::int64_t>(below_i64_max));
  test::expect_eq(checked_trunc<std::int64_t>(-0x1p63),
                  std::numeric_limits<std::int64_t>::min());
  const double below_i64_min =
      std::nextafter(-0x1p63, -std::numeric_limits<double>::infinity());
  test::expect_eq(saturate_trunc<std::int64_t>(below_i64_min),
                  std::numeric_limits<std::int64_t>::min());
  test::expect_throws<std::out_of_range>(
      [below_i64_min] { (void)checked_trunc<std::int64_t>(below_i64_min); });
  test::expect_eq(saturate_trunc<std::uint64_t>(0x1p64),
                  std::numeric_limits<std::uint64_t>::max());
  test::expect_throws<std::out_of_range>(
      [] { (void)checked_trunc<std::uint64_t>(0x1p64); });
  test::expect_eq(
      saturate_trunc<std::int64_t>(std::numeric_limits<double>::infinity()),
      std::numeric_limits<std::int64_t>::max());
  test::expect_eq(
      saturate_trunc<std::int64_t>(-std::numeric_limits<double>::infinity()),
      std::numeric_limits<std::int64_t>::min());
  test::expect_throws<std::invalid_argument>([] {
    (void)saturate_trunc<std::int64_t>(
        std::numeric_limits<double>::quiet_NaN());
  });
  test::expect_throws<std::invalid_argument>([] {
    (void)checked_trunc<std::int64_t>(std::numeric_limits<double>::quiet_NaN());
  });

  // saturate_round / checked_round round halfway away from zero and share the
  // same bool/char, NaN, and 2^63 / 2^64 boundary guarantees.
  constexpr auto can_saturate_round = []<typename T>() consteval {
    return requires(double v) { saturate_round<T>(v); };
  };
  constexpr auto can_check_round = []<typename T>() consteval {
    return requires(double v) { checked_round<T>(v); };
  };
  static_assert(!can_saturate_round.operator()<bool>());
  static_assert(!can_check_round.operator()<char>());
  test::expect_eq(saturate_round<std::int32_t>(0.5), 1);
  test::expect_eq(saturate_round<std::int32_t>(0.49), 0);
  test::expect_eq(saturate_round<std::int32_t>(-0.5), -1);
  test::expect_eq(checked_round<std::uint32_t>(-0.49), 0u);
  test::expect_eq(saturate_round<std::uint32_t>(-0.5), 0u);
  test::expect_throws<std::out_of_range>(
      [] { (void)checked_round<std::uint32_t>(-0.5); });
  test::expect_eq(saturate_round<std::int32_t>(2147483647.5),
                  std::numeric_limits<std::int32_t>::max());
  test::expect_throws<std::out_of_range>(
      [] { (void)checked_round<std::int32_t>(2147483647.5); });
  test::expect_eq(saturate_round<std::int64_t>(0x1p63),
                  std::numeric_limits<std::int64_t>::max());
  test::expect_throws<std::out_of_range>(
      [] { (void)checked_round<std::int64_t>(0x1p63); });
  test::expect_eq(checked_round<std::int64_t>(below_i64_max),
                  static_cast<std::int64_t>(below_i64_max));
  test::expect_eq(saturate_round<std::uint64_t>(0x1p64),
                  std::numeric_limits<std::uint64_t>::max());
  test::expect_throws<std::out_of_range>(
      [] { (void)checked_round<std::uint64_t>(0x1p64); });
  test::expect_throws<std::invalid_argument>([] {
    (void)saturate_round<std::int64_t>(
        std::numeric_limits<double>::quiet_NaN());
  });
  test::expect_throws<std::invalid_argument>([] {
    (void)checked_round<std::int64_t>(std::numeric_limits<double>::quiet_NaN());
  });

  cruiser->set_max_fuel(ship_template(ShipType::STYPE_CRUISER).max_fuel);
  cruiser->destroy_cew();
  test::expect_eq(cruiser->cew(), 0);
  test::expect_eq(cruiser->cew_range(), 0);

  cruiser->install_cloak();
  test::expect_true(cruiser->cloak());
  cruiser->destroy_cloak();
  test::expect_false(cruiser->cloak());
}

void test_ship_battery_mode_and_flags_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().mode())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().bombard())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().examined())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().guns())>);
  static_assert(!std::is_lvalue_reference_v<
                decltype(std::declval<Ship&>().active_battery())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});

  test::expect_false(cruiser->mode());
  cruiser->set_radiative_mode(true);
  test::expect_true(cruiser->mode());
  cruiser->set_radiative_mode(false);
  test::expect_false(cruiser->mode());

  test::expect_false(cruiser->bombard());
  cruiser->set_bombard(true);
  test::expect_true(cruiser->bombard());
  cruiser->set_bombard(false);
  test::expect_false(cruiser->bombard());

  test::expect_false(cruiser->examined());
  cruiser->mark_examined();
  test::expect_true(cruiser->examined());

  // Validate active battery guards against empty PRIMARY/SECONDARY batteries
  cruiser->set_primary_battery(0, guntype_t::NONE);
  cruiser->set_secondary_battery(0, guntype_t::NONE);
  test::expect_false(cruiser->set_active_battery(ActiveBattery::PRIMARY));
  test::expect_false(cruiser->set_active_battery(ActiveBattery::SECONDARY));
  test::expect_true(cruiser->set_active_battery(ActiveBattery::NONE));
  cruiser->set_primary_battery(2, guntype_t::LIGHT);
  test::expect_true(cruiser->set_active_battery(ActiveBattery::PRIMARY));
  test::expect_eq(cruiser->guns(), ActiveBattery::PRIMARY);
  test::expect_eq(cruiser->active_battery(), ActiveBattery::PRIMARY);
  cruiser->set_secondary_battery(1, guntype_t::MEDIUM);
  test::expect_true(cruiser->set_active_battery(ActiveBattery::SECONDARY));
  test::expect_eq(cruiser->guns(), ActiveBattery::SECONDARY);
  test::expect_eq(cruiser->active_battery(), ActiveBattery::SECONDARY);
}

void test_ship_power_switch_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().on())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  test::expect_false(cruiser->on());

  cruiser->power_on();
  test::expect_true(cruiser->on());
  test::expect_false(cruiser->toggle_power());
  test::expect_false(cruiser->on());
  test::expect_true(cruiser->toggle_power());
  test::expect_true(cruiser->on());

  cruiser->power_off();
  test::expect_false(cruiser->on());
}

void test_ship_active_and_notified_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().active())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().notified())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  test::expect_true(cruiser->active());
  cruiser->set_active(false);
  test::expect_false(cruiser->active());
  cruiser->set_active(true);
  test::expect_true(cruiser->active());

  test::expect_false(cruiser->notified());
  cruiser->set_notified(true);
  test::expect_true(cruiser->notified());
  cruiser->set_notified(false);
  test::expect_false(cruiser->notified());
}

void test_ship_alive_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().alive())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  test::expect_true(cruiser->alive());
  cruiser->mark_destroyed();
  test::expect_false(cruiser->alive());
  cruiser->admin_override_alive(true);
  test::expect_true(cruiser->alive());
}

void test_ship_identity_and_designation_lockdown() {
  static_assert(
      std::is_const_v<
          std::remove_reference_t<decltype(std::declval<Ship&>().name())>>);
  static_assert(std::is_const_v<std::remove_reference_t<
                    decltype(std::declval<Ship&>().shipclass())>>);
  static_assert(!std::is_lvalue_reference_v<
                decltype(std::declval<Ship&>().build_type())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().number())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  test::expect_eq(cruiser->build_type(), ShipType::STYPE_CRUISER);
  test::expect_eq(cruiser->number(), shipnum_t{0});
  test::expect_false(cruiser->set_number(shipnum_t{0}));
  test::expect_eq(cruiser->number(), shipnum_t{0});
  test::expect_true(cruiser->set_number(shipnum_t{42}));
  test::expect_eq(cruiser->number(), shipnum_t{42});
  test::expect_false(cruiser->set_number(shipnum_t{0}));
  test::expect_eq(cruiser->number(), shipnum_t{42});

  cruiser->set_name("Enterprise");
  test::expect_eq(cruiser->name(), "Enterprise");
  cruiser->set_shipclass("Explorer");
  test::expect_eq(cruiser->shipclass(), "Explorer");
}

void test_ship_ownership_and_governorate_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().owner())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().governor())>);
  []<typename F = ShipFactory> {
    static_assert(
        !requires { F::create_from_template(ShipType::STYPE_CRUISER); });
    static_assert(!requires {
      F::create_from_template(ShipType::STYPE_CRUISER, player_t{2});
    });
  }();

  // create_from_template requires valid (player >= 1, governor >= 1) and
  // assigns both atomically.
  for (const Recipient bad : {
           Recipient{},
           Recipient{player_t{0}, governor_t{1}},
           Recipient{player_t{-1}, governor_t{1}},
           Recipient{player_t{2}, governor_t{0}},
           Recipient{player_t{2}, governor_t{-1}},
       }) {
    test::expect_throws<std::invalid_argument>([bad]() {
      (void)ShipFactory::create_from_template(ShipType::STYPE_CRUISER, bad);
    });
  }
  auto delegated = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, governor_t{3}});
  test::expect_eq(delegated->commander(),
                  (Recipient{player_t{2}, governor_t{3}}));
  auto seeded_vn = ShipFactory::create_from_template(
      ShipType::OTYPE_VN, Recipient{player_t{2}, governor_t{3}});
  test::expect_eq(seeded_vn->commander(),
                  (Recipient{player_t{2}, governor_t{3}}));
  test::expect_eq(seeded_vn->as<VonNeumannShip>()->progenitor(), player_t{2});

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  test::expect_eq(cruiser->owner(), player_t{2});
  test::expect_eq(cruiser->governor(), governor_t{1});

  // set_commander validates both player and governor before mutating either
  test::expect_throws<std::invalid_argument>(
      [&]() { cruiser->set_commander(Recipient{player_t{0}, governor_t{4}}); });
  test::expect_throws<std::invalid_argument>([&]() {
    cruiser->set_commander(Recipient{player_t{-2}, governor_t{4}});
  });
  test::expect_throws<std::invalid_argument>(
      [&]() { cruiser->set_commander(Recipient{player_t{3}, governor_t{0}}); });
  test::expect_throws<std::invalid_argument>([&]() {
    cruiser->set_commander(Recipient{player_t{3}, governor_t{-1}});
  });
  test::expect_eq(cruiser->commander(),
                  (Recipient{player_t{2}, governor_t{1}}));
  cruiser->set_commander(Recipient{player_t{3}, governor_t{2}});
  test::expect_eq(cruiser->commander(),
                  (Recipient{player_t{3}, governor_t{2}}));

  test::expect_false(cruiser->set_governor(governor_t{0}));
  test::expect_false(cruiser->set_governor(governor_t{-1}));
  test::expect_eq(cruiser->governor(), governor_t{2});
  test::expect_true(cruiser->set_governor(governor_t{4}));
  test::expect_eq(cruiser->governor(), governor_t{4});
}

void test_ship_tech_complexity_and_armor_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().tech())>);
  static_assert(!std::is_lvalue_reference_v<
                decltype(std::declval<Ship&>().complexity())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().armor())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  test::expect_true(cruiser->set_tech(42.5));
  expect_near(cruiser->tech(), 42.5);
  test::expect_false(cruiser->set_tech(-5.0));
  expect_near(cruiser->tech(), 42.5);
  test::expect_false(
      cruiser->set_tech(std::numeric_limits<double>::quiet_NaN()));
  expect_near(cruiser->tech(), 42.5);
  test::expect_false(
      cruiser->set_tech(std::numeric_limits<double>::infinity()));
  expect_near(cruiser->tech(), 42.5);
  test::expect_true(cruiser->set_tech(0.0));
  expect_near(cruiser->tech(), 0.0);

  static_assert(!std::is_convertible_v<armor_t, hangar_t>);
  test::expect_eq(armor_t::try_from(-1), std::nullopt);
  test::expect_eq(armor_t::try_from(armor_t::max() + 1), std::nullopt);
  test::expect_eq(armor_t::try_from(0), std::optional<armor_t>{0});
  test::expect_eq(armor_t::try_from(armor_t::max()),
                  std::optional<armor_t>{armor_t::max()});
  test::expect_throws<std::out_of_range>([] { (void)armor_t{-1}; });
  test::expect_throws<std::out_of_range>(
      [] { (void)armor_t{armor_t::max() + 1}; });

  cruiser->set_armor(armor_t::clamped(-5));
  test::expect_eq(cruiser->armor(), 0);
  cruiser->set_armor(armor_t::clamped(armor_t::max() + 50));
  test::expect_eq(cruiser->armor(), armor_t::max());
  cruiser->set_armor(15);
  test::expect_eq(cruiser->armor(), 15);
}

void test_ship_size_and_build_cost_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().size())>);
  static_assert(!std::is_lvalue_reference_v<
                decltype(std::declval<Ship&>().build_cost())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  cruiser->set_size(-12);
  test::expect_eq(cruiser->size(), 0);
  cruiser->set_size(120);
  test::expect_eq(cruiser->size(), 120);
  expect_near(cruiser->base_mass(),
              ShipPersistence::to_struct(*cruiser).base_mass);

  cruiser->set_build_cost(-50);
  test::expect_eq(cruiser->build_cost(), 0);
  cruiser->set_build_cost(750);
  test::expect_eq(cruiser->build_cost(), 750);
}

void test_ship_capacity_and_speed_lockdown() {
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().max_crew())>);
  static_assert(!std::is_lvalue_reference_v<
                decltype(std::declval<Ship&>().max_resource())>);
  static_assert(!std::is_lvalue_reference_v<
                decltype(std::declval<Ship&>().max_destruct())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().max_fuel())>);
  static_assert(
      !std::is_lvalue_reference_v<decltype(std::declval<Ship&>().max_speed())>);

  auto cruiser = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  cruiser->set_max_crew(-5);
  test::expect_eq(cruiser->max_crew(), 0);
  cruiser->set_max_crew(80);
  test::expect_eq(cruiser->max_crew(), 80);

  cruiser->set_max_resource(-10);
  test::expect_eq(cruiser->max_resource(), 0);
  cruiser->set_max_resource(500);
  test::expect_eq(cruiser->max_resource(), 500);

  cruiser->set_max_destruct(-10);
  test::expect_eq(cruiser->max_destruct(), 0);
  cruiser->set_max_destruct(200);
  test::expect_eq(cruiser->max_destruct(), 200);

  cruiser->set_max_fuel(-12.0);
  expect_near(cruiser->max_fuel(), 0.0);
  cruiser->set_max_fuel(std::numeric_limits<double>::quiet_NaN());
  expect_near(cruiser->max_fuel(), 0.0);
  cruiser->set_max_fuel(std::numeric_limits<double>::infinity());
  expect_near(cruiser->max_fuel(), 0.0);
  cruiser->set_max_fuel(0.0);
  expect_near(cruiser->max_fuel(), 0.0);
  cruiser->set_max_fuel(250.0);
  expect_near(cruiser->max_fuel(), 250.0);

  cruiser->set_max_speed(speed_t{6});
  cruiser->set_speed(speed_t{6});
  cruiser->set_max_speed(speed_t{3});
  test::expect_eq(cruiser->max_speed(), speed_t{3});
  test::expect_eq(cruiser->speed(), speed_t{3});
}

void test_factory_blueprint_and_replication_lockdown() {
  static_assert(std::is_const_v<std::remove_reference_t<
                    decltype(std::declval<FactoryShip&>().blueprint())>>);

  auto fac_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{2}, Race::leader_id});
  auto& fac = *fac_ptr->as<FactoryShip>();
  fac.set_blueprint_cew(CewStrength::clamped(-5), CewRange::clamped(-10));
  test::expect_eq(fac.blueprint().cew, 0);
  test::expect_eq(fac.blueprint().cew_range, 0);
  fac.set_blueprint_cew(15, 250);
  test::expect_eq(fac.blueprint().cew, 15);
  test::expect_eq(fac.blueprint().cew_range, 250);

  fac.set_blueprint_build_cost(-25);
  test::expect_eq(fac.blueprint().build_cost, 0);
  fac.set_blueprint_max_hangar(hangar_t::clamped(-8));
  test::expect_eq(fac.blueprint().max_hangar, 0);

  FactoryBlueprint dirty_bp{
      .build_type = ShipType::STYPE_CRUISER,
      .armor = armor_t::clamped(-4),
      .max_crew = -10,
      .max_resource = -20,
      .max_destruct = -30,
      .max_fuel = -5.0,
      .max_speed = speed_t{4},
      .max_hangar = hangar_t::clamped(-3),
      .cew = CewStrength::clamped(-2),
      .cew_range = CewRange::clamped(-9),
      .build_cost = -100,
      .base_mass = std::numeric_limits<double>::quiet_NaN(),
      .complexity = std::numeric_limits<double>::infinity(),
  };
  fac.restore_blueprint(dirty_bp);
  test::expect_eq(fac.blueprint().armor, 0);
  test::expect_eq(fac.blueprint().max_crew, 0);
  test::expect_eq(fac.blueprint().max_resource, 0);
  test::expect_eq(fac.blueprint().max_destruct, 0);
  expect_near(fac.blueprint().max_fuel, 0.0);
  test::expect_eq(fac.blueprint().max_hangar, 0);
  test::expect_eq(fac.blueprint().cew, 0);
  test::expect_eq(fac.blueprint().cew_range, 0);
  test::expect_eq(fac.blueprint().build_cost, 0);
  expect_near(fac.blueprint().base_mass, 0.0);
  expect_near(fac.blueprint().complexity, 0.0);

  auto parent_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_VN, Recipient{player_t{2}, Race::leader_id});
  auto& parent = *parent_ptr->as<AutonomousShip>();
  parent.set_coordinates(UniverseCoordinates{120.0, 240.0});
  parent.place_on_planet(PlanetId{starnum_t{2}, planetnum_t{3}},
                         Coordinates{4, 5});
  parent.set_armor(5);
  parent.set_tech(40.0);
  parent.set_max_fuel(100.0);
  parent.add_fuel(80.0);

  auto vn_child_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_VN, Recipient{player_t{2}, Race::leader_id});
  auto* vn_child = vn_child_ptr->as<VonNeumannShip>();
  vn_child->initialize_replicated_from(parent,
                                       PlanetId{starnum_t{2}, planetnum_t{3}});
  test::expect_eq(vn_child->armor(), 5 + VN_REPLICATION_ARMOR_BONUS);
  expect_near(vn_child->tech(), 40.0 + VN_REPLICATION_TECH_BONUS);
  test::expect_eq(vn_child->generation(), 2u);
  test::expect_true(std::holds_alternative<Landed>(vn_child->location()));
  test::expect_eq(vn_child->land_coords(), Coordinates{4, 5});

  auto bers_child_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_BERS, Recipient{player_t{2}, Race::leader_id});
  auto* bers_child = bers_child_ptr->as<BerserkerShip>();
  bers_child->initialize_replicated_from(
      parent, PlanetId{starnum_t{2}, planetnum_t{3}}, player_t{11});
  test::expect_eq(bers_child->name(), "b");
  test::expect_eq(bers_child->armor(), 5 + BERSERKER_REPLICATION_ARMOR_BONUS);
  test::expect_true(bers_child->mounted());
  test::expect_true(bers_child->hyper_drive().is_ready());
  test::expect_eq(bers_child->target(), player_t{11});

  auto unguided_bers_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_BERS, Recipient{player_t{2}, Race::leader_id});
  auto* unguided_bers = unguided_bers_ptr->as<BerserkerShip>();
  unguided_bers->initialize_replicated_from(
      parent, PlanetId{starnum_t{2}, planetnum_t{3}}, std::nullopt);
  test::expect_eq(unguided_bers->name(), "0");

  // Replicated autonomous armor bonuses saturate at armor_t::max().
  parent.set_armor(armor_t{95});
  auto capped_bers_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_BERS, Recipient{player_t{2}, Race::leader_id});
  capped_bers_ptr->as<BerserkerShip>()->initialize_replicated_from(
      parent, PlanetId{starnum_t{2}, planetnum_t{3}}, std::nullopt);
  test::expect_eq(capped_bers_ptr->armor(), armor_t::max());

  parent.set_armor(armor_t::max());
  auto capped_vn_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_VN, Recipient{player_t{2}, Race::leader_id});
  capped_vn_ptr->as<VonNeumannShip>()->initialize_replicated_from(
      parent, PlanetId{starnum_t{2}, planetnum_t{3}});
  test::expect_eq(capped_vn_ptr->armor(), armor_t::max());
  test::expect_eq(unguided_bers->target(), std::nullopt);
}

void test_shuttle_and_nvi_invariants() {
  auto shuttle_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  auto* shuttle = shuttle_ptr->as<ShuttleShip>();
  test::expect_ne(shuttle, nullptr);
  test::expect_true(shuttle->can_strap_cargo_to_hull());
  test::expect_true(shuttle->can_exceed_resource_capacity());
  shuttle->dock_into_carrier(shipnum_t{99});
  test::expect_false(shuttle->can_strap_cargo_to_hull());
  test::expect_false(shuttle->can_exceed_resource_capacity());

  auto cruiser_ptr = ShipFactory::create_from_template(
      ShipType::STYPE_CRUISER, Recipient{player_t{2}, Race::leader_id});
  test::expect_eq(cruiser_ptr->as<ShuttleShip>(), nullptr);
  test::expect_false(cruiser_ptr->can_strap_cargo_to_hull());
  test::expect_false(cruiser_ptr->can_exceed_resource_capacity());

  auto vn_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_VN, Recipient{player_t{2}, Race::leader_id});
  test::expect_false(vn_ptr->can_strap_cargo_to_hull());
  test::expect_true(vn_ptr->can_exceed_resource_capacity());

  // Base numeric & ownership invariant rejections
  for (const auto bad_type :
       {ShipType::STYPE_CRUISER, ShipType::STYPE_SHUTTLE}) {
    test::expect_throws<std::invalid_argument>([bad_type]() {
      (void)ShipPersistence::from_struct(
          ship_struct{.owner = -1, .type = bad_type});
    });
    test::expect_throws<std::invalid_argument>([bad_type]() {
      (void)ShipPersistence::from_struct(
          ship_struct{.owner = player_t{0}, .type = bad_type});
    });
    test::expect_throws<std::invalid_argument>([bad_type]() {
      (void)ShipPersistence::from_struct(
          ship_struct{.owner = std::nullopt, .type = bad_type});
    });
  }
  test::expect_throws<std::invalid_argument>([]() {
    (void)ShipPersistence::from_struct(
        ship_struct{.owner = player_t{0}, .type = ShipType::OTYPE_VN});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)ShipPersistence::from_struct(ship_struct{
        .owner = player_t{2}, .governor = 0, .type = ShipType::STYPE_SHUTTLE});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)ShipPersistence::from_struct(ship_struct{
        .owner = player_t{2}, .size = -1, .type = ShipType::STYPE_CRUISER});
  });

  // Subclass SpecialData variant mismatches fail NVI validate_invariants()
  const std::array<std::pair<ShipType, SpecialData>, 11> mismatched_specs = {{
      {ShipType::STYPE_CRUISER, PodData{}},
      {ShipType::STYPE_SHUTTLE, PodData{}},
      {ShipType::OTYPE_VN, PodData{}},
      {ShipType::STYPE_MIRROR, PodData{}},
      {ShipType::STYPE_POD, MindData{}},
      {ShipType::STYPE_MISSILE, PodData{}},
      {ShipType::STYPE_MINE, PodData{}},
      {ShipType::OTYPE_TERRA, PodData{}},
      {ShipType::OTYPE_TRANSDEV, PodData{}},
      {ShipType::OTYPE_TOXWC, PodData{}},
      {ShipType::OTYPE_FACTORY, PodData{}},
  }};
  for (const auto& [stype, wrong_special] : mismatched_specs) {
    test::expect_throws<std::invalid_argument>([&]() {
      (void)ShipPersistence::from_struct(ship_struct{
          .owner = player_t{2}, .special = wrong_special, .type = stype});
    });
  }

  // Equipment, spatial/destination, & subclass payload invariant rejections
  test::expect_eq(charge_t::try_from(-1), std::nullopt);
  test::expect_eq(charge_t::try_from(0), std::optional<charge_t>{0});
  test::expect_eq(charge_t::try_from(HYPER_DRIVE_READY_CHARGE.value()),
                  std::optional<charge_t>{HYPER_DRIVE_READY_CHARGE});
  test::expect_eq(charge_t::try_from(HYPER_DRIVE_READY_CHARGE.value() + 1),
                  std::nullopt);
  test::expect_eq(charge_t::clamped(-5), charge_t{0});
  test::expect_eq(charge_t::clamped(5), HYPER_DRIVE_READY_CHARGE);
  test::expect_throws<std::out_of_range>([] { (void)charge_t{-1}; });
  test::expect_throws<std::out_of_range>(
      [] { (void)charge_t{HYPER_DRIVE_READY_CHARGE.value() + 1}; });

  ship_struct bad_gun{.type = ShipType::STYPE_CRUISER};
  bad_gun.primary_battery = GunBattery{2, static_cast<guntype_t>(99)};
  for (const auto& bad : std::to_array<ship_struct>({
           bad_gun,
           {.type = ShipType::STYPE_CRUISER, .mounted = true},
           {.protect = {.ship = shipnum_t{0}}, .type = ShipType::STYPE_CRUISER},
           {.hyper_drive = {.on = true, .has = false},
            .type = ShipType::STYPE_CRUISER},
           {.hyper_drive = {.charge = 1, .has = false},
            .type = ShipType::STYPE_CRUISER},
           {.location = Spaceborne{.order = NavigateCourse{.turns = 0}},
            .type = ShipType::STYPE_CRUISER},
           {.hyper_drive = {.on = true, .has = true},
            .location = Spaceborne{.order = NavigateCourse{.turns = 2}},
            .type = ShipType::STYPE_CRUISER},
           {.hyper_drive = {.on = true, .has = true},
            .location = Landed{.planet = PlanetId{starnum_t{1}, planetnum_t{1}},
                               .sector = Coordinates{0, 0}},
            .type = ShipType::STYPE_CRUISER},
           {.hyper_drive = {.on = true, .has = true},
            .location = Moored{DeepSpace{}, shipnum_t{1}},
            .type = ShipType::STYPE_CRUISER},
           {.hyper_drive = {.on = true, .has = true},
            .location = Berthed{shipnum_t{1}},
            .type = ShipType::STYPE_CRUISER},
           {.special = MindData{.progenitor = 0}, .type = ShipType::OTYPE_VN},
           {.special = MindData{.target_player = 0},
            .type = ShipType::OTYPE_BERS},
           {.special = MindData{.who_killed = 0}, .type = ShipType::OTYPE_VN},
           {.special = AimedAtData::at_star(0), .type = ShipType::STYPE_MIRROR},
           {.special = PodData{.decay = -1}, .type = ShipType::STYPE_POD},
           {.special = TriggerData{.radius = -1}, .type = ShipType::STYPE_MINE},
           {.special = TransportData{.target_ship = shipnum_t{0}},
            .type = ShipType::OTYPE_TRANSDEV},
           {.special = FactoryBlueprint{.max_crew = -1},
            .type = ShipType::OTYPE_FACTORY},
           {.special = FactoryBlueprint{.max_fuel = -1.0},
            .type = ShipType::OTYPE_FACTORY},
       })) {
    ship_struct copy = bad;
    if (!copy.owner.has_value()) {
      copy.owner = player_t{2};
    }
    test::expect_throws<std::invalid_argument>(
        [&] { (void)ShipPersistence::from_struct(copy); });
  }
  // Spatial/destination ID wrappers reject 0 at construction, and
  // ShipPersistence::from_struct still rejects public-field mutation back to 0.
  test::expect_throws<std::invalid_argument>(
      [] { (void)InStar{starnum_t{0}}; });
  test::expect_throws<std::invalid_argument>(
      [] { (void)Moored{DeepSpace{}, shipnum_t{0}}; });
  test::expect_throws<std::invalid_argument>(
      [] { (void)Berthed{shipnum_t{0}}; });
  test::expect_throws<std::invalid_argument>(
      [] { (void)StarDestination{starnum_t{0}}; });
  test::expect_throws<std::invalid_argument>(
      [] { (void)ShipTarget{shipnum_t{0}}; });
  {
    InStar bad_star{starnum_t{1}};
    bad_star.star = starnum_t{0};
    Moored bad_moored{DeepSpace{}, shipnum_t{1}};
    bad_moored.partner = shipnum_t{0};
    Berthed bad_berthed{shipnum_t{1}};
    bad_berthed.carrier = shipnum_t{0};
    StarDestination bad_star_dest{starnum_t{1}};
    bad_star_dest.star = starnum_t{0};
    ShipTarget bad_ship_target{shipnum_t{1}};
    bad_ship_target.ship = shipnum_t{0};
    for (const ShipLocation& bad_loc : std::array<ShipLocation, 6>{{
             Spaceborne{bad_star},
             Moored{bad_star, shipnum_t{1}},
             bad_moored,
             bad_berthed,
             Spaceborne{.order = bad_star_dest},
             Spaceborne{.order = bad_ship_target},
         }}) {
      test::expect_throws<std::invalid_argument>([&] {
        (void)ShipPersistence::from_struct(ship_struct{
            .owner = player_t{2},
            .location = bad_loc,
            .type = ShipType::STYPE_CRUISER,
        });
      });
    }
  }

  // Invalid ShipType values throw descriptive std::invalid_argument instead of
  // hitting std::unreachable() or silently falling back to a default template.
  static_assert(is_valid_ship_type(ShipType::STYPE_POD));
  static_assert(is_valid_ship_type(ShipType::STYPE_LANDER));
  static_assert(!is_valid_ship_type(static_cast<ShipType>(-1)));
  static_assert(!is_valid_ship_type(static_cast<ShipType>(NUMSTYPES)));
  for (const int raw : {-1, NUMSTYPES, 99}) {
    const auto bad_type = static_cast<ShipType>(raw);
    const std::string needle = std::format("({})", raw);
    const auto expect_names_raw = [&](auto&& fn) {
      bool threw = false;
      try {
        fn();
      } catch (const std::invalid_argument& e) {
        threw = true;
        test::expect_contains(e.what(), needle);
      }
      test::expect_true(threw);
    };
    expect_names_raw([&]() { (void)default_special_data(bad_type); });
    expect_names_raw([&]() {
      (void)holds_expected_special_data(bad_type, std::monostate{});
    });
    expect_names_raw([&]() {
      (void)ShipPersistence::from_struct(
          ship_struct{.owner = player_t{2}, .type = bad_type});
    });
    expect_names_raw([&]() {
      (void)ShipPersistence::from_struct(ship_struct{
          .owner = player_t{2}, .special = PodData{}, .type = bad_type});
    });
    expect_names_raw([&]() {
      (void)ShipPersistence::from_struct(
          ship_struct{.owner = player_t{2},
                      .build_type = bad_type,
                      .type = ShipType::STYPE_CRUISER});
    });
    expect_names_raw([&]() {
      (void)ShipPersistence::from_struct(
          ship_struct{.owner = player_t{2},
                      .special = FactoryBlueprint{.build_type = bad_type},
                      .type = ShipType::OTYPE_FACTORY});
    });
    expect_names_raw([&]() {
      (void)ShipFactory::create_from_template(
          bad_type, Recipient{player_t{2}, Race::leader_id});
    });
  }
  auto factory_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{2}, Race::leader_id});
  auto* factory = factory_ptr->as<FactoryShip>();
  factory->set_blueprint_build_type(ShipType::STYPE_FIGHTER);
  constexpr auto bad_ship_type = static_cast<ShipType>(99);
  test::expect_throws<std::invalid_argument>(
      [&]() { factory->set_blueprint_build_type(bad_ship_type); });
  test::expect_throws<std::invalid_argument>(
      [&]() { factory->configure_blueprint(bad_ship_type); });
  test::expect_throws<std::invalid_argument>([&]() {
    factory->restore_blueprint(FactoryBlueprint{.build_type = bad_ship_type});
  });
  test::expect_eq(factory->blueprint().build_type, ShipType::STYPE_FIGHTER);

  // Non-empty destination setters reject Moored and Berthed ships
  shuttle->set_number(shipnum_t{11});
  shuttle->enter_star_orbit(1);
  auto moor_partner = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  moor_partner->set_number(shipnum_t{77});
  moor_partner->enter_star_orbit(1);
  shuttle->moor_together(*moor_partner);
  test::expect_throws<std::logic_error>(
      [&] { shuttle->set_star_destination(2); });
  test::expect_true(std::holds_alternative<Moored>(shuttle->location()));
  shuttle->unmoor_together(*moor_partner);
  shuttle->set_star_destination(2);
  test::expect_true(shuttle->destination() ==
                    ShipDestination{StarDestination{2}});
  shuttle->dock_into_carrier(shipnum_t{99});
  test::expect_throws<std::logic_error>(
      [&] { shuttle->set_planet_destination(PlanetId{2, 1}); });
  test::expect_true(shuttle->location() ==
                    ShipLocation{Berthed{shipnum_t{99}}});
  test::expect_eq(shuttle->carrier_id(), shipnum_t{99});
  test::expect_true(shuttle->destination() == ShipDestination{NoDestination{}});
}

struct ExternalShipSubclassProbe : Ship {
  template <typename S>
  static consteval bool lacks_removed_helpers() {
    return !requires { &S::calculate_hull_size; } && !requires {
      &S::sanitize_non_negative_double;
    } && !requires { &S::ensure_valid_special_data; } && !requires {
      &S::clamp_weapon_power;
    } && !requires(S& s) { s.detach_simulated_mooring(); };
  }
};

void test_ship_detail_internalization() {
  static_assert(ExternalShipSubclassProbe::lacks_removed_helpers<
                ExternalShipSubclassProbe>());
  []<typename T = const ship_struct, typename S = const Ship> {
    static_assert(!requires(T& s) { s.special = std::monostate{}; });
    static_assert(noexcept(std::declval<S&>().special()));
  }();

  auto fac_ptr = ShipFactory::create_from_template(
      ShipType::OTYPE_FACTORY, Recipient{player_t{3}, Race::leader_id});
  auto* fac = fac_ptr->as<FactoryShip>();
  test::expect_true(
      std::holds_alternative<FactoryBlueprint>(std::as_const(*fac).special()));
  fac->set_max_fuel(-0.0);
  test::expect_false(std::signbit(fac->max_fuel()));
  fac->set_max_fuel(std::numeric_limits<double>::quiet_NaN());
  expect_near(fac->max_fuel(), 0.0);

  FactoryBlueprint bp = fac->blueprint();
  bp.primary_battery = GunBattery::create(2, guntype_t::LIGHT);
  bp.secondary_battery = GunBattery::create(1, guntype_t::MEDIUM);
  bp.max_crew = 10;
  bp.max_resource = 50;
  bp.max_fuel = 100.0;
  bp.max_destruct = 20;
  bp.max_hangar = 3;
  fac->restore_blueprint(bp);
  const auto expected_size = static_cast<ship_size_t>(
      std::floor(1.0 + SIZE_GUNS * 3.0 + SIZE_CREW * 10 + SIZE_RESOURCE * 50 +
                 SIZE_FUEL * 100.0 + SIZE_DESTRUCT * 20 + 3));
  test::expect_eq(fac->blueprint_size(), expected_size);

  auto repaired =
      ShipPersistence::from_struct({.owner = player_t{4},
                                    .max_crew = bp.max_crew,
                                    .max_resource = bp.max_resource,
                                    .max_destruct = bp.max_destruct,
                                    .max_fuel = bp.max_fuel,
                                    .special = std::monostate{},
                                    .type = ShipType::OTYPE_BERS,
                                    .primary_battery = bp.primary_battery,
                                    .secondary_battery = bp.secondary_battery,
                                    .max_hangar = bp.max_hangar});
  test::expect_eq(repaired->calculate_size(), expected_size);
  test::expect_true(
      std::holds_alternative<MindData>(std::as_const(*repaired).special()));
  test::expect_eq(std::as_const(*repaired).as<BerserkerShip>()->progenitor(),
                  player_t{4});
  // Unowned/unknown progenitor stays std::nullopt instead of defaulting to 1
  const auto unknown_vn = ShipPersistence::from_struct(ship_struct{
      .special = MindData{.progenitor = std::nullopt},
      .type = ShipType::OTYPE_VN,
  });
  test::expect_eq(unknown_vn->as<VonNeumannShip>()->progenitor(), std::nullopt);
  const auto default_mind =
      std::get<MindData>(default_special_data(ShipType::OTYPE_VN));
  test::expect_eq(default_mind.progenitor, std::nullopt);
  repaired->set_tech(1e20);
  test::expect_eq(repaired->max_safe_laser_strength(),
                  std::numeric_limits<weapon_power_t>::max());

  // Every specialty subclass hydrates its payload at construction so const
  // reads never lazily repair data_.special.
  for (const ShipType stype :
       {ShipType::OTYPE_VN, ShipType::OTYPE_BERS, ShipType::STYPE_MIRROR,
        ShipType::STYPE_POD, ShipType::STYPE_MISSILE, ShipType::STYPE_MINE,
        ShipType::OTYPE_TERRA, ShipType::OTYPE_TRANSDEV, ShipType::OTYPE_TOXWC,
        ShipType::OTYPE_FACTORY}) {
    const auto hydrated = ShipPersistence::from_struct(
        {.owner = player_t{2}, .special = std::monostate{}, .type = stype});
    test::expect_eq(hydrated->special().index(),
                    default_special_data(stype, player_t{2}).index());
  }

  // Corrupted subclass payload fails fast on both const and mutable as<T>().
  struct CorruptFactoryProbe : FactoryShip {
    CorruptFactoryProbe() {
      data_.special = std::monostate{};
    }
  };
  CorruptFactoryProbe corrupt_factory;
  test::expect_throws<std::logic_error>(
      [&] { (void)std::as_const(corrupt_factory).as<FactoryShip>(); });
  test::expect_throws<std::logic_error>(
      [&] { (void)corrupt_factory.as<FactoryShip>(); });
}

}  // namespace

int main() {
  test_hull_efficiency();
  test_laser_overload_thresholds();
  test_crew_ratio();
  test_fuel_predicates();
  test_available_resource_capacity();
  test_admin_overrides();
  test_fuel_consumption();
  test_resource_consumption();
  test_destruct_consumption();
  test_clamped_add_and_consume();
  test_ship_joint_crew_capacity();
  test_dynamic_base_mass();
  test_gun_caliber_domain();
  test_gun_battery_invariants_and_operations();
  test_active_gun_battery_and_formatting();
  test_ship_continuous_coordinates();
  test_crystals_domain();
  test_decomposed_ship_mass();
  test_simulated_ship();
  test_damage_and_radiation_subsystem();
  test_ship_location_transitions();
  test_carrier_craft_loading_and_unloading();
  test_ship_cargo_transfer();
  test_ship_moor_together_and_commandability();
  test_mirror_aim_and_formatting_helpers();
  test_blueprint_complexity_defense_and_capture();
  test_moveship_and_followable();
  test_orbital_and_destination_transitions();
  test_subclass_special_data_clamping();
  test_ship_constructor_lockdown_and_polymorphic_clone();
  test_ship_turn_mutators();
  test_ship_order_hangar_and_aim_lockdown();
  test_ship_special_and_subclass_helpers();
  test_gun_battery_and_navigation_lockdown();
  test_ship_hyperdrive_lockdown();
  test_ship_protect_lockdown();
  test_ship_crystal_mount_lockdown();
  test_ship_directed_energy_and_cloak_lockdown();
  test_ship_battery_mode_and_flags_lockdown();
  test_ship_power_switch_lockdown();
  test_ship_active_and_notified_lockdown();
  test_ship_alive_lockdown();
  test_ship_identity_and_designation_lockdown();
  test_ship_ownership_and_governorate_lockdown();
  test_ship_tech_complexity_and_armor_lockdown();
  test_ship_size_and_build_cost_lockdown();
  test_ship_capacity_and_speed_lockdown();
  test_factory_blueprint_and_replication_lockdown();
  test_shuttle_and_nvi_invariants();
  test_ship_detail_internalization();
  std::println(std::cout, "All Ship domain tests passed!");
  return 0;
}
