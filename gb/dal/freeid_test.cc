// SPDX-License-Identifier: Apache-2.0

/// \file freeid_test.cc
/// \brief Unit tests for monotonic high-water-mark ID allocation in
/// repositories.

import dallib;
import gb.entities;
import gb.repositories;
import test;
import std;

int main() {
  TestContext ctx;
  ctx.with_galaxy();
  JsonStore store(ctx.db);
  RaceRepository(store).save(make_test_race({.player = 2}));
  ShipRepository ship_repo(store);

  std::println(std::cout, "Testing monotonic ship ID management...");

  // Empty table should return 1
  const auto id1 = ship_repo.next_available_id();
  test::expect_eq(id1, 1);
  std::println(std::cout, "✓ Empty table returns ID 1");

  // Create ships at 1, 2, 3, verify next is 4
  for (shipnum_t num : {shipnum_t{1}, shipnum_t{2}, shipnum_t{3}}) {
    auto ship = ShipFactory::create_from_template(
        ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
    ship->set_number(num);
    ship->set_name(std::format("Ship{}", num.value));
    ship_repo.save(*ship);
  }

  const auto id2 = ship_repo.next_available_id();
  test::expect_eq(id2, 4);
  std::println(std::cout, "✓ Sequential IDs 1,2,3 -> next is 4");

  // Delete middle ship 2, verify next is still 4 (monotonic, no gap reuse)
  ship_repo.delete_ship(2);
  const auto id3 = ship_repo.next_available_id();
  test::expect_eq(id3, 4);
  std::println(std::cout, "✓ Delete ship 2 -> next remains 4 (no gap reuse)");

  // Delete highest ship 3, verify sqlite_sequence preserves high-water mark 3
  // so next is still 4
  ship_repo.delete_ship(3);
  const auto id4 = ship_repo.next_available_id();
  test::expect_eq(id4, 4);
  std::println(
      std::cout,
      "✓ Delete highest ship 3 -> next remains 4 via AUTOINCREMENT sequence");

  // Delete remaining ship 1 (table now empty), verify next is still 4
  ship_repo.delete_ship(1);
  const auto id5 = ship_repo.next_available_id();
  test::expect_eq(id5, 4);
  std::println(std::cout,
               "✓ Delete all ships -> next remains 4 (never reuses dead IDs)");

  // Test commodities work the same way
  std::println(std::cout, "\nTesting monotonic commod ID management...");

  CommodRepository commod_repo(ctx.db);

  const auto cid1 = commod_repo.next_available_id();
  test::expect_eq(cid1, 1);
  std::println(std::cout, "✓ Empty commod table returns ID 1");

  // Create some commods
  Commod c1{1, 2, 1, CommodType::RESOURCE, 100, PlanetTarget{1, 1}};
  c1.mark_ready_for_delivery();
  commod_repo.save(c1);

  Commod c2{2, 2, 1, CommodType::FUEL, 200, PlanetTarget{1, 1}};
  c2.mark_ready_for_delivery();
  commod_repo.save(c2);

  Commod c4{4, 2, 1, CommodType::CRYSTAL, 300, PlanetTarget{1, 1}};
  c4.mark_ready_for_delivery();
  commod_repo.save(c4);

  const auto cid2 = commod_repo.next_available_id();
  test::expect_eq(cid2, 5);
  std::println(std::cout, "✓ Commod IDs 1,2,4 -> next is 5 (after max)");

  commod_repo.delete_commod(4);
  const auto cid3 = commod_repo.next_available_id();
  test::expect_eq(cid3, 5);
  std::println(std::cout,
               "✓ Delete highest commod 4 -> next remains 5 (no reuse)");

  std::println(std::cout, "\n✅ All monotonic ID management tests passed!");
  return 0;
}
