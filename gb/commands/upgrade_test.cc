// SPDX-License-Identifier: Apache-2.0

/// \file upgrade_test.cc
/// \brief Unit tests for upgrade command and AP deduction.

import gb.entities;
import gb.services;
import test;
import commands;
import std;

namespace {

void test_upgrade_command() {
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(500.0); });
  ctx.em.mutate_star(1, [&](Star& s) { s.set_AP(races.empire, 10); });

  const auto type = ShipType::STYPE_FIGHTER;
  const auto ship_id = TestShipBuilder(ctx.em, type)
                           .owned_by(races.empire, 1)
                           .named("Upgradeable")
                           .in_star_orbit(1, 100.0, 200.0)
                           .with_fuel(10.0)
                           .with_resource(500)
                           .with_guns(shipdata_primary(ShipType::STYPE_BATTLE),
                                      ship_template(type).max_guns)
                           .with_armor(ship_template(type).base_armor)
                           .with_max_speed(5)
                           .build();

  // Create GameObj for command execution
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // 1. Scope rejection at UNIV scope
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 2");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");
  std::println(std::cout, "    ✓ Scope rejection at universe level verified");

  // 2. Scope rejection at STAR scope
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 2");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");
  std::println(std::cout, "    ✓ Scope rejection at star level verified");

  // 3. Guest rejection
  ctx.em.mutate_race(races.empire,
                     [](Race& r) { r.set_role(RaceRole::Guest); });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 2");
  test::expect_contains(g.out.str(), "Guest races cannot use this command.");
  std::println(std::cout, "    ✓ Guest rejection verified");

  // Restore non-guest race
  ctx.em.mutate_race(races.empire,
                     [](Race& r) { r.set_role(RaceRole::Mortal); });
  ctx.setup_game_obj(g, races.empire, 1);

  // 4. Upgrade ship armor (at SHIP scope)
  std::println(std::cout, "Upgrade ship armor");
  {
    ctx.setup_game_obj(g, races.empire, 1);
    g.set_scope_ship(ship_id);

    const auto* ship_before = ctx.em.peek_ship(ship_id);
    test::expect_ne(ship_before, nullptr);
    const armor_t initial_armor = ship_before->armor();
    const armor_t target_armor = initial_armor + 2;
    const resource_t initial_resource = ship_before->resource();
    const auto* star_before = ctx.em.peek_star(1);
    test::expect_eq(star_before->AP(races.empire), 10);
    std::println(std::cout, "    Before: armor={}, resource={}, star AP={}",
                 initial_armor, initial_resource,
                 star_before->AP(races.empire));

    // upgrade armor target_armor
    ctx.assert_dispatch_success(
        g, std::format("upgrade armor {}", target_armor), 1);

    // Clear cache to force reload from database
    ctx.em.clear_cache();

    const auto* ship_after = ctx.em.peek_ship(ship_id);
    test::expect_ne(ship_after, nullptr);
    const auto* star_after = ctx.em.peek_star(1);
    test::expect_eq(star_after->AP(races.empire), 9);  // 1 Star AP deducted
    std::println(std::cout, "    After: armor={}, resource={}, star AP={}",
                 ship_after->armor(), ship_after->resource(),
                 star_after->AP(races.empire));

    // Armor should have increased
    test::expect_eq(ship_after->armor(), target_armor);
    std::println(
        std::cout,
        "    ✓ Armor upgrade applied and 1 Star AP deducted (was {}, now {})",
        initial_armor, ship_after->armor());
  }

  // 5. Upgrade ship speed
  std::println(std::cout, "Upgrade ship speed");
  {
    ctx.setup_game_obj(g, races.empire, 1);
    g.set_scope_ship(ship_id);

    const auto* ship_before = ctx.em.peek_ship(ship_id);
    test::expect_ne(ship_before, nullptr);
    int initial_speed = ship_before->max_speed().value();
    int target_speed = initial_speed + 1;
    const resource_t initial_resource = ship_before->resource();
    const auto* star_before = ctx.em.peek_star(1);
    test::expect_eq(star_before->AP(races.empire), 9);
    std::println(std::cout, "    Before: max_speed={}, resource={}, star AP={}",
                 initial_speed, initial_resource,
                 star_before->AP(races.empire));

    // upgrade speed target_speed
    ctx.assert_dispatch_success(
        g, std::format("upgrade speed {}", target_speed), 1);

    ctx.em.clear_cache();

    const auto* ship_after = ctx.em.peek_ship(ship_id);
    test::expect_ne(ship_after, nullptr);
    const auto* star_after = ctx.em.peek_star(1);
    test::expect_eq(star_after->AP(races.empire),
                    8);  // Another 1 Star AP deducted
    std::println(std::cout, "    After: max_speed={}, resource={}, star AP={}",
                 ship_after->max_speed(), ship_after->resource(),
                 star_after->AP(races.empire));

    // Speed should have increased
    test::expect_eq(ship_after->max_speed(), target_speed);
    std::println(
        std::cout,
        "    ✓ Speed upgrade applied and 1 Star AP deducted (was {}, now {})",
        initial_speed, ship_after->max_speed());
  }

  std::println(std::cout, "Verify upgrades persist after cache clear");
  {
    ctx.em.clear_cache();

    const auto* ship_check = ctx.em.peek_ship(ship_id);
    test::expect_ne(ship_check, nullptr);

    // Values should still reflect upgrades
    std::println(
        std::cout, "    Final values: armor={}, max_speed={}, resource={}",
        ship_check->armor(), ship_check->max_speed(), ship_check->resource());

    std::println(std::cout, "    ✓ Upgrades persisted to database");
  }
}

void test_upgrade_numeric_attributes_and_validations() {
  std::println(std::cout, "\nTest upgrade numeric attributes and validations");
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(500.0); });

  // Cruiser supports crew, cargo, hangar, fuel, destruct, primary, secondary,
  // cew, laser, jump, mount.
  const auto type = ShipType::STYPE_CRUISER;
  const auto ship_id = TestShipBuilder(ctx.em, type)
                           .owned_by(races.empire, 1)
                           .named("CruiserOne")
                           .in_star_orbit(1, 100.0, 200.0)
                           .with_fuel(100.0)
                           .with_resource(5000)
                           .with_armor(ship_template(type).base_armor)
                           .with_max_speed(ship_template(type).base_speed)
                           .build();

  ctx.em.mutate_ship(ship_id, [](Ship& s) {
    s.set_build_cost(cost(s));
    s.set_size(s.calculate_size());
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);

  // Negative value rejected
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor -1");
  test::expect_contains(g.out.str(),
                        "Invalid value: expected a non-negative integer.");

  // Unknown characteristic rejected
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade shields 10");
  test::expect_contains(g.out.str(), "Unknown characteristic.");

  // Downgrade rejected when build_cost exceeds candidate cost
  ctx.em.mutate_ship(ship_id,
                     [](Ship& s) { s.set_build_cost(s.build_cost() + 500); });
  const auto cur_armor = ctx.em.peek_ship(ship_id)->armor();
  g.out.str("");
  ctx.assert_dispatch_rejected(g,
                               std::format("upgrade armor {}", cur_armor + 1));
  test::expect_contains(g.out.str(), "You cannot downgrade ships!");
  ctx.em.mutate_ship(ship_id, [](Ship& s) { s.set_build_cost(cost(s)); });

  // Upgrade crew, cargo, hangar, fuel, destruct
  const auto target_crew = ctx.em.peek_ship(ship_id)->max_crew() + 10;
  ctx.assert_dispatch_success(g, std::format("upgrade crew {}", target_crew),
                              1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->max_crew(), target_crew);

  const auto target_cargo = ctx.em.peek_ship(ship_id)->max_resource() + 20;
  ctx.assert_dispatch_success(g, std::format("upgrade cargo {}", target_cargo),
                              1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->max_resource(), target_cargo);

  const auto target_hangar = ctx.em.peek_ship(ship_id)->max_hangar() + 5;
  ctx.assert_dispatch_success(
      g, std::format("upgrade hangar {}", target_hangar), 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->max_hangar(), target_hangar);

  const auto target_fuel = ctx.em.peek_ship(ship_id)->max_fuel() + 25;
  ctx.assert_dispatch_success(
      g, std::format("upgrade fuel {}", static_cast<int>(target_fuel)), 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->max_fuel(), target_fuel);

  const auto target_destruct = ctx.em.peek_ship(ship_id)->max_destruct() + 15;
  ctx.assert_dispatch_success(
      g, std::format("upgrade destruct {}", target_destruct), 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->max_destruct(), target_destruct);

  std::println(std::cout,
               "    ✓ Crew, cargo, hangar, fuel, destruct upgrades verified");
}

void test_upgrade_weapons_and_systems() {
  std::println(std::cout, "\nTest upgrade weapons and boolean systems");
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(25000.0); });

  const auto type = ShipType::STYPE_CRUISER;
  const auto ship_id = TestShipBuilder(ctx.em, type)
                           .owned_by(races.empire, 1)
                           .named("CruiserWeapons")
                           .in_star_orbit(1, 100.0, 200.0)
                           .with_fuel(100.0)
                           .with_resource(15000)
                           .with_armor(ship_template(type).base_armor)
                           .with_max_speed(ship_template(type).base_speed)
                           .build();

  ctx.em.mutate_ship(ship_id, [](Ship& s) {
    s.set_max_resource(20000);
    s.set_primary_battery(2, guntype_t::LIGHT);
    s.set_secondary_battery(1, guntype_t::LIGHT);
    s.set_build_cost(cost(s));
    s.set_size(s.calculate_size());
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);

  // Primary battery validation & upgrades
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary");
  test::expect_contains(g.out.str(), "Missing gun characteristic.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary strength");
  test::expect_contains(g.out.str(), "Missing strength.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary strength -3");
  test::expect_contains(g.out.str(),
                        "Invalid strength: expected a non-negative integer.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary caliber");
  test::expect_contains(g.out.str(), "Missing caliber.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary caliber super");
  test::expect_contains(g.out.str(),
                        "Invalid caliber: expected light, medium, or heavy.");

  // Upgrade primary caliber from light -> medium -> heavy, and strength -> 4
  ctx.assert_dispatch_success(g, "upgrade primary caliber medium", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->primary_battery().caliber(),
                  guntype_t::MEDIUM);

  ctx.assert_dispatch_success(g, "upgrade primary caliber heavy", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->primary_battery().caliber(),
                  guntype_t::HEAVY);

  ctx.assert_dispatch_success(g, "upgrade primary strength 4", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->primary_battery().count(), 4U);

  // Secondary battery upgrades
  ctx.assert_dispatch_success(g, "upgrade secondary caliber medium", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->secondary_battery().caliber(),
                  guntype_t::MEDIUM);

  ctx.assert_dispatch_success(g, "upgrade secondary strength 3", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->secondary_battery().count(), 3U);

  // Boolean systems & CEW before tech discoveries
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade mount");
  test::expect_contains(
      g.out.str(), "Your race does not now how to utilize crystal power yet.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade hyperdrive");
  test::expect_contains(
      g.out.str(),
      "That characteristic either doesn't exist or can't be modified.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade laser");
  test::expect_contains(g.out.str(), "Your race cannot build lasers.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade cew strength 50");
  test::expect_contains(g.out.str(),
                        "Your race cannot build confined energy weapons.");

  // Grant discoveries and verify upgrades succeed
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_discoveries({
        .hyperdrive = true,
        .laser = true,
        .cew = true,
        .crystal = true,
    });
  });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);

  ctx.assert_dispatch_success(g, "upgrade mount", 1);
  test::expect_true(ctx.em.peek_ship(ship_id)->mount());

  ctx.assert_dispatch_success(g, "upgrade hyperdrive", 1);
  test::expect_true(ctx.em.peek_ship(ship_id)->hyper_drive().has);

  ctx.assert_dispatch_success(g, "upgrade laser", 1);
  test::expect_true(ctx.em.peek_ship(ship_id)->laser());

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade laser");
  test::expect_contains(
      g.out.str(),
      "That characteristic either doesn't exist or can't be modified.");

  ctx.assert_dispatch_success(g, "upgrade cew strength 50", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->cew(), 50);

  ctx.assert_dispatch_success(g, "upgrade cew range 100", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->cew_range(), 100);

  // CEW and battery strength upgrades clamp at 10000 (matching modify)
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(1.0e12); });
  ctx.em.mutate_ship(ship_id, [](Ship& s) {
    s.set_max_resource(10'000'000);
    s.add_resource(5'000'000);
  });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);
  ctx.assert_dispatch_success(g, "upgrade cew strength 50000", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->cew(), 10000);
  ctx.assert_dispatch_rejected(g, "upgrade cew strength 60000");
  ctx.assert_dispatch_success(g, "upgrade cew range 50000", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->cew_range(), 10000);
  ctx.assert_dispatch_success(g, "upgrade primary strength 50000", 1);
  test::expect_eq(ctx.em.peek_ship(ship_id)->primary_battery().count(), 10000);
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(ship_id)->cew(), 10000);
  test::expect_eq(ctx.em.peek_ship(ship_id)->cew_range(), 10000);
  ctx.verify_universe_invariants();

  std::println(std::cout,
               "    ✓ Batteries, CEW, mount, hyperdrive, and laser verified");
}

void test_upgrade_preconditions_and_carrier_hangar() {
  std::println(std::cout,
               "\nTest upgrade preconditions and carrier hangar capacity");
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(25000.0); });

  // Ship 1: Carrier in star orbit
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(races.empire, 1)
                              .named("FleetCarrier")
                              .in_star_orbit(1, 100.0, 200.0)
                              .with_resource(1000)
                              .build();

  // Ship 2: Cruiser berthed inside Carrier (Ship 1)
  const auto ctype = ShipType::STYPE_CRUISER;
  const auto cruiser_id = TestShipBuilder(ctx.em, ctype)
                              .owned_by(races.empire, 1)
                              .named("DockedCruiser")
                              .with_resource(2000)
                              .with_armor(ship_template(ctype).base_armor)
                              .build();

  ctx.em.mutate_ship(cruiser_id, [carrier_id](Ship& s) {
    s.dock_into_carrier(carrier_id);
    s.set_max_resource(5000);
    s.set_build_cost(cost(s));
    s.set_size(s.calculate_size());
  });

  const auto initial_cruiser_size = ctx.em.peek_ship(cruiser_id)->size();
  const auto initial_cruiser_mass = ctx.em.peek_ship(cruiser_id)->mass();
  ctx.em.mutate_ship(
      carrier_id, [initial_cruiser_size, initial_cruiser_mass](Ship& c) {
        c.admin_override_max_hangar(initial_cruiser_size +
                                    1);  // Only 1 unit of free hangar
        c.load_docked_craft(initial_cruiser_size, initial_cruiser_mass);
      });

  // Ship 3: Factory (cannot upgrade)
  const auto factory_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                              .owned_by(races.empire, 1)
                              .named("Factory")
                              .in_star_orbit(1, 100.0, 200.0)
                              .build();

  // Ship 4: Spore Pod (not modifiable)
  const auto pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                          .owned_by(races.empire, 1)
                          .named("Pod")
                          .in_star_orbit(1, 100.0, 200.0)
                          .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // Factory rejection
  g.set_scope_ship(factory_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 5");
  test::expect_contains(g.out.str(), "You can't upgrade factories.");

  // Pod rejection
  g.set_scope_ship(pod_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 5");
  test::expect_contains(g.out.str(), "This ship cannot be upgraded.");

  // Damaged ship rejection
  ctx.em.mutate_ship(cruiser_id, [](Ship& s) {
    test::expect_false(s.apply_damage(10).destroyed);
  });
  g.set_scope_ship(cruiser_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 10");
  test::expect_contains(g.out.str(), "You cannot upgrade damaged ships.");
  ctx.em.mutate_ship(cruiser_id, [](Ship& s) { s.repair_damage(10); });

  // Carrier hangar overflow rejection when expanding hangar by +50
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade hangar 80");
  test::expect_contains(g.out.str(), "Not enough free hangar space on");

  // Expand carrier max_hangar and verify docked cruiser upgrade updates carrier
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.admin_override_max_hangar(500); });
  ctx.assert_dispatch_success(g, "upgrade hangar 80", 1);
  const auto new_cruiser_size = ctx.em.peek_ship(cruiser_id)->size();
  test::expect_gt(new_cruiser_size, initial_cruiser_size);
  test::expect_eq(ctx.em.peek_ship(carrier_id)->hangar(), new_cruiser_size);

  // Insufficient tech rejection
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(0.1); });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(cruiser_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 20");
  test::expect_contains(g.out.str(),
                        "This upgrade requires an engineering technology of");

  // Insufficient onboard and carrier resources rejection
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(25000.0); });
  ctx.em.mutate_ship(cruiser_id, [](Ship& s) { s.admin_override_resource(0); });
  ctx.em.mutate_ship(carrier_id, [](Ship& c) { c.admin_override_resource(0); });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(cruiser_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 20");
  test::expect_contains(g.out.str(),
                        "resources on board to make this modification.");

  std::println(std::cout, "    ✓ Preconditions and carrier hangar capacity "
                          "synchronization verified");
}

void test_upgrade_json_god_mode_and_edge_cases() {
  std::println(std::cout,
               "\nTest upgrade JSON output, God mode, and edge cases");
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_tech(25000.0);
    r.set_discovery(&TechDiscoveries::cew);
  });

  // Ship 1: Unarmed Cruiser owned by Imperium
  const auto ctype = ShipType::STYPE_CRUISER;
  const auto ship1_id = TestShipBuilder(ctx.em, ctype)
                            .owned_by(races.empire, 1)
                            .named("UnarmedCruiser")
                            .in_star_orbit(1, 100.0, 200.0)
                            .with_resource(5000)
                            .with_armor(ship_template(ctype).base_armor)
                            .build();

  ctx.em.mutate_ship(ship1_id, [](Ship& s) {
    s.set_max_resource(5000);
    s.set_primary_battery(0, guntype_t::NONE);
    s.set_secondary_battery(0, guntype_t::NONE);
    s.set_active_battery(ActiveBattery::NONE);
    s.recalculate_hull_stats();
  });

  // Ship 2: Cruiser owned by Nomads (non-commandable by Imperium)
  const auto ship2_id = TestShipBuilder(ctx.em, ctype)
                            .owned_by(races.nomad, 1)
                            .named("EnemyCruiser")
                            .in_star_orbit(1, 100.0, 200.0)
                            .with_resource(5000)
                            .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // Rejected at non-SHIP scope
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 5");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");

  // Non-commandable ship rejection (owned by Nomads)
  g.set_scope_ship(ship2_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 5");
  test::expect_contains(g.out.str(),
                        std::format("You don't own ship #{}.", ship2_id));

  // Switch to Ship 1
  g.set_scope_ship(ship1_id);

  // 1. NoCaliberDefined when upgrading battery strength with NONE caliber
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary strength 2");
  test::expect_contains(g.out.str(), "No caliber defined.");

  // 2. InvalidGunCharacteristic when 3rd arg is unknown
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary range 5");
  test::expect_contains(
      g.out.str(), "Invalid gun characteristic: expected strength or caliber.");

  // 3. CEW option validation, surplus trailing token rejection, and missing
  // args
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade cew");
  test::expect_contains(g.out.str(), "Missing CEW option.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade cew strength");
  test::expect_contains(g.out.str(), "Missing strength.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade cew range");
  test::expect_contains(g.out.str(), "Missing range.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade cew caliber 10");
  test::expect_contains(g.out.str(),
                        "Invalid CEW option: expected strength or range.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade cew strength -5");
  test::expect_contains(g.out.str(),
                        "Invalid strength: expected a non-negative integer.");

  // 4. Upgrading secondary battery when active_battery is NONE activates
  // SECONDARY
  ctx.em.mutate_ship(ship1_id, [](Ship& s) {
    s.set_secondary_battery(1, guntype_t::LIGHT);
    s.set_active_battery(ActiveBattery::NONE);
    s.set_build_cost(cost(s));
  });
  ctx.assert_dispatch_success(g, "upgrade secondary caliber medium", 1);
  ctx.assert_dispatch_success(g, "upgrade secondary strength 2", 1);
  test::expect_eq(ctx.em.peek_ship(ship1_id)->active_battery(),
                  ActiveBattery::SECONDARY);

  // Reset to primary-only with active_battery NONE and verify PRIMARY
  // activation
  ctx.em.mutate_ship(ship1_id, [](Ship& s) {
    s.set_primary_battery(1, guntype_t::LIGHT);
    s.set_secondary_battery(0, guntype_t::NONE);
    s.set_active_battery(ActiveBattery::NONE);
    s.recalculate_hull_stats();
  });
  const double base_mass_before = ctx.em.peek_ship(ship1_id)->base_mass();
  ctx.assert_dispatch_success(g, "upgrade primary caliber medium", 1);
  ctx.assert_dispatch_success(g, "upgrade primary strength 2", 1);
  test::expect_eq(ctx.em.peek_ship(ship1_id)->active_battery(),
                  ActiveBattery::PRIMARY);
  test::expect_gt(ctx.em.peek_ship(ship1_id)->base_mass(), base_mass_before);

  // 5. "resource" alias for "cargo" (small sub-integer-cost bump exercises
  // minimum net_cost = 1), plus missing value, downward value, and no-op
  // rejections (0r, 0 AP)
  const auto cur_res_cap = ctx.em.peek_ship(ship1_id)->max_resource();
  ctx.assert_dispatch_success(
      g, std::format("upgrade resource {}", cur_res_cap + 1), 1);
  test::expect_eq(ctx.em.peek_ship(ship1_id)->max_resource(), cur_res_cap + 1);
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("upgrade resource {}", cur_res_cap + 2), 1);
  test::expect_eq(ctx.em.peek_ship(ship1_id)->max_resource(), cur_res_cap + 2);
  test::expect_contains(g.out.str(),
                        "Characteristic modified at a cost of 1 resources.");

  const auto res_before_reject = ctx.em.peek_ship(ship1_id)->resource();
  const auto ap_before_reject = ctx.em.peek_star(1)->AP(races.empire);
  const auto cur_armor = ctx.em.peek_ship(ship1_id)->armor();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor");
  test::expect_contains(g.out.str(), "Missing value.");

  // Surplus trailing tokens rejected per mode with 0 AP and 0 resources spent
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade mount extra");
  test::expect_contains(g.out.str(), "Too many arguments.");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 20 extra");
  test::expect_contains(g.out.str(), "Too many arguments.");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary strength 4 extra");
  test::expect_contains(g.out.str(), "Syntax: upgrade");
  test::expect_eq(ctx.em.peek_ship(ship1_id)->resource(), res_before_reject);
  test::expect_eq(ctx.em.peek_star(1)->AP(races.empire), ap_before_reject);

  g.out.str("");
  ctx.assert_dispatch_rejected(g,
                               std::format("upgrade armor {}", cur_armor - 1));
  test::expect_contains(g.out.str(), "You cannot downgrade ships!");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary strength 1");
  test::expect_contains(g.out.str(), "You cannot downgrade ships!");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade primary caliber light");
  test::expect_contains(g.out.str(), "You cannot downgrade ships!");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade speed 0");
  test::expect_contains(g.out.str(), "You cannot downgrade ships!");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, std::format("upgrade armor {}", cur_armor));
  test::expect_contains(g.out.str(), "No change;");
  test::expect_eq(ctx.em.peek_ship(ship1_id)->resource(), res_before_reject);
  test::expect_eq(ctx.em.peek_star(1)->AP(races.empire), ap_before_reject);

  // 6. God mode + UiMode::JSON: Deity does not bypass tech or resource cost
  // (interim Deity-owned ship until Step 4.4/4.13 adds `no_gods`)
  GameObj god_g(ctx.em, registry, races.deity, governor_t{1});
  {
    const auto suppress = ctx.suppress_auto_invariants();
    ctx.em.mutate_race(races.deity, [](Race& r) { r.set_tech(0.0); });
    const auto deity_ship_id = TestShipBuilder(ctx.em, ctype)
                                   .owned_by(races.deity, 1)
                                   .named("DeityCruiser")
                                   .in_star_orbit(1, 100.0, 200.0)
                                   .with_resource(50000)
                                   .with_armor(ship_template(ctype).base_armor)
                                   .build();
    ctx.setup_game_obj(god_g, races.deity, 1);
    god_g.set_scope_ship(deity_ship_id);
    god_g.set_ui_mode(UiMode::JSON);
    ctx.assert_dispatch_rejected(god_g, "upgrade armor 50");
    test::expect_contains(god_g.out.str(), "technology");

    ctx.em.mutate_race(races.deity, [](Race& r) { r.set_tech(2000.0); });
    god_g.out.str("");
    const auto res_before_god = ctx.em.peek_ship(deity_ship_id)->resource();
    ctx.assert_dispatch_success(god_g, "upgrade armor 50", 0);
    test::expect_contains(god_g.out.str(), R"("type":"message")");
    test::expect_contains(god_g.out.str(), R"("type":"ship")");
    test::expect_eq(ctx.em.peek_ship(deity_ship_id)->armor(), 50);
    test::expect_lt(ctx.em.peek_ship(deity_ship_id)->resource(),
                    res_before_god);
    ctx.em.mutate_ship(deity_ship_id, [&](Ship& s) { ctx.em.destroy_ship(s); });
  }

  // 7. Mortal zero-cargo Fighter upgrades using planetary and carrier stores,
  // and Gamma Ray Laser rejects CEW upgrades
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_tech(500.0);
    r.set_discovery(&TechDiscoveries::cew);
  });
  ctx.em.mutate_star(1, [&](Star& s) { s.set_AP(races.empire, 50); });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    auto& col = p.ensure_colony(races.empire);
    col.drain_stockpile();
    col.deposit(CommodType::RESOURCE, 500);
  });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_ui_mode(UiMode::ASCII);

  const shipnum_t landed_ftr = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                   .owned_by(races.empire, 1)
                                   .landed_on(1, 1, {0, 0})
                                   .with_resource(0)
                                   .build();
  g.set_scope_ship(landed_ftr);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade cargo 10");
  test::expect_contains(g.out.str(), "doesn't exist or can't be modified");
  ctx.assert_dispatch_success(g, "upgrade armor 5", 1);
  test::expect_eq(ctx.em.peek_ship(landed_ftr)->armor(), 5);
  test::expect_lt(ctx.em.peek_planet(1, 1)
                      ->colony(races.empire)
                      .commodity(CommodType::RESOURCE),
                  500);

  const shipnum_t carrier = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                .owned_by(races.empire, 1)
                                .in_star_orbit(1)
                                .with_resource(300)
                                .with_max_hangar(200)
                                .with_crew(30, 0)
                                .build();
  const shipnum_t berthed_ftr = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                    .owned_by(races.empire, 1)
                                    .in_star_orbit(1)
                                    .with_resource(0)
                                    .build();
  ctx.em.mutate_ship(berthed_ftr,
                     [&](Ship& f) { f.dock_into_carrier(carrier); });
  ctx.em.mutate_ship(carrier, [&](Ship& c) {
    c.load_docked_craft(*ctx.em.peek_ship(berthed_ftr));
  });
  g.set_scope_ship(berthed_ftr);
  ctx.assert_dispatch_success(g, "upgrade armor 5", 1);
  test::expect_eq(ctx.em.peek_ship(berthed_ftr)->armor(), 5);
  test::expect_lt(ctx.em.peek_ship(carrier)->resource(), 300);

  // Berthed inside a foreign-owned carrier cannot draw from the alien carrier's
  // stockpile
  ctx.em.mutate_ship(carrier, [&](Ship& c) {
    c.set_commander(Recipient{races.nomad, Race::leader_id});
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 6");
  test::expect_contains(g.out.str(), "resources on board");

  const shipnum_t gr_id = TestShipBuilder(ctx.em, ShipType::OTYPE_GR)
                              .owned_by(races.empire, 1)
                              .landed_on(1, 1, {0, 0})
                              .with_damage(0)
                              .with_resource(50)
                              .build();
  g.set_scope_ship(gr_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade cew strength 5");
  test::expect_contains(g.out.str(), "doesn't exist or can't be modified");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade secondary strength 5");
  test::expect_contains(g.out.str(), "doesn't exist or can't be modified");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade secondary caliber light");
  test::expect_contains(g.out.str(), "doesn't exist or can't be modified");

  // In-system 0 Star AP rejected cleanly before mutating the ship
  ctx.em.mutate_star(1, [&](Star& s) { s.set_AP(races.empire, 0); });
  g.set_scope_ship(gr_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 5");
  test::expect_contains(g.out.str(), "You don't have 1 action points there.");
  ctx.em.mutate_star(1, [&](Star& s) { s.set_AP(races.empire, 50); });

  // Deep-space ship (snum == 0): mortal requires and deducts 1 Universe AP;
  // Deity upgrades for 0 AP without throwing EntityNotFoundError
  const shipnum_t deep_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                  .owned_by(races.empire, 1)
                                  .in_deep_space()
                                  .with_resource(200)
                                  .build();
  ctx.em.mutate_universe([&](Universe& u) { u.set_AP(races.empire, 0); });
  ctx.assert_dispatch_success(g, std::format("cs #{}", deep_ship));
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "upgrade armor 6");
  test::expect_contains(g.out.str(), "You need 1 universe action point.");

  ctx.em.mutate_universe([&](Universe& u) { u.set_AP(races.empire, 5); });
  ctx.assert_dispatch_success(g, "upgrade armor 6", 0, 1);
  test::expect_eq(ctx.em.peek_ship(deep_ship)->armor(), 6);
  test::expect_eq(ctx.em.peek_universe()->get_AP(races.empire), 4);

  {
    const auto suppress = ctx.suppress_auto_invariants();
    const shipnum_t deity_deep_ship =
        TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
            .owned_by(races.deity, 1)
            .in_deep_space()
            .with_resource(200)
            .build();
    god_g.set_ui_mode(UiMode::ASCII);
    god_g.set_scope_ship(deity_deep_ship);
    ctx.assert_dispatch_success(god_g, "upgrade armor 6", 0, 0);
    test::expect_eq(ctx.em.peek_ship(deity_deep_ship)->armor(), 6);
    ctx.em.mutate_ship(deity_deep_ship,
                       [&](Ship& s) { ctx.em.destroy_ship(s); });
  }

  std::println(std::cout,
               "    ✓ JSON output, God mode, battery activation, and edge "
               "cases verified");
}

}  // namespace

int main() {
  test_upgrade_command();
  test_upgrade_numeric_attributes_and_validations();
  test_upgrade_weapons_and_systems();
  test_upgrade_preconditions_and_carrier_hangar();
  test_upgrade_json_god_mode_and_edge_cases();
  std::println(std::cout, "\n✅ All upgrade tests passed!");
  return 0;
}
