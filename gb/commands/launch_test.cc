// SPDX-License-Identifier: Apache-2.0

/// \file launch_test.cc
/// \brief Unit tests for launch and undock commands

import commands;
import dallib;
import gb.entities;
import gb.mechanics;
import gb.presentation.navigation;
import gb.services;
import test;
import std;

namespace {

constexpr player_t pilot_player = 2;
constexpr player_t observer_player = 3;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Pilots", 100.0, false, pilot_player);
  world.add_race("Observers", 100.0, false, observer_player);
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(pilot_player);
    s.mark_inhabited_by(pilot_player);
    s.set_AP(pilot_player, 50);
  });
  ctx.em.mutate_universe([](Universe& u) { u.set_AP(pilot_player, 50); });

  // Create test shuttle landed on the planet at (5, 5)
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(pilot_player, 1)
      .named("TestShuttle")
      .landed_on(1, 1, Coordinates(5, 5))
      .with_fuel(20.0)
      .build();
}

void test_launch_happy_paths() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Launch landed ship from planet (costs 1 Star AP)
  ctx.assert_dispatch_success(g, "launch #1", 1);
  test::expect_contains(g.out.str(), "launched from planet");

  // Verify ship is no longer docked and has fuel consumed
  const auto* launched_ship = ctx.em.peek_ship(1);
  test::expect_true(launched_ship != nullptr);
  test::expect_true(
      std::holds_alternative<Spaceborne>(launched_ship->location()));
  test::expect_true(launched_ship->destination() ==
                    ShipDestination{NoDestination{}});
  test::expect_lt(launched_ship->fuel(), 1000.0);  // Fuel consumed
  // Launching must not insert empty colony records for uninvolved races
  test::expect_false(ctx.em.peek_planet(1, 1)->has_colony(observer_player));

  // Verify planet is now explored
  const auto* explored_planet = ctx.em.peek_planet(1, 1);
  test::expect_true(explored_planet != nullptr);
  test::expect_eq(explored_planet->explored(), 1);

  // 2. Undock alias dispatch
  // Re-dock ship to another ship to test undock
  const shipnum_t partner_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                   .owned_by(pilot_player, 1)
                                   .in_planet_orbit(1, 1)
                                   .build();
  test::expect_true(ctx.em.moor_ships(shipnum_t{1}, partner_id).has_value());
  ctx.assert_dispatch_success(g, "undock #1", 0);
  test::expect_contains(g.out.str(), "undocked");

  // Unilateral exits from a moored pair must throw without breaking the
  // mooring, leaving `undock` to release both ships symmetrically.
  const OrbitalFrame planet_frame{
      OrbitingPlanet{PlanetId{starnum_t{1}, planetnum_t{1}}}};
  const ShipLocation expected_orbit{Spaceborne{planet_frame}};
  test::expect_true(ctx.em.moor_ships(shipnum_t{1}, partner_id).has_value());
  ctx.em.mutate_ship(partner_id, [](Ship& s) {
    test::expect_throws<std::logic_error>(
        [&] { s.set_ship_destination(shipnum_t{1}); });
    test::expect_throws<std::logic_error>(
        [&] { s.dock_into_carrier(shipnum_t{1}); });
  });
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->moored_ship_id(), partner_id);
  test::expect_eq(ctx.em.peek_ship(partner_id)->moored_ship_id(), shipnum_t{1});
  ctx.assert_dispatch_success(g, "undock #1", 0);
  ctx.em.clear_cache();
  test::expect_true(ctx.em.peek_ship(1)->location() == expected_orbit);
  test::expect_true(ctx.em.peek_ship(partner_id)->location() == expected_orbit);

  // A synthetic non-reciprocal Moored row fails fast on launch_single_ship
  // without mutating the Spaceborne partner's active destination.
  ship_struct stray_raw =
      ShipPersistence::to_struct(*ShipFactory::create_from_template(
          ShipType::STYPE_SHUTTLE, Recipient{pilot_player, Race::leader_id}));
  stray_raw.governor = governor_t{1};
  stray_raw.location = Moored{.frame = planet_frame, .partner = partner_id};
  const shipnum_t stray_id =
      ctx.em.create_ship(ShipPersistence::from_struct(std::move(stray_raw)))
          ->number();
  ctx.em.mutate_ship(partner_id,
                     [&](Ship& s) { s.set_ship_destination(stray_id); });
  ctx.em.mutate_ship(stray_id, [&](Ship& s) {
    test::expect_throws<std::logic_error>(
        [&] { (void)launch_single_ship(ctx.em, s, pilot_player, false); });
  });
  test::expect_eq(ctx.em.peek_ship(stray_id)->moored_ship_id(), partner_id);
  test::expect_true(ctx.em.peek_ship(partner_id)->destination() ==
                    ShipDestination{ShipTarget{stray_id}});
  ctx.em.mutate_ship(partner_id, [](Ship& s) { s.clear_destination(); });
  {
    const auto barrier = ctx.em.create_deletion_barrier();
    ctx.em.delete_ship(stray_id);
  }

  ctx.verify_universe_invariants();
}

void test_launch_insufficient_ap() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set Star AP to 0
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(pilot_player, 0); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_rejected(g, "launch #1");
  test::expect_contains(g.out.str(), "action points");

  ctx.verify_universe_invariants();
}

void test_launch_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Min/max args check (< 2 or > 2 args)
  ctx.assert_dispatch_rejected(g, "launch");
  test::expect_contains(g.out.str(), "Syntax: launch <ship>");
  ctx.assert_dispatch_rejected(g, "launch #1 extra");
  test::expect_contains(g.out.str(), "Syntax: launch <ship>");

  // 2. Launch non-docked/non-landed ship
  ctx.em.mutate_ship(
      1, [](Ship& s) { s.launch_to_orbit(ScopeLevel::LEVEL_PLAN); });
  ctx.assert_dispatch_rejected(g, "launch #1");
  test::expect_contains(g.out.str(), "is not landed or docked");

  ctx.verify_universe_invariants();
}

void test_launch_canister_ships() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Launching landed Dust canister disperses effect on planet and destroys
  // ship
  const auto canist_id = TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
                             .owned_by(pilot_player)
                             .named("DustCanister")
                             .with_alive(true)
                             .with_active(true)
                             .with_max_speed(1)
                             .landed_on(1, 1, {5, 5})
                             .with_fuel(1000.0)
                             .build();

  ctx.assert_dispatch_success(g, std::format("launch #{}", canist_id.value), 1);
  test::expect_contains(g.out.str(), "A cloud of dust envelopes your planet.");

  ctx.em.clear_cache();
  test::expect_throws<EntityNotFoundError>(
      [&] { (void)ctx.em.peek_ship(canist_id); });
  {
    const auto effects = ctx.em.peek_planet(1, 1)->atmospheric_effects();
    test::expect_eq(effects.size(), 1U);
    test::expect_eq(effects[0].kind, AtmosphericEffectKind::Dust);
    test::expect_eq(effects[0].age, 0);
  }

  // 2. Launching landed Greenhouse canister while scoped inside it reconciles
  // scope back to planet, disperses Greenhouse, and destroys ship
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.ensure_colony(pilot_player).set_explored(true);
  });
  const auto green_id = TestShipBuilder(ctx.em, ShipType::OTYPE_GREEN)
                            .owned_by(pilot_player)
                            .named("GreenCanister")
                            .with_alive(true)
                            .with_active(true)
                            .with_max_speed(1)
                            .landed_on(1, 1, {5, 5})
                            .with_fuel(1000.0)
                            .build();
  g.set_scope_ship(green_id);
  ctx.assert_dispatch_success(g, std::format("launch #{}", green_id.value), 1);
  test::expect_contains(g.out.str(), "Greenhouse gases surround the planet.");
  test::expect_eq(g.level(), ScopeLevel::LEVEL_PLAN);
  ctx.em.clear_cache();
  test::expect_throws<EntityNotFoundError>(
      [&] { (void)ctx.em.peek_ship(green_id); });
  test::expect_eq(ctx.em.peek_planet(1, 1)->atmospheric_effects().size(), 2U);

  // 3. Carrier canister launch rules across landed, star, deep space, and
  // planetary orbit scopes
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(pilot_player, 1)
                              .named("GasCarrier")
                              .landed_on(1, 1, {5, 5})
                              .with_max_hangar(100)
                              .build();
  const auto landed_can = TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
                              .owned_by(pilot_player, 1)
                              .landed_on(1, 1, {5, 5})
                              .build();
  const auto orb_can = TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
                           .owned_by(pilot_player, 1)
                           .landed_on(1, 1, {5, 5})
                           .build();
  const auto orb_green = TestShipBuilder(ctx.em, ShipType::OTYPE_GREEN)
                             .owned_by(pilot_player, 1)
                             .landed_on(1, 1, {5, 5})
                             .build();
  test::expect_true(ctx.em.dock_carrier(landed_can, carrier_id).has_value());
  test::expect_true(ctx.em.dock_carrier(orb_can, carrier_id).has_value());
  test::expect_true(ctx.em.dock_carrier(orb_green, carrier_id).has_value());
  g.set_scope_ship(carrier_id);

  // 3a. Landed carrier deploys canister onto planet surface without dispersing
  ctx.assert_dispatch_success(g, std::format("launch #{}", landed_can.value),
                              0);
  test::expect_contains(g.out.str(), "Landed on Sol/Earth.");
  test::expect_true(
      std::holds_alternative<Landed>(ctx.em.peek_ship(landed_can)->location()));
  test::expect_eq(ctx.em.peek_planet(1, 1)->atmospheric_effects().size(), 2U);

  // 3b. Orbiting carrier in LEVEL_STAR / LEVEL_UNIV rejects canister launch
  ctx.em.mutate_ship(carrier_id, [](Ship& c) { c.enter_star_orbit(1); });
  ctx.em.sync_carrier_descendants(*ctx.em.peek_ship(carrier_id));
  const auto hangar_before = ctx.em.peek_ship(carrier_id)->hangar();
  ctx.assert_dispatch_rejected(g, std::format("launch #{}", orb_green.value));
  test::expect_contains(g.out.str(),
                        "Canisters can only be launched in planetary orbit.");
  test::expect_eq(ctx.em.peek_ship(carrier_id)->hangar(), hangar_before);
  test::expect_true(ctx.em.peek_ship(orb_green)->location() ==
                    ShipLocation{Berthed{carrier_id}});

  ctx.em.mutate_ship(carrier_id, [](Ship& c) { c.enter_deep_space(); });
  ctx.em.sync_carrier_descendants(*ctx.em.peek_ship(carrier_id));
  ctx.assert_dispatch_rejected(g, std::format("launch #{}", orb_green.value));
  test::expect_contains(g.out.str(),
                        "Canisters can only be launched in planetary orbit.");

  // 3c. Orbiting carrier in LEVEL_PLAN disperses & destroys canisters cleanly
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.enter_planet_orbit(PlanetId{1, 1}); });
  ctx.em.sync_carrier_descendants(*ctx.em.peek_ship(carrier_id));
  ctx.assert_dispatch_success(g, std::format("launch #{}", orb_green.value), 0);
  test::expect_contains(g.out.str(), "Orbiting Sol/Earth.");
  test::expect_contains(g.out.str(), "Greenhouse gases surround the planet.");
  ctx.assert_dispatch_success(g, std::format("launch #{}", orb_can.value), 0);
  test::expect_contains(g.out.str(), "A cloud of dust envelopes your planet.");

  ctx.em.clear_cache();
  test::expect_throws<EntityNotFoundError>(
      [&] { (void)ctx.em.peek_ship(orb_green); });
  test::expect_throws<EntityNotFoundError>(
      [&] { (void)ctx.em.peek_ship(orb_can); });
  const auto summary =
      ctx.em.peek_planet(1, 1)->summarize_atmospheric_effects();
  test::expect_eq(summary.dust_count, 2);
  test::expect_eq(summary.greenhouse_count, 2);
  test::expect_eq(summary.temp_modifier, 0);

  ctx.verify_universe_invariants();
}

void test_canister_relaunch_no_ghost_ships() {
  TestContext ctx;
  const auto races = ctx.with_races();

  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(50.0); });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.ensure_colony(races.empire).deposit(CommodType::RESOURCE, 100);
    p.ensure_colony(races.empire).deposit(CommodType::FUEL, 50);
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_success(g, "build h 0,0");
  ctx.assert_dispatch_success(g, "load h f");
  ctx.assert_dispatch_success(g, "launch h");
  test::expect_contains(g.out.str(), "Greenhouse gases surround the planet.");

  // Rebuilding and fueling a second greenhouse canister must not hit a ghost
  // ship from the first launch
  ctx.assert_dispatch_success(g, "build h 0,0");
  ctx.assert_dispatch_success(g, "load h f 1");
  test::expect_false(g.out.str().contains("not landed"));

  const auto summary =
      ctx.em.peek_planet(1, 1)->summarize_atmospheric_effects();
  test::expect_eq(summary.greenhouse_count, 1);
  test::expect_eq(summary.temp_modifier, 10);

  ctx.verify_universe_invariants();
}

void test_launch_from_carrier_all_scopes() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(pilot_player, 1)
                              .named("MotherCarrier")
                              .landed_on(1, 1, {5, 5})
                              .with_max_hangar(100)
                              .build();
  g.set_scope_ship(carrier_id);

  // 1. Online factory berthed in carrier cannot be launched
  const auto fac_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                          .owned_by(pilot_player, 1)
                          .with_on(true)
                          .build();
  ctx.em.mutate_ship(fac_id, [&](Ship& f) { f.dock_into_carrier(carrier_id); });
  ctx.assert_dispatch_rejected(g, std::format("launch #{}", fac_id.value));
  test::expect_contains(g.out.str(),
                        "Factories cannot be launched once turned on.");

  // 2. Dock shuttle #1 into carrier at (1, 1), then move carrier to landed on
  // Star 2 Planet 1 (Vega/Prime) at sector (7, 8) and launch onto planet
  // surface
  test::expect_true(ctx.em.dock_carrier(1, carrier_id).has_value());
  ctx.em.mutate_ship(
      1, [&](Ship& s) { s.dock_into_carrier(*ctx.em.peek_ship(carrier_id)); });
  ctx.em.mutate_ship(carrier_id, [](Ship& c) {
    c.set_coordinates({200.0, 300.0});
    c.place_on_planet(PlanetId{2, 1}, {7, 8});
  });
  ctx.assert_dispatch_success(g, "launch #1", 0);
  test::expect_contains(g.out.str(), "Landed on Vega/Vega-Prime.");
  const auto* deployed = ctx.em.peek_ship(1);
  test::expect_true(
      deployed->location() ==
      ShipLocation{Landed{.planet = PlanetId{starnum_t{2}, planetnum_t{1}},
                          .sector = Coordinates{7, 8}}});
  test::expect_true(deployed->destination() ==
                    ShipDestination{NoDestination{}});
  test::expect_eq(deployed->orbited_planet_id(),
                  PlanetId{starnum_t{2}, planetnum_t{1}});
  test::expect_false(deployed->docked_host_id().has_value());
  test::expect_eq(deployed->land_coords(), (Coordinates{7, 8}));
  test::expect_eq(deployed->coordinates(), (UniverseCoordinates{200.0, 300.0}));

  // 3. Dock shuttle #1 at (1, 1), move carrier to LEVEL_PLAN orbit at Star 2
  // Planet 1 (Vega/Vega-Prime) -> shuttle launches into LEVEL_PLAN at (2, 1)
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.enter_planet_orbit(PlanetId{1, 1}); });
  ctx.em.mutate_ship(
      1, [&](Ship& s) { s.dock_into_carrier(*ctx.em.peek_ship(carrier_id)); });
  ctx.em.mutate_ship(carrier_id, [](Ship& c) {
    c.enter_planet_orbit(PlanetId{2, 1});
    c.set_coordinates({210.0, 310.0});
    c.load_docked_craft(10, 10.0);
  });
  ctx.assert_dispatch_success(g, "launch #1", 0);
  test::expect_contains(g.out.str(), "Orbiting Vega/Vega-Prime.");
  const auto* orbiter = ctx.em.peek_ship(1);
  test::expect_true(orbiter->location() ==
                    ShipLocation{Spaceborne{OrbitingPlanet{
                        PlanetId{starnum_t{2}, planetnum_t{1}}}}});
  test::expect_eq(orbiter->orbited_planet_id(),
                  PlanetId{starnum_t{2}, planetnum_t{1}});
  test::expect_true(orbiter->destination() == ShipDestination{NoDestination{}});
  test::expect_false(orbiter->docked_host_id().has_value());
  test::expect_eq(orbiter->coordinates(), (UniverseCoordinates{210.0, 310.0}));

  // Restore carrier to Star 1 for LEVEL_STAR test
  ctx.em.mutate_ship(carrier_id, [](Ship& c) { c.enter_star_orbit(1); });

  // 4. Carrier in LEVEL_STAR -> shuttle launches into LEVEL_STAR
  ctx.em.mutate_ship(
      carrier_id, [](Ship& c) { c.launch_to_orbit(ScopeLevel::LEVEL_STAR); });
  ctx.em.mutate_ship(1, [&](Ship& s) { s.dock_into_carrier(carrier_id); });
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.load_docked_craft(10, 10.0); });
  ctx.assert_dispatch_success(g, "launch #1", 0);
  test::expect_contains(g.out.str(), "Orbiting Sol.");
  test::expect_true(ctx.em.peek_ship(1)->location() ==
                    ShipLocation{Spaceborne{InStar{starnum_t{1}}}});

  // 5. Carrier in LEVEL_UNIV -> shuttle launches into LEVEL_UNIV
  ctx.em.mutate_ship(
      carrier_id, [](Ship& c) { c.launch_to_orbit(ScopeLevel::LEVEL_UNIV); });
  ctx.em.mutate_ship(1, [&](Ship& s) { s.dock_into_carrier(carrier_id); });
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.load_docked_craft(10, 10.0); });
  ctx.assert_dispatch_success(g, "launch #1", 0);
  test::expect_contains(g.out.str(), "Universe level.");
  test::expect_true(ctx.em.peek_ship(1)->location() ==
                    ShipLocation{Spaceborne{DeepSpace{}}});

  // 6. Nested carrier (Berthed) rejected
  const auto super_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                            .owned_by(pilot_player, 1)
                            .in_star_orbit(1)
                            .build();
  ctx.em.mutate_ship(carrier_id,
                     [&](Ship& c) { c.dock_into_carrier(super_id); });
  ctx.em.mutate_ship(1, [&](Ship& s) { s.dock_into_carrier(carrier_id); });
  ctx.assert_dispatch_rejected(g, "launch #1");
  test::expect_contains(
      g.out.str(), "mothership is currently berthed inside another vessel");
}

void test_launch_planet_fuel_precheck_preserves_ap_and_coords() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  const auto no_fuel_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                              .owned_by(pilot_player, 1)
                              .landed_on(1, 1, {5, 5})
                              .with_fuel(0.0)
                              .build();
  ctx.em.mutate_ship(no_fuel_id,
                     [](Ship& s) { s.set_coordinates({42.0, 42.0}); });

  const ap_t ap_before = ctx.em.peek_star(1)->AP(pilot_player);
  ctx.assert_dispatch_rejected(g, std::format("launch #{}", no_fuel_id.value));
  test::expect_contains(g.out.str(), "does not have enough fuel");

  // Verify AP was NOT deducted and landed coordinates were NOT corrupted
  test::expect_eq(ctx.em.peek_star(1)->AP(pilot_player), ap_before);
  test::expect_eq(ctx.em.peek_ship(no_fuel_id)->coordinates(),
                  UniverseCoordinates{42.0, 42.0});

  // Also test overloaded and 0-speed landed ship rejections
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.add_fuel(1000.0);
    s.add_resource(s.max_resource_capacity() + 50);
  });
  ctx.assert_dispatch_rejected(g, "launch #1");
  test::expect_contains(g.out.str(), "too overloaded to launch");

  const auto zero_speed_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                 .owned_by(pilot_player, 1)
                                 .landed_on(1, 1, {5, 5})
                                 .with_max_speed(0)
                                 .build();
  ctx.assert_dispatch_rejected(g,
                               std::format("launch #{}", zero_speed_id.value));
  test::expect_contains(g.out.str(), "not designed to be launched");
}

void test_launch_mcdc_undock_observers_and_json() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);

  // 1. Offline factory berthed inside a carrier (s.type() == OTYPE_FACTORY &&
  // !s.on(), and !s.max_speed_capacity() && not Landed) launches cleanly
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(pilot_player, 1)
                              .named("MotherCarrier")
                              .landed_on(1, 1, {5, 5})
                              .with_max_hangar(100)
                              .build();
  g.set_scope_ship(carrier_id);
  const auto off_fac_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                              .owned_by(pilot_player, 1)
                              .with_on(false)
                              .with_max_speed(0)
                              .build();
  ctx.em.mutate_ship(off_fac_id,
                     [&](Ship& f) { f.dock_into_carrier(carrier_id); });
  ctx.assert_dispatch_success(g, std::format("launch #{}", off_fac_id.value),
                              0);
  test::expect_contains(g.out.str(), "Landed on Sol/Earth.");

  // 2. Undocking a moored ship in LEVEL_UNIV (insufficient Univ AP, then
  // sufficient Univ AP) and in LEVEL_PLAN (insufficient Star AP)
  g.set_scope_univ();
  const auto univ_s1 = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                           .owned_by(pilot_player, 1)
                           .named("UnivAlpha")
                           .in_deep_space()
                           .build();
  const auto univ_s2 = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                           .owned_by(pilot_player, 1)
                           .named("UnivBeta")
                           .in_deep_space()
                           .build();
  ctx.em.mutate_ship(univ_s1, [&](Ship& s1) {
    ctx.em.mutate_ship(univ_s2, [&](Ship& s2) { s1.moor_together(s2); });
  });

  ctx.em.mutate_universe([](Universe& u) { u.set_AP(pilot_player, 0); });
  ctx.assert_dispatch_rejected(g, std::format("undock #{}", univ_s1.value));
  test::expect_contains(g.out.str(), "You need 1 universe action point.");

  // Deity bypasses Universe AP requirement when undocking in LEVEL_UNIV
  ctx.em.mutate_universe([](Universe& u) { u.set_AP(1, 0); });
  GameObj god_g(ctx.em, registry, player_t{1}, governor_t{1});
  ctx.setup_game_obj(god_g, 1, 1);
  god_g.set_scope_univ();
  ctx.assert_dispatch_success(god_g, std::format("undock #{}", univ_s1.value),
                              0, 0);
  ctx.em.mutate_ship(univ_s1, [&](Ship& s1) {
    ctx.em.mutate_ship(univ_s2, [&](Ship& s2) { s1.moor_together(s2); });
  });

  ctx.em.mutate_universe([](Universe& u) { u.set_AP(pilot_player, 5); });
  ctx.assert_dispatch_success(g, std::format("undock #{}", univ_s1.value), 0,
                              1);
  test::expect_contains(g.out.str(), "undocked from");

  // Insufficient Star AP when undocking moored ship in LEVEL_PLAN (and Deity
  // bypass for both undock and planet launch)
  g.set_scope_planet(PlanetId{1, 1});
  const auto plan_s2 = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                           .owned_by(pilot_player, 1)
                           .in_planet_orbit(1, 1)
                           .build();
  ctx.em.mutate_ship(1, [&](Ship& s1) {
    s1.enter_planet_orbit(PlanetId{1, 1});
    ctx.em.mutate_ship(plan_s2, [&](Ship& s2) { s1.moor_together(s2); });
  });
  ctx.em.mutate_star(1, [](Star& st) {
    st.set_AP(pilot_player, 0);
    st.set_AP(1, 0);
  });
  ctx.assert_dispatch_rejected(g, "undock #1");
  test::expect_contains(g.out.str(), "You don't have 1 action points there.");

  god_g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_success(god_g, "undock #1", 0, 0);
  ctx.em.mutate_ship(1, [](Ship& s1) {
    s1.place_on_planet(PlanetId{1, 1}, {5, 5});
    s1.add_fuel(100.0);
  });
  ctx.assert_dispatch_success(god_g, "launch #1", 0, 0);

  // 3. Foreign player with sectors on planet receives launch observation
  // telegram, and UiMode::JSON renders canonical message and dirty ship stanzas
  ctx.em.mutate_star(1, [](Star& st) { st.set_AP(pilot_player, 10); });
  ctx.em.mutate_ship(1, [](Ship& s1) {
    s1.place_on_planet(PlanetId{1, 1}, {5, 5});
    s1.add_fuel(100.0);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(observer_player, {.numsectsowned = 3});
  });

  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, "launch #1", 1);
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("type":"ship")");
  test::expect_contains(g.out.str(), "launched from planet");
  g.set_ui_mode(UiMode::ASCII);

  const auto observer_telegrams = ctx.em.get_telegrams(observer_player, 1);
  test::expect_false(observer_telegrams.empty());
  test::expect_contains(observer_telegrams.back().message,
                        "observed launching from planet /Sol/Earth.");

  // 5. Exhaustive format_launch_error coverage
  for (const auto reason : all_launch_error_reasons) {
    const LaunchError err{
        .reason = reason,
        .ship_display = "Shuttle #1",
        .target_ship_display = "Carrier #2",
        .star_name = "Sol",
        .planet_name = "Earth",
        .planet_gravity = 1.0,
        .required_fuel = 12.5,
    };
    test::expect_false(GB::presentation::format_launch_error(err).empty());
  }

  // 6. Landed carrier blocks orbital-only Station surface deployment while
  // allowing AFV ground deployment, blocks orbit-to-surface `land` teleport,
  // and rejects irradiated ships on launch/land
  const auto landed_mothership = TestShipBuilder(ctx.em, ShipType::STYPE_LANDER)
                                     .owned_by(pilot_player, 1)
                                     .landed_on(1, 1, {5, 5})
                                     .with_max_hangar(200)
                                     .build();
  const auto station_id = TestShipBuilder(ctx.em, ShipType::STYPE_STATION)
                              .owned_by(pilot_player, 1)
                              .with_size(10)
                              .build();
  const auto afv_id = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                          .owned_by(pilot_player, 1)
                          .with_size(5)
                          .build();
  ctx.em.mutate_ship(station_id,
                     [&](Ship& s) { s.dock_into_carrier(landed_mothership); });
  ctx.em.mutate_ship(afv_id,
                     [&](Ship& s) { s.dock_into_carrier(landed_mothership); });
  ctx.em.mutate_ship(landed_mothership,
                     [](Ship& m) { m.admin_override_hangar(15); });
  g.set_scope_ship(landed_mothership);
  ctx.assert_dispatch_rejected(g, std::format("launch #{}", station_id.value));
  test::expect_contains(g.out.str(), "not designed to be launched");
  ctx.assert_dispatch_success(g, std::format("launch #{}", afv_id.value), 0);
  test::expect_true(
      std::holds_alternative<Landed>(ctx.em.peek_ship(afv_id)->location()));

  // 7. Orbiting carrier rejects launching speed-0 ground installations/AFVs
  // into space while landed carrier still deploys them onto planet surface
  const auto pdn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                          .owned_by(pilot_player, 1)
                          .with_size(10)
                          .build();
  ctx.em.mutate_ship(afv_id,
                     [&](Ship& s) { s.dock_into_carrier(landed_mothership); });
  ctx.em.mutate_ship(pdn_id,
                     [&](Ship& s) { s.dock_into_carrier(landed_mothership); });
  ctx.em.mutate_ship(landed_mothership, [](Ship& m) {
    m.enter_planet_orbit(PlanetId{1, 1});
    m.admin_override_hangar(25);
  });
  ctx.em.sync_carrier_descendants(*ctx.em.peek_ship(landed_mothership));
  const hangar_t orb_hangar_before =
      ctx.em.peek_ship(landed_mothership)->hangar();
  ctx.assert_dispatch_rejected(g, std::format("launch #{}", pdn_id.value));
  test::expect_contains(g.out.str(), "not designed to be launched");
  ctx.assert_dispatch_rejected(g, std::format("launch #{}", afv_id.value));
  test::expect_contains(g.out.str(), "not designed to be launched");
  test::expect_eq(ctx.em.peek_ship(landed_mothership)->hangar(),
                  orb_hangar_before);
  test::expect_true(ctx.em.peek_ship(pdn_id)->location() ==
                    ShipLocation{Berthed{landed_mothership}});
  ctx.em.mutate_ship(landed_mothership, [](Ship& m) {
    m.place_on_planet(PlanetId{1, 1}, {5, 5});
  });
  ctx.assert_dispatch_success(g, std::format("launch #{}", pdn_id.value), 0);
  test::expect_true(
      std::holds_alternative<Landed>(ctx.em.peek_ship(pdn_id)->location()));

  const auto orb_ftr = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                           .owned_by(pilot_player, 1)
                           .in_planet_orbit(1, 1)
                           .with_fuel(50.0)
                           .build();
  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_rejected(
      g, std::format("land #{} #{}", orb_ftr.value, landed_mothership.value));
  ctx.em.mutate_ship(orb_ftr, [](Ship& s) { s.set_active(false); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, std::format("land #{} 5,5", orb_ftr.value));
  test::expect_contains(g.out.str(), "irradiated");
}

}  // namespace

int main() {
  test_launch_happy_paths();
  test_launch_canister_ships();
  test_canister_relaunch_no_ghost_ships();
  test_launch_insufficient_ap();
  test_launch_domain_errors();
  test_launch_from_carrier_all_scopes();
  test_launch_planet_fuel_precheck_preserves_ap_and_coords();
  test_launch_mcdc_undock_observers_and_json();

  std::println(std::cout, "✓ launch_test passed!");
  return 0;
}
