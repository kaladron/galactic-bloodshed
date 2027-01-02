// SPDX-License-Identifier: Apache-2.0

/// \file planet_repository_test.cc
/// \brief Unit tests for PlanetRepository CRUD operations and SQLite JSON
/// persistence.

import dallib;
import gb.entities;
import gb.repositories;
import test;
import std;

int main() {
  TestContext ctx;
  ctx.with_races();
  for (starnum_t s = 4; s <= 6; ++s) {
    ctx.create_star(std::format("Star{}", s), s).build();
  }

  // Create JsonStore and PlanetRepository
  JsonStore store(ctx.db);
  PlanetRepository repo(store);

  // Create and save a basic planet
  std::println(std::cout, "Save and retrieve basic planet...");
  Planet planet1{PlanetId{1, 2}, PlanetType::EARTH, Coordinates{20, 15}};
  planet1.set_system_coordinates({100.5, 200.7});
  planet1.admin_override_demographics({
      .popn = 100000,
      .troops = 5000,
      .maxpopn = 150000,
      .total_resources = 50000,
  });
  planet1.enslave_to(3);
  planet1.set_type(PlanetType::MARS);
  planet1.set_expltimer(5);
  planet1.set_explored(true);

  // Save to star 1, planet 2
  test::expect_true(repo.save(planet1));

  // Retrieve and verify
  auto retrieved1 = test::require_value(repo.find_by_location(PlanetId{1, 2}));
  test::expect_eq(retrieved1.planet_order(), 2);
  test::expect_eq(retrieved1.system_coordinates(),
                  SystemCoordinates{100.5, 200.7});
  test::expect_eq(retrieved1.dimensions(), Coordinates(20, 15));
  test::expect_eq(retrieved1.popn(), 100000);
  test::expect_eq(retrieved1.troops(), 5000);
  test::expect_eq(retrieved1.maxpopn(), 150000);
  test::expect_eq(retrieved1.total_resources(), 50000);
  test::expect_eq(retrieved1.slaved_to(), 3);
  test::expect_eq(retrieved1.type(), PlanetType::MARS);
  test::expect_eq(retrieved1.expltimer(), 5);
  test::expect_eq(retrieved1.explored(), 1);
  std::println(std::cout, "✓ Basic planet save/retrieve works");

  // Save planet with conditions
  std::println(std::cout,
               "\nTest 2: Save planet with atmospheric conditions...");
  Planet planet2{PlanetId{2, 1}, PlanetType::ICEBALL, Coordinates{15, 15}};
  planet2.set_system_coordinates({50.0, 75.0});
  planet2.set_rtemp(45);
  planet2.set_temp(50);
  planet2.set_conditions(ConditionValues{
      .methane = 1,
      .oxygen = 20,
      .co2 = 5,
      .hydrogen = 10,
      .nitrogen = 15,
      .sulfur = 2,
      .helium = 8,
      .other = 3,
  });
  planet2.set_toxic(25);

  test::expect_true(repo.save(planet2));

  auto retrieved2 = test::require_value(repo.find_by_location(PlanetId{2, 1}));
  test::expect_eq(retrieved2.planet_order(), 1);
  test::expect_eq(retrieved2.rtemp(), 45);
  test::expect_eq(retrieved2.temp(), 50);
  test::expect_eq(retrieved2.conditions(AtmosphereConditions::OXYGEN), 20);
  test::expect_eq(retrieved2.conditions(AtmosphereConditions::CO2), 5);
  test::expect_eq(retrieved2.conditions(AtmosphereConditions::HYDROGEN), 10);
  test::expect_eq(retrieved2.conditions(AtmosphereConditions::NITROGEN), 15);
  test::expect_eq(retrieved2.conditions(AtmosphereConditions::SULFUR), 2);
  test::expect_eq(retrieved2.conditions(AtmosphereConditions::HELIUM), 8);
  test::expect_eq(retrieved2.conditions(AtmosphereConditions::OTHER), 3);
  test::expect_eq(retrieved2.conditions(AtmosphereConditions::METHANE), 1);
  test::expect_eq(retrieved2.toxic(), 25);
  std::println(std::cout, "✓ Atmospheric conditions preserved correctly");

  // Save planet with player info
  std::println(std::cout, "\nTest 3: Save planet with player info...");
  Planet planet3{PlanetId{3, 1}, PlanetType::ASTEROID, Coordinates{25, 15}};
  planet3.set_system_coordinates({123.4, 567.8});

  // Initialize Colony for player 2
  planet3.ensure_colony(2).deposit_stockpile({
      .resources = 10000,
      .destruct = 250,
      .fuel = 500,
      .crystals = 100,
  });
  planet3.admin_override_colony_demographics(2, {
                                                    .popn = 50000,
                                                    .troops = 2000,
                                                    .numsectsowned = 150,
                                                    .mob_points = 50000,
                                                    .comread = 80,
                                                    .guns = 10,
                                                });
  auto& col3 = planet3.ensure_colony(2);
  col3.set_last_production(TurnProduction{
      .commodities =
          {.resources = 500, .destruct = 50, .fuel = 200, .crystals = 10},
      .money = 1000,
      .tech = 15.5,
      .estimated_capacity = 2500.75,
  });
  col3.set_tech_invest(5000);
  col3.set_mob_set(90);
  col3.set_tox_thresh(30);
  col3.set_explored(true);
  col3.set_autorep(1);
  col3.set_tax(15);
  col3.set_newtax(18);

  test::expect_true(repo.save(planet3));

  auto retrieved3 = repo.find_by_location(PlanetId{3, 1});
  test::expect_true(retrieved3.has_value());
  if (retrieved3) {
    test::expect_eq(retrieved3->planet_order(), 1);
    test::expect_eq(retrieved3->colony(2).popn(), 50000);
    test::expect_eq(retrieved3->colony(2).troops(), 2000);
    test::expect_eq(
        retrieved3->colony(2).stockpile(),
        Stockpile{
            .resources = 10000, .destruct = 250, .fuel = 500, .crystals = 100});
    test::expect_eq(retrieved3->colony(2).last_production(),
                    planet3.colony(2).last_production());
    test::expect_eq(retrieved3->colony(2).tech_invest(), 5000);
    test::expect_eq(retrieved3->colony(2).sectors_owned(), 150);
    test::expect_eq(retrieved3->colony(2).combat_readiness(), 80);
    test::expect_eq(retrieved3->colony(2).mob_set(), 90);
    test::expect_eq(retrieved3->colony(2).tox_thresh(),
                    std::optional<std::uint32_t>{30});
    test::expect_eq(retrieved3->colony(2).explored(), true);
    test::expect_eq(retrieved3->colony(2).autorep(), 1);
    test::expect_eq(retrieved3->colony(2).tax(), 15);
    test::expect_eq(retrieved3->colony(2).newtax(), 18);
    test::expect_eq(retrieved3->colony(2).guns(), 10);
    test::expect_eq(retrieved3->colony(2).mob_points(), 50000);
  }
  if (const auto valid_json = store.retrieve_multi(
          "tbl_planet", {{"star_id", 3}, {"planet_order", 1}})) {
    test::expect_ne(valid_json->find(R"("colonies":)"), std::string::npos);
    std::string bad_json = *valid_json;
    const auto pos = bad_json.find(R"("resources":10000)");
    test::expect_ne(pos, std::string::npos);
    bad_json.replace(pos, 17, R"("resources":-1)");
    test::expect_true(store.store_multi(
        "tbl_planet", {{"star_id", 3}, {"planet_order", 1}}, bad_json));
    test::expect_throws<std::invalid_argument>(
        [&] { (void)repo.find_by_location(PlanetId{3, 1}); });

    std::string bad_sects_json = *valid_json;
    const auto sects_pos = bad_sects_json.find(R"("numsectsowned":150)");
    test::expect_ne(sects_pos, std::string::npos);
    bad_sects_json.replace(sects_pos, 19, R"("numsectsowned":-1)");
    test::expect_true(store.store_multi(
        "tbl_planet", {{"star_id", 3}, {"planet_order", 1}}, bad_sects_json));
    test::expect_throws<std::invalid_argument>(
        [&] { (void)repo.find_by_location(PlanetId{3, 1}); });

    for (const std::string_view bad_guns :
         {R"("guns":-1)", R"("guns":10001)"}) {
      std::string bad_guns_json = *valid_json;
      const auto guns_pos = bad_guns_json.find(R"("guns":10)");
      test::expect_ne(guns_pos, std::string::npos);
      bad_guns_json.replace(guns_pos, 9, bad_guns);
      test::expect_true(store.store_multi(
          "tbl_planet", {{"star_id", 3}, {"planet_order", 1}}, bad_guns_json));
      test::expect_throws<std::runtime_error>(
          [&] { (void)repo.find_by_location(PlanetId{3, 1}); });
    }
    test::expect_true(repo.save(planet3));
  }
  std::println(std::cout, "✓ Player info preserved correctly");

  // Save planet with routes
  std::println(std::cout, "\nTest 4: Save planet with shipping routes...");
  Planet planet4{PlanetId{4, 3}, PlanetType::EARTH, Coordinates{30, 15}};
  planet4.set_system_coordinates({10.0, 20.0});

  // Initialize sparse shipping routes (channels 1 and 2) for player 2
  planet4.configure_route(2, 1,
                          {
                              .active = true,
                              .destination = PlanetTarget{5, 3},
                              .load = CommodityManifest::parse("fdrx"),
                              .landing_coords = {10, 10},
                          });
  planet4.configure_route(2, 2,
                          {
                              .active = true,
                              .destination = PlanetTarget{7, 2},
                              .load = CommodityManifest::parse("fd"),
                              .unload = CommodityManifest::parse("rx"),
                              .landing_coords = {15, 12},
                          });

  test::expect_true(repo.save(planet4));

  auto retrieved4 = repo.find_by_location(PlanetId{4, 3});
  test::expect_true(retrieved4.has_value());
  if (retrieved4) {
    test::expect_eq(retrieved4->planet_order(), 3);
    test::expect_eq(retrieved4->colony(2).routes().size(), 2U);
    test::expect_eq(retrieved4->colony(2).routes(), planet4.colony(2).routes());
  }
  if (const auto valid_json = store.retrieve_multi(
          "tbl_planet", {{"star_id", 4}, {"planet_order", 3}})) {
    std::string bad_json = *valid_json;
    const auto pos = bad_json.find(R"("star":5)");
    test::expect_ne(pos, std::string::npos);
    bad_json.replace(pos, 8, R"("star":0)");
    test::expect_true(store.store_multi(
        "tbl_planet", {{"star_id", 4}, {"planet_order", 3}}, bad_json));
    test::expect_throws<std::invalid_argument>(
        [&] { (void)repo.find_by_location(PlanetId{4, 3}); });
    test::expect_true(repo.save(planet4));
  }
  std::println(std::cout, "✓ Shipping routes preserved correctly");

  // Update existing planet
  std::println(std::cout, "\nTest 5: Update existing planet...");
  retrieved1.admin_override_demographics({.popn = 200000, .troops = 10000});
  test::expect_true(repo.save(retrieved1));

  auto updated = repo.find_by_location(PlanetId{1, 2});
  test::expect_true(updated.has_value());
  if (!updated) {
    return 1;
  }
  test::expect_eq(updated->planet_order(), 2);
  test::expect_eq(updated->popn(), 200000);
  test::expect_eq(updated->troops(), 10000);

  // Corrupt non-colony JSON fields are rejected during hydration
  if (const auto valid_json = store.retrieve_multi(
          "tbl_planet", {{"star_id", 1}, {"planet_order", 2}})) {
    const auto expect_corrupt_rejected = [&](std::string_view from,
                                             std::string_view to) {
      std::string bad_json = *valid_json;
      const auto pos = bad_json.find(from);
      test::expect_ne(pos, std::string::npos);
      bad_json.replace(pos, from.size(), to);
      test::expect_true(store.store_multi(
          "tbl_planet", {{"star_id", 1}, {"planet_order", 2}}, bad_json));
      test::expect_throws<std::invalid_argument>(
          [&] { (void)repo.find_by_location(PlanetId{1, 2}); });
    };
    expect_corrupt_rejected(R"("popn":200000)", R"("popn":-1)");
    expect_corrupt_rejected(R"("type":2)", R"("type":99)");
    expect_corrupt_rejected(R"("dimensions":{"x":20,"y":15})",
                            R"("dimensions":{"x":-1,"y":15})");
    expect_corrupt_rejected(
        R"("dimensions":{"x":20,"y":15})",
        std::format(R"("dimensions":{{"x":{},"y":15}})", MAX_X + 1));
    expect_corrupt_rejected(
        R"("dimensions":{"x":20,"y":15})",
        std::format(R"("dimensions":{{"x":20,"y":{}}})", MAX_Y + 1));
    test::expect_true(repo.save(retrieved1));
  }
  std::println(std::cout, "✓ Planet update works correctly");

  // Multiple planets in same star system
  std::println(std::cout, "\nTest 6: Multiple planets in same star...");
  Planet planet5{PlanetId{5, 1}, PlanetType::GASGIANT, Coordinates{10, 10}};
  planet5.set_system_coordinates({200.0, 300.0});

  Planet planet6{PlanetId{5, 2}, PlanetType::WATER, Coordinates{12, 12}};
  planet6.set_system_coordinates({250.0, 350.0});

  // Save both to star 5
  test::expect_true(repo.save(planet5));
  test::expect_true(repo.save(planet6));

  auto p5 = test::require_value(repo.find_by_location(PlanetId{5, 1}));
  auto p6 = test::require_value(repo.find_by_location(PlanetId{5, 2}));
  test::expect_eq(p5.planet_order(), 1);
  test::expect_eq(p6.planet_order(), 2);
  test::expect_eq(p5.type(), PlanetType::GASGIANT);
  test::expect_eq(p6.type(), PlanetType::WATER);
  std::println(std::cout, "✓ Multiple planets per star works correctly");

  // Non-existent planet returns nullopt
  std::println(std::cout, "\nTest 7: Non-existent planet returns nullopt...");
  auto not_found = repo.find_by_location(PlanetId{99, 99});
  test::expect_false(not_found.has_value());
  std::println(std::cout, "✓ Non-existent planet correctly returns nullopt");

  // Multiple players on same planet
  std::println(std::cout, "\nTest 8: Multiple players on same planet...");
  Planet planet7{PlanetId{6, 1}, PlanetType::EARTH, Coordinates{20, 15}};
  planet7.set_system_coordinates({111.1, 222.2});

  planet7.ensure_colony(2).deposit(CommodType::FUEL, 1000);
  planet7.admin_override_colony_demographics(2, {.popn = 50000});
  planet7.ensure_colony(3).deposit(CommodType::FUEL, 500);
  planet7.admin_override_colony_demographics(3, {.popn = 30000});
  planet7.ensure_colony(4).deposit(CommodType::FUEL, 250);
  planet7.admin_override_colony_demographics(4, {.popn = 10000});

  test::expect_true(repo.save(planet7));

  auto retrieved7 = repo.find_by_location(PlanetId{6, 1});
  test::expect_true(retrieved7.has_value());
  if (retrieved7) {
    test::expect_eq(retrieved7->planet_order(), 1);
    test::expect_eq(retrieved7->colony(2).commodity(CommodType::FUEL), 1000);
    test::expect_eq(retrieved7->colony(2).popn(), 50000);
    test::expect_eq(retrieved7->colony(3).commodity(CommodType::FUEL), 500);
    test::expect_eq(retrieved7->colony(3).popn(), 30000);
    test::expect_eq(retrieved7->colony(4).commodity(CommodType::FUEL), 250);
    test::expect_eq(retrieved7->colony(4).popn(), 10000);
  }
  std::println(std::cout, "✓ Multiple players per planet preserved correctly");

  // Test 9: Atmospheric canister effects round-trip & corrupt age rejection
  planet7.add_atmospheric_effect(AtmosphericEffectKind::Dust);
  planet7.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
  (void)planet7.tick_atmospheric_effects();
  test::expect_true(repo.save(planet7));

  auto retrieved_atm = repo.find_by_location(PlanetId{6, 1});
  test::expect_true(retrieved_atm.has_value());
  if (retrieved_atm) {
    test::expect_eq(retrieved_atm->atmospheric_effects().size(), 2U);
    test::expect_eq(retrieved_atm->atmospheric_effects()[0].kind,
                    AtmosphericEffectKind::Dust);
    test::expect_eq(retrieved_atm->atmospheric_effects()[0].age, 1);
    test::expect_eq(retrieved_atm->atmospheric_effects()[1].kind,
                    AtmosphericEffectKind::Greenhouse);
    test::expect_eq(retrieved_atm->atmospheric_effects()[1].age, 1);
  }

  if (const auto valid_json = store.retrieve_multi(
          "tbl_planet", {{"star_id", 6}, {"planet_order", 1}})) {
    std::string bad_json = *valid_json;
    const auto pos = bad_json.find(R"("age":1)");
    test::expect_ne(pos, std::string::npos);
    bad_json.replace(pos, 7, R"("age":-1)");
    test::expect_true(store.store_multi(
        "tbl_planet", {{"star_id", 6}, {"planet_order", 1}}, bad_json));
    test::expect_throws<std::invalid_argument>(
        [&] { (void)repo.find_by_location(PlanetId{6, 1}); });
    for (const std::string_view bad_scalar :
         {R"({"popn":"bad"})", R"({"toxic":-1})", R"({"toxic":101})",
          R"({"temp":-274})"}) {
      test::expect_true(store.store_multi(
          "tbl_planet", {{"star_id", 6}, {"planet_order", 1}}, bad_scalar));
      test::expect_throws<std::runtime_error>(
          [&] { (void)repo.find_by_location(PlanetId{6, 1}); });
    }
    test::expect_true(repo.save(planet7));
  }

  std::println(std::cout, "\n✅ All PlanetRepository tests passed!");
  return 0;
}
