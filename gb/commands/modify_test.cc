// SPDX-License-Identifier: Apache-2.0

/// \file modify_test.cc
/// \brief Unit tests for the modify command (factory blueprint attribute
/// modification).

import dallib;
import gb.entities;
import gb.presentation;
import gb.services;
import test;
import commands;
import std;

namespace {

void test_modify_command_matrix() {
  TestContext ctx;
  const auto races = ctx.with_races();

  shipnum_t factory_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                             .owned_by(races.empire, 1)
                             .named("Factory")
                             .in_star_orbit(1)
                             .with_fuel(100.0)
                             .with_resource(1000)
                             .with_crew(50, 0)
                             .with_on(false)
                             .with_size(100)
                             .build();

  ctx.em.mutate_ship(factory_id, [](Ship& s) {
    s.as<FactoryShip>()->configure_blueprint(ShipType::STYPE_CRUISER);
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);

  TestCommandMatrix(ctx, GB::commands::modify_cmd)
      .with_invalid_scopes(
          {Place::universe(), Place::star(1), Place::planet(PlanetId{1, 1})})
      .with_valid_command("modify armor 20")
      .with_invalid_command("modify armor -5")
      .run_matrix(g);

  std::println(std::cout, "✓ modify command matrix tests passed");
}

void test_modify_attributes_and_batteries() {
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_tech(200.0);
    r.set_discoveries({.hyperdrive = true, .crystal = true});
  });

  shipnum_t factory_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                             .owned_by(races.empire, 1)
                             .named("Factory")
                             .in_star_orbit(1)
                             .with_fuel(100.0)
                             .with_resource(1000)
                             .with_crew(50, 0)
                             .with_on(false)
                             .with_size(100)
                             .build();

  shipnum_t non_factory_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .with_crew(10, 0)
                                 .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // 0. Non-factory ship rejected
  g.set_scope_ship(non_factory_id);
  ctx.assert_dispatch_rejected(g, "modify armor 20");
  test::expect_contains(g.out.str(), "That is not a factory.");

  // 1. Modify before make
  g.set_scope_ship(factory_id);
  ctx.assert_dispatch_rejected(g, "modify armor 20");
  test::expect_contains(g.out.str(), "No ship design specified.");

  // Designate Dreadnought ('D') which has primary, secondary, cew, laser, etc.
  ctx.assert_dispatch_success(g, "make D");

  // Online factory rejected
  ctx.em.mutate_ship(factory_id, [](Ship& s) { s.power_on(); });
  ctx.assert_dispatch_rejected(g, "modify armor 20");
  test::expect_contains(g.out.str(), "This factory is already online.");
  ctx.em.mutate_ship(factory_id, [](Ship& s) { s.power_off(); });

  // 2. Modify with no characteristic
  ctx.assert_dispatch_rejected(g, "modify");
  test::expect_contains(g.out.str(), "Syntax: modify");

  // Missing scalar value rejected without zeroing blueprint armor (latent fix)
  const auto armor_before_missing =
      ctx.em.peek_ship(factory_id)->as<FactoryShip>()->blueprint().armor;
  ctx.assert_dispatch_rejected(g, "modify armor");
  test::expect_contains(g.out.str(), "Missing value.");
  test::expect_eq(
      ctx.em.peek_ship(factory_id)->as<FactoryShip>()->blueprint().armor,
      armor_before_missing);

  // Non-numeric value rejected
  ctx.assert_dispatch_rejected(g, "modify armor abc");
  test::expect_contains(g.out.str(),
                        "Invalid value: expected a non-negative integer.");

  // Surplus trailing tokens rejected per mode
  ctx.assert_dispatch_rejected(g, "modify mount extra");
  test::expect_contains(g.out.str(), "Too many arguments.");
  ctx.assert_dispatch_rejected(g, "modify armor 20 extra");
  test::expect_contains(g.out.str(), "Too many arguments.");
  ctx.assert_dispatch_rejected(g, "modify primary strength 5 extra");
  test::expect_contains(g.out.str(), "Syntax: modify");

  // 3. Modify simple numeric attributes (including both cargo and resource)
  test::expect_eq(GB::commands::find_command_descriptor("mod"),
                  &GB::commands::modify_cmd);
  ctx.assert_dispatch_success(g, "mod armor 40");
  test::expect_eq(
      ctx.em.peek_ship(factory_id)->as<FactoryShip>()->blueprint().armor, 40);
  ctx.assert_dispatch_success(g, "modify armor 45");
  ctx.assert_dispatch_success(g, "modify crew 150");
  ctx.assert_dispatch_success(g, "modify cargo 300");
  ctx.assert_dispatch_success(g, "modify resource 350");
  ctx.assert_dispatch_success(g, "modify hangar 80");
  ctx.assert_dispatch_rejected(g, "modify hanger 75");
  test::expect_contains(g.out.str(), "Unknown characteristic.");
  ctx.assert_dispatch_success(g, "modify fuel 250");
  ctx.assert_dispatch_success(g, "modify destruct 120");
  ctx.assert_dispatch_success(g, "modify speed 99");
  test::expect_eq(
      ctx.em.peek_ship(factory_id)->as<FactoryShip>()->blueprint().max_speed,
      9);
  ctx.assert_dispatch_success(g, "modify speed 0");
  test::expect_eq(
      ctx.em.peek_ship(factory_id)->as<FactoryShip>()->blueprint().max_speed,
      1);
  ctx.assert_dispatch_success(g, "modify speed 6");

  const auto bp_of = [&]() -> const FactoryBlueprint& {
    return ctx.em.peek_ship(factory_id)->as<FactoryShip>()->blueprint();
  };
  test::expect_eq(bp_of().armor, 45);
  test::expect_eq(bp_of().max_crew, 150);
  test::expect_eq(bp_of().max_resource, 350);
  test::expect_eq(bp_of().max_hangar, 80);
  test::expect_eq(bp_of().max_fuel, 250);
  test::expect_eq(bp_of().max_destruct, 120);
  test::expect_eq(bp_of().max_speed, 6);

  // 4. Modify boolean toggles (with and without discoveries)
  bool initial_mount = bp_of().mount;
  ctx.assert_dispatch_success(g, "modify mount");
  test::expect_eq(bp_of().mount, !initial_mount);

  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_discovery(&TechDiscoveries::crystal, false);
  });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);
  ctx.assert_dispatch_rejected(g, "modify mount");
  test::expect_contains(g.out.str(),
                        "That characteristic either doesn't exist or can't be");
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_discovery(&TechDiscoveries::crystal, true);
  });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);

  bool initial_hyper = bp_of().has_hyperdrive;
  ctx.assert_dispatch_success(g, "modify hyperdrive");
  test::expect_eq(bp_of().has_hyperdrive, !initial_hyper);

  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_discovery(&TechDiscoveries::hyperdrive, false);
  });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);
  ctx.assert_dispatch_rejected(g, "modify hyperdrive");
  test::expect_contains(g.out.str(),
                        "That characteristic either doesn't exist or can't be");
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_discovery(&TechDiscoveries::hyperdrive, true);
  });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);

  // Laser without discovery
  ctx.assert_dispatch_rejected(g, "modify laser");
  test::expect_contains(g.out.str(),
                        "Your race does not understand lasers yet.");

  // Enable laser discovery and toggle
  ctx.em.mutate_race(races.empire,
                     [](Race& r) { r.set_discovery(&TechDiscoveries::laser); });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);
  ctx.assert_dispatch_success(g, "modify laser");
  test::expect_true(bp_of().laser);

  // 5. Modify primary & secondary batteries
  ctx.assert_dispatch_rejected(g, "modify primary");
  test::expect_contains(g.out.str(), "Missing gun characteristic.");

  ctx.assert_dispatch_rejected(g, "modify primary strength");
  test::expect_contains(g.out.str(), "Missing strength.");

  ctx.assert_dispatch_rejected(g, "modify primary caliber");
  test::expect_contains(g.out.str(), "Missing caliber.");

  ctx.assert_dispatch_rejected(g, "modify primary strength -1");
  test::expect_contains(g.out.str(),
                        "Invalid strength: expected a non-negative integer.");

  ctx.assert_dispatch_success(g, "modify primary strength 12");
  test::expect_eq(bp_of().primary_battery.count(), 12);

  ctx.assert_dispatch_rejected(g, "modify primary caliber super");
  test::expect_contains(g.out.str(),
                        "Invalid caliber: expected light, medium, or heavy.");

  ctx.assert_dispatch_success(g, "modify primary caliber medium");
  test::expect_eq(bp_of().primary_battery.caliber(), guntype_t::MEDIUM);

  ctx.assert_dispatch_success(g, "modify secondary strength 8");
  test::expect_eq(bp_of().secondary_battery.count(), 8);

  ctx.assert_dispatch_success(g, "modify secondary caliber light");
  test::expect_eq(bp_of().secondary_battery.caliber(), guntype_t::LIGHT);

  ctx.assert_dispatch_rejected(g, "modify primary unknown 5");
  test::expect_contains(
      g.out.str(), "Invalid gun characteristic: expected strength or caliber.");

  // 6. Modify CEWs
  ctx.assert_dispatch_rejected(g, "modify cew strength 50");
  test::expect_contains(
      g.out.str(), "Your race does not understand confined energy weapons.");

  ctx.em.mutate_race(races.empire,
                     [](Race& r) { r.set_discovery(&TechDiscoveries::cew); });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);

  ctx.assert_dispatch_rejected(g, "modify cew");
  test::expect_contains(g.out.str(), "Missing CEW option.");

  ctx.assert_dispatch_rejected(g, "modify cew strength");
  test::expect_contains(g.out.str(), "Missing strength.");

  ctx.assert_dispatch_rejected(g, "modify cew range");
  test::expect_contains(g.out.str(), "Missing range.");

  ctx.assert_dispatch_rejected(g, "modify cew strength -5");
  test::expect_contains(g.out.str(),
                        "Invalid strength: expected a non-negative integer.");

  ctx.assert_dispatch_rejected(g, "modify cew unknown 10");
  test::expect_contains(g.out.str(),
                        "Invalid CEW option: expected strength or range.");

  ctx.assert_dispatch_success(g, "modify cew strength 50");
  test::expect_eq(bp_of().cew, 50);

  ctx.assert_dispatch_success(g, "modify cew range 200");
  test::expect_eq(bp_of().cew_range, 200);

  // Print specs with active CEW to cover CEW range/energy display
  ctx.assert_dispatch_success(g, "make");
  test::expect_contains(g.out.str(), "Opt Range:");
  test::expect_contains(g.out.str(), "Energy:");

  // 7. Unknown characteristic
  ctx.assert_dispatch_rejected(g, "modify unknown 10");
  test::expect_contains(g.out.str(), "Unknown characteristic.");

  // 8. Cost limit check (> 65535.0) restores full ship state, and CEW/battery
  //    strength/range clamp at 10000 without 32-bit overflow.
  ctx.assert_dispatch_success(g, "modify cew strength 10000");
  ctx.assert_dispatch_rejected(g, "modify cew range 60000");
  test::expect_contains(g.out.str(), "The max cost allowed is 65535");
  test::expect_eq(bp_of().cew_range, 200);

  ctx.assert_dispatch_success(g, "modify cew range 0");
  ctx.assert_dispatch_success(g, "modify cew strength 50000");
  test::expect_eq(bp_of().cew, 10000);
  ctx.assert_dispatch_rejected(g, "modify cew range 50000");
  test::expect_contains(g.out.str(), "The max cost allowed is 65535");
  test::expect_eq(bp_of().cew_range, 0);

  ctx.assert_dispatch_success(g, "modify cew strength 0");
  ctx.assert_dispatch_success(
      g, std::format("modify cew range {}", std::numeric_limits<int>::max()));
  test::expect_eq(bp_of().cew_range, 10000);
  ctx.assert_dispatch_rejected(g, std::format("modify cew strength {}",
                                              std::numeric_limits<int>::max()));
  test::expect_contains(g.out.str(), "The max cost allowed is 65535");
  test::expect_eq(bp_of().cew, 0);
  test::expect_ge(bp_of().build_cost, resource_t{0});

  ctx.assert_dispatch_success(g, "modify primary strength 50000");
  test::expect_eq(bp_of().primary_battery.count(), 10000);

  ctx.em.clear_cache();
  test::expect_eq(bp_of().cew, 0);
  test::expect_eq(bp_of().cew_range, 10000);
  test::expect_eq(bp_of().primary_battery.count(), 10000);
  ctx.verify_universe_invariants();

  // 9. UiMode::JSON verification
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  ctx.assert_dispatch_success(g, "modify armor 30");
  test::expect_contains(g.out.str(), R"("type":"message")");
  g.set_ui_mode(GB::presentation::UiMode::ASCII);

  // 10. Non-modifiable ship (probe ':') with and without hyperdrive discovery
  ctx.em.mutate_ship(factory_id, [](Ship& s) {
    s.as<FactoryShip>()->configure_blueprint(ShipType::OTYPE_PROBE);
  });
  ctx.assert_dispatch_rejected(g, "modify armor 10");
  test::expect_contains(
      g.out.str(),
      "You may only modify hyperdrive installation on this kind of ship.");
  ctx.assert_dispatch_rejected(g, "modify mount");
  test::expect_contains(
      g.out.str(),
      "You may only modify hyperdrive installation on this kind of ship.");
  ctx.assert_dispatch_success(g, "modify hyperdrive");

  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_discovery(&TechDiscoveries::hyperdrive, false);
  });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);
  ctx.assert_dispatch_rejected(g, "modify armor 10");
  test::expect_contains(g.out.str(),
                        "Sorry, but you can't modify this ship right now.");

  std::println(std::cout, "✓ modify attributes and batteries tests passed");
}

void test_modify_template_capability_restrictions() {
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_tech(200.0);
    r.set_discoveries({
        .hyperdrive = true,
        .laser = true,
        .cew = true,
        .crystal = true,
    });
  });

  shipnum_t factory_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                             .owned_by(races.empire, 1)
                             .named("Factory")
                             .in_star_orbit(1)
                             .with_fuel(100.0)
                             .with_resource(1000)
                             .with_crew(50, 0)
                             .with_on(false)
                             .with_size(100)
                             .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);

  // 1. Space Mine ('+'): modifiable, but lacks primary, secondary, cew, mount,
  // hyperdrive, laser, crew, cargo, and hangar capacities.
  ctx.assert_dispatch_success(g, "make +");
  ctx.assert_dispatch_rejected(g, "modify primary strength 5");
  ctx.assert_dispatch_rejected(g, "modify primary caliber light");
  ctx.assert_dispatch_rejected(g, "modify secondary strength 5");
  ctx.assert_dispatch_rejected(g, "modify cew strength 5");
  ctx.assert_dispatch_rejected(g, "modify mount");
  ctx.assert_dispatch_rejected(g, "modify hyperdrive");
  ctx.assert_dispatch_rejected(g, "modify laser");
  ctx.assert_dispatch_rejected(g, "modify crew 10");
  ctx.assert_dispatch_rejected(g, "modify cargo 10");
  ctx.assert_dispatch_rejected(g, "modify hangar 10");

  // 2. Space Telescope ('='): modifiable, but max_destruct == 0.
  ctx.assert_dispatch_success(g, "make =");
  ctx.assert_dispatch_rejected(g, "modify destruct 10");

  // 3. Mech ('R'): modifiable, but base_speed == 0.
  ctx.assert_dispatch_success(g, "make R");
  ctx.assert_dispatch_rejected(g, "modify speed 4");

  // 4. Gamma Ray Laser ('G'): modifiable, but max_fuel == 0.
  ctx.em.mutate_ship(factory_id, [](Ship& s) {
    s.as<FactoryShip>()->configure_blueprint(ShipType::OTYPE_GR);
  });
  ctx.assert_dispatch_rejected(g, "modify fuel 10");

  ctx.verify_universe_invariants();
  std::println(std::cout, "✓ modify template capability restrictions passed");
}

}  // namespace

int main() {
  test_modify_command_matrix();
  test_modify_attributes_and_batteries();
  test_modify_template_capability_restrictions();

  std::println(std::cout, "\n✅ All modify tests passed!");
  return 0;
}
