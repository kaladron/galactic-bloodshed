// SPDX-License-Identifier: Apache-2.0

///// \file ship_spatial_parity_test.cc
/// \brief Test suite verifying indexed spatial queries and ShipList spatial
/// helpers.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

namespace {

void test_empty_universe_parity(TestContext& ctx) {
  JsonStore store(ctx.db);
  ShipRepository ships_repo(store);

  // When no ships exist, all spatial queries return empty vectors matching
  // empty lists
  test::expect_true(ships_repo.find_in_star(starnum_t{1}).empty());
  test::expect_true(
      ships_repo.find_on_planet(PlanetId{starnum_t{1}, planetnum_t{1}})
          .empty());
  test::expect_true(ships_repo.find_in_hangar(shipnum_t{1}).empty());
  test::expect_true(ships_repo.find_by_owner(player_t{2}).empty());
  test::expect_true(ships_repo.find_alive().empty());

  std::println(std::cout, "✓ Empty universe parity verified");
}

void test_star_spatial_parity(TestContext& ctx) {
  JsonStore store(ctx.db);
  ShipRepository ships_repo(store);

  // Star 1 already exists in with_galaxy(); add ships in orbit
  const auto s1 = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                      .owned_by(2)
                      .in_star_orbit(1)
                      .with_alive(true)
                      .build();

  const auto s2 = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                      .owned_by(2)
                      .in_star_orbit(1)
                      .with_alive(true)
                      .build();
  ctx.em.mutate_ship(s2, [&](Ship& s) { ctx.em.destroy_ship(s); });

  const auto s3 = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                      .owned_by(3)
                      .in_star_orbit(1)
                      .with_alive(true)
                      .build();

  // 1. Query via ShipRepository indexed spatial queries
  auto indexed_alive = ships_repo.find_in_star(starnum_t{1});

  test::expect_eq(indexed_alive.size(), 2);
  test::expect_eq(indexed_alive, (std::vector<shipnum_t>{s1, s3}));

  // 2. Query via ShipList::readonly_in_star
  std::vector<shipnum_t> shiplist_in_star_alive;
  for (const Ship& s : ShipList::readonly_in_star(ctx.em, starnum_t{1})) {
    shiplist_in_star_alive.push_back(s.number());
  }
  test::expect_eq(indexed_alive, shiplist_in_star_alive);

  // 3. Query via ShipList::in_star (mutable)
  std::vector<shipnum_t> shiplist_in_star_mutable;
  for (auto handle : ShipList::in_star(ctx.em, starnum_t{1})) {
    shiplist_in_star_mutable.push_back(handle->number());
  }
  test::expect_eq(indexed_alive, shiplist_in_star_mutable);

  // 4. Verify GameObj Star ScopeLevel matches
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);
  g.set_scope_star(1);

  std::vector<shipnum_t> shiplist_scope_alive;
  for (const Ship& s :
       ShipList::readonly(ctx.em, g, ShipList::IterationType::Scope)) {
    if (s.alive()) {
      shiplist_scope_alive.push_back(s.number());
    }
  }
  test::expect_eq(indexed_alive, shiplist_scope_alive);

  std::println(std::cout, "✓ Star spatial query parity verified");
}

void test_planet_spatial_parity(TestContext& ctx) {
  JsonStore store(ctx.db);
  ShipRepository ships_repo(store);

  // Planet (Star 1, Planet 1) already exists in with_galaxy()
  const auto p1 = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                      .owned_by(2)
                      .in_planet_orbit(1, 1)
                      .with_alive(true)
                      .build();

  const auto p2 = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                      .owned_by(2)
                      .in_planet_orbit(1, 1)
                      .with_alive(true)
                      .build();

  // Destroyed ship on same planet (should be excluded)
  const auto p3 = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                      .owned_by(2)
                      .in_planet_orbit(1, 1)
                      .with_alive(true)
                      .build();
  ctx.em.mutate_ship(p3, [&](Ship& s) { ctx.em.destroy_ship(s); });

  // 1. Query via ShipRepository indexed spatial query
  auto indexed_alive =
      ships_repo.find_on_planet(PlanetId{starnum_t{1}, planetnum_t{1}});

  // 2. Verify results
  test::expect_eq(indexed_alive.size(), 2);
  test::expect_eq(indexed_alive, (std::vector<shipnum_t>{p1, p2}));

  // 3. Query via ShipList::readonly_on_planet
  std::vector<shipnum_t> shiplist_on_planet;
  for (const Ship& s : ShipList::readonly_on_planet(
           ctx.em, PlanetId{starnum_t{1}, planetnum_t{1}})) {
    shiplist_on_planet.push_back(s.number());
  }
  test::expect_eq(indexed_alive, shiplist_on_planet);

  // 4. Verify ShipList Scope iteration at planet scope
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);
  g.set_scope_planet(PlanetId{1, 1});

  std::vector<shipnum_t> shiplist_scope_alive;
  for (const Ship& s :
       ShipList::readonly(ctx.em, g, ShipList::IterationType::Scope)) {
    if (s.alive()) {
      shiplist_scope_alive.push_back(s.number());
    }
  }
  test::expect_eq(indexed_alive, shiplist_scope_alive);

  std::println(std::cout, "✓ Planet spatial query parity verified");
}

void test_hangar_docked_parity(TestContext& ctx) {
  JsonStore store(ctx.db);
  ShipRepository ships_repo(store);

  // Carrier ship contains docked fighters
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(2)
                              .in_star_orbit(1)
                              .with_alive(true)
                              .build();

  const auto f1_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                         .owned_by(2)
                         .docked_to(carrier_id)
                         .with_alive(true)
                         .build();

  const auto f2_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                         .owned_by(2)
                         .docked_to(carrier_id)
                         .with_alive(true)
                         .build();

  // 1. Query via ShipRepository indexed hangar query
  auto indexed_hangar = ships_repo.find_in_hangar(carrier_id);

  // 2. Verify results
  test::expect_eq(indexed_hangar.size(), 2);
  test::expect_eq(indexed_hangar, (std::vector<shipnum_t>{f1_id, f2_id}));

  // 3. Verify ShipList::readonly_in_carrier
  std::vector<shipnum_t> shiplist_carrier;
  for (const Ship& s : ShipList::readonly_in_carrier(ctx.em, carrier_id)) {
    shiplist_carrier.push_back(s.number());
  }
  test::expect_eq(indexed_hangar, shiplist_carrier);

  // 4. Verify ShipList::in_carrier (mutable)
  std::vector<shipnum_t> shiplist_carrier_mutable;
  for (auto handle : ShipList::in_carrier(ctx.em, carrier_id)) {
    shiplist_carrier_mutable.push_back(handle->number());
  }
  test::expect_eq(indexed_hangar, shiplist_carrier_mutable);

  std::println(std::cout, "✓ Hangar docked query parity verified");
}

void test_star_system_nested_berth_parity() {
  TestContext ctx;
  ctx.with_galaxy();
  ctx.em.create_race(make_test_race({.player = 2}));
  JsonStore store(ctx.db);
  ShipRepository ships_repo(store);

  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(2)
                              .in_star_orbit(1)
                              .build();
  const auto sub_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                          .owned_by(2)
                          .docked_to(carrier_id)
                          .build();
  const auto pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                          .owned_by(2)
                          .docked_to(sub_id)
                          .build();
  const auto deep_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                           .owned_by(2)
                           .in_deep_space()
                           .build();
  const auto deep_pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                               .owned_by(2)
                               .docked_to(deep_id)
                               .build();

  const std::vector<shipnum_t> expected{carrier_id, sub_id, pod_id};
  test::expect_eq(ships_repo.find_in_star_system(starnum_t{1}), expected);
  test::expect_eq(ctx.em.ships_in_star_system(starnum_t{1}), expected);
  test::expect_false(std::ranges::contains(
      ctx.em.ships_in_star_system(starnum_t{1}), deep_pod_id));
  test::expect_true(ctx.em.ships_in_star_system(starnum_t{0}).empty());

  // Cold cache (including loading only the deepest child into ship_cache)
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.ships_in_star_system(starnum_t{1}), expected);
  ctx.em.clear_cache();
  test::expect_true(ctx.em.peek_ship(pod_id)->location() ==
                    ShipLocation{Berthed{sub_id}});
  test::expect_eq(ctx.em.ships_in_star_system(starnum_t{1}), expected);

  std::println(std::cout, "✓ Star-system nested berth query parity verified");
}

void test_empire_and_global_parity(TestContext& ctx) {
  JsonStore store(ctx.db);
  ShipRepository ships_repo(store);

  // Query player 2 ships via index
  auto p2_indexed = ships_repo.find_by_owner(player_t{2});

  // Collect player 2 ships via ShipList AllAlive
  std::vector<shipnum_t> p2_shiplist;
  for (const Ship& s :
       ShipList::readonly(ctx.em, ShipList::IterationType::AllAlive)) {
    if (s.owner() == 2) {
      p2_shiplist.push_back(s.number());
    }
  }
  test::expect_eq(p2_indexed, p2_shiplist);

  // Query all alive ships via index
  auto all_alive_indexed = ships_repo.find_alive();

  // Collect all alive ships via ShipList AllAlive
  std::vector<shipnum_t> all_alive_shiplist;
  for (const Ship& s :
       ShipList::readonly(ctx.em, ShipList::IterationType::AllAlive)) {
    all_alive_shiplist.push_back(s.number());
  }
  test::expect_eq(all_alive_indexed, all_alive_shiplist);

  std::println(std::cout, "✓ Empire and global query parity verified");
}

}  // namespace

int main() {
  std::println(std::cout, "Running Ship spatial parity tests...");

  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder(ctx)
      .add_race("Fleet", 10.0, false, 2)
      .add_race("Foreign", 10.0, false, 3);
  test_empty_universe_parity(ctx);
  test_star_spatial_parity(ctx);
  test_planet_spatial_parity(ctx);
  test_hangar_docked_parity(ctx);
  test_star_system_nested_berth_parity();
  test_empire_and_global_parity(ctx);

  std::println(std::cout, "\nAll Ship spatial parity tests passed!");
  return 0;
}
