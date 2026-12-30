// SPDX-License-Identifier: Apache-2.0

/// \file scrap_test.cc
/// \brief Unit tests for scrap command

import commands;
import gb.entities;
import gb.mechanics;
import gb.presentation.session;
import gb.presentation.ship_ops;
import gb.services;
import test;
import std;

namespace {

constexpr player_t scrap_player = 2;
constexpr player_t rival_player = 3;

void setup_scrap_galaxy(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Scrappers", 100.0, false, scrap_player);
  world.add_race("Rivals", 100.0, false, rival_player);
  ctx.em.mutate_universe([](Universe& u) { u.set_AP(scrap_player, 50); });
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(scrap_player);
    s.mark_inhabited_by(scrap_player);
    s.set_AP(scrap_player, 50);
  });
  ctx.em.mutate_planet(1, 1,
                       [](Planet& p) { p.mark_explored_by(scrap_player); });
  ctx.em.mutate_star(2, [](Star& s) {
    s.mark_explored_by(scrap_player);
    s.set_AP(scrap_player, 50);
  });
  ctx.em.mutate_planet(2, 1,
                       [](Planet& p) { p.mark_explored_by(scrap_player); });
}

void setup_test_world(TestContext& ctx) {
  setup_scrap_galaxy(ctx);
  ctx.with_populated_planet(1, 1, scrap_player, 1000, Coordinates{5, 5});

  auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                        .owned_by(scrap_player, governor_t{1})
                        .named("Carrier")
                        .in_star_orbit(1)
                        .with_crew(10, 0)
                        .with_fuel(100.0)
                        .with_resource(100)
                        .build();

  auto fighter_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                        .owned_by(scrap_player, governor_t{1})
                        .named("ToScrap")
                        .in_star_orbit(1)
                        .with_crew(5, 0)
                        .with_fuel(50.0)
                        .with_resource(20)
                        .with_destruct(10)
                        .build();

  test::expect_true(ctx.em.moor_ships(carrier_id, fighter_id).has_value());
  ctx.em.mutate_ship(fighter_id, [](Ship& s) { s.set_build_cost(100); });
}

void test_scrap_happy_paths() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, scrap_player, governor_t{1});
  ctx.setup_game_obj(g, scrap_player, 1);
  g.set_scope_star(1);

  // 1. Scrap docked fighter (1 AP deducted via dynamic AP) and reject extra
  ctx.assert_dispatch_rejected(g, "scrap #2 extra");
  test::expect_contains(g.out.str(), "Syntax: scrap <ship>");
  ctx.assert_dispatch_success(g, "scrap #2", 1);

  ctx.em.clear_cache();
  test::expect_throws<EntityNotFoundError>([&]() { ctx.em.peek_ship(2); });

  const auto* carrier_after = ctx.em.peek_ship(1);
  test::expect_ne(carrier_after, nullptr);
  test::expect_gt(carrier_after->resource(), 100);
  test::expect_true(
      std::holds_alternative<Spaceborne>(carrier_after->location()));

  ctx.verify_universe_invariants();
}

void test_scrap_docked_capacity_clamping() {
  TestContext ctx;
  setup_scrap_galaxy(ctx);

  // Host cruiser with tight remaining capacities:
  // max_resource=140 (has 100 -> room for 40)
  // max_fuel=120 (has 100 -> room for 20)
  // max_destruct=25 (has 20 -> room for 5)
  // max_crew=20 (has 5 popn, 5 troops -> 10 berths free total)
  // max_crystals_capacity=127 (has 126 -> room for 1)
  auto host_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                     .owned_by(scrap_player, governor_t{1})
                     .named("Host")
                     .in_star_orbit(1)
                     .with_crew(5, 5)
                     .with_fuel(100.0)
                     .with_resource(100)
                     .with_destruct(20)
                     .with_crystals(126)
                     .build();
  ctx.em.mutate_ship(host_id, [](Ship& s) {
    s.set_max_resource(140);
    s.set_max_fuel(120.0);
    s.set_max_destruct(25);
    s.set_max_crew(20);
  });

  // Ship to scrap has:
  // build_cost=100, resource=30 -> scrapval=80 (clamped to 40)
  // fuel=50 -> clamped to 20
  // destruct=15 -> clamped to 5
  // troops=12, popn=8 -> troops clamped to 10, leaving 0 berths for crew!
  // crystals=2, mounted=1 -> 3 total (clamped to 1)
  auto scrap_id = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                      .owned_by(scrap_player, governor_t{1})
                      .named("LoadedScrap")
                      .in_star_orbit(1)
                      .with_crew(8, 12)
                      .with_fuel(50.0)
                      .with_resource(30)
                      .with_destruct(15)
                      .with_crystals(2)
                      .build();
  test::expect_true(ctx.em.moor_ships(host_id, scrap_id).has_value());
  ctx.em.mutate_ship(scrap_id, [](Ship& s) {
    s.set_build_cost(100);
    s.install_crystal_mount();
    s.mount_crystal();
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, scrap_player, governor_t{1});
  ctx.setup_game_obj(g, scrap_player, 1);
  g.set_scope_star(1);

  ctx.assert_dispatch_success(g, std::format("scrap #{}", scrap_id.value), 1);

  test::expect_contains(g.out.str(), "scrap value(with stockpile) : 80 rp's.");
  test::expect_contains(g.out.str(), "(There is only room for 40 resources.)");
  test::expect_contains(g.out.str(), "Fuel recovery: 50.");
  test::expect_contains(g.out.str(), "(There is only room for 20.00 fuel.)");
  test::expect_contains(g.out.str(), "Weapons recovery: 15.");
  test::expect_contains(g.out.str(), "(There is only room for 5 destruct.)");
  test::expect_contains(g.out.str(), "Population/Troops recovery: 8/12.");
  test::expect_contains(g.out.str(), "(There is only room for 10 troops.)");
  test::expect_contains(g.out.str(), "(There is only room for 0 crew.)");
  test::expect_contains(g.out.str(), "(There is only room for 1 crystals.)");
  test::expect_contains(g.out.str(), "Crystal recovery: 1.");
  test::expect_contains(g.out.str(), "Destroyed.");

  const auto* host_after = ctx.em.peek_ship(host_id);
  test::expect_ne(host_after, nullptr);
  test::expect_eq(host_after->resource(), 140);
  test::expect_eq(host_after->fuel(), 120.0);
  test::expect_eq(host_after->destruct(), 25);
  test::expect_eq(host_after->troops(), 15);
  test::expect_eq(host_after->popn(), 5);
  test::expect_eq(host_after->crystals(), 127);

  // Also test Shuttle host (can_strap_cargo_to_hull() == true, so resources are
  // NOT clamped) and carrier hangar docking (LEVEL_SHIP)
  auto shuttle_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                        .owned_by(scrap_player, governor_t{1})
                        .in_star_orbit(1)
                        .with_crew(2, 0)
                        .with_resource(50)
                        .build();
  auto pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                    .owned_by(scrap_player, governor_t{1})
                    .in_star_orbit(1)
                    .with_crew(2, 0)
                    .with_resource(100)
                    .build();
  test::expect_true(ctx.em.moor_ships(shuttle_id, pod_id).has_value());
  ctx.em.mutate_ship(pod_id, [](Ship& s) { s.set_build_cost(50); });

  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("scrap #{}", pod_id.value), 1);
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->resource(), 175);

  // Carrier hangar docking (LEVEL_SHIP) -> reclaims resources into carrier
  auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                        .owned_by(scrap_player, governor_t{1})
                        .in_star_orbit(1)
                        .with_crew(10, 0)
                        .with_resource(100)
                        .build();
  auto hangar_fighter = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                            .owned_by(scrap_player, governor_t{1})
                            .with_crew(2, 0)
                            .with_resource(20)
                            .build();
  ctx.em.mutate_ship(hangar_fighter, [&](Ship& s) {
    s.dock_into_carrier(*ctx.em.peek_ship(carrier_id));
    s.set_build_cost(40);
  });
  ctx.em.flush_all();
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("scrap #{}", hangar_fighter.value),
                              1);
  test::expect_eq(ctx.em.peek_ship(carrier_id)->resource(), 140);

  ctx.verify_universe_invariants();
}

void test_scrap_landed_sectors_and_spaceborne() {
  TestContext ctx;
  setup_scrap_galaxy(ctx);
  ctx.with_populated_planet(1, 1, scrap_player, 1000, Coordinates{5, 5});

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, scrap_player, governor_t{1});
  ctx.setup_game_obj(g, scrap_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Landed on owned sector (5, 5) with crew, troops, fuel, destruct,
  // crystals
  auto owned_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                        .owned_by(scrap_player, governor_t{1})
                        .landed_on(1, 1, Coordinates{5, 5})
                        .with_crew(6, 4)
                        .with_fuel(20.0)
                        .with_resource(10)
                        .with_destruct(5)
                        .with_crystals(2)
                        .build();
  ctx.em.mutate_ship(owned_ship, [](Ship& s) { s.set_build_cost(40); });

  ctx.assert_dispatch_success(g, std::format("scrap #{}", owned_ship.value), 1);
  test::expect_contains(g.out.str(), "Population/Troops recovery: 6/4.");
  test::expect_contains(g.out.str(), "Crystal recovery: 2.");
  test::expect_contains(g.out.str(), "Scrapped.");
  ctx.verify_universe_invariants();

  // 2. Landed on unowned sector (2, 2) with crew + troops -> colonizes sector
  auto col_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                      .owned_by(scrap_player, governor_t{1})
                      .landed_on(1, 1, Coordinates{2, 2})
                      .with_crew(5, 3)
                      .with_resource(10)
                      .build();
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("scrap #{}", col_ship.value), 1);
  test::expect_contains(g.out.str(), "Sector 2,2 Colonized.");
  ctx.verify_universe_invariants();

  // 3. Crewless ship landed on unowned sector (3, 3) -> reclaims resources
  // without claiming empty 0-pop sector
  auto canister_id = TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
                         .owned_by(scrap_player, governor_t{1})
                         .landed_on(1, 1, Coordinates{3, 3})
                         .with_crew(0, 0)
                         .with_resource(15)
                         .build();
  ctx.em.mutate_ship(canister_id, [](Ship& s) { s.set_max_crew(0); });
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("scrap #{}", canister_id.value),
                              1);
  test::expect_eq(
      ctx.em.peek_sectormap(1, 1)->get(Coordinates{3, 3}).get_owner(),
      player_t{0});
  ctx.verify_universe_invariants();

  // 4. Landed on foreign-owned sector (4, 4) -> crew and crystals blocked
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    ctx.em.mutate_planet(1, 1, [&](Planet& p) {
      p.adjust_sector_population(smap.get(Coordinates{4, 4}), rival_player, 50,
                                 10);
    });
  });
  auto foreign_sect_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                               .owned_by(scrap_player, governor_t{1})
                               .landed_on(1, 1, Coordinates{4, 4})
                               .with_crew(5, 2)
                               .with_crystals(1)
                               .with_resource(10)
                               .build();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("scrap #{}", foreign_sect_ship.value), 1);
  test::expect_contains(g.out.str(),
                        "You don't own this sector; no crew can be recovered.");
  test::expect_contains(
      g.out.str(), "You don't own this sector; no crystals can be recovered.");
  ctx.verify_universe_invariants();

  // 5. Spaceborne ship in star orbit (neither landed nor docked) -> Destroyed,
  // no resources reclaimed
  g.set_scope_star(1);
  auto space_ship = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                        .owned_by(scrap_player, governor_t{1})
                        .in_star_orbit(1)
                        .with_crew(2, 0)
                        .build();
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("scrap #{}", space_ship.value), 1);
  test::expect_contains(g.out.str(), "is not landed or docked.");
  test::expect_contains(g.out.str(), "No resources can be reclaimed.");
  test::expect_contains(g.out.str(), "Destroyed.");
  ctx.verify_universe_invariants();
}

void test_scrap_insufficient_ap() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set Star AP to 0
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(scrap_player, 0); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, scrap_player, governor_t{1});
  ctx.setup_game_obj(g, scrap_player, 1);
  g.set_scope_star(1);

  ctx.assert_dispatch_rejected(g, "scrap #2");
  test::expect_contains(g.out.str(), "action points");
}

void test_scrap_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, scrap_player, governor_t{1});
  ctx.setup_game_obj(g, scrap_player, 1);
  g.set_scope_star(1);

  // 1. Min args check (< 2 args)
  ctx.assert_dispatch_rejected(g, "scrap");
  test::expect_contains(g.out.str(), "Syntax: scrap <ship>");

  // 2. Uncrewed ship rejection
  ctx.em.mutate_ship(2, [](Ship& s) { s.admin_override_popn(0); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "scrap #2");
  test::expect_contains(g.out.str(), "no crew");

  // Restore crew, then test a synthetic non-reciprocal Moored ship against a
  // partner moored elsewhere and then free -> OtherShipNotDocked (0 AP spent).
  const ap_t ap_before = ctx.em.peek_star(1)->AP(scrap_player);
  const shipnum_t host_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                .owned_by(scrap_player, governor_t{1})
                                .in_star_orbit(1)
                                .build();
  const shipnum_t decoy_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                 .owned_by(scrap_player, governor_t{1})
                                 .in_star_orbit(1)
                                 .build();
  auto stray_template = ShipFactory::create_from_template(
      ShipType::STYPE_FIGHTER, Recipient{scrap_player, Race::leader_id});
  stray_template->admin_override_popn(5);
  ship_struct stray_raw = ShipPersistence::to_struct(*stray_template);
  stray_raw.location =
      Moored{.frame = InStar{starnum_t{1}}, .partner = host_id};
  const shipnum_t stray_id =
      ctx.em.create_ship(ShipPersistence::from_struct(std::move(stray_raw)))
          ->number();
  ctx.em.mutate_ship(2, [](Ship& s) { s.admin_override_popn(5); });
  test::expect_true(ctx.em.moor_ships(host_id, decoy_id).has_value());
  g.out.str("");
  ctx.assert_dispatch_rejected(g, std::format("scrap #{}", stray_id.value));
  test::expect_contains(g.out.str(), "Warning, other ship not docked..");
  test::expect_true(ctx.em.unmoor_ships(host_id).has_value());
  g.out.str("");
  ctx.assert_dispatch_rejected(g, std::format("scrap #{}", stray_id.value));
  test::expect_contains(g.out.str(), "Warning, other ship not docked..");
  test::expect_eq(ctx.em.peek_star(1)->AP(scrap_player), ap_before);

  // 3. Deep space (LEVEL_UNIV) ship with 0 universe AP vs 1 universe AP
  auto deep_ship = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                       .owned_by(scrap_player, governor_t{1})
                       .in_deep_space()
                       .with_crew(2, 0)
                       .build();
  g.set_scope_univ();
  ctx.em.mutate_universe([](Universe& u) { u.set_AP(scrap_player, 0); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, std::format("scrap #{}", deep_ship.value));
  test::expect_contains(g.out.str(), "You need 1 universe action point.");

  ctx.em.mutate_universe([](Universe& u) { u.set_AP(scrap_player, 2); });
  g.out.str("");
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  ctx.assert_dispatch_success(g, std::format("scrap #{}", deep_ship.value));
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("type":"ship")");
  test::expect_contains(g.out.str(), R"("alive":false)");
  test::expect_eq(ctx.em.peek_universe()->get_AP(scrap_player), ap_t{1});
}

void test_scrap_toxic_waste_warning() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, scrap_player, governor_t{1});
  ctx.setup_game_obj(g, scrap_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Create Toxic Waste Canister landed on planet
  auto tox_id = TestShipBuilder(ctx.em, ShipType::OTYPE_TOXWC)
                    .owned_by(scrap_player, governor_t{1})
                    .named("HazMat")
                    .landed_on(1, 1, Coordinates{5, 5})
                    .with_crew(1, 0)
                    .with_special(WasteData{.toxic = 25})
                    .build();

  ctx.assert_dispatch_success(g, std::format("scrap #{}", tox_id.value), 1);
  test::expect_contains(g.out.str(),
                        "WARNING: This will release 25 toxin points");

  ctx.em.clear_cache();
  test::expect_throws<EntityNotFoundError>([&]() { ctx.em.peek_ship(tox_id); });
  test::expect_eq(static_cast<int>(ctx.em.peek_planet(1, 1)->toxic()), 25);

  // Berthing a loaded Toxic Waste Canister inside a landed Carrier and
  // scrapping it must still release its stored toxicity onto the planet
  auto landed_carrier = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                            .owned_by(scrap_player, governor_t{1})
                            .landed_on(1, 1, Coordinates{5, 5})
                            .with_crew(10, 0)
                            .with_max_hangar(200)
                            .build();
  auto berthed_tox = TestShipBuilder(ctx.em, ShipType::OTYPE_TOXWC)
                         .owned_by(scrap_player, governor_t{1})
                         .landed_on(1, 1, Coordinates{5, 5})
                         .with_crew(1, 0)
                         .with_special(WasteData{.toxic = 20})
                         .build();
  test::expect_true(
      ctx.em.dock_carrier(berthed_tox, landed_carrier).has_value());

  g.set_scope_ship(landed_carrier);
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("scrap #{}", berthed_tox.value),
                              1);
  test::expect_contains(g.out.str(),
                        "WARNING: This will release 20 toxin points");
  test::expect_eq(static_cast<int>(ctx.em.peek_planet(1, 1)->toxic()), 45);

  // Canister berthed inside a carrier in stellar orbit releases 0 planetary
  // toxin
  const auto star_carrier = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                .owned_by(scrap_player, 1)
                                .in_star_orbit(1)
                                .with_max_hangar(50)
                                .with_crew(10, 0)
                                .build();
  const auto star_tox = TestShipBuilder(ctx.em, ShipType::OTYPE_TOXWC)
                            .owned_by(scrap_player, 1)
                            .docked_to(star_carrier)
                            .with_special(WasteData{.toxic = 20})
                            .build();
  g.set_scope_ship(star_carrier);
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("scrap #{}", star_tox.value), 1);
  test::expect_false(g.out.str().contains("WARNING"));
  test::expect_eq(static_cast<int>(ctx.em.peek_planet(1, 1)->toxic()), 45);

  ctx.verify_universe_invariants();
}

void test_scrap_query_and_scope_reconciliation() {
  TestContext ctx;
  setup_scrap_galaxy(ctx);
  ctx.with_populated_planet(1, 1, scrap_player, 1000, Coordinates{5, 5});
  ctx.em.mutate_race(scrap_player, [](Race& r) { r.set_tech(200.0); });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    auto& col = p.ensure_colony(scrap_player);
    col.drain_stockpile();
    col.deposit_stockpile({.resources = 5000, .fuel = 500});
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, scrap_player, governor_t{1});
  ctx.setup_game_obj(g, scrap_player, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // Starting #1 Shuttle, then build #2 Factory, #3 Terraformer, #4 Waste
  // Canister, and #5 Cruiser
  const auto shuttle_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                              .owned_by(scrap_player, 1)
                              .landed_on(1, 1, {5, 5})
                              .with_crew(10, 0)
                              .with_fuel(50.0)
                              .build();
  test::expect_eq(shuttle_id, shipnum_t{1});
  ctx.assert_dispatch_success(g, "build F 5,5");
  ctx.assert_dispatch_success(g, "build T 5,5");
  ctx.assert_dispatch_success(g, "build w 5,5");
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(scrap_player, 1)
                              .in_star_orbit(1, {50.0, 0.0})
                              .with_crew(50, 0)
                              .with_fuel(100.0)
                              .with_max_hangar(50)
                              .with_speed(4)
                              .build();
  test::expect_eq(carrier_id, shipnum_t{5});
  ctx.em.mutate_ship(2, [](Ship& s) { s.admin_override_popn(5); });
  ctx.em.mutate_ship(3, [](Ship& s) { s.admin_override_popn(5); });

  // Issue #58 workflow: scrap #3 (Terraformer), then query 'ship 3' & 'ship #3'
  ctx.assert_dispatch_success(g, "scrap #3");
  for (const auto* arg : {"3", "#3"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, std::format("ship {}", arg));
    test::expect_contains(g.out.str(), "no such ship");
  }
  // Scrap #2 (Factory) while scoped directly to #2 (cs #2 -> scrap #2)
  ctx.assert_dispatch_success(g, "cs #2");
  test::expect_eq(g.level(), ScopeLevel::LEVEL_SHIP);
  test::expect_eq(g.shipno(), shipnum_t{2});
  ctx.assert_dispatch_success(g, "scrap #2");
  test::expect_eq(g.level(), ScopeLevel::LEVEL_PLAN);
  test::expect_eq(g.shipno(), shipnum_t{0});
  test::expect_contains(GB::presentation::do_prompt(g), "/Sol/Earth");

  for (const auto* arg : {"2", "#2"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, std::format("ship {}", arg));
    test::expect_contains(g.out.str(), "no such ship");
  }
  g.out.str("");
  ctx.assert_dispatch_success(g, "ship");
  test::expect_contains(g.out.str(), "Shuttle");
  test::expect_contains(g.out.str(), "Tox Waste Canistr");
  g.out.str("");
  ctx.assert_dispatch_success(g, "ship 1");
  test::expect_contains(g.out.str(), "Shuttle");
  g.out.str("");
  ctx.assert_dispatch_success(g, "ship #1");
  test::expect_contains(g.out.str(), "Shuttle");

  // Nested carrier -> star-orbit -> deep-space scope reconciliation, plus
  // parent refresh when a scoped ship moves to another star before dying
  const auto child_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                            .owned_by(scrap_player, 1)
                            .docked_to(carrier_id)
                            .with_crew(2, 0)
                            .build();
  ctx.assert_dispatch_success(g, std::format("cs #{}", child_id));
  ctx.assert_dispatch_success(g, std::format("scrap #{}", child_id));
  test::expect_eq(g.level(), ScopeLevel::LEVEL_SHIP);
  test::expect_eq(g.shipno(), carrier_id);
  test::expect_contains(GB::presentation::do_prompt(g), "/Sol/#5");

  ctx.assert_dispatch_success(g, "scrap #5");
  test::expect_eq(g.level(), ScopeLevel::LEVEL_STAR);
  test::expect_contains(GB::presentation::do_prompt(g), "/Sol");

  const auto roam_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                           .owned_by(scrap_player, 1)
                           .landed_on(1, 1, {5, 5})
                           .with_crew(2, 0)
                           .build();
  ctx.assert_dispatch_success(g, std::format("cs #{}", roam_id));
  ctx.em.mutate_ship(roam_id, [](Ship& s) { s.enter_star_orbit(2); });
  test::expect_true(g.reconcile_ship_scope() == ShipScopeStatus::Valid);
  ctx.em.mutate_ship(roam_id, [&](Ship& s) { ctx.em.destroy_ship(s); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "report");
  test::expect_contains(g.out.str(), "scope reset to /Vega");
  test::expect_eq(g.level(), ScopeLevel::LEVEL_STAR);
  test::expect_eq(g.snum(), starnum_t{2});
  test::expect_true(g.reconcile_ship_scope() == ShipScopeStatus::Valid);

  // Captured/gifted ship, dead ship (!alive), foreign carrier skip, and
  // unexplored planet/star celestial step-up
  const auto captured_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                               .owned_by(scrap_player, 1)
                               .in_planet_orbit(1, 1)
                               .with_crew(2, 0)
                               .build();
  ctx.assert_dispatch_success(g, std::format("cs #{}", captured_id));
  ctx.em.mutate_ship(captured_id, [](Ship& s) {
    s.set_commander(Recipient{rival_player, Race::leader_id});
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "report");
  test::expect_contains(
      g.out.str(),
      std::format("You don't own ship #{}. Scope reset to /Sol/Earth",
                  captured_id));
  test::expect_eq(g.level(), ScopeLevel::LEVEL_PLAN);

  const auto allied_carrier = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                  .owned_by(rival_player, 1)
                                  .in_star_orbit(1)
                                  .with_crew(10, 0)
                                  .build();
  const auto guest_fighter = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                 .owned_by(scrap_player, 1)
                                 .in_star_orbit(1)
                                 .with_crew(2, 0)
                                 .build();
  test::expect_true(
      ctx.em.dock_carrier(guest_fighter, allied_carrier).has_value());
  ctx.assert_dispatch_success(g, std::format("cs #{}", guest_fighter));
  {
    auto defer = ctx.em.create_deferred_write_scope();
    ctx.em.mutate_ship(guest_fighter, [&](Ship& s) { ctx.em.destroy_ship(s); });
    g.out.str("");
    ctx.assert_dispatch_rejected(g, "report");
    test::expect_contains(
        g.out.str(),
        std::format("Ship #{} no longer exists; scope reset to /Sol",
                    guest_fighter));
    test::expect_eq(g.level(), ScopeLevel::LEVEL_STAR);
    defer.commit();
  }

  // Unexplored planet -> explored star; unexplored star -> UNIV
  ctx.em.mutate_planet(2, 1,
                       [](Planet& p) { p.clear_explored_by(scrap_player); });
  g.set_scope_planet(PlanetId{2, 1});
  g.reconcile_scope();
  test::expect_eq(g.level(), ScopeLevel::LEVEL_STAR);
  test::expect_eq(g.snum(), starnum_t{2});

  ctx.em.mutate_star(2, [](Star& s) { s.clear_explored_by(scrap_player); });
  g.reconcile_scope();
  test::expect_eq(g.level(), ScopeLevel::LEVEL_UNIV);

  ctx.em.mutate_star(2, [](Star& s) { s.mark_explored_by(scrap_player); });
  ctx.em.mutate_planet(2, 1,
                       [](Planet& p) { p.mark_explored_by(scrap_player); });

  const auto deep_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                           .owned_by(scrap_player, 1)
                           .in_deep_space()
                           .with_crew(2, 0)
                           .build();
  ctx.em.mutate_universe([](Universe& u) { u.set_AP(scrap_player, 5); });
  ctx.assert_dispatch_success(g, std::format("cs #{}", deep_id));
  ctx.assert_dispatch_success(g, std::format("scrap #{}", deep_id));
  test::expect_eq(g.level(), ScopeLevel::LEVEL_UNIV);

  // Stale LEVEL_SHIP pre-dispatch guard & ':' Place::resolve_visible safety
  {
    const auto gone = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                          .owned_by(scrap_player, 1)
                          .in_planet_orbit(1, 1)
                          .build();
    g.set_scope_ship(gone);
    ctx.em.mutate_ship(gone, [&](Ship& s) { ctx.em.destroy_ship(s); });
    const auto colon_res =
        Place::resolve_visible(ctx.em, g.scope_context(), ":");
    test::expect_false(colon_res.has_value());
    test::expect_eq(colon_res.error().kind, PlaceErrorKind::ShipNotFound);
  }

  for (const std::string_view cmd : {"fuel #1 :", "build : 1", "make f",
                                     "modify armor 5", "upgrade speed 4"}) {
    const auto gone = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                          .owned_by(scrap_player, 1)
                          .in_planet_orbit(1, 1)
                          .build();
    g.set_scope_ship(gone);
    ctx.em.mutate_ship(gone, [&](Ship& s) { ctx.em.destroy_ship(s); });
    g.out.str("");
    ctx.assert_dispatch_rejected(g, cmd);
    test::expect_contains(
        g.out.str(),
        std::format("Ship #{} no longer exists; scope reset to /Sol/Earth",
                    gone));
    test::expect_eq(g.level(), ScopeLevel::LEVEL_PLAN);
  }
  GameObj god_g(ctx.em, registry, player_t{1}, governor_t{1});
  ctx.setup_game_obj(god_g, 1, 1);
  const auto god_gone = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                            .owned_by(1, 1)
                            .in_planet_orbit(1, 1)
                            .build();
  god_g.set_scope_ship(god_gone);
  ctx.em.mutate_ship(god_gone, [&](Ship& s) { ctx.em.destroy_ship(s); });
  ctx.assert_dispatch_rejected(god_g, "fix ship fuel 10");
  test::expect_contains(
      god_g.out.str(),
      std::format("Ship #{} no longer exists; scope reset to /Sol/Earth",
                  god_gone));

  // Deep-space carrier (storbits == 0) with berthed shuttle: scrapping the
  // berthed shuttle deducts Universe AP cleanly without calling peek_star(0),
  // and `scrap *` at LEVEL_SHIP only scraps ships in that carrier's scope.
  const auto deep_hab = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                            .owned_by(scrap_player, 1)
                            .in_deep_space()
                            .with_crew(50, 0)
                            .with_max_hangar(100)
                            .build();
  const auto deep_shuttle = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                .owned_by(scrap_player, 1)
                                .in_deep_space()
                                .with_crew(2, 0)
                                .build();
  const auto distant_probe = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                                 .owned_by(scrap_player, 1)
                                 .in_star_orbit(1)
                                 .build();
  test::expect_true(ctx.em.dock_carrier(deep_shuttle, deep_hab).has_value());
  ctx.em.mutate_universe([](Universe& u) { u.set_AP(scrap_player, 5); });
  g.set_scope_ship(deep_hab);
  ctx.assert_dispatch_success(g, std::format("scrap #{}", deep_shuttle.value),
                              0);
  test::expect_eq(ctx.em.peek_universe()->get_AP(scrap_player), 4);
  ctx.assert_dispatch_rejected(g, "scrap :");
  test::expect_true(ctx.em.peek_ship(distant_probe)->alive());

  ctx.verify_universe_invariants();
}

void test_scrap_god_ap_follows_session() {
  TestContext ctx;
  setup_scrap_galaxy(ctx);
  ctx.em.mutate_star(1, [](Star& s) {
    s.set_AP(player_t{1}, 0);
    s.set_AP(scrap_player, 0);
  });
  const auto probe = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                         .owned_by(scrap_player, governor_t{1})
                         .in_star_orbit(1)
                         .build();

  // RaceRole::God without god=true does not bypass star AP deduction.
  const Race deity = *ctx.em.peek_race(player_t{1});
  ctx.em.mutate_ship(probe, [&](Ship& s) {
    const auto res = scrap_single_ship(ctx.em, s, deity, /*god=*/false);
    test::expect_false(res.has_value());
    test::expect_eq(res.error(), ScrapError::InsufficientStarAp);
  });
  test::expect_true(ctx.em.peek_ship(probe)->alive());

  // Mortal race with g.god()==true bypasses star AP via scrap.cc forwarding.
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, scrap_player, governor_t{1});
  ctx.setup_game_obj(g, scrap_player, governor_t{1});
  g.set_scope_star(1);
  g.set_god(true);
  ctx.assert_dispatch_success(g, std::format("scrap #{}", probe.value), 0);
  test::expect_eq(ctx.em.peek_star(1)->AP(scrap_player), 0);
  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_scrap_happy_paths();
  test_scrap_docked_capacity_clamping();
  test_scrap_landed_sectors_and_spaceborne();
  test_scrap_toxic_waste_warning();
  test_scrap_insufficient_ap();
  test_scrap_domain_errors();
  test_scrap_query_and_scope_reconciliation();
  test_scrap_god_ap_follows_session();

  std::println(std::cout, "✓ scrap_test passed!");
  return 0;
}
