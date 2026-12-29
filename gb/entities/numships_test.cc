// SPDX-License-Identifier: Apache-2.0

/// \file numships_test.cc
/// \brief Unit tests for EntityManager::num_ships() count and ship retrieval.

import gb.entities;
import gb.services;
import test;
import std;

int main() {
  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder(ctx).add_race("Explorers", 10.0, false, 2);
  EntityManager& entity_manager = ctx.em;

  // Get initial count (should be 0 before ships are added)
  shipnum_t initial_count = entity_manager.num_ships();
  test::expect_eq(initial_count, 0);

  // Create test ships
  auto test_ship1 = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{1}, Race::leader_id});
  test_ship1->set_number(1);
  test_ship1->set_name("TestShip1");

  auto test_ship2 = ShipFactory::create_from_template(
      ShipType::STYPE_CARGO, Recipient{player_t{1}, Race::leader_id});
  test_ship2->set_number(2);
  test_ship2->set_name("TestShip2");

  auto test_ship3 = ShipFactory::create_from_template(
      ShipType::STYPE_FIGHTER, Recipient{player_t{2}, Race::leader_id});
  test_ship3->set_number(3);
  test_ship3->set_name("TestShip3");

  // Store ships via EntityManager
  entity_manager.create_ship(std::move(test_ship1));
  entity_manager.create_ship(std::move(test_ship2));
  entity_manager.create_ship(std::move(test_ship3));

  // Test that num_ships() returns the correct count
  shipnum_t count_after_inserts = entity_manager.num_ships();
  test::expect_eq(count_after_inserts, 3);

  // Test that we can retrieve the ships
  const auto* retrieved_ship1 = entity_manager.peek_ship(1);
  test::expect_ne(retrieved_ship1, nullptr);
  test::expect_eq(retrieved_ship1->number(), 1);
  test::expect_eq(retrieved_ship1->name(), "TestShip1");
  test::expect_eq(retrieved_ship1->type(), ShipType::STYPE_SHUTTLE);

  const auto* retrieved_ship2 = entity_manager.peek_ship(2);
  test::expect_ne(retrieved_ship2, nullptr);
  test::expect_eq(retrieved_ship2->number(), 2);
  test::expect_eq(retrieved_ship2->name(), "TestShip2");
  test::expect_eq(retrieved_ship2->type(), ShipType::STYPE_CARGO);

  const auto* retrieved_ship3 = entity_manager.peek_ship(3);
  test::expect_ne(retrieved_ship3, nullptr);
  test::expect_eq(retrieved_ship3->number(), 3);
  test::expect_eq(retrieved_ship3->name(), "TestShip3");
  test::expect_eq(retrieved_ship3->type(), ShipType::STYPE_FIGHTER);

  // Test that retrieving a non-existent ship throws EntityNotFoundError
  test::expect_throws<EntityNotFoundError>(
      [&]() { entity_manager.peek_ship(999); });

  // Test that retrieving with invalid ship number (0) throws
  // EntityNotFoundError
  test::expect_throws<EntityNotFoundError>(
      [&]() { entity_manager.peek_ship(0); });

  // Test that retrieving with negative ship number throws EntityNotFoundError
  test::expect_throws<EntityNotFoundError>(
      [&]() { entity_manager.peek_ship(-1); });

  std::println(std::cout, "Numships and ship storage test passed!");
  std::println(std::cout, "Initial count: {}, Final count: {}", initial_count,
               count_after_inserts);
  return 0;
}