// SPDX-License-Identifier: Apache-2.0

/// \file assault_test.cc
/// \brief Unit tests for hostile boarding assault command,
/// execute_defensive_fire, and assault_single_ship mechanics.

import commands;
import dallib;
import gb.entities;
import gb.mechanics;
import gb.presentation.combat;
import gb.services;
import test;
import std;

namespace {

constexpr player_t attacker = 2;
constexpr player_t defender = 3;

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
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.mark_explored_by(attacker);
    p.mark_explored_by(defender);
  });

  // Ship 1: Attacker Fighter
  TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
      .owned_by(attacker, 1)
      .named("Docker")
      .in_star_orbit(1, 100.0, 200.0)
      .with_max_crew(30)
      .with_crew(0, 10)
      .with_fuel(100.0)
      .build();

  // Ship 2: Attacker Carrier (close to ship 1)
  TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
      .owned_by(attacker, 1)
      .named("Carrier")
      .in_star_orbit(1, 100.0, 200.0)
      .with_fuel(100.0)
      .build();

  // Ship 3: Defender Cargo Ship (target for assault)
  TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
      .owned_by(defender, 1)
      .named("Target")
      .in_star_orbit(1, 100.0, 200.0)
      .with_destruct(0)
      .with_fuel(100.0)
      .build();

  // Ship 4: Far away ship
  TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
      .owned_by(attacker, 1)
      .named("FarTarget")
      .in_star_orbit(1, 500.0, 500.0)
      .with_fuel(100.0)
      .build();
}

void test_assault_happy_path_and_json_presentation() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_star(1);

  // 1. Successful assault (1 AP deducted via dynamic AP)
  ctx.assert_dispatch_success(g, "assault #1 #3", 1);
  test::expect_contains(g.out.str(), "Damage taken:  You:");
  test::expect_true(g.out.str().contains("VICTORY") ||
                    g.out.str().contains("CAPTURED"));
  test::expect_eq(ctx.em.peek_ship(3)->owner(), attacker);

  // 2. JSON presentation mode for assault
  test::expect_true(ctx.em.unmoor_ships(shipnum_t{1}).has_value());
  ctx.em.mutate_ship(1, [](Ship& s) { s.admin_override_troops(10); });
  ctx.em.mutate_ship(3, [](Ship& s) {
    s.set_commander(Recipient{defender, Race::leader_id});
    s.clear_crew();
  });
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "assault #1 #3", 1);
  test::expect_contains(g.out.str(), R"("type":"combat_event")");
  test::expect_contains(g.out.str(), R"("kind":"assault")");

  ctx.verify_universe_invariants();
}

void test_assault_insufficient_ap_and_guest_rejection() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set Star AP to 0 for attacker
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(attacker, 0); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_star(1);

  ctx.assert_dispatch_rejected(g, "assault #1 #3");
  test::expect_contains(g.out.str(), "action points");

  // Guest race rejection
  ctx.em.mutate_race(defender, [](Race& r) { r.set_role(RaceRole::Guest); });
  GameObj g2(ctx.em, registry, defender, governor_t{1});
  ctx.setup_game_obj(g2, defender, 1);
  g2.set_scope_star(1);

  ctx.assert_dispatch_rejected(g2, "assault #3 #1");
  test::expect_contains(g2.out.str(), "Guest races cannot use this command.");

  ctx.verify_universe_invariants();
}

void test_assault_validation_and_ap_invariants() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_star(1);

  // Set star AP to 5 to verify failed assaults do NOT deduct AP
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(attacker, 5); });

  // 0. Min args check and max args check via dispatcher
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault");
  test::expect_contains(g.out.str(), "Syntax: assault ");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #3 5 mil extra");
  test::expect_contains(g.out.str(), "Syntax: assault ");

  // 1. Invalid population type ("aliens"), reversed args, and invalid boarders
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #3 5 aliens");
  test::expect_contains(g.out.str(), "Assault with what?");
  ctx.assert_dispatch_rejected(g, "assault #1 #3 civ 5");
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(g.out.str(), "Syntax: assault ");
  ctx.assert_dispatch_rejected(g, "assault #1 #3 0");
  test::expect_contains(g.out.str(),
                        "Invalid boarders: expected a positive integer.");
  test::expect_contains(g.out.str(), "Syntax: assault ");
  ctx.assert_dispatch_rejected(g, "assault #1 #3 aliens");
  test::expect_contains(g.out.str(),
                        "Invalid boarders: expected a positive integer.");
  test::expect_contains(g.out.str(), "Syntax: assault ");
  ctx.assert_dispatch_rejected(g, "assault #1 #3 civ");
  test::expect_contains(g.out.str(),
                        "You have no crew on this ship to assault with.");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 5);

  // Hoisted target parsing fails even when source ship selector matches none
  ctx.assert_dispatch_rejected(g, "assault #999 badnum");
  test::expect_contains(g.out.str(), "Invalid ship number.");

  // 2. Pods cannot assault
  shipnum_t pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                         .owned_by(attacker, 1)
                         .named("SporePod")
                         .in_star_orbit(1, 100.0, 200.0)
                         .with_crew(0, 5)
                         .with_fuel(100.0)
                         .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, std::format("assault #{} #3", pod_id.value));
  test::expect_contains(g.out.str(), "Sorry. Pods cannot be used to assault.");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 5);

  // 3. No civilians on ship when assaulting with "civ"
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #3 5 civ");
  test::expect_contains(g.out.str(),
                        "You have no crew on this ship to assault with.");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 5);

  // 4. No troops on ship when assaulting with "mil" (4-arg and 5-arg forms)
  ctx.em.mutate_ship(1, [](Ship& s) { s.admin_override_troops(0); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #3 mil");
  test::expect_contains(g.out.str(),
                        "You have no troops on this ship to assault with.");
  ctx.assert_dispatch_rejected(g, "assault #1 #3 5 mil");
  test::expect_contains(g.out.str(),
                        "You have no troops on this ship to assault with.");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 5);
  ctx.em.mutate_ship(1, [](Ship& s) { s.admin_override_troops(10); });

  // 5. Cannot assault Von Neumann machines or Berserkers (owned or unowned)
  shipnum_t vn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_VN)
                        .owned_by(defender, 1)
                        .named("VNProbe")
                        .in_star_orbit(1, 100.0, 200.0)
                        .build();
  const shipnum_t unowned_vn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_VN)
                                      .unowned()
                                      .in_star_orbit(1, 100.0, 200.0)
                                      .build();
  const shipnum_t owned_bers_id = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                                      .owned_by(defender, 1)
                                      .in_star_orbit(1, 100.0, 200.0)
                                      .build();
  const shipnum_t unowned_bers_id =
      TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
          .unowned()
          .in_star_orbit(1, 100.0, 200.0)
          .build();
  for (const shipnum_t target_id :
       {vn_id, unowned_vn_id, owned_bers_id, unowned_bers_id}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(
        g, std::format("assault #1 #{}", target_id.value));
    test::expect_contains(g.out.str(),
                          "You can't assault Von Neumann machines.");
    test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 5);
  }

  // 6. Cannot use a docked ship or hangar-berthed ship to assault
  test::expect_true(ctx.em.moor_ships(shipnum_t{1}, shipnum_t{2}).has_value());
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #3");
  test::expect_contains(g.out.str(), "Your ship is already docked.");
  test::expect_true(ctx.em.unmoor_ships(shipnum_t{1}).has_value());
  ctx.em.mutate_ship(1, [](Ship& s) { s.dock_into_carrier(2); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #3");
  test::expect_contains(g.out.str(), "Your ship is landed on another ship.");
  ctx.em.mutate_ship(1, [](Ship& s) { s.enter_star_orbit(1); });
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 5);

  // 7. Irradiated ship, self-assault, non-existent target, invalid ship number,
  // different scope, too far away, insufficient fuel
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.set_active(false);
    s.admin_override_radiation(85);
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #3");
  test::expect_contains(g.out.str(), "is irradiated 85% and inactive.");
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.set_active(true);
    s.admin_override_radiation(0);
  });

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #1");
  test::expect_contains(g.out.str(), "You can't dock with yourself!");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #9999");
  test::expect_contains(g.out.str(), "The ship wasn't found.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 badnum");
  test::expect_contains(g.out.str(), "Invalid ship number.");

  ctx.em.mutate_ship(3, [](Ship& s) { s.enter_deep_space(); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #3");
  test::expect_contains(g.out.str(), "Those ships are not in the same scope.");
  // Cross-star orbit (same LEVEL_STAR, different storbits) and dead target
  ctx.em.mutate_ship(3, [](Ship& s) { s.enter_star_orbit(2); });
  ctx.assert_dispatch_rejected(g, "assault #1 #3");
  test::expect_contains(g.out.str(), "Those ships are not in the same scope.");
  {
    auto dws = ctx.em.create_deferred_write_scope();
    ctx.em.mutate_ship(3, [](Ship& s) {
      s.enter_star_orbit(1);
      s.mark_destroyed();
    });
    ctx.assert_dispatch_rejected(g, "assault #1 #3");
    test::expect_contains(g.out.str(), "The ship wasn't found.");
    dws.rollback();
  }
  ctx.em.mutate_ship(3, [](Ship& s) { s.enter_star_orbit(1); });

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #4");
  test::expect_contains(g.out.str(), "10.00 or closer");

  ctx.em.mutate_ship(1, [](Ship& s) { s.admin_override_fuel(0.0); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "assault #1 #3");
  test::expect_contains(g.out.str(), "Not enough fuel.");
  ctx.em.mutate_ship(1, [](Ship& s) { s.admin_override_fuel(100.0); });

  ctx.verify_universe_invariants();
}

void test_assault_combat_boobytrap_and_unmooring() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_star(1);

  // 1a. Repulsed boarding assault where attacker survives: moderate defense
  ctx.em.mutate_race(attacker, [](Race& r) { r.set_fighters(10); });
  ctx.em.mutate_race(defender, [](Race& r) { r.set_fighters(10); });
  ctx.em.mutate_ship(3, [](Ship& s) {
    s.set_max_crew(100);
    s.admin_override_crew(0, 3);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, "assault #1 #3 1 military", 1);
  test::expect_contains(g.out.str(), "The boarding was repulsed; try again.");
  test::expect_eq(ctx.em.peek_ship(3)->owner(), defender);

  // 1b. Overwhelming defense destroys attacking ship during boarding
  ctx.em.mutate_ship(3, [](Ship& s) { s.admin_override_crew(20, 80); });
  shipnum_t doomed_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                            .owned_by(attacker, 1)
                            .named("DoomedFighter")
                            .in_star_orbit(1, 100.0, 200.0)
                            .with_damage(99)
                            .with_crew(0, 2)
                            .with_fuel(100.0)
                            .build();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("assault #{} #3 2 mil", doomed_id.value), 1);
  test::expect_contains(g.out.str(),
                        "The assault was too much for your bucket of bolts.");

  // 2. Assaulting spaceborne-moored ship unmoors it first (and hyperdrive off)
  shipnum_t partner_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                             .owned_by(defender, 1)
                             .named("MooredPartner")
                             .in_star_orbit(1, 100.0, 200.0)
                             .build();
  ctx.em.mutate_ship(3, [](Ship& s) { s.clear_crew(); });
  test::expect_true(ctx.em.moor_ships(shipnum_t{3}, partner_id).has_value());
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.admin_override_troops(20);
    s.install_hyperdrive();
    test::expect_true(s.engage_hyperdrive());
  });

  g.out.str("");
  ctx.assert_dispatch_success(g, "assault #1 #3 5 mil", 1);
  test::expect_contains(g.out.str(), "Hyper-drive deactivated.");
  test::expect_contains(g.out.str(), "VICTORY! the ship is yours!");
  test::expect_eq(ctx.em.peek_ship(3)->owner(), attacker);
  test::expect_true(std::holds_alternative<Spaceborne>(
      ctx.em.peek_ship(partner_id)->location()));

  // 3. Boobytrapped unmanned robot ship inflicts boobytrap damage on attacker
  test::expect_true(ctx.em.unmoor_ships(shipnum_t{1}).has_value());
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.admin_override_damage(0);
    s.admin_override_troops(20);
  });
  shipnum_t mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                          .owned_by(defender, 1)
                          .named("BoobyMine")
                          .in_star_orbit(1, 100.0, 200.0)
                          .with_max_crew(0)
                          .with_destruct(5)
                          .build();
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("assault #1 #{}", mine_id.value),
                              1);
  test::expect_contains(g.out.str(), "Their boobytrap gave you");
  test::expect_contains(g.out.str(), "VICTORY! the ship is yours!");

  // Unmanned ship without boobytrap (max_crew == 0 && destruct == 0)
  test::expect_true(ctx.em.unmoor_ships(shipnum_t{1}).has_value());
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.admin_override_damage(0);
    s.admin_override_troops(20);
  });
  shipnum_t safe_mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                               .owned_by(defender, 1)
                               .named("SafeMine")
                               .in_star_orbit(1, 100.0, 200.0)
                               .with_max_crew(0)
                               .with_destruct(0)
                               .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("assault #1 #{} aliens", safe_mine_id.value));
  test::expect_contains(g.out.str(),
                        "Invalid boarders: expected a positive integer.");
  test::expect_eq(ctx.em.peek_ship(safe_mine_id)->owner(), defender);
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("assault #1 #{} 5", safe_mine_id.value), 1);
  test::expect_contains(g.out.str(), "VICTORY! the ship is yours!");
  test::expect_true(ctx.em.unmoor_ships(safe_mine_id).has_value());

  // 4. Universe scope assault (deducts Universe AP)
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.enter_deep_space();
    s.admin_override_troops(20);
  });
  shipnum_t univ_target = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                              .owned_by(defender, 1)
                              .named("UnivCargo")
                              .in_star_orbit(1, 100.0, 200.0)
                              .build();
  ctx.em.mutate_ship(univ_target, [](Ship& s) { s.enter_deep_space(); });
  g.set_scope_univ();
  ctx.em.mutate_universe([](Universe& u) { u.set_AP(attacker, 0); });
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("assault #1 #{}", univ_target.value));
  test::expect_contains(g.out.str(), "You need 1 universe action point.");

  ctx.em.mutate_universe([](Universe& u) { u.set_AP(attacker, 5); });
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("assault #1 #{}", univ_target.value), 0);
  test::expect_eq(ctx.em.peek_universe()->get_AP(attacker), 4);

  // 5. Civilian boarding assault (victory with civilian boarders)
  g.set_scope_star(1);
  test::expect_true(ctx.em.unmoor_ships(shipnum_t{1}).has_value());
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.enter_star_orbit(1);
    s.set_max_crew(30);
    s.admin_override_crew(30, 0);
  });
  shipnum_t civ_target = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                             .owned_by(defender, 1)
                             .named("CivTarget")
                             .in_star_orbit(1, 100.0, 200.0)
                             .with_destruct(0)
                             .with_crew(0, 0)
                             .build();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("assault #1 #{} 20 civ", civ_target.value), 1);
  test::expect_contains(g.out.str(), "VICTORY! the ship is yours!");
  test::expect_eq(ctx.em.peek_ship(civ_target)->owner(), attacker);
  test::expect_eq(ctx.em.peek_ship(civ_target)->popn(), 20);

  // 6. Illegal boarder count (0 or negative boarders requested)
  test::expect_true(ctx.em.unmoor_ships(shipnum_t{1}).has_value());
  ctx.em.mutate_ship(1, [](Ship& s) { s.admin_override_crew(0, 20); });
  shipnum_t zero_target = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                              .owned_by(defender, 1)
                              .named("ZeroTarget")
                              .in_star_orbit(1, 100.0, 200.0)
                              .with_destruct(0)
                              .with_crew(5, 5)
                              .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("assault #1 #{} 0 mil", zero_target.value));
  test::expect_contains(g.out.str(),
                        "Invalid boarders: expected a positive integer.");
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("assault #1 #{} -1 mil", zero_target.value));
  test::expect_contains(g.out.str(),
                        "Invalid boarders: expected a positive integer.");
  ctx.em.mutate_ship(1, [&](Ship& s) {
    for (const population_t bad_count : {0, -1}) {
      auto res =
          assault_single_ship(ctx.em, s, zero_target, PopulationType::MIL,
                              bad_count, attacker, governor_t{1}, false);
      test::expect_false(res.has_value());
      test::expect_contains(
          GB::presentation::render_assault_error(res.error()),
          std::format("Illegal number of boarders ({}).", bad_count));
    }
  });

  // 7. Defender ship destroyed during boarding combat: boarders die on target
  // and do NOT return to attacking ship #1.
  ctx.em.mutate_ship(zero_target, [](Ship& s) {
    s.admin_override_damage(99);
    s.admin_override_crew(1, 0);
  });
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("assault #1 #{} 20 mil", zero_target.value), 1);
  test::expect_contains(g.out.str(),
                        "Their ship DESTROYED!!!  Boarders are dead.");
  test::expect_eq(ctx.em.peek_ship(1)->troops(), 0);

  // 8. Target ship already landed/in hangar cannot be assaulted
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.enter_planet_orbit(PlanetId{1, 1});
    s.admin_override_troops(20);
  });
  shipnum_t landed_target = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                                .owned_by(defender, 1)
                                .named("LandedTarget")
                                .landed_on(1, 1, {1, 1})
                                .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("assault #1 #{}", landed_target.value));
  test::expect_contains(g.out.str(), "is already docked.");

  ctx.verify_universe_invariants();
}

void test_assault_defensive_fire_and_escort_retaliation() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_star(1);

  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(attacker, 10); });

  // 1. Defensive gun fire from target destroys the attacking ship (!s.alive()).
  // Transaction must commit so AP is deducted and attacker stays dead, and
  // defending player receives the defensive fire telegram.
  shipnum_t gun_defender = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                               .owned_by(defender, 1)
                               .named("GunDefender")
                               .in_star_orbit(1, 100.0, 200.0)
                               .with_guns(guntype_t::HEAVY, 10)
                               .with_crew(20, 20)
                               .with_fuel(500.0)
                               .build();
  ctx.em.mutate_ship(gun_defender, [](Ship& s) { s.set_tech(1000.0); });

  shipnum_t fragile_attacker = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                   .owned_by(attacker, 1)
                                   .named("FragileAttacker")
                                   .in_star_orbit(1, 100.0, 200.0)
                                   .with_armor(0)
                                   .with_damage(50)
                                   .with_crew(0, 10)
                                   .with_fuel(100.0)
                                   .build();

  g.out.str("");
  ctx.assert_dispatch_success(g,
                              std::format("assault #{} #{}",
                                          fragile_attacker.value,
                                          gun_defender.value),
                              1);
  test::expect_throws<EntityNotFoundError>(
      [&]() { ctx.em.peek_ship(fragile_attacker); });
  test::expect_true(ctx.em.peek_ship(gun_defender)->alive());
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 9);

  const auto p2_telegrams = ctx.em.get_telegrams(defender, 1);
  test::expect_false(p2_telegrams.empty());

  // 2a. Target fires defensive guns, and attacker's self-defense retaliation
  // destroys the target ship (!s2.alive()). Transaction must commit.
  shipnum_t glass_defender = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                 .owned_by(defender, 1)
                                 .named("GlassDefender")
                                 .in_star_orbit(1, 100.0, 200.0)
                                 .with_guns(guntype_t::HEAVY, 5)
                                 .with_destruct(100)
                                 .with_armor(0)
                                 .with_size(1)
                                 .with_damage(99)
                                 .with_crew(5, 5)
                                 .with_fuel(500.0)
                                 .build();
  ctx.em.mutate_ship(glass_defender, [](Ship& s) { s.set_tech(100000.0); });

  shipnum_t heavy_attacker = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                                 .owned_by(attacker, 1)
                                 .named("HeavyAttacker")
                                 .in_star_orbit(1, 100.0, 200.0)
                                 .with_guns(guntype_t::HEAVY, 100)
                                 .with_destruct(500)
                                 .with_armor(0)
                                 .with_max_resource(500000)
                                 .with_max_hangar(0)
                                 .with_max_crew(220)
                                 .with_crew(200, 20)
                                 .with_fuel(500.0)
                                 .build();
  ctx.em.mutate_ship(heavy_attacker, [](Ship& s) {
    s.set_tech(1000.0);
    s.set_auto_retaliate(true);
    s.recalculate_hull_stats();
  });

  g.out.str("");
  ctx.assert_dispatch_success(g,
                              std::format("assault #{} #{}",
                                          heavy_attacker.value,
                                          glass_defender.value),
                              1);
  test::expect_true(ctx.em.peek_ship(heavy_attacker)->alive());
  test::expect_throws<EntityNotFoundError>(
      [&]() { ctx.em.peek_ship(glass_defender); });
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 8);

  // 2b. Target fires defensive guns at an attacker with self-retaliate off,
  // and an escort ship protecting the attacker retaliates.
  ctx.em.mutate_ship(heavy_attacker, [](Ship& s) {
    s.admin_override_damage(0);
    s.set_auto_retaliate(false);
    s.admin_override_troops(20);
  });

  shipnum_t escort_ship = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                              .owned_by(attacker, 1)
                              .named("EscortShip")
                              .in_star_orbit(1, 100.0, 200.0)
                              .with_guns(guntype_t::HEAVY, 100)
                              .with_destruct(500)
                              .with_crew(200, 20)
                              .with_fuel(500.0)
                              .build();
  ctx.em.mutate_ship(escort_ship, [&](Ship& s) {
    s.set_tech(100000.0);
    test::expect_true(s.set_protect_ship(heavy_attacker));
  });

  shipnum_t escort_target = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                                .owned_by(defender, 1)
                                .named("EscortTarget")
                                .in_star_orbit(1, 100.0, 200.0)
                                .with_guns(guntype_t::HEAVY, 5)
                                .with_destruct(100)
                                .with_armor(0)
                                .with_size(10000)
                                .with_max_hangar(0)
                                .with_damage(99)
                                .with_crew(5, 5)
                                .with_fuel(500.0)
                                .build();
  ctx.em.mutate_ship(escort_target, [](Ship& s) { s.set_tech(100000.0); });

  g.out.str("");
  ctx.assert_dispatch_success(
      g,
      std::format("assault #{} #{}", heavy_attacker.value, escort_target.value),
      1);
  test::expect_throws<EntityNotFoundError>(
      [&]() { ctx.em.peek_ship(escort_target); });
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), 7);

  // 3. Defensive laser fire with crystal mounted, plus laser self-retaliation
  // and planet-orbit laser escort retaliation
  ctx.em.mutate_ship(heavy_attacker, [](Ship& s) {
    s.enter_planet_orbit(PlanetId{1, 1});
    s.admin_override_troops(20);
    s.install_laser();
    s.install_crystal_mount();
    s.mount_crystal();
    s.set_fire_laser(5);
    s.set_auto_retaliate(true);
  });
  ctx.em.mutate_ship(escort_ship, [&](Ship& s) {
    s.enter_planet_orbit(PlanetId{1, 1});
    s.install_laser();
    s.install_crystal_mount();
    s.mount_crystal();
    s.set_fire_laser(5);
    test::expect_true(s.set_protect_ship(heavy_attacker));
  });

  // Also add an inactive escort and an escort protecting a different ship in
  // planet orbit to exercise is_eligible_escort rejection branches
  shipnum_t inactive_escort =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(attacker, 1)
          .named("InactiveEscort")
          .in_planet_orbit(1, 1, UniverseCoordinates{100.0, 200.0})
          .with_crew(10, 10)
          .build();
  ctx.em.mutate_ship(inactive_escort, [&](Ship& s) {
    s.set_active(false);
    test::expect_true(s.set_protect_ship(heavy_attacker));
  });

  shipnum_t other_escort =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(attacker, 1)
          .named("OtherEscort")
          .in_planet_orbit(1, 1, UniverseCoordinates{100.0, 200.0})
          .with_crew(10, 10)
          .build();
  ctx.em.mutate_ship(other_escort, [&](Ship& s) {
    test::expect_true(s.set_protect_ship(shipnum_t{1}));
  });

  shipnum_t laser_defender =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(defender, 1)
          .named("LaserDefender")
          .in_planet_orbit(1, 1, UniverseCoordinates{100.0, 200.0})
          .with_armor(0)
          .with_size(10000)
          .with_crew(20, 20)
          .with_fuel(500.0)
          .build();
  ctx.em.mutate_ship(laser_defender, [](Ship& s) {
    s.install_laser();
    s.install_crystal_mount();
    s.mount_crystal();
    s.set_fire_laser(5);
    s.set_tech(100000.0);
  });

  g.set_scope_planet(PlanetId{1, 1});
  g.out.str("");
  ctx.assert_dispatch_success(g,
                              std::format("assault #{} #{}",
                                          heavy_attacker.value,
                                          laser_defender.value),
                              1);
  test::expect_contains(g.out.str(), "Distance to");

  // 4. Defensive laser overload (high fire_laser strength triggers crystal
  // overload)
  (void)ctx.em.unmoor_ships(heavy_attacker);
  ctx.em.mutate_ship(heavy_attacker, [](Ship& s) {
    s.admin_override_troops(20);
    s.admin_override_damage(0);
  });
  shipnum_t overload_defender =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(defender, 1)
          .named("OverloadDefender")
          .in_planet_orbit(1, 1, UniverseCoordinates{100.0, 200.0})
          .with_crew(0, 0)
          .with_fuel(5000.0)
          .build();
  ctx.em.mutate_ship(overload_defender, [](Ship& s) {
    s.install_laser();
    s.install_crystal_mount();
    s.mount_crystal();
    s.set_fire_laser(500);
    s.set_tech(1.0);
  });

  g.out.str("");
  ctx.assert_dispatch_success(g,
                              std::format("assault #{} #{}",
                                          heavy_attacker.value,
                                          overload_defender.value),
                              1);
  test::expect_contains(g.out.str(), "Distance to");

  // 5. execute_defensive_fire with dead or inactive defender returns nullopt;
  // defensive fire killing the lone boarding troop aborts boarding while the
  // attacking ship survives.
  ctx.em.mutate_ship(heavy_attacker, [&](Ship& att) {
    SimulatedShip dead_def{att};
    dead_def.mark_destroyed();
    test::expect_false(
        execute_defensive_fire(ctx.em, att, dead_def).has_value());
    dead_def.admin_override_alive(true);
    dead_def.set_active(false);
    test::expect_false(
        execute_defensive_fire(ctx.em, att, dead_def).has_value());
  });

  ctx.em.mutate_ship(escort_ship, [](Ship& s) { s.clear_protect_ship(); });

  ctx.em.mutate_race(attacker, [](Race& r) {
    r.set_tech(100.0);
    r.set_morale(100);
  });
  ctx.em.mutate_race(defender, [](Race& r) {
    r.set_tech(100.0);
    r.set_morale(100);
  });

  shipnum_t moderate_defender =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(defender, 1)
          .named("ModerateDefender")
          .in_planet_orbit(1, 1, UniverseCoordinates{100.0, 200.0})
          .with_crew(1, 0)
          .with_fuel(5000.0)
          .build();
  ctx.em.mutate_ship(moderate_defender, [](Ship& s) {
    s.set_tech(1000.0);
    s.install_laser();
    s.install_crystal_mount();
    s.mount_crystal();
    s.set_fire_laser(60);
  });

  bool civ_lost = false;
  for (int attempt = 0; attempt < 25 && !civ_lost; ++attempt) {
    (void)ctx.em.unmoor_ships(heavy_attacker);
    ctx.em.mutate_star(1, [](Star& s) { s.set_AP(attacker, 10); });
    ctx.em.mutate_ship(moderate_defender, [](Ship& s) {
      s.set_commander(Recipient{defender, Race::leader_id});
      s.admin_override_damage(0);
      s.admin_override_crew(1, 0);
      s.admin_override_destruct(500);
    });
    ctx.em.mutate_ship(heavy_attacker, [](Ship& s) {
      s.admin_override_damage(0);
      s.set_max_resource(50000);
      s.set_armor(0);
      s.set_tech(1.0);
      s.admin_override_crew(1, 0);
      s.destroy_laser();
      s.set_auto_retaliate(false);
      s.recalculate_hull_stats();
    });
    ctx.em.mutate_ship(heavy_attacker, [&](Ship& s) {
      auto res =
          assault_single_ship(ctx.em, s, moderate_defender, PopulationType::CIV,
                              1, attacker, governor_t{1}, true);
      if (res && !res->boarding.has_value() && s.alive()) {
        civ_lost = true;
      }
    });
  }
  test::expect_true(civ_lost);
  ctx.em.mutate_ship(heavy_attacker,
                     [](Ship& s) { s.admin_override_popn(10); });

  // 6. Extreme boarding troop counts do not overflow int64_t before widening
  const population_t huge_troops = std::numeric_limits<population_t>::max() / 2;
  ctx.em.mutate_race(attacker, [](Race& r) { r.set_fighters(10); });
  ctx.em.mutate_race(defender, [](Race& r) { r.set_fighters(10); });
  const shipnum_t big_att = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                .owned_by(attacker, 1)
                                .in_star_orbit(1, 50.0, 50.0)
                                .with_max_crew(huge_troops)
                                .with_crew(0, huge_troops)
                                .with_fuel(100.0)
                                .build();
  const shipnum_t big_def = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                .owned_by(defender, 1)
                                .in_star_orbit(1, 50.0, 50.0)
                                .with_max_crew(huge_troops)
                                .with_crew(0, huge_troops)
                                .with_destruct(0)
                                .with_fuel(100.0)
                                .build();
  ctx.em.mutate_ship(big_att, [&](Ship& s) {
    const auto res =
        assault_single_ship(ctx.em, s, big_def, PopulationType::MIL,
                            huge_troops, attacker, governor_t{1}, false);
    test::expect_true(res.has_value());
    test::expect_true(res->boarding.has_value());
    test::expect_true(std::isfinite(res->boarding->attack_strength));
    test::expect_true(std::isfinite(res->boarding->defense_strength));
  });

  ctx.verify_universe_invariants();
}

void test_assault_syncs_berthed_descendants() {
  TestContext ctx;
  setup_test_world(ctx);

  const UniverseCoordinates start_coords{100.0, 200.0};
  const shipnum_t carrier_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
          .owned_by(attacker, 1)
          .named("AssaultCarrier")
          .in_star_orbit(1, start_coords.x, start_coords.y)
          .with_max_crew(30)
          .with_crew(0, 10)
          .with_fuel(100.0)
          .build();
  const shipnum_t child_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
          .owned_by(attacker, 1)
          .named("EscortFighter")
          .in_star_orbit(1, start_coords.x, start_coords.y)
          .with_fuel(100.0)
          .build();
  const shipnum_t target_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                                  .owned_by(defender, 1)
                                  .named("UnarmedTarget")
                                  .in_star_orbit(1, 108.0, 200.0)
                                  .with_destruct(0)
                                  .with_crew(0, 0)
                                  .with_fuel(100.0)
                                  .build();
  test::expect_true(ctx.em.dock_carrier(child_id, carrier_id).has_value());

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_star(1);

  ctx.assert_dispatch_success(
      g, std::format("assault #{} #{}", carrier_id.value, target_id.value), 1);

  ctx.em.clear_cache();
  const auto* carrier = ctx.em.peek_ship(carrier_id);
  const auto* child = ctx.em.peek_ship(child_id);
  test::expect_ne(carrier->coordinates(), start_coords);
  test::expect_eq(child->coordinates(), carrier->coordinates());
  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_assault_happy_path_and_json_presentation();
  test_assault_insufficient_ap_and_guest_rejection();
  test_assault_validation_and_ap_invariants();
  test_assault_combat_boobytrap_and_unmooring();
  test_assault_defensive_fire_and_escort_retaliation();
  test_assault_syncs_berthed_descendants();

  std::println(std::cout, "✓ assault_test passed!");
  return 0;
}
