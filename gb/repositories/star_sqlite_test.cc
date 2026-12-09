// SPDX-License-Identifier: Apache-2.0

/// \file star_sqlite_test.cc
/// \brief Unit tests for Star SQLite table persistence and round-trip
/// verification.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

int main() {
  // CRITICAL: Always create in-memory database BEFORE calling
  // initialize_schema()
  Database db(":memory:");

  // Initialize database tables - this creates all required tables
  initialize_schema(db);

  Star test_star_obj{starnum_t{1}, "TestStar", {100.5, 200.75}};
  test_star_obj.set_stability(10);
  test_star_obj.set_nova_stage(0);
  test_star_obj.set_temperature(15);
  test_star_obj.set_gravity(1.0);

  // Initialize governor and AP maps
  for (player_t p : all_players()) {
    test_star_obj.set_governor(p, static_cast<governor_t>(p.value));
    test_star_obj.set_AP(p, (p.value - 1) * 100);
  }

  // Initialize explored and inhabited sets
  for (player_t p : {player_t{2}, player_t{4}, player_t{6}}) {
    test_star_obj.mark_explored_by(p);
  }
  for (player_t p : {player_t{1}, player_t{2}, player_t{5}, player_t{6}}) {
    test_star_obj.mark_inhabited_by(p);
  }

  // Initialize planet names
  for (planetnum_t i = 1; i <= 5; ++i) {
    test_star_obj.set_planet_name(i, std::format("Planet{}", i.value - 1));
  }

  // Use Repository to save - this is how new objects are created
  JsonStore store(db);
  StarRepository star_repo(store);
  star_repo.save(test_star_obj);

  // Create EntityManager to test retrieval
  EntityManager em(db);

  // Test EntityManager peek - reads from SQLite via cache
  const auto* retrieved_star_ptr = em.peek_star(1);
  test::expect_ne(retrieved_star_ptr, nullptr);
  test::expect_eq(*retrieved_star_ptr, test_star_obj);

  // Verify sparse maps pruned leader default governor and zero AP in storage
  const star_struct& retrieved =
      StarPersistence::to_struct(*retrieved_star_ptr);
  test::expect_false(retrieved.governor.contains(player_t{1}));
  for (player_t p : all_players()) {
    test::expect_eq(retrieved_star_ptr->governor(p), test_star_obj.governor(p));
  }

  test::expect_false(retrieved.AP.contains(player_t{1}));
  for (player_t p : all_players()) {
    test::expect_eq(retrieved_star_ptr->AP(p), test_star_obj.AP(p));
  }

  // Verify explored and inhabited sets
  test::expect_true(retrieved_star_ptr->explored() == test_star_obj.explored());
  test::expect_true(retrieved_star_ptr->inhabited() ==
                    test_star_obj.inhabited());

  // Verify planet names
  for (planetnum_t i = 1; i <= 5; ++i) {
    test::expect_eq(retrieved_star_ptr->get_planet_name(i),
                    test_star_obj.get_planet_name(i));
  }

  // Database connection will be cleaned up automatically by Database destructor

  std::println(std::cout, "Star SQLite storage test passed!");
  return 0;
}
