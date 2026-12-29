// SPDX-License-Identifier: Apache-2.0

/// \file planet_sqlite_test.cc
/// \brief Unit tests for Planet SQLite table persistence and round-trip
/// verification.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

int main() {
  TestContext ctx;
  ctx.with_races();

  // Create a test Planet
  Planet test_planet{PlanetId{1, 2}, PlanetType::EARTH, Coordinates{20, 19}};

  // Initialize scalar fields
  test_planet.set_system_coordinates({100.5, 200.7});
  test_planet.admin_override_demographics({
      .popn = 100000,
      .troops = 5000,
      .maxpopn = 150000,
      .total_resources = 50000,
  });
  test_planet.enslave_to(3);
  test_planet.set_type(PlanetType::MARS);
  test_planet.set_expltimer(5);
  test_planet.set_explored(true);

  // Initialize conditions
  test_planet.set_rtemp(45);
  test_planet.set_temp(50);
  test_planet.set_conditions(ConditionValues{
      .methane = 1,
      .oxygen = 20,
      .co2 = 5,
      .hydrogen = 10,
      .nitrogen = 15,
      .sulfur = 2,
      .helium = 8,
      .other = 3,
  });
  test_planet.set_toxic(25);

  // Initialize Colony for player 1
  test_planet.ensure_colony(1).deposit_stockpile({
      .resources = 10000,
      .destruct = 250,
      .fuel = 500,
      .crystals = 100,
  });
  test_planet.admin_override_colony_demographics(1, {
                                                        .popn = 50000,
                                                        .troops = 2000,
                                                        .numsectsowned = 150,
                                                        .mob_points = 50000,
                                                        .comread = 80,
                                                        .guns = 10,
                                                    });
  auto& col1 = test_planet.ensure_colony(1);
  col1.set_last_production(TurnProduction{
      .commodities =
          {.resources = 500, .destruct = 50, .fuel = 200, .crystals = 10},
      .money = 1000,
      .tech = 15.5,
      .estimated_capacity = 2500.75,
  });
  col1.set_tech_invest(5000);
  col1.set_mob_set(90);
  col1.set_tox_thresh(30);
  col1.set_explored(true);
  col1.set_autorep(1);
  col1.set_tax(15);
  col1.set_newtax(18);

  // Initialize sparse shipping routes (channels 1 and 2) for player 1
  test_planet.configure_route(1, 1,
                              {
                                  .active = true,
                                  .destination = PlanetTarget{5, 3},
                                  .load = CommodityManifest::parse("fdrx"),
                                  .landing_coords = {10, 15},
                              });
  test_planet.configure_route(1, 2,
                              {
                                  .active = true,
                                  .destination = PlanetTarget{7, 2},
                                  .load = CommodityManifest::parse("fd"),
                                  .unload = CommodityManifest::parse("rx"),
                                  .landing_coords = {15, 18},
                              });

  // Initialize Colony for player 2 (to test multiple players)
  test_planet.ensure_colony(2).deposit_stockpile({
      .resources = 5000,
      .destruct = 150,
      .fuel = 300,
      .crystals = 20,
  });
  test_planet.admin_override_colony_demographics(
      2, {.popn = 20000, .troops = 1000});

  // Save planet using repository
  JsonStore store(ctx.db);
  PlanetRepository planet_repo(store);
  planet_repo.save(test_planet);

  // Test EntityManager peek - reads from SQLite
  const auto* retrieved_ptr =
      ctx.em.peek_planet(1, 2);  // star_id = 1, planet_order = 2
  test::expect_ne(retrieved_ptr, nullptr);
  const Planet& retrieved = *retrieved_ptr;

  // Verify scalar fields
  test::expect_eq(retrieved.star_id(), test_planet.star_id());
  test::expect_eq(retrieved.planet_order(), test_planet.planet_order());
  test::expect_eq(retrieved.system_coordinates(),
                  test_planet.system_coordinates());
  test::expect_eq(retrieved.dimensions(), test_planet.dimensions());
  test::expect_eq(retrieved.popn(), test_planet.popn());
  test::expect_eq(retrieved.troops(), test_planet.troops());
  test::expect_eq(retrieved.maxpopn(), test_planet.maxpopn());
  test::expect_eq(retrieved.total_resources(), test_planet.total_resources());
  test::expect_eq(retrieved.slaved_to(), test_planet.slaved_to());
  test::expect_eq(retrieved.type(), test_planet.type());
  test::expect_eq(retrieved.expltimer(), test_planet.expltimer());
  test::expect_eq(retrieved.explored(), test_planet.explored());

  // Verify conditions
  test::expect_eq(retrieved.rtemp(), test_planet.rtemp());
  test::expect_eq(retrieved.temp(), test_planet.temp());
  test::expect_eq(retrieved.conditions(AtmosphereConditions::OXYGEN),
                  test_planet.conditions(AtmosphereConditions::OXYGEN));
  test::expect_eq(retrieved.conditions(AtmosphereConditions::CO2),
                  test_planet.conditions(AtmosphereConditions::CO2));
  test::expect_eq(retrieved.conditions(AtmosphereConditions::HYDROGEN),
                  test_planet.conditions(AtmosphereConditions::HYDROGEN));
  test::expect_eq(retrieved.conditions(AtmosphereConditions::NITROGEN),
                  test_planet.conditions(AtmosphereConditions::NITROGEN));
  test::expect_eq(retrieved.conditions(AtmosphereConditions::SULFUR),
                  test_planet.conditions(AtmosphereConditions::SULFUR));
  test::expect_eq(retrieved.conditions(AtmosphereConditions::HELIUM),
                  test_planet.conditions(AtmosphereConditions::HELIUM));
  test::expect_eq(retrieved.conditions(AtmosphereConditions::OTHER),
                  test_planet.conditions(AtmosphereConditions::OTHER));
  test::expect_eq(retrieved.conditions(AtmosphereConditions::METHANE),
                  test_planet.conditions(AtmosphereConditions::METHANE));
  test::expect_eq(retrieved.toxic(), test_planet.toxic());

  // Verify Colony for player 1
  test::expect_eq(retrieved.colony(1).stockpile(),
                  test_planet.colony(1).stockpile());
  test::expect_eq(retrieved.colony(1).popn(), test_planet.colony(1).popn());
  test::expect_eq(retrieved.colony(1).troops(), test_planet.colony(1).troops());
  test::expect_eq(retrieved.colony(1).last_production(),
                  test_planet.colony(1).last_production());
  test::expect_eq(retrieved.colony(1).tech_invest(),
                  test_planet.colony(1).tech_invest());
  test::expect_eq(retrieved.colony(1).sectors_owned(),
                  test_planet.colony(1).sectors_owned());
  test::expect_eq(retrieved.colony(1).combat_readiness(),
                  test_planet.colony(1).combat_readiness());
  test::expect_eq(retrieved.colony(1).mob_set(),
                  test_planet.colony(1).mob_set());
  test::expect_eq(retrieved.colony(1).tox_thresh(),
                  test_planet.colony(1).tox_thresh());
  test::expect_eq(retrieved.colony(1).explored(),
                  test_planet.colony(1).explored());
  test::expect_eq(retrieved.colony(1).autorep(),
                  test_planet.colony(1).autorep());
  test::expect_eq(retrieved.colony(1).tax(), test_planet.colony(1).tax());
  test::expect_eq(retrieved.colony(1).newtax(), test_planet.colony(1).newtax());
  test::expect_eq(retrieved.colony(1).guns(), test_planet.colony(1).guns());
  test::expect_eq(retrieved.colony(1).mob_points(),
                  test_planet.colony(1).mob_points());

  // Verify sparse shipping routes for player 1
  test::expect_eq(retrieved.colony(1).routes().size(), 2U);
  test::expect_eq(retrieved.colony(1).routes(), test_planet.colony(1).routes());

  // Verify Colony for player 2
  test::expect_eq(retrieved.colony(2).stockpile(),
                  test_planet.colony(2).stockpile());
  test::expect_eq(retrieved.colony(2).popn(), test_planet.colony(2).popn());
  test::expect_eq(retrieved.colony(2).troops(), test_planet.colony(2).troops());

  // Verify non-inserting colony reads never pollute in-memory or stored state
  test::expect_eq(retrieved.colonies().size(), 2U);
  test::expect_false(retrieved.has_colony(3));
  test::expect_false(retrieved.find_colony(3).has_value());
  test::expect_eq(retrieved.colony(3).popn(), 0);
  test::expect_false(retrieved.is_explored_by(3));
  test::expect_eq(retrieved.sectors_owned_by(3), 0);
  test::expect_eq(retrieved.colonies().size(), 2U);
  test::expect_false(retrieved.has_colony(3));
  const auto reloaded = planet_repo.find_by_location(PlanetId{1, 2});
  test::expect_true(reloaded.has_value());
  if (reloaded) {
    test::expect_eq(reloaded->colonies().size(), 2U);
    test::expect_false(reloaded->has_colony(3));
  }

  // Database connection will be cleaned up automatically by Database destructor

  std::println(std::cout, "Planet SQLite storage test passed!");
  return 0;
}
