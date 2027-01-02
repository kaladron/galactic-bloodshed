// SPDX-License-Identifier: Apache-2.0

/// \file test_context_test.cc
/// \brief Unit tests for TestContext and test expectation assertion utilities.

import commands;
import dallib;
import gb.entities;
import gb.presentation;
import gb.repositories;
import gb.services;
import test;
import std;

namespace {

bool mock_success_cmd(GB::commands::CommandArgs, GameObj& g) {
  g.out << "mock success\n";
  return true;
}

bool mock_failure_cmd(GB::commands::CommandArgs, GameObj& g) {
  g.out << "mock failure\n";
  return false;
}

void test_expectation_utilities() {
  std::println(std::cout,
               "Test: Modern expectation and diagnostic assertion utilities");

  // 1. Basic equality & inequality
  test::expect_eq(42, 42, "Integer equality");
  test::expect_eq(std::string("hello"), std::string("hello"),
                  "String equality");
  test::expect_ne(10, 20, "Integer inequality");

  // 2. Strong ID type comparisons (formats seamlessly)
  player_t p1{1};
  player_t p2{1};
  player_t p3{2};
  test::expect_eq(p1, p2, "Strong ID equality");
  test::expect_ne(p1, p3, "Strong ID inequality");

  starnum_t s1{0};
  test::expect_eq(s1, starnum_t{0}, "Starnum equality");

  // 3. Relational comparisons (ge, le, gt, lt)
  test::expect_ge(10, 10, "Greater or equal (equal case)");
  test::expect_ge(15, 10, "Greater or equal (greater case)");
  test::expect_le(10, 10, "Less or equal (equal case)");
  test::expect_le(5, 10, "Less or equal (less case)");
  test::expect_gt(15, 10, "Strictly greater");
  test::expect_lt(5, 10, "Strictly less");

  // 4. Boolean assertions
  test::expect_true(true, "True condition");
  test::expect_true(1 + 1 == 2, "Expression true");
  test::expect_false(false, "False condition");
  test::expect_false(1 + 1 == 3, "Expression false");

  // 5. String contains, non-containment, and non-overlapping occurrence counts
  std::string output = "Sector 5,5 colonized by player 2 (Federation)";
  test::expect_contains(output, "colonized by player 2", "Sub-string matching");
  test::expect_contains(output, "Federation");
  test::expect_not_contains(output, "Romulans", "Negative substring matching");
  test::expect_not_contains(output, R"("type":"session")");

  static_assert(test::count_occurrences("", "x") == 0);
  static_assert(test::count_occurrences("abc", "") == 0);
  static_assert(test::count_occurrences("abc", "z") == 0);
  static_assert(test::count_occurrences("x", "x") == 1);
  static_assert(test::count_occurrences("xx", "x") == 2);
  static_assert(test::count_occurrences("--a--", "--") == 2);
  static_assert(test::count_occurrences("aaaa", "aa") == 2);
  test::expect_count(output, "5", 2, "Exact substring count");
  test::expect_count(output, "Romulans", 0);

  // 6. Exception expectations
  test::expect_throws<std::runtime_error>(
      []() { throw std::runtime_error("Simulated domain error"); },
      "Expected std::runtime_error");

  test::expect_throws<EntityNotFoundError>(
      []() { throw EntityNotFoundError("Race not found: player=999"); },
      "Expected EntityNotFoundError");

  test::expect_no_throw(
      []() {
        int x = 10 + 20;
        (void)x;
      },
      "Expected safe lambda without exception");

  std::println(std::cout,
               "  ✓ All expectation utilities verified successfully");
}

void test_default_deity_seeded() {
  std::println(std::cout, "Test: TestContext seeds disembodied Player 1 Deity");
  TestContext ctx;

  const auto* deity = ctx.em.peek_race(player_t{1});
  test::expect_eq(deity->player_id(), player_t{1});
  test::expect_eq(deity->name(), "Deity");
  test::expect_true(deity->is_deity_race());
  test::expect_false(deity->guest());
  test::expect_eq(deity->password(), "godpass");
  test::expect_eq(deity->leader().password, "govpass");
  test::expect_eq(deity->gov_ship(), std::nullopt);
  test::expect_eq(deity->leader().default_level(), ScopeLevel::LEVEL_UNIV);
  test::expect_eq(deity->leader().default_star(), starnum_t{0});
  test::expect_eq(deity->leader().default_planet(), planetnum_t{0});
  test::expect_ne(ctx.em.peek_block(player_t{1}), nullptr);
  test::expect_ne(ctx.em.peek_power(player_t{1}), nullptr);
  test::expect_no_throw([&]() { ctx.verify_universe_invariants(); });
}

void test_test_context_dispatch_helpers() {
  std::println(std::cout,
               "Test: TestContext dispatch and AP accounting helpers");
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2}));

  // Setup Star 1 with 20 AP
  ctx.create_star("Sol", 1).with_ap(2, 20).build();

  // Setup Universe with 30 AP
  {
    JsonStore store(ctx.db);
    UniverseRepository universe_repo(store);
    Universe u{};
    u.set_AP(player_t{2}, 30);
    universe_repo.save(u);
  }

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, player_t{2}, governor_t{1});
  g.set_scope_star(1);

  GB::commands::CommandDescriptor star_cost_cmd{
      .name = "star_cost",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(5),
      .handler = &mock_success_cmd,
  };

  GB::commands::CommandDescriptor univ_cost_cmd{
      .name = "univ_cost",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_univ(10),
      .handler = &mock_success_cmd,
  };

  GB::commands::CommandDescriptor fail_cmd{
      .name = "fail_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(5),
      .handler = &mock_failure_cmd,
  };

  // 1. Success dispatch with star AP verification (20 -> 15)
  ctx.assert_dispatch_success(g, star_cost_cmd, "star_cost",
                              /*expected_star_ap_deducted=*/5);
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 15);
  test::expect_contains(g.out.str(), "mock success");

  // 2. Success dispatch with universe AP verification (30 -> 20)
  ctx.assert_dispatch_success(g, univ_cost_cmd, "univ_cost",
                              /*expected_star_ap_deducted=*/0,
                              /*expected_univ_ap_deducted=*/10);
  test::expect_eq(ctx.em.peek_universe()->get_AP(2), 20);

  // 3. Rejected dispatch due to handler returning false (AP remains 15)
  ctx.assert_dispatch_rejected(g, fail_cmd, "fail_cmd");
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 15);

  // 4. Rejected dispatch due to insufficient AP (have 15, need 50 -> remains
  // 15)
  GB::commands::CommandDescriptor expensive_cmd{
      .name = "expensive_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(50),
      .handler = &mock_success_cmd,
  };
  ctx.assert_dispatch_rejected(g, expensive_cmd, "expensive_cmd");
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 15);
}

void test_test_world_builder() {
  std::println(std::cout, "Test: TestWorldBuilder fixture creation");
  TestContext ctx;

  // Build custom solar system via TestWorldBuilder (2 races, 1 star, 1 planet)
  TestWorldBuilder(ctx)
      .add_race("Federation", 100.0, false)
      .add_race("Klingons", 100.0, false)
      .add_star("Sol", 100)
      .add_planet(1, PlanetType::EARTH, "Earth", 10, 10);

  // 1. Verify auto-assigned Player 2 & 3 races (leaving Player 1 untouched)
  test::expect_ne(ctx.em.peek_race(player_t{1})->name(), "Federation");
  const auto* r2 = ctx.em.peek_race(2);
  test::expect_true(r2 != nullptr, "Race 2 must exist");
  test::expect_eq(r2->name(), "Federation");
  test::expect_eq(r2->player_id(), player_t{2});
  test::expect_eq(r2->tech(), 100.0);
  test::expect_false(r2->guest());

  const auto* r3 = ctx.em.peek_race(3);
  test::expect_true(r3 != nullptr, "Race 3 must exist");
  test::expect_eq(r3->name(), "Klingons");
  test::expect_eq(r3->player_id(), player_t{3});
  test::expect_true(
      ctx.em.peek_block(player_t{2})->is_member(player_t{2}),
      "TestWorldBuilder must register self-membership on Block 2");
  test::expect_true(
      ctx.em.peek_block(player_t{3})->is_member(player_t{3}),
      "TestWorldBuilder must register self-membership on Block 3");

  // 2. Verify Star 1 auto-exploration and AP
  const auto* star = ctx.em.peek_star(1);
  test::expect_true(star != nullptr, "Star 1 must exist");
  test::expect_eq(star->get_name(), "Sol");
  test::expect_false(star->is_explored_by(player_t{1}),
                     "Player 1 must not be auto-assigned by TestWorldBuilder");
  test::expect_true(star->is_explored_by(player_t{2}),
                    "Player 2 explored Star 1");
  test::expect_true(star->is_explored_by(player_t{3}),
                    "Player 3 explored Star 1");
  test::expect_false(star->has_AP(player_t{1}));
  test::expect_eq(star->AP(player_t{2}), 100);
  test::expect_eq(star->AP(player_t{3}), 100);

  // 3. Verify Planet 1,1 auto-exploration and SectorMap
  const auto* planet = ctx.em.peek_planet(1, 1);
  test::expect_true(planet != nullptr, "Planet /1/1 must exist");
  test::expect_eq(planet->type(), PlanetType::EARTH);
  test::expect_false(planet->is_explored_by(1));
  test::expect_false(planet->has_colony(1));
  test::expect_true(planet->is_explored_by(2));
  test::expect_true(planet->is_explored_by(3));
  test::expect_eq(planet->colony(2).commodity(CommodType::DESTRUCT), 1000);

  const auto* smap = ctx.em.peek_sectormap(1, 1);
  test::expect_true(smap != nullptr, "SectorMap for /1/1 must exist");
  test::expect_eq(smap->get(Coordinates{0, 0}).coords(), Coordinates{0, 0});

  std::println(std::cout, "  ✓ TestWorldBuilder verified successfully");
}

void test_test_ship_builder() {
  std::println(std::cout,
               "Test: TestShipBuilder canonical baseline construction");
  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder(ctx)
      .add_race("Federation", 100.0, false, 2)
      .add_race("Klingons", 100.0, false, 3);

  // 1. Battleship built with ShipTemplate defaults and star orbit
  shipnum_t bb_num = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                         .owned_by(2)
                         .named("USS Enterprise")
                         .in_star_orbit(1, 10.0, 20.0)
                         .build();

  test::expect_eq(bb_num, shipnum_t{1});
  const auto* bb = ctx.em.peek_ship(bb_num);
  test::expect_true(bb != nullptr, "Battleship must exist");
  test::expect_eq(bb->name(), "USS Enterprise");
  test::expect_eq(bb->type(), ShipType::STYPE_BATTLE);
  test::expect_eq(bb->owner(), player_t{2});
  const auto& battle_tmpl = ship_template(ShipType::STYPE_BATTLE);
  test::expect_eq(bb->armor(), battle_tmpl.base_armor);
  test::expect_eq(bb->max_crew(), battle_tmpl.max_crew);
  test::expect_eq(bb->max_fuel(), battle_tmpl.max_fuel);
  test::expect_eq(bb->fuel(), static_cast<double>(battle_tmpl.max_fuel));
  test::expect_true(bb->location() ==
                    ShipLocation{Spaceborne{InStar{starnum_t{1}}}});
  test::expect_eq(bb->orbited_star(), starnum_t{1});
  test::expect_eq(bb->coordinates(), UniverseCoordinates(10.0, 20.0));
  test::expect_true(std::holds_alternative<Spaceborne>(bb->location()));

  // 2. Landed transport with customized crew, resource, and damage
  Coordinates land_loc{3, 4};
  shipnum_t lander_num = TestShipBuilder(ctx.em, ShipType::STYPE_LANDER)
                             .owned_by(3)
                             .named("Bird of Prey")
                             .landed_on(1, 1, land_loc)
                             .with_crew(100, 50)
                             .with_resource(500)
                             .with_damage(15)
                             .with_cew(20, 1500)
                             .build();

  test::expect_eq(lander_num, shipnum_t{2});
  const auto* lander = ctx.em.peek_ship(lander_num);
  test::expect_true(lander != nullptr, "Lander must exist");
  test::expect_eq(lander->name(), "Bird of Prey");
  test::expect_true(
      lander->location() ==
      ShipLocation{Landed{.planet = PlanetId{starnum_t{1}, planetnum_t{1}},
                          .sector = lander->land_coords()}});
  test::expect_eq(lander->orbited_planet_id(),
                  PlanetId{starnum_t{1}, planetnum_t{1}});
  test::expect_true(std::holds_alternative<Landed>(lander->location()));
  test::expect_false(std::holds_alternative<Spaceborne>(lander->location()));
  test::expect_eq(lander->land_coords().x, 3);
  test::expect_eq(lander->land_coords().y, 4);
  test::expect_eq(lander->popn(), 100);
  test::expect_eq(lander->troops(), 50);
  test::expect_eq(lander->resource(), 500);
  test::expect_eq(lander->damage(), 15U);
  test::expect_eq(lander->cew(), 20U);
  test::expect_eq(lander->cew_range(), 1500U);

  // 3. Docked ship attached to parent ship
  shipnum_t fighter_num = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                              .owned_by(2)
                              .docked_to(bb_num)
                              .build();

  test::expect_eq(fighter_num, shipnum_t{3});
  const auto* fighter = ctx.em.peek_ship(fighter_num);
  test::expect_true(fighter != nullptr, "Fighter must exist");
  test::expect_true(fighter->location() == ShipLocation{Berthed{bb_num}});
  test::expect_eq(fighter->carrier_id(), bb_num);
  test::expect_true(std::holds_alternative<Berthed>(fighter->location()));
  test::expect_false(std::holds_alternative<Spaceborne>(fighter->location()));

  // 4. In-planet-orbit ship automatically resolves planet coordinates (Earth at
  // 100, 0)
  shipnum_t shuttle_num = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                              .owned_by(2)
                              .in_planet_orbit(1, 1)
                              .build();
  const auto* shuttle = ctx.em.peek_ship(shuttle_num);
  test::expect_true(shuttle != nullptr);
  test::expect_true(shuttle->location() ==
                    ShipLocation{Spaceborne{OrbitingPlanet{
                        PlanetId{starnum_t{1}, planetnum_t{1}}}}});
  test::expect_eq(shuttle->orbited_planet_id(),
                  PlanetId{starnum_t{1}, planetnum_t{1}});
  test::expect_eq(shuttle->coordinates(), UniverseCoordinates(100.0, 0.0));

  // Verify lander also resolved planet coordinates
  test::expect_eq(lander->coordinates(), UniverseCoordinates(100.0, 0.0));

  // 5. In-planet-orbit ship with explicit UniverseCoordinates
  shipnum_t univ_orbiter_num =
      TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
          .owned_by(2)
          .in_planet_orbit(1, 1, UniverseCoordinates{105.0, 5.0})
          .build();
  const auto* univ_orbiter = ctx.em.peek_ship(univ_orbiter_num);
  test::expect_true(univ_orbiter != nullptr);
  test::expect_eq(univ_orbiter->coordinates(), UniverseCoordinates(105.0, 5.0));

  // 6. In-planet-orbit ship with explicit SystemCoordinates (relative to star
  // at 0, 0)
  shipnum_t sys_orbiter_num =
      TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
          .owned_by(2)
          .in_planet_orbit(1, 1, SystemCoordinates{110.0, 10.0})
          .build();
  const auto* sys_orbiter = ctx.em.peek_ship(sys_orbiter_num);
  test::expect_true(sys_orbiter != nullptr);
  test::expect_eq(sys_orbiter->coordinates(), UniverseCoordinates(110.0, 10.0));

  // 7. Mine with size and on status
  shipnum_t mine_num = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                           .owned_by(2)
                           .with_destruct(10)
                           .with_size(15)
                           .with_on(true)
                           .build();
  const auto* mine = ctx.em.peek_ship(mine_num);
  test::expect_true(mine != nullptr);
  test::expect_eq(mine->size(), 15U);
  test::expect_true(mine->on());

  // 8. In-star-orbit ship with explicit SystemCoordinates
  shipnum_t star_sys_orbiter_num =
      TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
          .owned_by(2)
          .in_star_orbit(1, SystemCoordinates{50.0, 75.0})
          .build();
  const auto* star_sys_orbiter = ctx.em.peek_ship(star_sys_orbiter_num);
  test::expect_true(star_sys_orbiter != nullptr);
  test::expect_eq(star_sys_orbiter->coordinates(),
                  UniverseCoordinates(50.0, 75.0));

  []<typename Ctx = TestContext> {
    static_assert(!requires(Ctx& c, GameObj& g) { c.setup_game_obj(g); });
    static_assert(!requires(Ctx& c) { c.with_populated_planet(); });
    static_assert(!requires(Ctx& c) { c.with_populated_planet(starnum_t{1}); });
    static_assert(!requires(Ctx& c) {
      c.with_populated_planet(starnum_t{1}, planetnum_t{1});
    });
  }();

  // 9. Detached in-memory TestShipBuilder and order-independent mass invariants
  auto mem_order_a = TestShipBuilder(ShipType::STYPE_CRUISER)
                         .numbered(77)
                         .owned_by(2)
                         .with_fuel(200.0)
                         .with_resource(50)
                         .with_crew(20, 10)
                         .build_in_memory();
  auto mem_order_b = TestShipBuilder(ShipType::STYPE_CRUISER)
                         .numbered(77)
                         .owned_by(2)
                         .with_crew(20, 10)
                         .with_resource(50)
                         .with_fuel(200.0)
                         .build_in_memory();
  test::expect_eq(mem_order_a->number(), shipnum_t{77});
  test::expect_eq(mem_order_a->mass(), mem_order_a->local_mass());
  test::expect_eq(mem_order_a->mass(), mem_order_b->mass());

  // 10. Explicit ownership requirement and autonomous progenitor defaults
  test::expect_throws<std::logic_error>(
      [&] { (void)TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE).build(); });
  test::expect_throws<std::logic_error>([&] {
    (void)TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE).build_handle();
  });
  test::expect_throws<std::logic_error>(
      [] { (void)TestShipBuilder(ShipType::STYPE_SHUTTLE).build_in_memory(); });

  const auto wild_vn =
      TestShipBuilder(ShipType::OTYPE_VN).unowned().build_in_memory();
  test::expect_eq(wild_vn->owner(), std::nullopt);
  test::expect_eq(wild_vn->as<VonNeumannShip>()->progenitor(), std::nullopt);

  const auto owned_vn =
      TestShipBuilder(ShipType::OTYPE_VN).owned_by(3).build_in_memory();
  test::expect_eq(owned_vn->owner(), player_t{3});
  test::expect_eq(owned_vn->as<VonNeumannShip>()->progenitor(), player_t{3});

  const auto cleared_vn = TestShipBuilder(ShipType::OTYPE_VN)
                              .owned_by(3)
                              .unowned()
                              .build_in_memory();
  test::expect_eq(cleared_vn->owner(), std::nullopt);
  test::expect_eq(cleared_vn->as<VonNeumannShip>()->progenitor(), std::nullopt);

  const auto custom_before = TestShipBuilder(ShipType::OTYPE_VN)
                                 .with_special(MindData{.progenitor = 4})
                                 .owned_by(3)
                                 .build_in_memory();
  test::expect_eq(custom_before->as<VonNeumannShip>()->progenitor(),
                  player_t{4});

  const auto custom_before_unowned =
      TestShipBuilder(ShipType::OTYPE_VN)
          .with_special(MindData{.progenitor = 4})
          .unowned()
          .build_in_memory();
  test::expect_eq(custom_before_unowned->as<VonNeumannShip>()->progenitor(),
                  player_t{4});

  const auto custom_after = TestShipBuilder(ShipType::OTYPE_VN)
                                .owned_by(3)
                                .with_special(MindData{.progenitor = 4})
                                .build_in_memory();
  test::expect_eq(custom_after->as<VonNeumannShip>()->progenitor(),
                  player_t{4});

  std::println(std::cout, "  ✓ TestShipBuilder verified successfully");
}

void test_test_planet_builder() {
  std::println(std::cout, "Test: TestPlanetBuilder fluent construction");
  TestContext ctx;
  const auto races = ctx.with_races();

  // 1. Build a custom desert planet on Star 1 using create_planet
  planetnum_t ares_id =
      ctx.create_planet(1, PlanetType::MARS, Coordinates{6, 6})
          .named("Ares")
          .with_position(SystemCoordinates{200.0, 150.0})
          .with_toxicity(25)
          .with_temperature(65)
          .with_rtemp(60)
          .with_condition(AtmosphereConditions::CO2, 85)
          .with_tax(races.empire, 15, 20)
          .with_crystals(races.empire, 7)
          .with_enslaved_to(races.newcomer)
          .with_route(races.empire, 1, 2, 1, CommodityManifest::parse("fr"), {},
                      Coordinates{1, 1})
          .with_stockpiles(races.empire, 500, 300, 100)
          .with_explored(races.empire, true)
          .with_all_sectors(SectorType::SEC_DESERT, 40, 60, 80)
          .with_colony(races.empire, 2000, Coordinates{1, 1}, /*fert=*/80,
                       /*eff=*/100, /*res=*/150, /*troops=*/200)
          .build();

  test::expect_eq(ares_id, planetnum_t{3});
  const auto* ares = ctx.em.peek_planet(1, ares_id);
  test::expect_true(ares != nullptr, "Ares must exist");
  test::expect_eq(ares->type(), PlanetType::MARS);
  test::expect_eq(ares->dimensions().x, 6);
  test::expect_eq(ares->dimensions().y, 6);
  test::expect_eq(ares->system_coordinates(), SystemCoordinates{200.0, 150.0});
  test::expect_eq(ares->toxic(), 25);
  test::expect_eq(ares->temp(), 65);
  test::expect_eq(ares->rtemp(), 60);
  test::expect_eq(ares->conditions(AtmosphereConditions::CO2), 85);
  test::expect_eq(ares->slaved_to(), races.newcomer);
  const auto& ares_col = ares->colony(races.empire);
  test::expect_eq(ares_col.tax(), 15);
  test::expect_eq(ares_col.newtax(), 20);
  test::expect_eq(ares_col.commodity(CommodType::CRYSTAL), 7);
  const auto ares_rt = ares_col.find_route(1);
  test::expect_true(ares_rt.has_value());
  if (ares_rt) {
    test::expect_true(ares_rt->has_destination());
    test::expect_eq(ares_rt->destination(),
                    std::optional<PlanetTarget>{PlanetTarget{2, 1}});
  }
  test::expect_true(ares_col.explored());
  test::expect_eq(ares_col.commodity(CommodType::RESOURCE), 500);
  test::expect_eq(ares_col.commodity(CommodType::FUEL), 300);
  test::expect_eq(ares_col.commodity(CommodType::DESTRUCT), 100);
  test::expect_eq(ares->popn(), 2000);
  test::expect_eq(ares->troops(), 200);
  test::expect_eq(ares->sectors_owned_by(races.empire), 1);
  test::expect_eq(ares->colony(races.empire).popn(), 2000);
  test::expect_eq(ares->colony(races.empire).troops(), 200);

  // Verify SectorMap
  const auto* smap = ctx.em.peek_sectormap(1, ares_id);
  test::expect_true(smap != nullptr, "SectorMap must exist");
  const auto& capital = smap->get(Coordinates{1, 1});
  test::expect_eq(capital.get_owner(), races.empire);
  test::expect_eq(capital.get_popn(), 2000);
  test::expect_eq(capital.get_troops(), 200);
  test::expect_eq(capital.get_fert(), 80);
  test::expect_eq(capital.get_eff(), 100);
  test::expect_eq(capital.get_resource(), 150);

  const auto& wild = smap->get(Coordinates{0, 0});
  test::expect_eq(wild.get_condition(), SectorType::SEC_DESERT);
  test::expect_eq(wild.get_owner(), player_t{0});
  test::expect_eq(wild.get_fert(), 40);
  test::expect_eq(wild.get_eff(), 60);
  test::expect_eq(wild.get_resource(), 80);

  // Verify star planet name synchronized
  const auto* star = ctx.em.peek_star(1);
  test::expect_eq(star->get_planet_name(ares_id), "Ares");

  // Building a planet without .named() preserves an existing star name slot
  ctx.em.mutate_star(
      1, [](Star& s) { s.set_planet_name(planetnum_t{4}, "Preserved"); });
  const planetnum_t preserved_id =
      ctx.create_planet(1, PlanetType::EARTH, Coordinates{3, 3}, planetnum_t{4})
          .build();
  test::expect_eq(preserved_id, planetnum_t{4});
  test::expect_eq(ctx.em.peek_star(1)->get_planet_name(planetnum_t{4}),
                  "Preserved");

  // Verify TestStarBuilder fluent construction
  const auto* sirius = ctx.create_star("Sirius")
                           .with_position(500.0, -250.0)
                           .with_stability(80)
                           .with_nova_stage(2)
                           .with_temperature(120)
                           .with_gravity(2.5)
                           .with_ap(races.empire, 45)
                           .with_governor(races.empire, 2)
                           .with_explored(races.empire, true)
                           .with_inhabited(races.newcomer, true)
                           .with_planet_names({"Sirius-A", "Sirius-B"})
                           .build_and_peek();
  test::expect_true(sirius != nullptr, "Sirius must exist");
  test::expect_eq(sirius->star_id(), starnum_t{4});
  test::expect_eq(sirius->get_name(), "Sirius");
  test::expect_eq(sirius->coordinates(), UniverseCoordinates{500.0, -250.0});
  test::expect_eq(sirius->stability(), 80);
  test::expect_eq(sirius->nova_stage(), 2);
  test::expect_eq(sirius->temperature(), 120);
  test::expect_eq(sirius->gravity(), 2.5);
  test::expect_eq(sirius->AP(races.empire), 45);
  test::expect_eq(sirius->governor(races.empire), governor_t{2});
  test::expect_true(sirius->is_explored_by(races.empire));
  test::expect_true(sirius->is_inhabited_by(races.newcomer));
  test::expect_eq(sirius->numplanets(), 2);
  test::expect_eq(sirius->get_planet_name(1), "Sirius-A");
  test::expect_eq(sirius->get_planet_name(2), "Sirius-B");

  // Create planets for Sirius so universe invariants pass
  ctx.create_planet(4, PlanetType::GASGIANT, Coordinates{4, 4}, 1)
      .named("Sirius-A")
      .build();
  ctx.create_planet(4, PlanetType::ICEBALL, Coordinates{4, 4}, 2)
      .named("Sirius-B")
      .with_colony(races.newcomer, 100)
      .build();

  // Invariant verification across the universe
  test::expect_no_throw([&]() { ctx.verify_universe_invariants(); },
                        "TestPlanetBuilder must satisfy universe invariants");

  std::println(std::cout, "  ✓ TestPlanetBuilder verified successfully");
}

void test_recording_session_registry() {
  std::println(
      std::cout,
      "Test: RecordingSessionRegistry session and notification recording");
  RecordingSessionRegistry registry;

  // 1. Initial state
  test::expect_false(registry.update_in_progress());
  test::expect_true(registry.get_connected_sessions().empty());
  test::expect_true(registry.notifications.empty());

  // 2. Notification recording
  registry.notify_race(player_t{2}, "Planetary invasion detected!");
  registry.notify_player(player_t{3}, governor_t{1},
                         "Your treasury balance is low.");

  test::expect_eq(registry.notifications.size(), 2);
  test::expect_true(registry.has_received(player_t{2}, "Planetary invasion"));
  test::expect_true(registry.has_broadcast("invasion detected"));
  test::expect_true(registry.has_received(player_t{3}, "treasury balance"));
  test::expect_false(registry.has_received(player_t{4}, "Planetary invasion"));

  auto p2_msgs = registry.messages_for(player_t{2});
  test::expect_eq(p2_msgs.size(), 1);
  test::expect_eq(p2_msgs[0], "Planetary invasion detected!");

  registry.clear_notifications();
  test::expect_true(registry.notifications.empty());
  test::expect_false(registry.has_received(player_t{2}, "Planetary invasion"));

  // 3. Connected session queries
  registry.sessions = {
      SessionInfo{.player = 2, .governor = 1, .connected = true},
      SessionInfo{.player = 3, .governor = 2, .connected = false},
  };

  test::expect_true(registry.is_connected(player_t{2}, governor_t{1}));
  test::expect_false(registry.is_connected(player_t{3}, governor_t{2}));
  test::expect_false(registry.is_connected(player_t{4}, governor_t{1}));
  test::expect_eq(registry.get_connected_sessions().size(), 2);

  // 4. Update in progress flag
  registry.set_update_in_progress(true);
  test::expect_true(registry.update_in_progress());

  std::println(std::cout, "  ✓ RecordingSessionRegistry verified successfully");
}

void test_test_command_matrix() {
  std::println(std::cout, "Test: TestCommandMatrix 4-way runner");
  TestContext ctx;
  const auto races = ctx.with_races();

  const shipnum_t ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                                .owned_by(races.empire, 1)
                                .in_planet_orbit(1, 1)
                                .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_planet(PlanetId{1, 1});

  static auto matrix_cmd_handler = [](GB::commands::CommandArgs args,
                                      GameObj& g) {
    if (args.accept("bad")) {
      g.out << "Domain error occurred\n";
      return false;
    }
    g.present(GB::presentation::make_output_message("Command succeeded\n"));
    return true;
  };

  GB::commands::CommandDescriptor matrix_cmd{
      .name = "matrix_test_cmd",
      .roles = {.no_guests = true},
      .scopes = GB::commands::AllowedScopes::planet_only(),
      .ap = GB::commands::APCost::fixed_star(5),
      .min_args = 2,
      .handler = matrix_cmd_handler,
  };

  TestCommandMatrix(ctx, matrix_cmd)
      .with_valid_command("matrix_test_cmd good")
      .with_invalid_command("matrix_test_cmd bad")
      .with_invalid_scopes(
          {Place::universe(), Place::star(1), Place::ship(ship_id)})
      .with_expected_star_ap(5)
      .run_matrix(g);

  // Star AP was originally 100, deducted 5 on happy path (JSON pass restored)
  test::expect_eq(ctx.em.peek_star(1)->AP(races.empire), 95);

  // Read-only Guest-allowed command succeeds as Guest under ReadOnlyScope
  GB::commands::CommandDescriptor ro_matrix_cmd{
      .name = "matrix_ro_cmd",
      .scopes = GB::commands::AllowedScopes::planet_only(),
      .min_args = 2,
      .handler = matrix_cmd_handler,
  };
  TestCommandMatrix(ctx, ro_matrix_cmd)
      .with_valid_command("matrix_ro_cmd good")
      .with_invalid_command("matrix_ro_cmd bad")
      .run_matrix(g);

  // Mutating command without .no_guests is rejected as Guest via ReadOnlyScope
  GB::commands::CommandDescriptor mut_matrix_cmd{
      .name = "matrix_mut_cmd",
      .scopes = GB::commands::AllowedScopes::planet_only(),
      .handler =
          [](GB::commands::CommandArgs, GameObj& game) {
            game.entity_manager.mutate_block(
                game.player(), [](Block& b) { b.set_motto("Mutated"); });
            game.present(GB::presentation::make_output_message("Mutated\n"));
            return true;
          },
  };
  TestCommandMatrix(ctx, mut_matrix_cmd)
      .with_valid_command("matrix_mut_cmd")
      .run_matrix(g);
  test::expect_eq(ctx.em.peek_block(races.empire)->motto(), "Mutated");
  std::println(std::cout, "  ✓ TestCommandMatrix verified successfully");
}

void test_universe_invariants() {
  std::println(std::cout, "Test: verify_universe_invariants integrity checker");
  TestContext ctx;
  const auto races = ctx.with_races();

  // Add a ship using TestShipBuilder
  TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
      .owned_by(races.empire, governor_t{1})
      .named("Enterprise")
      .in_star_orbit(starnum_t{1}, 0.0, 0.0)
      .build();

  // Add a commodity
  Commod commod{1,   races.empire,      1, CommodType::RESOURCE,
                500, PlanetTarget{1, 1}};
  CommodRepository(ctx.db).save(commod);

  // Standard world satisfies all invariants
  test::expect_no_throw([&]() { ctx.verify_universe_invariants(); },
                        "Standard test world must satisfy universe invariants");

  // Verify that population in planet matches sectors
  ctx.em.mutate_planet_and_sectors(
      starnum_t{1}, planetnum_t{1}, [&](Planet& p, SectorMap& smap) {
        smap.get(Coordinates{0, 0}).set_popn_exact(1234);
        p.sync_demographics(smap);
      });
  test::expect_no_throw(
      [&]() { ctx.verify_universe_invariants(); },
      "Aligned planet and sector populations must satisfy invariants");

  std::println(std::cout,
               "  ✓ verify_universe_invariants verified successfully");
}

void test_procedural_universe_fixture() {
  std::println(std::cout,
               "Test: TestContext::with_universe procedural generation");

  TestContext ctx;
  ctx.with_universe();

  const auto* univ = ctx.em.peek_universe();
  test::expect_true(univ != nullptr, "Universe must exist");
  test::expect_eq(ctx.em.num_stars(), 3);
  test::expect_eq(univ->get_AP(player_t{1}), 0);
  test::expect_ne(ctx.em.peek_race(player_t{1}), nullptr);
  test::expect_ne(ctx.em.peek_block(player_t{1}), nullptr);
  test::expect_ne(ctx.em.peek_power(player_t{1}), nullptr);
  for (player_t pid = 2; pid <= 4; ++pid) {
    test::expect_eq(univ->get_AP(pid), 100);
    test::expect_ne(ctx.em.peek_race(pid), nullptr);
    test::expect_ne(ctx.em.peek_block(pid), nullptr);
    test::expect_ne(ctx.em.peek_power(pid), nullptr);
  }

  // Verify all stars explored and inhabited with 100 AP for mortal races 2..4
  // (leaving Player 1 Deity untouched)
  for (starnum_t snum = 1; snum <= 3; ++snum) {
    const auto* star = ctx.em.peek_star(snum);
    test::expect_true(star != nullptr, "Generated star must exist");
    test::expect_false(star->is_explored_by(player_t{1}));
    test::expect_false(star->is_inhabited_by(player_t{1}));
    test::expect_false(star->has_AP(player_t{1}));
    for (player_t pid = 2; pid <= 4; ++pid) {
      test::expect_true(star->is_explored_by(pid));
      test::expect_true(star->is_inhabited_by(pid));
      test::expect_eq(star->AP(pid), 100);
    }
  }

  // Verify Player 1 is Deity and Player 2 is mortal Federation
  const auto* deity = ctx.em.peek_race(1);
  test::expect_true(deity != nullptr);
  test::expect_true(deity->is_deity_race());
  const auto* r2 = ctx.em.peek_race(2);
  test::expect_true(r2 != nullptr);
  test::expect_eq(r2->name(), "Federation");
  test::expect_false(r2->is_deity_race());

  test::expect_no_throw([&]() { ctx.verify_universe_invariants(); },
                        "Procedural universe must satisfy universe invariants");

  std::println(std::cout, "  ✓ with_universe verified successfully");
}

void test_galaxy_and_archetype_races_fixture() {
  std::println(std::cout,
               "Test: TestContext::with_galaxy and with_races archetypes");

  // 1. with_galaxy() alone: 3 stars (2 planets each) + Player 1 Deity at /
  {
    TestContext ctx;
    ctx.with_galaxy();

    test::expect_eq(ctx.em.num_stars(), 3);
    test::expect_eq(ctx.em.num_ships(), 0U);
    const auto* sol = ctx.em.peek_star(1);
    test::expect_eq(sol->get_name(), "Sol");
    test::expect_eq(sol->coordinates(), UniverseCoordinates{0.0, 0.0});
    test::expect_eq(sol->stability(), 15);
    test::expect_eq(sol->numplanets(), 2);

    const auto* vega = ctx.em.peek_star(2);
    test::expect_eq(vega->get_name(), "Vega");
    test::expect_eq(vega->coordinates(), UniverseCoordinates{300.0, 400.0});
    test::expect_eq(vega->stability(), 45);
    test::expect_eq(vega->numplanets(), 2);

    const auto* antares = ctx.em.peek_star(3);
    test::expect_eq(antares->get_name(), "Antares");
    test::expect_eq(antares->coordinates(),
                    UniverseCoordinates{-300.0, -400.0});
    test::expect_eq(antares->stability(), 25);
    test::expect_eq(antares->numplanets(), 2);

    const auto* deity = ctx.em.peek_race(1);
    test::expect_true(deity->is_deity_race());
    test::expect_eq(deity->leader().default_level(), ScopeLevel::LEVEL_UNIV);
    test::expect_eq(deity->leader().default_star(), starnum_t{0});
    test::expect_eq(deity->leader().default_planet(), planetnum_t{0});
    test::expect_ne(ctx.em.peek_block(1), nullptr);
    test::expect_ne(ctx.em.peek_power(1), nullptr);
    ctx.verify_universe_invariants();
  }

  // 2. with_races(): auto-initializes galaxy and populates 3 mortal archetypes
  {
    TestContext ctx;
    const TestRaces races = ctx.with_races();

    test::expect_eq(races.deity, player_t{1});
    test::expect_eq(races.newcomer, player_t{2});
    test::expect_eq(races.nomad, player_t{3});
    test::expect_eq(races.empire, player_t{4});

    for (player_t pid :
         {races.deity, races.newcomer, races.nomad, races.empire}) {
      const auto* r = ctx.em.peek_race(pid);
      test::expect_ne(r, nullptr);
      test::expect_true(r->has_governor(Race::leader_id));
      test::expect_eq(r->translation_for(pid), 100);
      test::expect_ne(ctx.em.peek_block(pid), nullptr);
      test::expect_ne(ctx.em.peek_power(pid), nullptr);
    }

    // Newcomer (Player 2): freshly enrolled on /Antares/Antares-Prime, tech 0,
    // 1 sector, landed Gov_ship, fog-of-war intact (Sol/Vega unexplored)
    const auto* newcomer = ctx.em.peek_race(races.newcomer);
    test::expect_true(newcomer->is_active_mortal());
    test::expect_eq(newcomer->tech(), 0.0);
    test::expect_eq(newcomer->gov_ship(),
                    std::optional<shipnum_t>{races.newcomer_gov_ship});
    test::expect_false(ctx.em.peek_star(1)->is_explored_by(races.newcomer));
    test::expect_false(ctx.em.peek_star(2)->is_explored_by(races.newcomer));
    test::expect_true(ctx.em.peek_star(3)->is_explored_by(races.newcomer));
    test::expect_eq(ctx.em.peek_planet(3, 1)->sectors_owned_by(races.newcomer),
                    1);

    // Nomad (Player 3): 0 planetary colonies, cruiser in Sol orbit + shuttle in
    // deep space
    const auto* nomad = ctx.em.peek_race(races.nomad);
    test::expect_false(nomad->gov_ship().has_value());
    test::expect_eq(nomad->leader().default_level(), ScopeLevel::LEVEL_STAR);
    test::expect_eq(nomad->leader().default_star(), starnum_t{1});
    test::expect_true(ctx.em.peek_ship(races.nomad_cruiser)->location() ==
                      ShipLocation{Spaceborne{InStar{starnum_t{1}}}});
    test::expect_true(ctx.em.peek_ship(races.nomad_shuttle)->location() ==
                      ShipLocation{Spaceborne{DeepSpace{}}});
    for (starnum_t s = 1; s <= 3; ++s) {
      for (planetnum_t p = 1; p <= 2; ++p) {
        test::expect_eq(ctx.em.peek_planet(s, p)->sectors_owned_by(races.nomad),
                        0);
      }
    }

    // Empire (Player 4): colonies + stockpiles in Sol/Earth and Vega/Prime,
    // Antares unexplored, capital + orbital cruiser
    const auto* empire = ctx.em.peek_race(races.empire);
    test::expect_eq(empire->tech(), 100.0);
    test::expect_eq(empire->iq(), 150);
    test::expect_eq(empire->fighters(), 4);
    test::expect_eq(empire->metabolism(), 1.0);
    test::expect_eq(empire->mass(), 1.0);
    test::expect_eq(empire->leader().money(), 10'000);
    test::expect_eq(empire->gov_ship(),
                    std::optional<shipnum_t>{races.empire_gov_ship});
    test::expect_true(ctx.em.peek_star(1)->is_explored_by(races.empire));
    test::expect_true(ctx.em.peek_star(2)->is_explored_by(races.empire));
    test::expect_false(ctx.em.peek_star(3)->is_explored_by(races.empire));
    test::expect_eq(ctx.em.peek_planet(1, 1)
                        ->colony(races.empire)
                        .commodity(CommodType::RESOURCE),
                    1000);
    test::expect_eq(ctx.em.peek_planet(2, 1)
                        ->colony(races.empire)
                        .commodity(CommodType::RESOURCE),
                    1000);
    test::expect_true(ctx.em.peek_ship(races.empire_cruiser)->location() ==
                      ShipLocation{Spaceborne{OrbitingPlanet{
                          PlanetId{starnum_t{1}, planetnum_t{1}}}}});

    // 3. Test with_populated_planet fluent chaining
    ctx.with_populated_planet(1, 1, races.empire, 1500, Coordinates{2, 3});
    const auto* pop_planet = ctx.em.peek_planet(1, 1);
    test::expect_eq(pop_planet->popn(), 2500);
    test::expect_eq(pop_planet->sectors_owned_by(races.empire), 2);
    test::expect_eq(pop_planet->colony(races.empire).popn(), 2500);

    const auto* smap = ctx.em.peek_sectormap(1, 1);
    const auto& sect = smap->get(Coordinates{2, 3});
    test::expect_eq(sect.get_owner(), races.empire);
    test::expect_eq(sect.get_popn(), 1500);
    test::expect_eq(sect.get_condition(), SectorType::SEC_LAND);
    test::expect_eq(sect.get_fert(), 100);

    ctx.verify_universe_invariants();
  }

  std::println(std::cout, "  ✓ with_galaxy and with_races archetypes verified");
}

void test_make_test_race() {
  std::println(std::cout, "Test: make_test_race defaults");

  const Race defaults = make_test_race();
  test::expect_eq(defaults.player_id(), player_t{2});
  test::expect_eq(defaults.role(), RaceRole::Mortal);

  std::println(std::cout, "  ✓ make_test_race verified");
}

void test_make_test_power() {
  std::println(std::cout, "Test: make_test_power builder");

  const Power defaults = make_test_power(player_t{3});
  test::expect_eq(defaults.id(), player_t{3});
  test::expect_eq(defaults.troops(), 0);
  test::expect_eq(defaults.popn(), 0);
  test::expect_eq(defaults.resource(), 0);
  test::expect_eq(defaults.fuel(), 0);
  test::expect_eq(defaults.destruct(), 0);
  test::expect_eq(defaults.ships_owned(), std::uint32_t{0});
  test::expect_eq(defaults.planets_owned(), 0);
  test::expect_eq(defaults.money(), 0);

  const Power configured = make_test_power(player_t{7}, {.troops = 100,
                                                         .popn = 2000,
                                                         .resource = 300,
                                                         .fuel = 400,
                                                         .destruct = 50,
                                                         .ships_owned = 12,
                                                         .planets_owned = 4,
                                                         .money = 9000});
  test::expect_eq(configured.id(), player_t{7});
  test::expect_eq(configured.troops(), 100);
  test::expect_eq(configured.popn(), 2000);
  test::expect_eq(configured.resource(), 300);
  test::expect_eq(configured.fuel(), 400);
  test::expect_eq(configured.destruct(), 50);
  test::expect_eq(configured.ships_owned(), std::uint32_t{12});
  test::expect_eq(configured.planets_owned(), 4);
  test::expect_eq(configured.money(), 9000);

  test::expect_throws<std::invalid_argument>(
      [] { (void)make_test_power(player_t{0}); },
      "zero player ID must be rejected");
  test::expect_throws<std::invalid_argument>(
      [] { (void)make_test_power(player_t{2}, {.troops = -1}); },
      "negative troops must be rejected");
  test::expect_throws<std::invalid_argument>(
      [] { (void)make_test_power(player_t{2}, {.money = -1}); },
      "negative money must be rejected");

  std::println(std::cout, "  ✓ make_test_power verified");
}

void test_make_test_sector() {
  std::println(std::cout, "Test: make_test_sector builder");

  const Sector defaults = make_test_sector();
  test::expect_eq(defaults.coords(), Coordinates{0, 0});
  test::expect_eq(defaults.get_eff(), 0);
  test::expect_eq(defaults.get_fert(), 0);
  test::expect_eq(defaults.get_mobilization(), 0);
  test::expect_eq(defaults.get_crystals(), 0);
  test::expect_eq(defaults.get_resource(), 0);
  test::expect_eq(defaults.get_popn(), 0);
  test::expect_eq(defaults.get_troops(), 0);
  test::expect_eq(defaults.owner(), std::nullopt);
  test::expect_eq(defaults.get_type(), SectorType::SEC_SEA);
  test::expect_eq(defaults.get_condition(), SectorType::SEC_SEA);

  const Sector configured = make_test_sector({
      .coords = {3, 4},
      .eff = 80,
      .fert = 65,
      .mobilization = 25,
      .crystals = 4,
      .resource = 500,
      .popn = 1200,
      .troops = 50,
      .owner = player_t{2},
      .type = SectorType::SEC_LAND,
      .condition = SectorType::SEC_PLATED,
  });
  test::expect_eq(configured.coords(), Coordinates{3, 4});
  test::expect_eq(configured.get_eff(), 80);
  test::expect_eq(configured.get_fert(), 65);
  test::expect_eq(configured.get_mobilization(), 25);
  test::expect_eq(configured.get_crystals(), 4);
  test::expect_eq(configured.get_resource(), 500);
  test::expect_eq(configured.get_popn(), 1200);
  test::expect_eq(configured.get_troops(), 50);
  test::expect_eq(configured.owner(), player_t{2});
  test::expect_eq(configured.get_type(), SectorType::SEC_LAND);
  test::expect_eq(configured.get_condition(), SectorType::SEC_PLATED);

  test::expect_throws<std::invalid_argument>(
      [] { (void)make_test_sector({.coords = {-1, 0}}); });
  test::expect_throws<std::invalid_argument>(
      [] { (void)make_test_sector({.crystals = -1}); });
  test::expect_throws<std::invalid_argument>(
      [] { (void)make_test_sector({.resource = -1}); });
  test::expect_throws<std::invalid_argument>(
      [] { (void)make_test_sector({.popn = -1}); });
  test::expect_throws<std::invalid_argument>(
      [] { (void)make_test_sector({.troops = -1}); });
  test::expect_throws<std::invalid_argument>(
      [] { (void)make_test_sector({.owner = player_t{0}}); });

  std::println(std::cout, "  ✓ make_test_sector verified");
}

void test_format_or_fallback_variants() {
  const PlanetId pid{starnum_t{2}, planetnum_t{3}};
  test::expect_eq(test::format_or_fallback(pid), "(2,3)");
  test::expect_eq(test::format_or_fallback(OrbitalFrame{DeepSpace{}}),
                  "DeepSpace");
  test::expect_eq(test::format_or_fallback(OrbitalFrame{InStar{starnum_t{4}}}),
                  "InStar(4)");
  test::expect_eq(test::format_or_fallback(OrbitalFrame{OrbitingPlanet{pid}}),
                  "OrbitingPlanet(2,3)");

  test::expect_eq(
      test::format_or_fallback(ShipLocation{Spaceborne{InStar{starnum_t{4}}}}),
      "Spaceborne(InStar(4))");
  test::expect_eq(test::format_or_fallback(ShipLocation{
                      Spaceborne{.frame = InStar{starnum_t{4}},
                                 .order = StarDestination{starnum_t{5}}}}),
                  "Spaceborne(InStar(4), StarDestination(5))");
  test::expect_eq(
      test::format_or_fallback(ShipLocation{Spaceborne{
          .frame = DeepSpace{},
          .order = NavigateCourse{.bearing = bearing_t{270}, .turns = 4}}}),
      "Spaceborne(DeepSpace, NavigateCourse(270, 4))");
  test::expect_eq(
      test::format_or_fallback(ShipLocation{Moored{DeepSpace{}, shipnum_t{9}}}),
      "Moored(DeepSpace, #9)");
  test::expect_eq(test::format_or_fallback(ShipLocation{
                      Landed{.planet = pid, .sector = Coordinates{4, 5}}}),
                  "Landed((2,3), (4,5))");
  test::expect_eq(test::format_or_fallback(ShipLocation{Berthed{shipnum_t{7}}}),
                  "Berthed(#7)");

  const std::optional<ShipLocation> opt_loc =
      ShipLocation{Berthed{shipnum_t{7}}};
  test::expect_eq(test::format_or_fallback(opt_loc), "Berthed(#7)");
  test::expect_eq(test::format_or_fallback(std::optional<ShipLocation>{}),
                  "nullopt");

  test::expect_eq(test::format_or_fallback(ShipDestination{NoDestination{}}),
                  "NoDestination");
  test::expect_eq(
      test::format_or_fallback(ShipDestination{StarDestination{starnum_t{5}}}),
      "StarDestination(5)");
  test::expect_eq(
      test::format_or_fallback(ShipDestination{PlanetDestination{pid}}),
      "PlanetDestination(2,3)");
  test::expect_eq(
      test::format_or_fallback(ShipDestination{ShipTarget{shipnum_t{12}}}),
      "ShipTarget(#12)");
  test::expect_eq(test::format_or_fallback(
                      NavigateCourse{.bearing = bearing_t{270}, .turns = 4}),
                  "NavigateCourse(270, 4)");

  struct Opaque {};
  using GenericVar = std::variant<std::monostate, int, std::string, Opaque>;
  test::expect_eq(test::format_or_fallback(GenericVar{std::monostate{}}),
                  "variant[0](monostate)");
  test::expect_eq(test::format_or_fallback(GenericVar{42}), "variant[1](42)");
  test::expect_eq(test::format_or_fallback(GenericVar{std::string{"ok"}}),
                  "variant[2](ok)");
  test::expect_eq(test::format_or_fallback(GenericVar{Opaque{}}),
                  "variant[3](<unprintable object>)");

  struct Throwing {
    Throwing() = default;
    [[noreturn]] Throwing(const Throwing&) {
      throw std::runtime_error("boom");
    }
  };
  std::variant<int, Throwing> valueless{1};
  const Throwing source;
  test::expect_throws<std::runtime_error>(
      [&] { (void)valueless.emplace<Throwing>(source); });
  test::expect_true(valueless.valueless_by_exception());
  test::expect_eq(test::format_or_fallback(valueless),
                  "<valueless_by_exception>");

  std::println(std::cout, "  ✓ format_or_fallback variants verified");
}

}  // namespace

int main() {
  test_expectation_utilities();
  test_default_deity_seeded();
  test_test_context_dispatch_helpers();
  test_test_world_builder();
  test_test_ship_builder();
  test_test_planet_builder();
  test_recording_session_registry();
  test_test_command_matrix();
  test_universe_invariants();
  test_procedural_universe_fixture();
  test_galaxy_and_archetype_races_fixture();
  test_make_test_race();
  test_make_test_power();
  test_make_test_sector();
  test_format_or_fallback_variants();
  std::println(std::cout, "✓ test_context_test passed!");
  return 0;
}
