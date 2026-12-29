// SPDX-License-Identifier: Apache-2.0

/// \file sectormap_sqlite_test.cc
/// \brief Unit tests for SectorMap SQLite table persistence, caching, and
/// randomization.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

// Helper to populate a sector map with test data
void populate_sectormap(SectorMap& smap, const Planet& planet, int base_eff,
                        int base_popn) {
  for (int y = 0; y < planet.dimensions().y; y++) {
    for (int x = 0; x < planet.dimensions().x; x++) {
      auto& sector = smap.get(Coordinates{x, y});
      sector.set_coords({x, y});
      sector.set_efficiency_bounded(base_eff + (x * y));
      sector.set_fert(30 + x);
      sector.set_mobilization(10 + y);
      sector.set_crystals(resource_t{x} * 10);
      sector.set_resource(resource_t{y} * 20);
      sector.set_popn_exact(population_t{base_popn} * (x + 1) * (y + 1));
      sector.set_troops(x + y);
      sector.set_owner((x + y) % 2 + 1);

      // Vary sector types
      if (x == 0 || x == planet.dimensions().x - 1 || y == 0 ||
          y == planet.dimensions().y - 1) {
        sector.set_type(SectorType::SEC_SEA);
        sector.set_condition(SectorType::SEC_SEA);
      } else if ((x + y) % 3 == 0) {
        sector.set_type(SectorType::SEC_MOUNT);
        sector.set_condition(SectorType::SEC_MOUNT);
      } else if ((x + y) % 3 == 1) {
        sector.set_type(SectorType::SEC_LAND);
        sector.set_condition(SectorType::SEC_LAND);
      } else {
        sector.set_type(SectorType::SEC_FOREST);
        sector.set_condition(SectorType::SEC_FOREST);
      }
    }
  }
}

// Helper to verify two sector maps are identical
void verify_sectormap_equal(const SectorMap& original,
                            const SectorMap& retrieved, const Planet& planet) {
  for (int y = 0; y < planet.dimensions().y; y++) {
    for (int x = 0; x < planet.dimensions().x; x++) {
      const auto& orig = original.get(Coordinates{x, y});
      const auto& retr = retrieved.get(Coordinates{x, y});

      test::expect_eq(retr.coords(), orig.coords());
      test::expect_eq(retr.get_eff(), orig.get_eff());
      test::expect_eq(retr.get_fert(), orig.get_fert());
      test::expect_eq(retr.get_mobilization(), orig.get_mobilization());
      test::expect_eq(retr.get_crystals(), orig.get_crystals());
      test::expect_eq(retr.get_resource(), orig.get_resource());
      test::expect_eq(retr.get_popn(), orig.get_popn());
      test::expect_eq(retr.get_troops(), orig.get_troops());
      test::expect_eq(retr.get_owner(), orig.get_owner());
      test::expect_eq(retr.get_type(), orig.get_type());
      test::expect_eq(retr.get_condition(), orig.get_condition());
    }
  }
}

void test_entitymanager_sectormap(EntityManager& em, Database& db) {
  std::println(std::cout,
               "=== Testing EntityManager get_sectormap/peek_sectormap ===");

  // First, we need to create and save a planet so EntityManager can find it
  JsonStore store(db);
  PlanetRepository planets(store);

  Planet test_planet{PlanetId{5, 1}, PlanetType::WATER, Coordinates{8, 6}};
  planets.save(test_planet);

  // Create initial sector data using Repository (DAL layer)
  SectorMap initial_smap(test_planet);
  populate_sectormap(initial_smap, test_planet, 25, 50);
  SectorRepository sectors(store);
  sectors.save_map(initial_smap);

  // Test mutate_sectormap
  {
    em.mutate_sectormap(5, 1, [](SectorMap& smap) {
      // Verify data was loaded correctly
      test::expect_eq(smap.get(Coordinates{0, 0}).get_eff(),
                      25);  // base_eff + 0*0 = 25

      // Modify some sectors
      for (int i = 0; i < 4; i++) {
        auto& sector = smap.get(Coordinates{i, i});
        sector.set_efficiency_bounded(95);
        sector.set_popn_exact(77777);
      }
    });
  }

  std::println(std::cout, "  mutate_sectormap with auto-save: PASSED");

  // Clear cache to force reload from DB
  em.clear_cache();

  // Verify the updates persisted by loading again with with_sectormap
  {
    em.with_sectormap(5, 1, [](const SectorMap& smap) {
      for (int i = 0; i < 4; i++) {
        test::expect_eq(smap.get(Coordinates{i, i}).get_eff(), 95);
        test::expect_eq(smap.get(Coordinates{i, i}).get_popn(), 77777);
      }

      // Verify other sectors unchanged
      test::expect_eq(smap.get(Coordinates{5, 4}).get_eff(),
                      25 + 5 * 4);  // base_eff + x*y
    });
  }

  std::println(std::cout, "  Update persistence verified: PASSED");

  // Test peek_sectormap (read-only)
  {
    const SectorMap* smap_ptr = em.peek_sectormap(5, 1);
    test::expect_ne(smap_ptr, nullptr,
                    "peek_sectormap should return valid pointer");

    // Verify we see the updated data
    test::expect_eq(smap_ptr->get(Coordinates{0, 0}).get_eff(), 95);
  }

  std::println(std::cout, "  peek_sectormap read-only access: PASSED");

  // Test caching - multiple peeks should reference same data
  {
    const SectorMap* p1 = em.peek_sectormap(5, 1);
    const SectorMap* p2 = em.peek_sectormap(5, 1);
    test::expect_eq(p1, p2, "Multiple peeks should reference same cached data");

    // Modify via mutate_sectormap
    em.mutate_sectormap(5, 1, [](SectorMap& smap) {
      smap.get(Coordinates{7, 5}).set_efficiency_bounded(42);
    });

    // Should see change via peek
    test::expect_eq(p1->get(Coordinates{7, 5}).get_eff(), 42);
  }

  std::println(std::cout, "  Caching (single instance) verified: PASSED");

  // Test with non-existent planet
  {
    test::expect_throws<EntityNotFoundError>(
        [&em]() { std::ignore = em.peek_sectormap(999, 999); },
        "Non-existent planet should throw EntityNotFoundError");
  }

  std::println(std::cout, "  Non-existent planet handling: PASSED");
}

void test_multiple_planets_isolation(EntityManager& em, Database& db) {
  std::println(std::cout, "=== Testing multiple planets isolation ===");

  // Create and save planets so EntityManager can find them
  JsonStore store(db);
  PlanetRepository planets(store);

  Planet planet1{PlanetId{7, 1}, PlanetType::EARTH, Coordinates{6, 6}};
  planets.save(planet1);

  Planet planet2{PlanetId{7, 2}, PlanetType::WATER, Coordinates{4, 4}};
  planets.save(planet2);

  // Create different sector maps for each planet using Repository
  SectorMap smap1(planet1);
  populate_sectormap(smap1, planet1, 10, 100);
  SectorRepository sectors(store);
  sectors.save_map(smap1);

  SectorMap smap2(planet2);
  for (int y = 0; y < planet2.dimensions().y; y++) {
    for (int x = 0; x < planet2.dimensions().x; x++) {
      auto& sector = smap2.get(Coordinates{x, y});
      sector.set_coords({x, y});
      sector.set_efficiency_bounded(99);
      sector.set_popn_exact(12345);
      sector.set_type(SectorType::SEC_SEA);
      sector.set_condition(SectorType::SEC_SEA);
    }
  }
  sectors.save_map(smap2);

  // Load both via EntityManager and verify they're different
  const SectorMap* reload1 = em.peek_sectormap(7, 1);
  const SectorMap* reload2 = em.peek_sectormap(7, 2);

  test::expect_ne(reload1, nullptr);
  test::expect_ne(reload2, nullptr);

  // Planet 1 should have its values (base_eff=10, so (0,0) = 10 + 0*0 = 10)
  test::expect_eq(reload1->get(Coordinates{0, 0}).get_eff(), 10);
  test::expect_eq(reload1->get(Coordinates{0, 0}).get_popn(),
                  100);  // base_popn * 1 * 1

  // Planet 2 should have its own distinct values
  test::expect_eq(reload2->get(Coordinates{0, 0}).get_eff(), 99);
  test::expect_eq(reload2->get(Coordinates{0, 0}).get_popn(), 12345);

  std::println(std::cout, "  Planet isolation: PASSED");
}

void test_sectormap_random_and_shuffle() {
  std::println(std::cout, "=== Testing SectorMap shuffle and get_random ===");

  Planet test_planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 4}};

  SectorMap smap(test_planet);
  populate_sectormap(smap, test_planet, 10, 100);

  // 1. Test deterministic shuffle using explicit engine seed (collecting
  // Sector& view results)
  std::mt19937 mock_rng1(42);
  std::mt19937 mock_rng2(42);

  std::vector<std::pair<int, int>> coords1;
  for (Sector& s : smap.shuffle(mock_rng1)) {
    coords1.push_back({s.coords().x, s.coords().y});
  }

  std::vector<std::pair<int, int>> coords2;
  for (Sector& s : smap.shuffle(mock_rng2)) {
    coords2.push_back({s.coords().x, s.coords().y});
  }

  test::expect_eq(coords1.size(), 20);
  test::expect_eq(coords2.size(), 20);
  test::expect_eq(coords1, coords2);

  // Verify all sectors are present without duplicates in shuffled output
  std::set<std::pair<int, int>> unique_coords(coords1.begin(), coords1.end());
  test::expect_eq(unique_coords.size(), 20);

  // 2. Verify direct mutation through the returned Sector& view references
  for (Sector& s : smap.shuffle(mock_rng1)) {
    s.set_fert(99);
  }
  for (int x = 0; x < 5; ++x) {
    for (int y = 0; y < 4; ++y) {
      test::expect_eq(smap.get(Coordinates{x, y}).get_fert(), 99);
    }
  }

  // 3. Test get_random with deterministic mock engine
  std::mt19937 mock_rng3(999);
  auto& rand_sector = smap.get_random(mock_rng3);
  test::expect_ge(rand_sector.coords().x, 0);
  test::expect_lt(rand_sector.coords().x, 5);
  test::expect_ge(rand_sector.coords().y, 0);
  test::expect_lt(rand_sector.coords().y, 4);

  // 4. Test production game_rng() integration with seed_rand
  seed_rand(12345);
  std::vector<std::pair<int, int>> prod_coords1;
  for (Sector& s : smap.shuffle()) {
    prod_coords1.push_back({s.coords().x, s.coords().y});
  }

  seed_rand(12345);
  std::vector<std::pair<int, int>> prod_coords2;
  for (Sector& s : smap.shuffle()) {
    prod_coords2.push_back({s.coords().x, s.coords().y});
  }

  test::expect_eq(prod_coords1.size(), 20);
  test::expect_eq(prod_coords1, prod_coords2);

  std::println(std::cout, "  SectorMap shuffle and get_random: PASSED");
}

void test_sectormap_dirty_tracking_views_persistence(EntityManager& em,
                                                     Database& db) {
  std::println(
      std::cout,
      "Testing SectorMap dirty tracking on range views and shuffle...");

  JsonStore store(db);
  PlanetRepository planets(store);
  SectorRepository sectors(store);

  Planet test_planet{PlanetId{9, 1}, PlanetType::EARTH, Coordinates{4, 4}};
  planets.save(test_planet);

  SectorMap initial_smap(test_planet);
  for (int y = 0; y < test_planet.dimensions().y; ++y) {
    for (int x = 0; x < test_planet.dimensions().x; ++x) {
      initial_smap.get(Coordinates{x, y}).set_type(SectorType::SEC_LAND);
      initial_smap.get(Coordinates{x, y}).set_condition(SectorType::SEC_LAND);
    }
  }
  initial_smap.get(Coordinates{1, 1}).colonize(1, 200);
  sectors.save_map(initial_smap);

  // 1. Test that smap.occupied() marks only the occupied sector dirty and
  // persists
  {
    SectorMap smap = sectors.load_map(test_planet);
    test::expect_eq(smap.dirty_count(), 0);

    for (Sector& s : smap.occupied()) {
      s.set_popn_exact(500);
    }

    test::expect_eq(smap.dirty_count(), 1);
    test::expect_true(smap.is_dirty(Coordinates{1, 1}));
    sectors.save_map(smap);
    test::expect_eq(smap.dirty_count(), 0);
  }

  em.clear_cache();
  {
    SectorMap smap = sectors.load_map(test_planet);
    test::expect_eq(smap.get(Coordinates{1, 1}).get_popn(), 500);
  }

  // 2. Test that smap.shuffle() marks vended sectors dirty and persists
  {
    SectorMap smap = sectors.load_map(test_planet);
    test::expect_eq(smap.dirty_count(), 0);

    for (Sector& s :
         smap.shuffle() | std::views::filter(&Sector::is_occupied)) {
      s.set_popn_exact(900);
    }

    test::expect_gt(smap.dirty_count(), 0);
    sectors.save_map(smap);
    test::expect_eq(smap.dirty_count(), 0);
  }

  {
    SectorMap smap = sectors.load_map(test_planet);
    test::expect_eq(smap.get(Coordinates{1, 1}).get_popn(), 900);
  }

  // 3. Test that direct non-const iteration marks sectors dirty and persists
  {
    SectorMap smap = sectors.load_map(test_planet);
    test::expect_eq(smap.dirty_count(), 0);

    for (Sector& s : smap) {
      if (s.coords() == Coordinates{2, 2}) {
        s.set_popn_exact(1234);
      }
    }

    test::expect_eq(smap.dirty_count(), 16);
    sectors.save_map(smap);
    test::expect_eq(smap.dirty_count(), 0);
  }

  {
    SectorMap smap = sectors.load_map(test_planet);
    test::expect_eq(smap.get(Coordinates{2, 2}).get_popn(), 1234);
  }

  // 4. Test consume_dirty_sectors and out_saved tracking
  {
    SectorMap smap = sectors.load_map(test_planet);
    test::expect_eq(smap.dirty_count(), 0);
    smap.get(Coordinates{0, 1}).set_popn_exact(42);
    smap.get(Coordinates{3, 2}).set_popn_exact(84);
    test::expect_eq(smap.dirty_count(), 2);

    std::flat_set<Coordinates> saved_coords;
    sectors.save_map(smap, &saved_coords);
    test::expect_eq(smap.dirty_count(), 0);
    test::expect_eq(saved_coords.size(), 2);
    test::expect_true(saved_coords.contains(Coordinates{0, 1}));
    test::expect_true(saved_coords.contains(Coordinates{3, 2}));
  }

  std::println(std::cout,
               "  SectorMap dirty tracking views persistence: PASSED");
}

int main() {
  TestContext ctx;
  ctx.with_races();
  ctx.create_star("Star5", 5).build();
  ctx.create_star("Star7", 7).build();
  ctx.create_star("Star9", 9).build();

  // Run all tests
  test_entitymanager_sectormap(ctx.em, ctx.db);
  test_multiple_planets_isolation(ctx.em, ctx.db);
  test_sectormap_random_and_shuffle();
  test_sectormap_dirty_tracking_views_persistence(ctx.em, ctx.db);

  std::println(std::cout, "\nAll SectorMap tests passed!");
  return 0;
}
