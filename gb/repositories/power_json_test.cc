// SPDX-License-Identifier: Apache-2.0

/// \file power_json_test.cc
/// \brief Unit tests for Power entity SQLite JSON serialization and
/// EntityManager integration.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import gb.turn;
import test;
import std;

int main() {
  // Initialize database using Database class (in-memory for testing)
  Database db(":memory:");

  // Initialize database tables - this will create the tbl_power table
  initialize_schema(db);

  std::flat_map<player_t, Power> test_power;
  for (player_t p : all_players()) {
    test_power.emplace(p, make_test_power(p));
  }

  // Initialize some test data for a few players
  test_power.at(2) = make_test_power(player_t{2}, {.troops = 1000,
                                                   .popn = 50000,
                                                   .resource = 25000,
                                                   .fuel = 10000,
                                                   .destruct = 500,
                                                   .ships_owned = 20,
                                                   .planets_owned = 3,
                                                   .money = 100000});
  test_power.at(3) = make_test_power(player_t{3}, {.troops = 800,
                                                   .popn = 40000,
                                                   .resource = 20000,
                                                   .fuel = 8000,
                                                   .destruct = 400,
                                                   .ships_owned = 15,
                                                   .planets_owned = 2,
                                                   .money = 80000});

  // Test EntityManager - stores and retrieves power data
  // First save using repository
  JsonStore store(db);
  RaceRepository race_repo(store);
  PowerRepository power_repo(store);
  for (player_t p : all_players()) {
    race_repo.save(make_test_race(
        {.player = p,
         .role = p == player_t{1} ? RaceRole::God : RaceRole::Mortal}));
    power_repo.save(test_power.at(p));
  }

  // Now use EntityManager to retrieve
  EntityManager em(db);
  for (player_t p : all_players()) {
    const auto* power_ptr = em.peek_power(p);
    test::expect_ne(power_ptr, nullptr);  // Should exist now
    test::expect_eq(*power_ptr, test_power.at(p));
  }

  std::println(std::cout, "All power JSON serialization tests passed!");
  return 0;
}
