// SPDX-License-Identifier: Apache-2.0

/// \file block_json_test.cc
/// \brief Unit tests for Block entity SQLite JSON serialization and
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

  // Initialize database tables - this will create the tbl_block table
  initialize_schema(db);

  std::flat_map<player_t, Block> test_blocks;
  for (player_t p : all_players()) {
    test_blocks.emplace(p, Block{p});
  }

  // Initialize some test data for a few players
  auto& b1 = test_blocks.at(1);
  b1.set_name("TestPlayer1");
  b1.set_motto("TestMotto1");
  for (player_t p : {player_t{1}, player_t{2}, player_t{6}}) {
    b1.invite(p);
  }
  for (player_t p : {player_t{2}, player_t{3}, player_t{7}}) {
    b1.pledge(p);
  }
  b1.set_systems_owned(5);
  b1.accumulate_member_power(make_test_power(player_t{1}, {.money = 50000}));
  test::expect_eq(b1.members(), 1U);

  auto& b2 = test_blocks.at(2);
  b2.set_name("TestPlayer2");
  b2.set_motto("TestMotto2");
  for (player_t p : {player_t{1}, player_t{3}, player_t{4}}) {
    b2.invite(p);
  }
  for (player_t p : {player_t{1}, player_t{6}, player_t{9}}) {
    b2.pledge(p);
  }
  b2.set_systems_owned(3);
  b2.accumulate_member_power(make_test_power(player_t{2}, {.money = 30000}));
  test::expect_eq(b2.members(), 1U);

  // Test EntityManager - stores and retrieves block data
  // First save using repository
  JsonStore store(db);
  RaceRepository race_repo(store);
  BlockRepository block_repo(store);
  for (player_t p : all_players()) {
    race_repo.save(make_test_race({.player = p}));
    block_repo.save(test_blocks.at(p));
  }

  // Now use EntityManager to retrieve and verify
  EntityManager em(db);
  for (player_t p : all_players()) {
    const auto* block_ptr = em.peek_block(p);
    test::expect_ne(block_ptr, nullptr);  // Should exist now
    test::expect_eq(*block_ptr, test_blocks.at(p));
  }

  // Database connection will be cleaned up automatically by Sql destructor

  std::println(std::cout, "block SQLite JSON storage test passed!");
  return 0;
}