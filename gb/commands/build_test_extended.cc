// SPDX-License-Identifier: Apache-2.0
// Extended test coverage for build command

import dallib;
import gb.entities;
import gb.mechanics;
import gb.repositories;
import gb.services;
import test;
import commands;
import std;

// Helper to create test infrastructure
struct BuildTestFixture {
  TestContext ctx;
  Database& db = ctx.db;
  EntityManager& em = ctx.em;
  JsonStore store;
  starnum_t star_id{1};
  planetnum_t planet_id{1};
  player_t deity_id{1};
  player_t builder_id{2};
  player_t rival_id{3};

  BuildTestFixture() : store(ctx.db) {
    ctx.with_galaxy();
    TestWorldBuilder world(ctx);
    world.add_race("Builders", 500.0, false, builder_id);
    world.add_race("Rivals", 100.0, false, rival_id);
    ctx.with_populated_planet(star_id, planet_id, builder_id, 100,
                              Coordinates{5, 5});
    ctx.em.mutate_race(builder_id, [](Race& r) { r.set_tech(500.0); });
    ctx.em.mutate_universe([this](Universe& u) { u.set_AP(builder_id, 50); });
    ctx.em.mutate_star(star_id, [this](Star& s) {
      s.mark_explored_by(builder_id);
      s.mark_inhabited_by(builder_id);
      s.set_AP(builder_id, 50);
      s.set_AP(deity_id, 50);
    });
    ctx.em.mutate_planet(star_id, planet_id, [this](Planet& p) {
      p.mark_explored_by(builder_id);
      auto& builder_col = p.ensure_colony(builder_id);
      builder_col.drain_stockpile();
      builder_col.deposit_stockpile({.resources = 50000, .fuel = 10000});
      auto& deity_col = p.ensure_colony(deity_id);
      deity_col.drain_stockpile();
      deity_col.deposit_stockpile({.resources = 50000, .fuel = 10000});
    });
    ctx.em.mutate_sectormap(star_id, planet_id, [](SectorMap& smap) {
      smap.get(Coordinates{5, 5}).set_condition(SectorType::SEC_LAND);
    });
  }

  void init_game_obj(GameObj& g, ScopeLevel level = ScopeLevel::LEVEL_PLAN,
                     shipnum_t shipno = 0, player_t player = 2) {
    ctx.setup_game_obj(g, player, 1);
    switch (level) {
      case ScopeLevel::LEVEL_UNIV:
        g.set_scope_univ();
        break;
      case ScopeLevel::LEVEL_STAR:
        g.set_scope_star(star_id);
        break;
      case ScopeLevel::LEVEL_PLAN:
        g.set_scope_planet(star_id, planet_id);
        break;
      case ScopeLevel::LEVEL_SHIP:
        g.set_scope_ship(shipno);
        break;
    }
  }

  shipnum_t count_ships() {
    return em.num_ships();
  }

  const Ship* get_ship(shipnum_t num) {
    return em.peek_ship(num);
  }

  const Planet* get_planet() {
    return em.peek_planet(star_id, planet_id);
  }
};

// Test: Multiple ship builds on planet (count > 1)
// CRITICAL: Tests x,y coordinate persistence across loop iterations
void test_planet_multiple_builds() {
  BuildTestFixture fixture;
  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);
  fixture.init_game_obj(g);

  shipnum_t initial_ships = fixture.count_ships();
  resource_t initial_resource = fixture.get_planet()
                                    ->colony(fixture.builder_id)
                                    .commodity(CommodType::RESOURCE);

  // Build 5 probes at sector 5,5
  command_t argv = {"build", ":", "5,5", "5"};
  GB::commands::dispatch_command(g, GB::commands::build_cmd, argv);

  // Clear cache to ensure fresh read from DB
  fixture.em.clear_cache();

  // Verify 5 ships were created
  shipnum_t ship_count = fixture.count_ships();
  test::expect_eq(ship_count, shipnum_t{initial_ships.value + 5});

  // Verify all ships at same location (assigned lowest available IDs 1..5)
  for (shipnum_t i = 1; i <= 5; i++) {
    const auto* ship = fixture.get_ship(i);
    test::expect_ne(ship, nullptr);
    test::expect_eq(ship->land_coords(), Coordinates(5, 5));
    test::expect_eq(ship->whatorbits(), ScopeLevel::LEVEL_PLAN);
  }

  // Verify resources deducted for all 5 ships
  const auto* planet = fixture.get_planet();
  const auto* race = fixture.em.peek_race(fixture.builder_id);
  resource_t cost_per_probe = Shipcost(ShipType::OTYPE_PROBE, *race);
  resource_t expected_resource = initial_resource - (5 * cost_per_probe);
  test::expect_eq(
      planet->colony(fixture.builder_id).commodity(CommodType::RESOURCE),
      expected_resource);

  std::println(std::cout, "✓ Planet multiple builds test passed");
}

// Test: Factory building multiple ships
void test_factory_multiple_builds() {
  BuildTestFixture fixture;
  shipnum_t initial_ships = fixture.count_ships();

  // Create a factory ship landed at 5,5 configured to build shuttles
  shipnum_t factory_num =
      TestShipBuilder(fixture.em, ShipType::OTYPE_FACTORY)
          .owned_by(fixture.builder_id, 1)
          .landed_on(fixture.star_id, fixture.planet_id, {5, 5})
          .with_resource(10000)
          .with_crew(100, 0)
          .with_on(true)
          .with_build_type(ShipType::STYPE_SHUTTLE)
          .build();

  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, factory_num);

  // Factory builds 3 ships
  command_t argv = {"build", "3"};
  GB::commands::dispatch_command(g, GB::commands::build_cmd, argv);

  fixture.em.clear_cache();

  // Verify ships created (1 factory + 3 built ships)
  shipnum_t ship_count = fixture.count_ships();
  test::expect_eq(ship_count, shipnum_t{initial_ships.value + 4});

  // Verify all built ships at factory's landed coordinates (5,5)
  for (shipnum_t i{factory_num.value + 1};
       i <= shipnum_t{factory_num.value + 3}; i++) {
    const auto* ship = fixture.get_ship(i);
    test::expect_ne(ship, nullptr);
    test::expect_eq(ship->land_coords(), Coordinates(5, 5));
  }

  std::println(std::cout, "✓ Factory multiple builds test passed");
}

// Test: Invalid sector coordinates
void test_invalid_coordinates() {
  BuildTestFixture fixture;
  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);
  fixture.init_game_obj(g);

  // Out of bounds - negative
  {
    command_t argv = {"build", ":", "-1,5", "1"};
    GB::commands::dispatch_command(g, GB::commands::build_cmd, argv);
    std::string output = g.out.str();
    test::expect_contains(output, "Illegal sector");
    g.out.str("");
  }

  // Out of bounds - too large
  {
    command_t argv = {"build", ":", "25,25", "1"};  // Planet is 20x20
    GB::commands::dispatch_command(g, GB::commands::build_cmd, argv);
    std::string output = g.out.str();
    test::expect_contains(output, "Illegal sector");
    g.out.str("");
  }

  // Invalid format
  {
    command_t argv = {"build", ":", "abc", "1"};
    GB::commands::dispatch_command(g, GB::commands::build_cmd, argv);
    std::string output = g.out.str();
    test::expect_contains(output, "Invalid sector format");
    g.out.str("");
  }

  std::println(std::cout, "✓ Invalid coordinates test passed");
}

// Test: Wrong scope level
void test_wrong_scope() {
  BuildTestFixture fixture;
  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);
  fixture.init_game_obj(g, ScopeLevel::LEVEL_UNIV);

  command_t argv = {"build", ":", "5,5", "1"};
  GB::commands::dispatch_command(g, GB::commands::build_cmd, argv);

  std::string output = g.out.str();
  test::expect_contains(output, "change scope");

  std::println(std::cout, "✓ Wrong scope test passed");
}

// Test: Ship cannot be built by planet and planet error conditions
void test_invalid_ship_for_planet() {
  BuildTestFixture fixture;
  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);
  fixture.init_game_obj(g);

  // 0. Empty ship type token and empty argument list fail safely
  {
    g.out.str("");
    test::expect_false(GB::commands::dispatch_command(
        g, GB::commands::build_cmd, {"build", ""}));
    test::expect_contains(g.out.str(), "No such ship type.");
  }
  {
    g.out.str("");
    test::expect_false(
        GB::commands::dispatch_command(g, GB::commands::build_cmd, {"build"}));
    test::expect_contains(g.out.str(), "Build what?");
  }

  // 1. Unknown ship type
  {
    g.out.str("");
    GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                   {"build", "9", "5,5", "1"});
    test::expect_contains(g.out.str(), "No such ship type.");
  }

  // 2. Dreadnought ('D') cannot be built on planets (requires Factory)
  {
    g.out.str("");
    GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                   {"build", "D", "5,5", "1"});
    test::expect_contains(g.out.str(),
                          "This ship cannot be built by a planet.");
  }

  // 3. Zero builds count
  {
    g.out.str("");
    GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                   {"build", ":", "5,5", "0"});
    test::expect_contains(g.out.str(),
                          "Invalid count: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: build ");
  }

  // 4. Autoloading enabled on planet build
  {
    fixture.em.mutate_race(fixture.builder_id,
                           [](Race& r) { r.leader().toggle.autoload = true; });
    fixture.init_game_obj(g);
    g.out.str("");
    GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                   {"build", ":", "5,5", "1"});
    test::expect_contains(g.out.str(), "Loaded with");
  }

  std::println(std::cout, "✓ Invalid ship for planet and autoload test passed");
}

// Test: Insufficient hangar space
void test_insufficient_hangar_space() {
  BuildTestFixture fixture;

  // Create a small ship with limited hangar space
  shipnum_t builder_num = TestShipBuilder(fixture.em, ShipType::STYPE_HABITAT)
                              .owned_by(fixture.builder_id, 1)
                              .in_star_orbit(fixture.star_id)
                              .with_resource(10000)
                              .with_max_hangar(1)
                              .with_hangar(1)
                              .with_crew(100, 0)
                              .build();

  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, builder_num);

  // Try to build a probe that won't fit in the hangar
  GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                 {"build", ":", "1"});
  test::expect_contains(g.out.str(), "Not enough hangar space.");

  std::println(std::cout, "✓ Insufficient hangar space test passed");
}

void test_ship_build_error_paths() {
  BuildTestFixture fixture;
  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);

  // 1. Unlanded factory cannot build
  shipnum_t factory_id = TestShipBuilder(fixture.em, ShipType::OTYPE_FACTORY)
                             .owned_by(fixture.builder_id, 1)
                             .in_star_orbit(fixture.star_id)
                             .with_resource(1000)
                             .with_crew(100, 0)
                             .with_on(true)
                             .with_build_type(ShipType::STYPE_SHUTTLE)
                             .build();

  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, factory_id);
  g.out.str("");
  GB::commands::dispatch_command(g, GB::commands::build_cmd, {"build", "1"});
  test::expect_contains(g.out.str(), "Factories must be landed on a planet.");

  // 2. Landed shuttle cannot build
  shipnum_t shuttle_id =
      TestShipBuilder(fixture.em, ShipType::STYPE_SHUTTLE)
          .owned_by(fixture.builder_id, 1)
          .landed_on(fixture.star_id, fixture.planet_id, {5, 5})
          .with_resource(1000)
          .with_crew(50, 0)
          .build();

  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, shuttle_id);
  g.out.str("");
  GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                 {"build", "H", "1"});
  test::expect_contains(g.out.str(), "This ship cannot build when landed.");

  // 3. Habitat ship build with autoload enabled and low tech error
  shipnum_t hab_id = TestShipBuilder(fixture.em, ShipType::STYPE_HABITAT)
                         .owned_by(fixture.builder_id, 1)
                         .in_star_orbit(fixture.star_id)
                         .with_resource(50000)
                         .with_max_hangar(500)
                         .with_hangar(0)
                         .with_crew(100, 0)
                         .with_fuel(500.0)
                         .build();

  fixture.em.mutate_race(fixture.builder_id,
                         [](Race& r) { r.leader().toggle.autoload = true; });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_id);

  // Autoloaded build of Space Probe (':') inside Habitat
  g.out.str("");
  GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                 {"build", ":", "1"});
  test::expect_contains(g.out.str(), "Loaded with");

  // Insufficient tech error when race tech is lowered
  fixture.em.mutate_race(fixture.builder_id, [](Race& r) { r.set_tech(1.0); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_id);
  g.out.str("");
  GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                 {"build", ":", "1"});
  test::expect_contains(g.out.str(), "engineering technology needed");

  std::println(std::cout, "✓ Ship build error and autoload paths test passed");
}

void test_build_info_and_json_presentation() {
  BuildTestFixture fixture;
  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);
  fixture.init_game_obj(g);

  // 1. "build ?" in ASCII and JSON modes for mortal without pods, mortal with
  // pods, and Deity (player 1)
  fixture.em.mutate_race(fixture.builder_id,
                         [](Race& r) { r.set_pods(false); });
  fixture.init_game_obj(g);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "?"}));
  test::expect_contains(g.out.str(), "Default ship parameters");

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "?"}));
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Default ship parameters");

  fixture.em.mutate_race(fixture.deity_id, [](Race& r) { r.set_pods(true); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_PLAN, 0, fixture.deity_id);
  g.set_ui_mode(UiMode::ASCII);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "?"}));
  test::expect_contains(g.out.str(), "Spore pod");

  // 2. "build ? <type>" for unprogrammed ship ('-'), 0 builders ('F'), 1
  // builder ('D'), and multiple builders (':') with custom ShipExam description
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "?", "-"}));
  test::expect_contains(g.out.str(),
                        "This ship type has not been programmed.\n");

  ShipExamRepository exams(fixture.store);
  exams.save(ShipExam{.ship_type = ShipType::OTYPE_FACTORY,
                      .name = "Factory",
                      .description = "Custom factory description no newline"});
  exams.save(ShipExam{.ship_type = ShipType::STYPE_DREADNT,
                      .name = "Dreadnaught",
                      .description = "Custom dread description\n"});
  fixture.em.clear_cache();
  fixture.init_game_obj(g);

  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "?", "F"}));
  test::expect_contains(g.out.str(), "Custom factory description no newline\n");
  test::expect_contains(g.out.str(), "Can be constructed on planet.");

  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "?", "D"}));
  test::expect_contains(g.out.str(), "Custom dread description\n");
  test::expect_contains(g.out.str(), "Can be built by F type ships.\n");

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "?", ":"}));
  test::expect_contains(g.out.str(), R"("type":"message")");

  std::println(std::cout, "✓ Build info and JSON presentation test passed");
}

void test_planet_and_factory_mcdc_branches() {
  BuildTestFixture fixture;
  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);

  // 1. Non-numeric and trailing-garbage build counts handled safely via
  // parse_int
  fixture.init_game_obj(g);
  for (const auto& bad : {"abc", "2abc"}) {
    g.out.str("");
    test::expect_false(GB::commands::dispatch_command(
        g, GB::commands::build_cmd, {"build", ":", "5,5", bad}));
    test::expect_contains(g.out.str(),
                          "Invalid count: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: build ");
  }

  // 2. Planet build on wasted sector rejected for mortal, allowed for Deity
  fixture.em.mutate_sectormap(
      fixture.star_id, fixture.planet_id, [&](SectorMap& smap) {
        smap.get(Coordinates{6, 6}).set_owner(fixture.builder_id);
        smap.get(Coordinates{6, 6}).set_popn_exact(50);
        smap.get(Coordinates{6, 6}).set_condition(SectorType::SEC_WASTED);
      });
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(
      g, GB::commands::build_cmd, {"build", ":", "6,6", "1"}));
  test::expect_contains(g.out.str(), "You can't build on wasted sectors.\n");

  // Deity (player 1) bypasses can_build_this, can_build_on_planet,
  // can_build_at_planet, and can_build_on_sector, and skips autoloading even
  // when autoload toggle is on
  fixture.em.mutate_race(fixture.deity_id, [](Race& r) {
    r.set_pods(false);
    r.governor(1).toggle.autoload = true;
  });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_PLAN, 0, fixture.deity_id);
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "p", "6,6", "1"}));
  test::expect_contains(g.out.str(), R"("type":"message")");
  g.set_ui_mode(UiMode::ASCII);

  // Mortal with AVPM building OTYPE_TRANSDEV ('[') skips autoloading
  fixture.em.mutate_race(fixture.builder_id, [](Race& r) {
    r.set_discovery(&TechDiscoveries::avpm);
    r.governor(1).toggle.autoload = true;
  });
  fixture.init_game_obj(g);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "[", "5,5", "1"}));
  test::expect_contains(g.out.str(), "Loaded with 0 crew and 0.0 fuel.\n");

  // 3. Factory validation and execution branches
  shipnum_t undesignated_fac =
      TestShipBuilder(fixture.em, ShipType::OTYPE_FACTORY)
          .owned_by(fixture.builder_id, 1)
          .landed_on(fixture.star_id, fixture.planet_id, {5, 5})
          .with_resource(1000)
          .with_crew(100, 0)
          .with_on(true)
          .build();
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, undesignated_fac);

  // Negative count ("build -1") and legacy extra arg ("build x 0") on factory
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "-1"}));
  test::expect_contains(g.out.str(),
                        "Invalid count: expected a positive integer.");
  test::expect_contains(g.out.str(), "Syntax: build ");

  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "x", "0"}));
  test::expect_contains(g.out.str(),
                        "Invalid count: expected a positive integer.");
  test::expect_contains(g.out.str(), "Syntax: build ");

  // Undesignated factory
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(
      g.out.str(),
      "This factory has not been designated to build a ship type.\n");

  // Non-factory-buildable blueprint (e.g. Probe) rejected on mortal factory
  shipnum_t bad_fac = TestShipBuilder(fixture.em, ShipType::OTYPE_FACTORY)
                          .owned_by(fixture.builder_id, 1)
                          .landed_on(fixture.star_id, fixture.planet_id, {5, 5})
                          .with_resource(1000)
                          .with_crew(100, 0)
                          .with_on(true)
                          .with_build_type(ShipType::OTYPE_PROBE)
                          .build();
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, bad_fac);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(),
                        "This ship type cannot be built by a Factory.");

  // Designated factory: tech check, planet check, sector check, resource check,
  // AP check, and autoloading
  shipnum_t fac_id = TestShipBuilder(fixture.em, ShipType::OTYPE_FACTORY)
                         .owned_by(fixture.builder_id, 1)
                         .landed_on(fixture.star_id, fixture.planet_id, {5, 5})
                         .with_resource(1000)
                         .with_crew(100, 0)
                         .with_on(true)
                         .with_build_type(ShipType::STYPE_SHUTTLE)
                         .build();

  fixture.em.mutate_race(fixture.builder_id, [](Race& r) { r.set_tech(1.0); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, fac_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(), "engineering technology needed");

  // Deity (player 1) bypasses tech check on factory
  shipnum_t god_fac_id =
      TestShipBuilder(fixture.em, ShipType::OTYPE_FACTORY)
          .owned_by(fixture.deity_id, 1)
          .landed_on(fixture.star_id, fixture.planet_id, {5, 5})
          .with_resource(1000)
          .with_crew(100, 0)
          .with_on(true)
          .with_build_type(ShipType::STYPE_SHUTTLE)
          .build();
  fixture.em.mutate_race(fixture.deity_id, [](Race& r) { r.set_tech(0.0); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, god_fac_id,
                        fixture.deity_id);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "1"}));

  // Restore mortal with high tech
  fixture.em.mutate_race(fixture.builder_id, [](Race& r) {
    r.set_tech(500.0);
    r.governor(1).toggle.autoload = true;
  });

  // Enslaved planet blocks factory build
  fixture.em.mutate_planet(fixture.star_id, fixture.planet_id,
                           [&](Planet& p) { p.enslave_to(fixture.rival_id); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, fac_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(), "You can't build that here.\n");
  fixture.em.mutate_planet(fixture.star_id, fixture.planet_id,
                           [](Planet& p) { p.free_slaves(); });

  // Wasted sector blocks factory build
  fixture.em.mutate_sectormap(
      fixture.star_id, fixture.planet_id, [](SectorMap& smap) {
        smap.get(Coordinates{5, 5}).set_condition(SectorType::SEC_WASTED);
      });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, fac_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(), "You can't build on wasted sectors.\n");
  fixture.em.mutate_sectormap(
      fixture.star_id, fixture.planet_id, [](SectorMap& smap) {
        smap.get(Coordinates{5, 5}).set_condition(SectorType::SEC_LAND);
      });

  // Insufficient planet resources on factory build
  fixture.em.mutate_planet(fixture.star_id, fixture.planet_id, [&](Planet& p) {
    auto& col = p.ensure_colony(fixture.builder_id);
    (void)col.withdraw_up_to(CommodType::RESOURCE,
                             col.commodity(CommodType::RESOURCE));
  });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, fac_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(), "You need");
  fixture.em.mutate_planet(fixture.star_id, fixture.planet_id, [&](Planet& p) {
    p.ensure_colony(fixture.builder_id).deposit(CommodType::RESOURCE, 50000);
  });

  // Insufficient star AP on factory build
  fixture.em.mutate_star(fixture.star_id,
                         [&](Star& s) { s.set_AP(fixture.builder_id, 0); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, fac_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(), "You don't have 1 action points there.\n");
  fixture.em.mutate_star(fixture.star_id,
                         [&](Star& s) { s.set_AP(fixture.builder_id, 50); });

  // Autoload on factory build
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, fac_id);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "1"}));
  test::expect_contains(g.out.str(), "Loaded with");

  std::println(std::cout, "✓ Planet and factory MC/DC branches test passed");
}

void test_non_factory_ship_mcdc_and_hangar_accounting() {
  BuildTestFixture fixture;
  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);

  // 1. Cargo ship landed vs in orbit
  shipnum_t cargo_landed =
      TestShipBuilder(fixture.em, ShipType::STYPE_CARGO)
          .owned_by(fixture.builder_id, 1)
          .landed_on(fixture.star_id, fixture.planet_id, {5, 5})
          .with_resource(50000)
          .with_crew(50, 0)
          .build();
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, cargo_landed);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "H", "1"}));
  test::expect_contains(g.out.str(), "This ship cannot build when landed.\n");

  // 2. Non-factory ship validation errors: missing arg, invalid type, cannot
  // build on ship, zero count (3 args and 4 args)
  shipnum_t hab_id = TestShipBuilder(fixture.em, ShipType::STYPE_HABITAT)
                         .owned_by(fixture.builder_id, 1)
                         .in_star_orbit(fixture.star_id)
                         .with_resource(50000)
                         .with_max_hangar(500)
                         .with_hangar(0)
                         .with_crew(100, 0)
                         .build();
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_id);

  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, GB::commands::build_cmd, {"build"}));
  test::expect_contains(g.out.str(), "Build what?\n");

  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "9"}));
  test::expect_contains(g.out.str(), "No such ship type.\n");

  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "D"}));
  test::expect_contains(g.out.str(), "This ship type cannot be built by a");

  // Unprogrammed OTYPE_OMCL ('l') is rejected inside a Habitat via
  // can_build_this()
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "l", "1"}));
  test::expect_contains(g.out.str(), "This ship type has not been programmed.");

  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", ":", "0"}));
  test::expect_contains(g.out.str(),
                        "Invalid count: expected a positive integer.");
  test::expect_contains(g.out.str(), "Syntax: build ");

  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(
      g, GB::commands::build_cmd, {"build", ":", "0,0", "0"}));
  test::expect_contains(g.out.str(),
                        "Invalid count: expected a positive integer.");
  test::expect_contains(g.out.str(), "Syntax: build ");

  // 3. Insufficient ship resources, insufficient star AP, insufficient univ AP
  fixture.em.mutate_ship(hab_id, [](Ship& s) { s.admin_override_resource(0); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", ":", "1"}));
  test::expect_contains(g.out.str(), "to construct the ship.\n");
  fixture.em.mutate_ship(hab_id, [](Ship& s) {
    s.set_max_resource(50000);
    s.admin_override_resource(50000);
  });

  fixture.em.mutate_star(fixture.star_id,
                         [&](Star& s) { s.set_AP(fixture.builder_id, 0); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", ":", "1"}));
  test::expect_contains(g.out.str(), "You don't have 1 action points there.\n");
  fixture.em.mutate_star(fixture.star_id,
                         [&](Star& s) { s.set_AP(fixture.builder_id, 50); });

  shipnum_t univ_hab = TestShipBuilder(fixture.em, ShipType::STYPE_HABITAT)
                           .owned_by(fixture.builder_id, 1)
                           .in_deep_space()
                           .with_resource(50000)
                           .with_max_hangar(500)
                           .with_hangar(0)
                           .with_crew(100, 0)
                           .build();
  fixture.em.mutate_universe(
      [&](Universe& u) { u.set_AP(fixture.builder_id, 0); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, univ_hab);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", ":", "1"}));
  test::expect_contains(g.out.str(), "You need 1 universe action point.\n");

  // Shuttle building outside (plan.outside == true) in deep space deducts
  // Universe AP rather than looking up star 0
  shipnum_t univ_shuttle = TestShipBuilder(fixture.em, ShipType::STYPE_SHUTTLE)
                               .owned_by(fixture.builder_id, 1)
                               .in_deep_space({123.0, 456.0})
                               .with_resource(5000)
                               .with_crew(20, 0)
                               .build();
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, univ_shuttle);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "S", "1"}));
  test::expect_contains(g.out.str(), "You need 1 universe action point.\n");

  fixture.em.mutate_universe(
      [&](Universe& u) { u.set_AP(fixture.builder_id, 2); });
  const shipnum_t expected_station_id = fixture.em.next_available_ship_number();
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "S", "1"}));
  test::expect_eq(fixture.em.peek_universe()->AP(fixture.builder_id), ap_t{1});
  const auto* built_station = fixture.get_ship(expected_station_id);
  test::expect_eq(built_station->type(), ShipType::STYPE_STATION);
  test::expect_eq(built_station->whatorbits(), ScopeLevel::LEVEL_UNIV);
  test::expect_eq(built_station->coordinates(),
                  UniverseCoordinates{123.0, 456.0});

  // 4. Hangar space accounting across multi-ship build loop
  const auto probe_size =
      getship(ShipType::OTYPE_PROBE, *fixture.em.peek_race(fixture.builder_id))
          ->size();
  shipnum_t tight_hab = TestShipBuilder(fixture.em, ShipType::STYPE_HABITAT)
                            .owned_by(fixture.builder_id, 1)
                            .in_star_orbit(fixture.star_id)
                            .with_resource(50000)
                            .with_max_hangar(probe_size)
                            .with_hangar(0)
                            .with_crew(100, 0)
                            .build();
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, tight_hab);
  g.out.str("");
  // Request 2 probes when hangar only fits 1: first succeeds, second stops with
  // "Not enough hangar space."
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", ":", "2"}));
  test::expect_contains(g.out.str(), "built at a cost of");
  test::expect_contains(g.out.str(), "Not enough hangar space.\n");
  test::expect_eq(fixture.get_ship(tight_hab)->hangar(), probe_size);

  // 5. Online Factory berthed inside a Habitat builds into the Habitat hangar
  shipnum_t fac_hab = TestShipBuilder(fixture.em, ShipType::STYPE_HABITAT)
                          .owned_by(fixture.builder_id, 1)
                          .in_star_orbit(fixture.star_id)
                          .with_resource(500)
                          .with_fuel(200.0)
                          .with_max_hangar(100)
                          .with_hangar(15)
                          .with_crew(100, 0)
                          .build();
  auto hab_fac = TestShipBuilder(fixture.em, ShipType::OTYPE_FACTORY)
                     .owned_by(fixture.builder_id, 1)
                     .docked_to(fac_hab, fixture.star_id)
                     .with_crew(20, 0)
                     .with_damage(0)
                     .with_on(true)
                     .build_handle();
  hab_fac->as<FactoryShip>()->configure_blueprint(
      ShipType::STYPE_SHUTTLE, fixture.em.peek_race(fixture.builder_id));
  const shipnum_t hab_fac_id = hab_fac->number();
  hab_fac.save();

  fixture.em.mutate_star(fixture.star_id,
                         [&](Star& s) { s.set_AP(fixture.builder_id, 0); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_fac_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(), "You don't have 1 action points there.\n");
  fixture.em.mutate_star(fixture.star_id,
                         [&](Star& s) { s.set_AP(fixture.builder_id, 50); });

  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_fac_id);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "2"}));
  test::expect_eq(fixture.em.ships_in_hangar(fac_hab).size(), 3U);
  test::expect_lt(fixture.get_ship(fac_hab)->resource(), 500);
  test::expect_gt(fixture.get_ship(fac_hab)->hangar(), 15);

  fixture.em.mutate_ship(fac_hab, [](Ship& s) { s.enter_deep_space(); });
  fixture.em.mutate_universe(
      [&](Universe& u) { u.set_AP(fixture.builder_id, 0); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_fac_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(), "You need 1 universe action point.\n");
  fixture.em.mutate_universe(
      [&](Universe& u) { u.set_AP(fixture.builder_id, 50); });
  fixture.em.mutate_ship(fac_hab,
                         [&](Ship& s) { s.enter_star_orbit(fixture.star_id); });

  // Online Factory berthed inside a non-Habitat carrier is rejected
  shipnum_t carrier_id = TestShipBuilder(fixture.em, ShipType::STYPE_CARRIER)
                             .owned_by(fixture.builder_id, 1)
                             .in_star_orbit(fixture.star_id)
                             .with_max_hangar(200)
                             .with_crew(30, 0)
                             .build();
  fixture.em.mutate_ship(hab_fac_id,
                         [&](Ship& s) { s.dock_into_carrier(carrier_id); });
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_fac_id);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(), "Factories must be landed on a planet.\n");

  std::println(std::cout,
               "✓ Non-factory ship MC/DC and hangar accounting test passed");
}

void test_multi_build_loop_revalidation() {
  BuildTestFixture fixture;
  auto& registry = get_test_session_registry();
  GameObj g(fixture.em, registry);

  // Enable autoload for builder_id Governor 1 so multi-build drains crew
  fixture.em.mutate_race(fixture.builder_id,
                         [](Race& r) { r.governor(1).toggle.autoload = true; });
  fixture.em.mutate_sectormap(fixture.star_id, fixture.planet_id,
                              [&](SectorMap& smap) {
                                auto& s = smap.get({3, 3});
                                s.set_condition(SectorType::SEC_LAND);
                                s.set_owner(fixture.builder_id);
                                s.set_popn_exact(100);
                              });

  // 1. Multi-count Quarry build stops at 1 Quarry on the same sector
  fixture.init_game_obj(g, ScopeLevel::LEVEL_PLAN);
  g.out.str("");
  const ap_t ap_before_quarry =
      fixture.em.peek_star(fixture.star_id)->AP(fixture.builder_id);
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "q", "3,3", "3"}));
  test::expect_contains(g.out.str(), "There already is a quarry here.\n");
  test::expect_eq(fixture.em.peek_star(fixture.star_id)->AP(fixture.builder_id),
                  ap_before_quarry - 1);

  // 2. Planet multi-build stops when autoload drains sector civilians to 0
  fixture.em.mutate_sectormap(fixture.star_id, fixture.planet_id,
                              [&](SectorMap& smap) {
                                auto& s = smap.get({4, 4});
                                s.set_condition(SectorType::SEC_LAND);
                                s.set_owner(fixture.builder_id);
                                s.set_popn_exact(5);
                              });
  g.out.str("");
  const ap_t ap_before_fac =
      fixture.em.peek_star(fixture.star_id)->AP(fixture.builder_id);
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "F", "4,4", "3"}));
  test::expect_contains(g.out.str(), "You have no more civs in the sector!\n");
  test::expect_eq(fixture.em.peek_star(fixture.star_id)->AP(fixture.builder_id),
                  ap_before_fac - 1);

  // 3. Ship multi-build stops when autoload drains builder crew to 0
  const shipnum_t hab_id = TestShipBuilder(fixture.em, ShipType::STYPE_HABITAT)
                               .owned_by(fixture.builder_id, 1)
                               .in_star_orbit(fixture.star_id)
                               .with_resource(5000)
                               .with_max_hangar(500)
                               .with_crew(5, 0)
                               .build();
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_id);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "F", "3"}));
  test::expect_eq(fixture.em.ships_in_hangar(hab_id).size(), 1U);
  test::expect_eq(fixture.get_ship(hab_id)->popn(), 0);

  // 4. Factory berthed inside a non-Habitat carrier or validated without EM
  // rejects with FactoryNotLanded; Deity builds bypass tech/crew/site checks
  const shipnum_t carrier_id =
      TestShipBuilder(fixture.em, ShipType::STYPE_CARRIER)
          .owned_by(fixture.builder_id, 1)
          .in_star_orbit(fixture.star_id)
          .with_max_hangar(200)
          .build();
  const shipnum_t carrier_fac =
      TestShipBuilder(fixture.em, ShipType::OTYPE_FACTORY)
          .owned_by(fixture.builder_id, 1)
          .docked_to(carrier_id, fixture.star_id)
          .with_build_type(ShipType::STYPE_SHUTTLE)
          .with_damage(0)
          .with_on(true)
          .build();
  test::expect_false(build_at_ship(fixture.builder_id, 1, false,
                                   *fixture.get_ship(carrier_fac), nullptr)
                         .has_value());
  test::expect_false(build_at_ship(fixture.builder_id, 1, false,
                                   *fixture.get_ship(carrier_fac), &fixture.em)
                         .has_value());

  // Online Habitat Factory with a ground-only (OTYPE_AFV) blueprint is
  // rejected before consuming Habitat resources or creating a trapped AFV
  const shipnum_t hab_afv_fac =
      TestShipBuilder(fixture.em, ShipType::OTYPE_FACTORY)
          .owned_by(fixture.builder_id, 1)
          .docked_to(hab_id, fixture.star_id)
          .with_build_type(ShipType::OTYPE_AFV)
          .with_crew(5, 0)
          .with_damage(0)
          .with_on(true)
          .build();
  const resource_t hab_res_before = fixture.get_ship(hab_id)->resource();
  const shipnum_t ships_before_afv = fixture.count_ships();
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, hab_afv_fac);
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                    {"build", "1"}));
  test::expect_contains(g.out.str(),
                        "Ground-only units cannot be built inside a Habitat.");
  test::expect_eq(fixture.get_ship(hab_id)->resource(), hab_res_before);
  test::expect_eq(fixture.count_ships(), ships_before_afv);

  fixture.em.mutate_race(fixture.deity_id, [](Race& r) { r.set_tech(0.0); });
  const shipnum_t god_hab_id =
      TestShipBuilder(fixture.em, ShipType::STYPE_HABITAT)
          .owned_by(fixture.deity_id, 1)
          .in_star_orbit(fixture.star_id)
          .with_resource(5000)
          .with_max_hangar(500)
          .with_crew(1, 0)
          .build();
  fixture.init_game_obj(g, ScopeLevel::LEVEL_SHIP, god_hab_id,
                        fixture.deity_id);
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "s", "1"}));
  fixture.init_game_obj(g, ScopeLevel::LEVEL_PLAN, 0, fixture.deity_id);
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::build_cmd,
                                                   {"build", "d", "4,4", "1"}));
}

int main() {
  try {
    std::println(std::cout, "Running extended build command tests...\n");

    // Phase 1: Critical multi-build tests
    test_planet_multiple_builds();
    test_factory_multiple_builds();

    // Phase 2: Error conditions and autoload paths
    test_invalid_coordinates();
    test_wrong_scope();
    test_invalid_ship_for_planet();
    test_insufficient_hangar_space();
    test_ship_build_error_paths();

    // Phase 3: Presentation and MC/DC coverage
    test_build_info_and_json_presentation();
    test_planet_and_factory_mcdc_branches();
    test_non_factory_ship_mcdc_and_hangar_accounting();
    test_multi_build_loop_revalidation();

    std::println(std::cout, "\n✅ All extended build tests passed!");
    return 0;
  } catch (const std::exception& e) {
    std::println(std::cerr, "Exception: {}", e.what());
    return 1;
  }
}
