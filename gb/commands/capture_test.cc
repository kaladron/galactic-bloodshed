// SPDX-License-Identifier: Apache-2.0

/// \file capture_test.cc
/// \brief Unit tests for capture command

import commands;
import gb.entities;
import gb.mechanics;
import gb.presentation;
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

  // Set attacker race likes and governor
  ctx.em.mutate_race(attacker, [](Race& r) {
    r.set_fighters(10);
    r.set_mass(1.0);
    r.set_morale(100);
    r.set_like(SectorType::SEC_LAND, 0.5);
    r.appoint_governor(2);
  });

  ctx.em.mutate_race(defender, [](Race& r) {
    r.set_fighters(1);
    r.set_mass(1.0);
    r.set_morale(50);
  });

  // Create sectormap with troops for attacker
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& sect = smap.get(Coordinates{5, 5});
    sect.set_owner(attacker);
    sect.set_popn_exact(50);
    sect.set_troops(100);
    sect.set_condition(SectorType::SEC_LAND);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.mark_explored_by(attacker);
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  // Create defender's ship (landed on planet at 5, 5)
  TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
      .owned_by(defender, 1)
      .named("Cargo")
      .landed_on(1, 1, Coordinates(5, 5))
      .with_crew(10, 5)
      .with_fuel(100.0)
      .build();
}

void test_capture_happy_path() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Execute capture command - capture #1 50 military
  ctx.assert_dispatch_success(g, "capture #1 50 military", 1);

  // Verify changes persisted
  const auto* final_smap = ctx.em.peek_sectormap(1, 1);
  test::expect_true(final_smap != nullptr);
  const auto& final_sector = final_smap->get(Coordinates{5, 5});
  test::expect_le(final_sector.get_troops(), 100);

  if (g.out.str().contains("DESTROYED")) {
    test::expect_throws<EntityNotFoundError>(
        [&] { (void)ctx.em.peek_ship(1); });
  } else {
    const auto* captured_ship = ctx.em.peek_ship(1);
    test::expect_true(captured_ship->owner() == attacker ||
                      captured_ship->owner() == defender);
  }

  ctx.verify_universe_invariants();
}

void test_capture_insufficient_ap() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set AP to 0
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(attacker, 0); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_rejected(g, "capture #1 50 military");
  test::expect_contains(g.out.str(), "action points");

  ctx.verify_universe_invariants();
}

void test_capture_role_and_scope_rejections() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});

  // 1. Scope rejection (LEVEL_UNIV)
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_univ();
  ctx.assert_dispatch_rejected(g, "capture #1");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");

  // 2. Star control rejection (Star governed by Gov 1, tested by Gov 2)
  ctx.em.mutate_star(1, [](Star& s) {
    s.set_governor(attacker, 1);  // Star governed by Gov 1
  });
  ctx.setup_game_obj(g, attacker, 2);  // Attacker, Gov 2
  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_rejected(g, "capture #1");
  test::expect_contains(g.out.str(), "not authorized");

  ctx.verify_universe_invariants();
}

void test_capture_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Min args check (< 2 args) and max args check (> 4 args)
  ctx.assert_dispatch_rejected(g, "capture");
  test::expect_contains(
      g.out.str(), "Syntax: capture <ship> [<number>] [civilians|military]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture #1 50 military extra");
  test::expect_contains(
      g.out.str(), "Syntax: capture <ship> [<number>] [civilians|military]");

  // 2. Enslaved planet check
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(defender); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture #1");
  test::expect_contains(g.out.str(), "enslaved");
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.free_slaves(); });

  // 3. Foreign ship not landed reports uniform ShipNotFound (no type leak)
  ctx.em.mutate_ship(1, [](Ship& s) { s.launch_to_orbit(); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture #1");
  test::expect_eq(g.out.str(), "No such ship.\n");
  ctx.em.mutate_ship(1, [](Ship& s) { s.land_on_planet({5, 5}); });

  // 4. Von Neumann machine and Berserker rejection (owned or unowned)
  shipnum_t vn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_VN)
                        .owned_by(defender, 1)
                        .landed_on(1, 1, Coordinates(5, 5))
                        .build();
  const shipnum_t unowned_vn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_VN)
                                      .unowned()
                                      .landed_on(1, 1, Coordinates(5, 5))
                                      .build();
  const shipnum_t owned_bers_id = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                                      .owned_by(defender, 1)
                                      .landed_on(1, 1, Coordinates(5, 5))
                                      .build();
  const shipnum_t unowned_bers_id =
      TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
          .unowned()
          .landed_on(1, 1, Coordinates(5, 5))
          .build();
  for (const shipnum_t target_id :
       {vn_id, unowned_vn_id, owned_bers_id, unowned_bers_id}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g,
                                 std::format("capture #{}", target_id.value));
    test::expect_contains(g.out.str(), "Von Neumann");
  }

  // 5. Unowned landing sector (must preserve Star AP)
  const auto initial_ap = ctx.em.peek_star(1)->AP(attacker);
  ctx.em.mutate_sectormap(
      1, 1, [](SectorMap& smap) { smap.get(Coordinates{2, 2}).set_owner(0); });
  const auto unowned_sect_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                                     .owned_by(defender, 1)
                                     .landed_on(1, 1, Coordinates(2, 2))
                                     .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("capture #{}", unowned_sect_ship.value));
  test::expect_contains(g.out.str(), "don't own the sector");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), initial_ap);

  // 6. Invalid population type, reversed order, zero/non-numeric boarders,
  // and zero available troops in sector
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture #1 10 lasers");
  test::expect_contains(g.out.str(), "Capture with what?");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), initial_ap);

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture #1 civ 5");
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(
      g.out.str(), "Syntax: capture <ship> [<number>] [civilians|military]");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), initial_ap);

  for (const std::string_view bad_count : {"0", "abc"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, std::format("capture #1 {}", bad_count));
    test::expect_contains(g.out.str(),
                          "Invalid boarders: expected a positive integer.");
    test::expect_contains(
        g.out.str(), "Syntax: capture <ship> [<number>] [civilians|military]");
  }
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), initial_ap);

  const population_t saved_troops =
      ctx.em.peek_sectormap(1, 1)->get(Coordinates{5, 5}).get_troops();
  ctx.em.mutate_sectormap(
      1, 1, [](SectorMap& smap) { smap.get(Coordinates{5, 5}).set_troops(0); });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture #1 mil");
  test::expect_contains(g.out.str(), "Illegal number of boarders");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), initial_ap);
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    smap.get(Coordinates{5, 5}).set_troops(saved_troops);
  });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  // 7. Illegal ship values, non-existent ship, self-owned ship, and wrong
  // planet/star
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture notaship");
  test::expect_contains(g.out.str(), "Illegal ship value");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture #0");
  test::expect_contains(g.out.str(), "Illegal ship value");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture #9999");
  test::expect_contains(g.out.str(), "No such ship");

  const auto own_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                            .owned_by(attacker, 1)
                            .landed_on(1, 1, Coordinates(5, 5))
                            .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, std::format("capture #{}", own_ship.value));
  test::expect_contains(g.out.str(), "already own");

  const auto other_star_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                                   .owned_by(defender, 1)
                                   .landed_on(2, 1, Coordinates(0, 0))
                                   .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("capture #{}", other_star_ship.value));
  test::expect_eq(g.out.str(), "No such ship.\n");

  const auto other_planet_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                                     .owned_by(defender, 1)
                                     .landed_on(1, 2, Coordinates(0, 0))
                                     .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("capture #{}", other_planet_ship.value));
  test::expect_eq(g.out.str(), "No such ship.\n");

  ctx.verify_universe_invariants();
}

void test_capture_hides_foreign_ship_types_and_locations() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  const auto initial_ap = ctx.em.peek_star(1)->AP(attacker);
  const auto dreadnought_type =
      std::string(ship_template(ShipType::STYPE_DREADNT).name);

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "capture #9999");
  const std::string missing_output = g.out.str();
  test::expect_eq(missing_output, "No such ship.\n");

  const auto assert_matches_missing = [&](shipnum_t id) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, std::format("capture #{}", id.value));
    test::expect_eq(g.out.str(), missing_output);
    test::expect_not_contains(g.out.str(), dreadnought_type);
    test::expect_not_contains(g.out.str(), "Von Neumann");
    test::expect_eq(ctx.em.peek_star(1)->AP(attacker), initial_ap);
  };

  // Destroyed ship awaiting deletion barrier
  {
    auto barrier = ctx.em.create_deletion_barrier();
    const auto dead_ship = TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
                               .owned_by(defender, 1)
                               .landed_on(1, 1, Coordinates(5, 5))
                               .build();
    ctx.em.mutate_ship(dead_ship, [&](Ship& s) { ctx.em.destroy_ship(s); });
    test::expect_false(ctx.em.peek_ship(dead_ship)->alive());
    assert_matches_missing(dead_ship);
  }

  // In-orbit (same planet, same star), deep-space, other-planet, and other-star
  // foreign ships all produce identical output with no ship type name
  const auto same_planet_orbit =
      TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
          .owned_by(defender, 1)
          .in_planet_orbit(1, 1)
          .build();
  const auto same_star_orbit = TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
                                   .owned_by(defender, 1)
                                   .in_star_orbit(1)
                                   .build();
  const auto deep_space = TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
                              .owned_by(defender, 1)
                              .in_deep_space()
                              .build();
  const auto other_planet = TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
                                .owned_by(defender, 1)
                                .landed_on(1, 2, Coordinates(0, 0))
                                .build();
  const auto other_planet_vn = TestShipBuilder(ctx.em, ShipType::OTYPE_VN)
                                   .owned_by(defender, 1)
                                   .landed_on(1, 2, Coordinates(1, 0))
                                   .build();
  const auto other_star = TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
                              .owned_by(defender, 1)
                              .landed_on(2, 1, Coordinates(0, 0))
                              .build();

  for (shipnum_t id : {same_planet_orbit, same_star_orbit, deep_space,
                       other_planet, other_planet_vn, other_star}) {
    assert_matches_missing(id);
  }

  // On a planet where the caller owns no sectors and has only a blind ship
  // (no sight), landed foreign ships and Von Neumann probes stay hidden
  g.set_scope_planet(PlanetId{1, 2});
  (void)TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(attacker, 1)
      .in_planet_orbit(1, 2)
      .with_crew(0, 0)
      .build();
  assert_matches_missing(other_planet);
  assert_matches_missing(other_planet_vn);

  // Deity bypasses sight for a landed ship, but still gets ShipNotFound for an
  // orbiting foreign ship
  const auto god_landed = capture_landed_ship(
      ctx.em, PlanetId{starnum_t{1}, planetnum_t{2}}, other_planet,
      std::nullopt, PopulationType::CIV, attacker, governor_t{1}, /*god=*/true);
  test::expect_false(god_landed.has_value());
  test::expect_eq(god_landed.error().reason,
                  CaptureErrorReason::SectorNotOwned);
  const auto god_orbit = capture_landed_ship(
      ctx.em, PlanetId{starnum_t{1}, planetnum_t{1}}, same_planet_orbit,
      std::nullopt, PopulationType::CIV, attacker, governor_t{1}, /*god=*/true);
  test::expect_false(god_orbit.has_value());
  test::expect_eq(god_orbit.error().reason, CaptureErrorReason::ShipNotFound);

  // Adding a ship with sight on (1, 2) exposes the landed ship's sector error
  (void)TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
      .owned_by(attacker, 1)
      .in_planet_orbit(1, 2)
      .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(g,
                               std::format("capture #{}", other_planet.value));
  test::expect_contains(g.out.str(), "don't own the sector");
  test::expect_eq(ctx.em.peek_star(1)->AP(attacker), initial_ap);

  ctx.verify_universe_invariants();
}

void test_capture_civilian_victory() {
  TestContext ctx;
  setup_test_world(ctx);

  // Setup empty enemy cargo ship with no crew
  shipnum_t target_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                              .owned_by(defender, 1)
                              .landed_on(1, 1, Coordinates(5, 5))
                              .with_crew(0, 0)
                              .with_destruct(0)
                              .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Capture with civilians
  ctx.assert_dispatch_success(
      g, std::format("capture #{} 20 civilians", target_ship.value));
  test::expect_contains(g.out.str(), "VICTORY! The ship is yours!");

  const auto victim_teles = ctx.em.get_telegrams(defender, 1);
  test::expect_false(victim_teles.empty());
  test::expect_contains(victim_teles.front().message, "BULLETIN from");
  test::expect_contains(victim_teles.front().message, "CAPTURED!");
  test::expect_contains(victim_teles.back().message, "CAPTURED ");

  ctx.em.clear_cache();
  const auto* ship = ctx.em.peek_ship(target_ship);
  test::expect_true(ship != nullptr);
  test::expect_eq(ship->owner(), attacker);
  test::expect_eq(ship->popn(), 20);

  const auto* smap = ctx.em.peek_sectormap(1, 1);
  test::expect_eq(smap->get(Coordinates{5, 5}).get_popn(), 30);

  // Capture with "civ" omitting count and 3-arg numeric count defaulting to civ
  shipnum_t civ_prefix_target = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                    .owned_by(defender, 1)
                                    .landed_on(1, 1, Coordinates(5, 5))
                                    .with_crew(0, 0)
                                    .with_destruct(0)
                                    .build();
  ctx.assert_dispatch_success(
      g, std::format("capture #{} civ", civ_prefix_target.value), 1);
  test::expect_eq(ctx.em.peek_ship(civ_prefix_target)->owner(), attacker);

  shipnum_t count_only_target = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                    .owned_by(defender, 1)
                                    .landed_on(1, 1, Coordinates(5, 5))
                                    .with_crew(0, 0)
                                    .with_destruct(0)
                                    .build();
  ctx.assert_dispatch_success(
      g, std::format("capture #{} 5", count_only_target.value), 1);
  test::expect_eq(ctx.em.peek_ship(count_only_target)->owner(), attacker);
  test::expect_eq(ctx.em.peek_ship(count_only_target)->popn(), 5);

  // Capture with military omitting optional <boarders> count
  shipnum_t mil_target = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                             .owned_by(defender, 1)
                             .landed_on(1, 1, Coordinates(5, 5))
                             .with_crew(0, 0)
                             .with_destruct(0)
                             .build();
  ctx.assert_dispatch_success(
      g, std::format("capture #{} military", mil_target.value), 1);
  test::expect_eq(ctx.em.peek_ship(mil_target)->owner(), attacker);
  test::expect_gt(ctx.em.peek_ship(mil_target)->troops(), 0);

  // Capture a manned landed ship (non-factory) and a manned landed factory
  ctx.em.mutate_race(attacker,
                     [](Race& r) { r.set_like(SectorType::SEC_LAND, 0.0); });
  ctx.em.mutate_race(defender, [](Race& r) {
    r.set_tech(100.0);
    r.set_morale(100);
  });
  for (ShipType stype : {ShipType::STYPE_CARGO, ShipType::OTYPE_FACTORY}) {
    shipnum_t manned_id = TestShipBuilder(ctx.em, stype)
                              .owned_by(defender, 1)
                              .landed_on(1, 1, Coordinates(5, 5))
                              .with_crew(1, 0)
                              .with_armor(0)
                              .with_destruct(0)
                              .build();
    while (ctx.em.peek_ship(manned_id)->owner() != attacker) {
      ctx.em.mutate_star(1, [](Star& s) { s.set_AP(attacker, 10); });
      ctx.em.mutate_ship(manned_id, [](Ship& s) {
        s.admin_override_damage(0);
        s.admin_override_popn(1);
      });
      ctx.assert_dispatch_success(
          g, std::format("capture #{} 2 civilians", manned_id.value));
    }
    test::expect_eq(ctx.em.peek_ship(manned_id)->owner(), attacker);
  }

  // Uncrewed ship boarded with 0 surviving boarders stays uncaptured
  shipnum_t empty_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                             .owned_by(defender, 1)
                             .landed_on(1, 1, Coordinates(5, 5))
                             .with_crew(0, 0)
                             .with_destruct(0)
                             .build();
  auto zero_res = execute_landed_ship_boarding(
      ctx.em, empty_ship, 0, PopulationType::CIV, attacker, governor_t{1});
  test::expect_false(zero_res.captured);

  ctx.verify_universe_invariants();
}

void test_capture_default_boarders_and_allied_ship() {
  TestContext ctx;
  setup_test_world(ctx);

  // Mark attacker allied with defender
  ctx.em.mutate_race(attacker,
                     [](Race& r) { r.declare_alliance_with(defender); });

  shipnum_t target_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                              .owned_by(defender, 1)
                              .landed_on(1, 1, Coordinates(5, 5))
                              .with_crew(0, 0)
                              .with_destruct(0)
                              .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Capture without specifying count or type (defaults to all available civs)
  ctx.assert_dispatch_success(g, std::format("capture #{}", target_ship.value));
  test::expect_contains(g.out.str(), "Boarding the ship of your ally");
  test::expect_contains(g.out.str(), "VICTORY! The ship is yours!");

  ctx.em.clear_cache();
  const auto* ship = ctx.em.peek_ship(target_ship);
  test::expect_eq(ship->owner(), attacker);

  // Also verify JSON presentation mode with "mil" prefix
  const auto json_target = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                               .owned_by(defender, 1)
                               .landed_on(1, 1, Coordinates(5, 5))
                               .with_crew(0, 0)
                               .with_destruct(0)
                               .build();
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("capture #{} 5 mil", json_target.value));
  test::expect_contains(g.out.str(), R"("type":"combat_event")");
  test::expect_contains(g.out.str(), R"("kind":"capture")");
  test::expect_contains(g.out.str(), R"("captured":true)");

  ctx.verify_universe_invariants();
}

void test_capture_booby_trap_robot_ship() {
  TestContext ctx;
  setup_test_world(ctx);

  // Create booby-trapped robot cargo ship (destruct > 0, crew == 0)
  shipnum_t target_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                              .owned_by(defender, 1)
                              .landed_on(1, 1, Coordinates(5, 5))
                              .with_crew(0, 0)
                              .with_destruct(5)
                              .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_success(
      g, std::format("capture #{} 10 military", target_ship.value));
  test::expect_true(g.out.str().contains("Booby trap triggered") ||
                    g.out.str().contains("VICTORY") ||
                    g.out.str().contains("DESTROYED"));

  // O(1) binomial booby-trap lethality on 10,000,000 boarders & exact 100% kill
  const auto reset_boarding_popn = [&] {
    ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
      smap.get(Coordinates{5, 5}).set_popn_exact(10'000'000);
    });
    ctx.em.mutate_planet(1, 1, [&](Planet& p) {
      p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
    });
  };
  reset_boarding_popn();
  bool saw_100pct_booby = false;
  for (int attempt = 0; attempt < 20 && !saw_100pct_booby; ++attempt) {
    const shipnum_t heavy_trap = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                                     .owned_by(defender, 1)
                                     .landed_on(1, 1, Coordinates(5, 5))
                                     .with_crew(0, 0)
                                     .with_destruct(100)
                                     .build();
    const auto trap_res = execute_landed_ship_boarding(
        ctx.em, heavy_trap, 10'000'000, PopulationType::CIV, attacker, 1);
    if (trap_res.booby_damage == 100) {
      test::expect_eq(trap_res.attacker_casualties, 10'000'000);
      test::expect_eq(trap_res.surviving_boarders, 0);
      saw_100pct_booby = true;
    }
    reset_boarding_popn();
  }
  test::expect_true(saw_100pct_booby);

  ctx.verify_universe_invariants();
}

void test_capture_boarders_wiped_and_ship_destroyed() {
  TestContext ctx;
  setup_test_world(ctx);

  // Strong defender ship
  shipnum_t dreadnought = TestShipBuilder(ctx.em, ShipType::STYPE_DREADNT)
                              .owned_by(defender, 1)
                              .landed_on(1, 1, Coordinates(5, 5))
                              .with_crew(500, 200)
                              .with_armor(100)
                              .build();

  ctx.em.mutate_race(defender, [](Race& r) {
    r.set_fighters(100);
    r.set_tech(200.0);
    r.set_morale(200);
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Send 1 civilian against dreadnought -> wiped out
  ctx.assert_dispatch_success(
      g, std::format("capture #{} 1 civilians", dreadnought.value));
  test::expect_contains(g.out.str(), "Attack strength:");
  test::expect_contains(g.out.str(), "killed your party to the last man");

  const auto defender_teles = ctx.em.get_telegrams(defender, 1);
  test::expect_ge(defender_teles.size(), 2u);
  test::expect_contains(defender_teles.front().message, "BULLETIN from");
  test::expect_contains(defender_teles.front().message, "You fought them off!");
  test::expect_contains(defender_teles.back().message, "assaults ");

  ctx.verify_universe_invariants();
}

void test_capture_command_matrix() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, attacker, governor_t{1});
  ctx.setup_game_obj(g, attacker, 1);
  g.set_scope_planet(PlanetId{1, 1});

  TestCommandMatrix(ctx, "capture")
      .with_valid_command("capture #1 5 military")
      .with_invalid_command("capture")
      .run_matrix(g);

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_capture_happy_path();
  test_capture_insufficient_ap();
  test_capture_role_and_scope_rejections();
  test_capture_domain_errors();
  test_capture_hides_foreign_ship_types_and_locations();
  test_capture_civilian_victory();
  test_capture_default_boarders_and_allied_ship();
  test_capture_booby_trap_robot_ship();
  test_capture_boarders_wiped_and_ship_destroyed();
  test_capture_command_matrix();

  std::println(std::cout, "✓ capture_test passed!");
  return 0;
}
