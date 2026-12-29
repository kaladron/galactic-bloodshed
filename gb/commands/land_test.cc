// SPDX-License-Identifier: Apache-2.0

/// \file land_test.cc
/// \brief Unit tests for land command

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
constexpr player_t rival_player = 3;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Pilots", 100.0, false, pilot_player);
  world.add_race("Rivals", 100.0, false, rival_player);
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(pilot_player);
    s.mark_inhabited_by(pilot_player);
    s.set_AP(pilot_player, 50);
  });
  ctx.em.mutate_planet(1, 1,
                       [](Planet& p) { p.mark_explored_by(pilot_player); });

  // Create a ship that can land (shuttle)
  const auto planet_coords =
      ctx.em.peek_planet(1, 1)->absolute_coordinates(*ctx.em.peek_star(1));
  const auto shuttle_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                              .owned_by(pilot_player, 1)
                              .named("TestShuttle")
                              .in_planet_orbit(1, 1)
                              .with_crew(2, 0)
                              .with_fuel(20.0)
                              .build();
  ctx.em.mutate_ship(shuttle_id,
                     [&](Ship& s) { s.set_coordinates(planet_coords); });
}

// Test: Land ship on planet coordinates
void test_land_on_planet() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.em.mutate_ship(1, [](Ship& s) {
    s.set_ship_destination(1);
    s.install_hyperdrive();
    test::expect_true(s.engage_hyperdrive());
  });

  // Land on planet coordinates (1 AP deducted via dynamic AP)
  ctx.assert_dispatch_success(g, "land #1 5,5", 1);
  test::expect_contains(g.out.str(), "landed on planet");

  const auto* s = ctx.em.peek_ship(1);
  test::expect_true(s != nullptr);
  // Ship should be landed (not spaceborne) after landing, with hyperdrive
  // disabled and navigation destination cleared
  test::expect_false(std::holds_alternative<Spaceborne>(s->location()));
  test::expect_true(std::holds_alternative<Landed>(s->location()));
  test::expect_true(
      s->location() ==
      ShipLocation{Landed{.planet = PlanetId{starnum_t{1}, planetnum_t{1}},
                          .sector = Coordinates{5, 5}}});
  test::expect_false(s->hyper_drive().on);
  test::expect_true(s->destination() == ShipDestination{NoDestination{}});
  test::expect_false(s->docked_host_id().has_value());
  test::expect_eq(s->land_coords(), Coordinates(5, 5));

  // Landing must not insert empty Colony entries for uncolonized races.
  test::expect_false(ctx.em.peek_planet(1, 1)->has_colony(rival_player));

  ctx.verify_universe_invariants();
}

// Test: Cannot land docked ship
void test_cannot_land_docked_ship() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // First land the ship so it is docked
  ctx.assert_dispatch_success(g, "land #1 5,5", 1);

  // Ship is already landed from first landing
  const auto* s_before = ctx.em.peek_ship(1);
  bool was_spaceborne =
      std::holds_alternative<Spaceborne>(s_before->location());

  // Try to land again on different coordinates
  ctx.assert_dispatch_rejected(g, "land #1 3,3");

  // Should still be at original location
  const auto* s_after = ctx.em.peek_ship(1);
  test::expect_eq(std::holds_alternative<Spaceborne>(s_after->location()),
                  was_spaceborne);

  ctx.verify_universe_invariants();
}

// Test: Create landed mothership and shuttle for friendly ground loading
void test_land_on_friendly_carrier() {
  TestContext ctx;
  setup_test_world(ctx);

  // Create a Lander mothership landed at (5, 5)
  TestShipBuilder(ctx.em, ShipType::STYPE_LANDER)
      .owned_by(pilot_player, 1)
      .named("TestLander")
      .landed_on(1, 1, Coordinates(5, 5))
      .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Spaceborne shuttle in orbit cannot teleport onto a landed mothership
  ctx.assert_dispatch_rejected(g, "land #1 #2");
  test::expect_contains(g.out.str(), "not in the same scope");

  // Land shuttle at (5, 5), power down, and load onto the landed mothership
  ctx.assert_dispatch_success(g, "land #1 5,5", 1);
  ctx.assert_dispatch_success(g, "order #1 off", 0);
  ctx.assert_dispatch_success(g, "land #1 #2", 0);
  test::expect_contains(g.out.str(), "loaded onto");

  const auto* shuttle_after = ctx.em.peek_ship(1);
  test::expect_true(shuttle_after != nullptr);
  test::expect_true(std::holds_alternative<Berthed>(shuttle_after->location()));
  test::expect_false(
      std::holds_alternative<Spaceborne>(shuttle_after->location()));
  test::expect_true(shuttle_after->location() ==
                    ShipLocation{Berthed{shipnum_t{2}}});

  ctx.verify_universe_invariants();
}

// Test: Insufficient AP rejection
void test_land_insufficient_ap() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set Star AP to 0
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(pilot_player, 0); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_rejected(g, "land #1 5,5");
  test::expect_contains(g.out.str(), "action points");

  ctx.verify_universe_invariants();
}

// Test: Domain validation errors
void test_land_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Min/max args check (< 3 or > 3 args)
  ctx.assert_dispatch_rejected(g, "land #1");
  test::expect_contains(g.out.str(), "Syntax: land <ship> <#mothership | x,y>");
  ctx.assert_dispatch_rejected(g, "land #1 5,5 extra");
  test::expect_contains(g.out.str(), "Syntax: land <ship> <#mothership | x,y>");

  // 2. Invalid coordinates format
  ctx.assert_dispatch_rejected(g, "land #1 bad_coords");
  test::expect_contains(g.out.str(), "Invalid coordinates format");

  ctx.verify_universe_invariants();
}

void test_land_spaceborne_on_carrier_and_edge_cases() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Carrier in planet orbit at same coordinates as shuttle #1
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(pilot_player, 1)
                              .named("OrbitCarrier")
                              .in_planet_orbit(1, 1)
                              .with_max_hangar(100)
                              .build();

  // 1. Non-existent target ship
  ctx.assert_dispatch_rejected(g, "land #1 #999");
  test::expect_contains(g.out.str(), "wasn't found");

  // 2. Invalid ship string
  ctx.assert_dispatch_rejected(g, "land #1 #abc");
  test::expect_contains(g.out.str(), "wasn't found");

  // 3. Factory target rejected
  const auto factory_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                              .owned_by(pilot_player, 1)
                              .in_planet_orbit(1, 1)
                              .build();
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", factory_id.value));
  test::expect_contains(g.out.str(), "Can't land on factories.");

  // 4. Foreign carrier rejected
  const auto enemy_carrier = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                 .owned_by(rival_player, 1)
                                 .in_planet_orbit(1, 1)
                                 .build();
  ctx.assert_dispatch_rejected(g,
                               std::format("land #1 #{}", enemy_carrier.value));
  test::expect_contains(g.out.str(), "Illegal format.");

  // 5. Different scope rejected
  ctx.em.mutate_ship(carrier_id, [](Ship& c) { c.enter_star_orbit(1); });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "not in the same scope");

  // 5b. Same scope (star / planet) but different star or planet rejected
  ctx.em.mutate_ship(1, [](Ship& s) { s.enter_star_orbit(1); });
  ctx.em.mutate_ship(carrier_id, [](Ship& c) { c.enter_star_orbit(2); });
  g.set_scope_star(1);
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "not in the same star system");

  ctx.em.mutate_ship(1, [](Ship& s) { s.enter_planet_orbit(PlanetId{1, 1}); });
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.enter_planet_orbit(PlanetId{1, 2}); });
  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "not landed on the same planet");

  // 6. Powered-on spaceborne ship (armed mine) rejected without losing fuel;
  // deep-space (LEVEL_UNIV) carrier landing succeeds when powered off
  g.set_scope_univ();
  const auto mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                           .owned_by(pilot_player, 1)
                           .in_deep_space()
                           .with_coordinates({10.0, 20.0})
                           .with_fuel(20.0)
                           .with_on(true)
                           .build();
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.enter_deep_space();
    s.set_coordinates({10.0, 20.0});
  });
  ctx.em.mutate_ship(carrier_id, [](Ship& c) {
    c.enter_deep_space();
    c.set_coordinates({11.0, 20.0});
  });
  const double mine_fuel_before = ctx.em.peek_ship(mine_id)->fuel();
  ctx.assert_dispatch_rejected(
      g, std::format("land #{} #{}", mine_id.value, carrier_id.value));
  test::expect_contains(g.out.str(), "must be turned off before loading");
  test::expect_eq(ctx.em.peek_ship(mine_id)->fuel(), mine_fuel_before);

  const double fuel_before = ctx.em.peek_ship(1)->fuel();
  ctx.assert_dispatch_success(g, std::format("land #1 #{}", carrier_id.value),
                              0);
  test::expect_contains(g.out.str(), "landed on");
  test::expect_true(ctx.em.peek_ship(1)->location() ==
                    ShipLocation{Berthed{carrier_id}});
  test::expect_eq(ctx.em.peek_ship(1)->carrier_id(), carrier_id);
  test::expect_true(ctx.em.peek_ship(1)->destination() ==
                    ShipDestination{NoDestination{}});
  test::expect_lt(ctx.em.peek_ship(1)->fuel(), fuel_before);
  test::expect_true(
      ctx.em.undock_carrier(1, ScopeLevel::LEVEL_UNIV).has_value());

  // Restore both to planet orbit, test distance > DIST_TO_DOCK
  g.set_scope_planet(PlanetId{1, 1});
  ctx.em.mutate_ship(1, [&](Ship& s) {
    s.enter_planet_orbit(PlanetId{1, 1});
    s.set_coordinates({0.0, 0.0});
  });
  ctx.em.mutate_ship(carrier_id, [](Ship& c) {
    c.enter_planet_orbit(PlanetId{1, 1});
    c.set_coordinates({50.0, 0.0});
  });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "or closer to");

  // Move carrier close, test insufficient fuel
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.set_coordinates({1.0, 0.0}); });
  ctx.em.mutate_ship(1, [](Ship& s) { s.consume_fuel(s.fuel()); });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "Not enough fuel.");

  // Restore fuel, test insufficient hangar space
  ctx.em.mutate_ship(1, [](Ship& s) { s.add_fuel(20.0); });
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.admin_override_max_hangar(0); });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "hangar space");

  // Restore hangar space, arm hyperdrive, and succeed
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.admin_override_max_hangar(100); });
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.install_hyperdrive();
    test::expect_true(s.engage_hyperdrive());
  });
  ctx.assert_dispatch_success(g, std::format("land #1 #{}", carrier_id.value),
                              0);
  test::expect_contains(g.out.str(), "landed on");
  test::expect_true(ctx.em.peek_ship(1)->location() ==
                    ShipLocation{Berthed{carrier_id}});
  test::expect_eq(ctx.em.peek_ship(1)->carrier_id(), carrier_id);
  test::expect_true(ctx.em.peek_ship(1)->destination() ==
                    ShipDestination{NoDestination{}});
  test::expect_false(ctx.em.peek_ship(1)->hyper_drive().on);
}

void test_land_mothership_loading_edge_cases() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Land shuttle #1 at (5, 5)
  ctx.assert_dispatch_success(g, "land #1 5,5", 1);

  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(pilot_player, 1)
                              .named("GroundCarrier")
                              .in_planet_orbit(1, 1)
                              .with_max_hangar(100)
                              .build();

  // 1. Mothership not landed
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "is not landed on a planet");

  // 2. Different star system
  ctx.em.mutate_ship(carrier_id, [](Ship& c) {
    c.enter_planet_orbit(PlanetId{2, 1});
    c.land_on_planet({5, 5});
  });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "not in the same star system");

  // 3. Different planet (/Sol/Mars already exists at (1, 2) in with_galaxy)
  ctx.em.mutate_ship(carrier_id, [](Ship& c) {
    c.enter_planet_orbit(PlanetId{1, 2});
    c.land_on_planet({5, 5});
  });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "not landed on the same planet");

  // 4. Different sector
  ctx.em.mutate_ship(carrier_id, [](Ship& c) {
    c.enter_planet_orbit(PlanetId{1, 1});
    c.land_on_planet({4, 4});
  });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "not in the same sector");

  // 5. Powered-on ship rejected
  ctx.em.mutate_ship(carrier_id, [](Ship& c) { c.set_land_coords({5, 5}); });
  ctx.em.mutate_ship(1, [](Ship& s) { s.power_on(); });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "must be turned off before loading");

  // 6. Insufficient hangar space
  ctx.em.mutate_ship(1, [](Ship& s) { s.power_off(); });
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.admin_override_max_hangar(0); });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "hangar space");

  // 7. Overloaded, Quarry, and Ship-to-Ship Docked rejections in land()
  ctx.em.mutate_ship(
      1, [](Ship& s) { s.add_resource(s.max_resource_capacity() + 100); });
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "too overloaded to land");

  const auto quarry_id = TestShipBuilder(ctx.em, ShipType::OTYPE_QUARRY)
                             .owned_by(pilot_player, 1)
                             .landed_on(1, 1, {5, 5})
                             .build();
  ctx.assert_dispatch_rejected(
      g, std::format("land #{} #{}", quarry_id.value, carrier_id.value));
  test::expect_contains(g.out.str(), "can't load quarries");
}

void test_land_planet_preconditions_and_crashes() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Out-of-bounds coordinates do NOT deduct Star AP
  const ap_t ap_before = ctx.em.peek_star(1)->AP(pilot_player);
  ctx.assert_dispatch_rejected(g, "land #1 99,99");
  test::expect_contains(g.out.str(), "Illegal coordinates.");
  test::expect_eq(ctx.em.peek_star(1)->AP(pilot_player), ap_before);

  // 2. Distance > DIST_TO_LAND does NOT deduct Star AP
  ctx.em.mutate_ship(1, [](Ship& s) { s.set_coordinates({500.0, 500.0}); });
  ctx.assert_dispatch_rejected(g, "land #1 5,5");
  test::expect_contains(g.out.str(), "or closer to the planet");
  test::expect_eq(ctx.em.peek_star(1)->AP(pilot_player), ap_before);

  // 3. Wasteland and allied/alien sector messages + defense fire
  const auto* star = ctx.em.peek_star(1);
  const auto* planet = ctx.em.peek_planet(1, 1);
  const auto planet_coords = planet->absolute_coordinates(*star);
  ctx.em.mutate_ship(1, [&](Ship& s) { s.set_coordinates(planet_coords); });
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& wasted = smap.get({2, 2});
    wasted.set_condition(SectorType::SEC_WASTED);
    wasted.set_efficiency_bounded(0);
    wasted.set_mobilization(0);
    smap.get({3, 3}).set_owner(rival_player);
  });
  ctx.assert_dispatch_success(g, "land #1 2,2", 1);
  test::expect_contains(g.out.str(), "Warning: That sector is a wasteland!");

  // Reset to orbit and land on alien sector (3, 3) (not allied)
  ctx.em.mutate_ship(1, [&](Ship& s) {
    s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
    s.set_coordinates(planet_coords);
    s.add_fuel(50.0);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(rival_player, {.numsectsowned = 1});
  });
  ctx.assert_dispatch_success(g, "land #1 3,3", 1);
  test::expect_contains(g.out.str(), "You have landed on an alien sector");

  // Reset to orbit and land on allied sector (3, 3) (mutual alliance)
  ctx.em.mutate_ship(1, [&](Ship& s) {
    s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
    s.set_coordinates(planet_coords);
    s.add_fuel(50.0);
  });
  ctx.em.mutate_race(pilot_player,
                     [](Race& r) { r.declare_alliance_with(rival_player); });
  ctx.em.mutate_race(rival_player,
                     [](Race& r) { r.declare_alliance_with(pilot_player); });
  ctx.assert_dispatch_success(g, "land #1 3,3", 1);
  test::expect_contains(g.out.str(), "You have landed on allied sector");

  // Trigger planetary defense fire when at war
  ctx.em.mutate_ship(1, [&](Ship& s) {
    s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
    s.set_coordinates(planet_coords);
    s.add_fuel(50.0);
  });
  ctx.em.mutate_race(rival_player,
                     [](Race& r) { r.declare_war_on(pilot_player); });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(rival_player,
                                         {.popn = 500, .guns = 5});
    auto& col = p.ensure_colony(rival_player);
    col.drain_stockpile();
    col.deposit(CommodType::DESTRUCT, 5);
  });
  ctx.assert_dispatch_success(g, "land #1 3,3", 1);
  test::expect_eq(ctx.em.peek_planet(1, 1)
                      ->colony(rival_player)
                      .commodity(CommodType::DESTRUCT),
                  0);

  // Planetary defense fire during landing must not narrow destruct > INT32_MAX
  const resource_t huge_destruct = resource_t{1} << 32;
  const auto armored_lander = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                  .owned_by(pilot_player, 1)
                                  .in_planet_orbit(1, 1, planet_coords)
                                  .with_armor(100)
                                  .with_crew(1, 0)
                                  .with_max_fuel(100.0)
                                  .with_fuel(50.0)
                                  .build();
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    auto& col = p.ensure_colony(rival_player);
    col.drain_stockpile();
    col.deposit(CommodType::DESTRUCT, huge_destruct);
  });
  ctx.assert_dispatch_success(
      g, std::format("land #{} 3,3", armored_lander.value), 1);
  test::expect_eq(ctx.em.peek_planet(1, 1)
                      ->colony(rival_player)
                      .commodity(CommodType::DESTRUCT),
                  huge_destruct - 5);

  // Clear rival destruct so the subsequent damage-crash landing is not fired on
  ctx.em.mutate_planet(
      1, 1, [](Planet& p) { p.ensure_colony(rival_player).drain_stockpile(); });

  // 4. Crash from insufficient fuel with Deity AP bypass on uncolonized planet
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(1, {.numsectsowned = 0});
  });
  ctx.em.mutate_star(1, [](Star& st) { st.set_AP(1, 0); });
  GameObj god_g(ctx.em, registry, player_t{1}, governor_t{1});
  ctx.setup_game_obj(god_g, 1, 1);
  god_g.set_scope_planet(PlanetId{1, 1});
  const auto crash_fuel_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                 .owned_by(1, 1)
                                 .in_planet_orbit(1, 1)
                                 .with_fuel(0.0)
                                 .build();
  ctx.em.mutate_ship(crash_fuel_id,
                     [&](Ship& s) { s.set_coordinates(planet_coords); });
  ctx.assert_dispatch_success(
      god_g, std::format("land #{} 5,5", crash_fuel_id.value), 0);
  test::expect_contains(god_g.out.str(), "while the landing required");
  test::expect_throws<EntityNotFoundError>(
      [&]() { ctx.em.peek_ship(crash_fuel_id); });

  // 5. Crash from 100% hull damage (persists ship destruction & deducts 1 AP)
  const auto crash_dmg_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                .owned_by(pilot_player, 1)
                                .in_planet_orbit(1, 1)
                                .with_fuel(20.0)
                                .with_damage(100)
                                .with_destruct(30)
                                .build();
  ctx.em.mutate_ship(crash_dmg_id, [&](Ship& s) {
    s.set_coordinates(planet_coords);
    s.set_max_destruct(30);
  });
  ctx.assert_dispatch_success(
      g, std::format("land #{} 5,5", crash_dmg_id.value), 1);
  test::expect_contains(g.out.str(), "Ship damage 100%");
  test::expect_throws<EntityNotFoundError>(
      [&]() { ctx.em.peek_ship(crash_dmg_id); });
}

void test_land_json_and_remaining_conditions() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, pilot_player, governor_t{1});
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_star(1);

  // 1. Star-scope spaceborne carrier landing + carrier mass conservation check
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(pilot_player, 1)
                              .named("StarCarrier")
                              .in_star_orbit(1)
                              .with_max_hangar(300)
                              .build();
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.enter_star_orbit(1);
    s.set_coordinates({0.0, 0.0});
  });
  ctx.em.mutate_ship(carrier_id,
                     [](Ship& c) { c.set_coordinates({2.0, 0.0}); });

  // Self-landing rejected in spaceborne mode without consuming fuel
  const double carrier_fuel_before = ctx.em.peek_ship(carrier_id)->fuel();
  ctx.assert_dispatch_rejected(
      g, std::format("land #{} #{}", carrier_id.value, carrier_id.value));
  test::expect_contains(g.out.str(), "Cannot dock a ship into its own");
  test::expect_eq(ctx.em.peek_ship(carrier_id)->fuel(), carrier_fuel_before);

  const double carrier_base_mass = ctx.em.peek_ship(carrier_id)->mass();
  ctx.assert_dispatch_success(g, std::format("land #1 #{}", carrier_id.value),
                              0);
  const double shuttle_post_land_mass = ctx.em.peek_ship(1)->mass();
  test::expect_true(std::abs(ctx.em.peek_ship(carrier_id)->mass() -
                             (carrier_base_mass + shuttle_post_land_mass)) <
                    1e-6);

  // Already docked to carrier rejected
  ctx.assert_dispatch_rejected(g, std::format("land #1 #{}", carrier_id.value));
  test::expect_contains(g.out.str(), "That ship is docked to another ship.");

  // Launch back out and verify carrier mass returns to exact base mass
  ctx.assert_dispatch_success(g, "launch #1", 0);
  test::expect_true(std::abs(ctx.em.peek_ship(carrier_id)->mass() -
                             carrier_base_mass) < 1e-6);

  // 2. Planetary landing preconditions: not orbiting planet, not equipped,
  // wrong scope (star & planet), not rated for maneuvering
  ctx.assert_dispatch_rejected(g, "land #1 5,5");
  test::expect_contains(g.out.str(), "doesn't orbit a planet");

  const auto hab_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                          .owned_by(pilot_player, 1)
                          .in_planet_orbit(1, 1)
                          .build();
  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_rejected(g, std::format("land #{} 5,5", hab_id.value));
  test::expect_contains(g.out.str(), "This ship is not equipped to land.");

  ctx.em.mutate_ship(1, [](Ship& s) { s.enter_planet_orbit(PlanetId{1, 1}); });
  g.set_scope_univ();
  ctx.assert_dispatch_rejected(g, "land #1 5,5");
  test::expect_contains(g.out.str(), "You have to cs to the planet it orbits.");

  g.set_scope_star(1);
  ctx.assert_dispatch_rejected(g, "land #1 5,5");
  test::expect_contains(g.out.str(), "You have to cs to the planet it orbits.");

  g.set_scope_planet(PlanetId{1, 1});
  ctx.em.mutate_ship(1, [](Ship& s) { s.set_max_speed(0); });
  ctx.assert_dispatch_rejected(g, "land #1 5,5");
  test::expect_contains(g.out.str(), "This ship is not rated for maneuvering.");
  ctx.em.mutate_ship(1, [](Ship& s) { s.set_max_speed(4); });

  // 3. One-way alliance on alien sector & landing on own sector & JSON mode
  const auto* star = ctx.em.peek_star(1);
  const auto* planet = ctx.em.peek_planet(1, 1);
  const auto planet_coords = planet->absolute_coordinates(*star);
  ctx.em.mutate_ship(1, [&](Ship& s) {
    s.set_coordinates(planet_coords);
    s.add_fuel(50.0);
  });
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get({1, 1}).set_owner(pilot_player);
    smap.get({3, 3}).set_owner(rival_player);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(pilot_player, {.numsectsowned = 1});
    p.admin_override_colony_demographics(
        rival_player, {.popn = 100, .numsectsowned = 1, .guns = 0});
    p.ensure_colony(rival_player).drain_stockpile();
  });
  ctx.em.mutate_race(pilot_player,
                     [](Race& r) { r.declare_alliance_with(rival_player); });

  // Land on one-way allied sector (pilot allied with rival, but rival not
  // allied with pilot)
  ctx.assert_dispatch_success(g, "land #1 3,3", 1);
  test::expect_contains(g.out.str(), "You have landed on an alien sector");

  // Self-landing rejected when landed
  ctx.em.mutate_ship(carrier_id, [](Ship& c) {
    c.place_on_planet(PlanetId{1, 1}, {3, 3});
    c.power_off();
  });
  ctx.assert_dispatch_rejected(
      g, std::format("land #{} #{}", carrier_id.value, carrier_id.value));
  test::expect_contains(g.out.str(), "Cannot dock a ship into its own");

  // Relaunch and land on own sector (1, 1) in JSON mode
  ctx.em.mutate_ship(1, [&](Ship& s) {
    s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
    s.set_coordinates(planet_coords);
    s.add_fuel(50.0);
  });
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, "land #1 1,1", 1);
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("type":"ship")");
  test::expect_contains(g.out.str(), "landed on planet");
  g.set_ui_mode(UiMode::ASCII);

  // 4. Ship destroyed by planetary defense fire during descent
  const auto doomed_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                             .owned_by(pilot_player, 1)
                             .in_planet_orbit(1, 1)
                             .with_damage(99)
                             .build();
  ctx.em.mutate_ship(doomed_id,
                     [&](Ship& s) { s.set_coordinates(planet_coords); });
  ctx.em.mutate_race(rival_player, [](Race& r) {
    r.declare_war_on(pilot_player);
    r.set_tech(500.0);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(rival_player,
                                         {.popn = 5000, .guns = 50});
    auto& col = p.ensure_colony(rival_player);
    col.drain_stockpile();
    col.deposit(CommodType::DESTRUCT, 50);
  });
  ctx.assert_dispatch_success(g, std::format("land #{} 1,1", doomed_id.value),
                              1);
  test::expect_throws<EntityNotFoundError>(
      [&]() { ctx.em.peek_ship(doomed_id); });

  // 5. Verify all LandErrorReason values format non-empty diagnostics
  for (const auto reason : all_land_error_reasons) {
    const LandError err{
        .reason = reason,
        .ship_display = "s1",
        .target_ship_input = "#bad",
        .target_ship_display = "s2",
        .target_ship_number = 2,
        .ship_size = 10,
        .star_name = "Sol",
        .planet_name = "Earth",
        .planet_gravity = 1.0,
        .distance_to_planet = 5.0,
    };
    test::expect_false(GB::presentation::format_land_error(err).empty());
  }
}

}  // namespace

int main() {
  test_land_on_planet();
  test_cannot_land_docked_ship();
  test_land_on_friendly_carrier();
  test_land_insufficient_ap();
  test_land_domain_errors();
  test_land_spaceborne_on_carrier_and_edge_cases();
  test_land_mothership_loading_edge_cases();
  test_land_planet_preconditions_and_crashes();
  test_land_json_and_remaining_conditions();

  std::println(std::cout, "✓ land_test passed!");
  return 0;
}
