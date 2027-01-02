// SPDX-License-Identifier: Apache-2.0

/// \file sector_repository_test.cc
/// \brief Unit tests for SectorRepository CRUD operations and SectorMap SQLite
/// persistence.

import dallib;
import gb.entities;
import gb.repositories;
import test;
import std;

int main() {
  TestContext ctx;
  ctx.with_races();
  ctx.create_star("Star5", 5).build();
  ctx.create_star("Star9", 9).build();
  ctx.create_star("Star10", 10).build();

  // Create JsonStore and SectorRepository
  JsonStore store(ctx.db);
  PlanetRepository planets(store);
  planets.save(Planet{PlanetId{5, 1}, PlanetType::EARTH, Coordinates{10, 10}});
  planets.save(Planet{PlanetId{5, 2}, PlanetType::EARTH, Coordinates{10, 10}});
  planets.save(Planet{PlanetId{9, 1}, PlanetType::EARTH, Coordinates{4, 4}});
  planets.save(Planet{PlanetId{10, 3}, PlanetType::EARTH, Coordinates{3, 3}});
  SectorRepository repo(ctx.db);

  // Create a test planet to associate sectors with
  Planet test_planet{PlanetId{5, 1}, PlanetType::EARTH, Coordinates{10, 10}};

  // Create a test sector via make_test_sector
  const Sector test_sector = make_test_sector({
      .coords = {5, 7},
      .eff = 75,
      .fert = 50,
      .mobilization = 25,
      .crystals = 100,
      .resource = 500,
      .popn = 10000,
      .troops = 250,
      .owner = 2,
      .type = SectorType::SEC_LAND,
      .condition = SectorType::SEC_LAND,
  });

  // Save sector
  std::println(std::cout, "Save sector...");
  bool saved = repo.save_sector(test_sector, test_planet.id(), 5, 7);
  test::expect_true(saved, "Failed to save sector");
  std::println(std::cout, "  ✓ Sector saved successfully");

  // Retrieve sector by location
  std::println(std::cout, "Retrieve sector by location...");
  auto retrieved = repo.find_sector(test_planet.id(), 5, 7);
  test::expect_true(retrieved.has_value(), "Failed to retrieve sector");
  if (!retrieved) {
    return 1;
  }
  std::println(std::cout, "  ✓ Sector retrieved successfully");

  // Verify data integrity using equality & accessor methods
  std::println(std::cout, "Verify data integrity...");
  test::expect_eq(*retrieved, test_sector);
  const sector_struct& raw_sector = SectorPersistence::to_struct(test_sector);
  test::expect_eq(SectorPersistence::from_struct(raw_sector), test_sector);
  test::expect_eq(retrieved->coords(), test_sector.coords());
  test::expect_eq(retrieved->get_eff(), test_sector.get_eff());
  test::expect_eq(retrieved->get_fert(), test_sector.get_fert());
  test::expect_eq(retrieved->get_mobilization(),
                  test_sector.get_mobilization());
  test::expect_eq(retrieved->get_crystals(), test_sector.get_crystals());
  test::expect_eq(retrieved->get_resource(), test_sector.get_resource());
  test::expect_eq(retrieved->get_popn(), test_sector.get_popn());
  test::expect_eq(retrieved->get_troops(), test_sector.get_troops());
  test::expect_eq(retrieved->owner(), test_sector.owner());
  test::expect_eq(retrieved->get_type(), test_sector.get_type());
  test::expect_eq(retrieved->get_condition(), test_sector.get_condition());
  std::println(std::cout, "  ✓ All fields match original");

  // Update sector using setters
  std::println(std::cout, "Update sector...");
  retrieved->set_efficiency_bounded(90);
  retrieved->set_popn_exact(15000);
  retrieved->set_crystals(150);
  saved = repo.save_sector(*retrieved, test_planet.id(), 5, 7);
  test::expect_true(saved, "Failed to update sector");
  std::println(std::cout, "  ✓ Sector updated successfully");

  // Retrieve updated sector
  std::println(std::cout, "Retrieve updated sector...");
  auto updated = test::require_value(repo.find_sector(test_planet.id(), 5, 7),
                                     "Failed to retrieve updated sector");
  test::expect_eq(updated.get_eff(), 90);
  test::expect_eq(updated.get_popn(), 15000);
  test::expect_eq(updated.get_crystals(), 150);
  std::println(std::cout, "  ✓ Updated values verified");

  // Save multiple sectors...
  std::println(std::cout, "Save multiple sectors...");
  const Sector sector2 = make_test_sector({
      .coords = {3, 4},
      .eff = 60,
      .fert = 45,
      .owner = 2,
      .type = SectorType::SEC_SEA,
  });
  repo.save_sector(sector2, test_planet.id(), 3, 4);

  const Sector sector3 = make_test_sector({
      .coords = {8, 2},
      .eff = 80,
      .fert = 30,
      .owner = 2,
      .type = SectorType::SEC_MOUNT,
  });
  repo.save_sector(sector3, test_planet.id(), 8, 2);
  std::println(std::cout, "  ✓ Multiple sectors saved");

  // Retrieve different sectors
  std::println(std::cout, "Retrieve different sectors...");
  auto sec2 = test::require_value(repo.find_sector(test_planet.id(), 3, 4));
  test::expect_eq(sec2.get_type(), SectorType::SEC_SEA);
  test::expect_eq(sec2.coords(), Coordinates{3, 4});

  auto sec3 = test::require_value(repo.find_sector(test_planet.id(), 8, 2));
  test::expect_eq(sec3.get_type(), SectorType::SEC_MOUNT);
  test::expect_eq(sec3.coords(), Coordinates{8, 2});
  std::println(std::cout, "  ✓ Different sectors retrieved correctly");

  // Find non-existent sector
  std::println(std::cout, "Find non-existent sector...");
  auto not_found = repo.find_sector(test_planet.id(), 99, 99);
  test::expect_false(not_found.has_value(),
                     "Should not find non-existent sector");
  std::println(std::cout,
               "  ✓ Correctly returns nullopt for non-existent sector");

  // Sectors on different planets don't interfere
  std::println(std::cout, "Different planets...");
  Planet planet2{PlanetId{5, 2}, PlanetType::EARTH, Coordinates{10, 10}};

  const Sector sector_p2 = make_test_sector({
      .coords = {5, 7},  // Same coordinates as sector on planet 1
      .eff = 70,
      .fert = 50,
      .owner = 3,  // Different owner
      .type = SectorType::SEC_LAND,
  });
  repo.save_sector(sector_p2, planet2.id(), 5, 7);

  // Both sectors should exist independently
  auto p1_sec = test::require_value(repo.find_sector(test_planet.id(), 5, 7));
  auto p2_sec = test::require_value(repo.find_sector(planet2.id(), 5, 7));
  test::expect_eq(p1_sec.get_owner(), 2);
  test::expect_eq(p2_sec.get_owner(), 3);
  std::println(std::cout, "  ✓ Sectors on different planets handled correctly");

  // Save and load SectorMap (bulk operation)
  std::println(std::cout, "Save and load SectorMap (bulk)...");
  Planet small_planet{PlanetId{10, 3}, PlanetType::EARTH, Coordinates{3, 3}};

  // Create a sector map with all sectors initialized
  SectorMap test_map(small_planet);  // true = initialize all sectors
  for (int y = 0; y < 3; y++) {
    for (int x = 0; x < 3; x++) {
      auto& sec = test_map.get(Coordinates{x, y});
      sec.set_coords({x, y});
      sec.set_efficiency_bounded(50 + x + y);
      sec.set_fert(40);
      sec.set_popn_exact(1000 + (x + y));  // Simple population value
      sec.set_owner(2);
      sec.set_type((x + y) % 2 == 0 ? SectorType::SEC_LAND
                                    : SectorType::SEC_SEA);
    }
  }

  // Save entire map
  bool map_saved = repo.save_map(test_map);
  test::expect_true(map_saved, "Failed to save sector map");
  std::println(std::cout, "  ✓ SectorMap saved successfully");

  // Load SectorMap
  std::println(std::cout, "Load SectorMap...");
  SectorMap loaded_map = repo.load_map(small_planet);

  // Verify all sectors loaded correctly
  for (int y = 0; y < 3; y++) {
    for (int x = 0; x < 3; x++) {
      const auto& original = test_map.get(Coordinates{x, y});
      const auto& loaded = loaded_map.get(Coordinates{x, y});
      test::expect_eq(loaded.coords(), original.coords());
      test::expect_eq(loaded.get_eff(), original.get_eff());
      test::expect_eq(loaded.get_fert(), original.get_fert());
      test::expect_eq(loaded.get_popn(), original.get_popn());
      test::expect_eq(loaded.get_owner(), original.get_owner());
      test::expect_eq(loaded.get_type(), original.get_type());
    }
  }
  std::println(std::cout, "  ✓ SectorMap loaded and verified");

  // Update and save SectorMap...
  std::println(std::cout, "Update and save SectorMap...");
  for (int y = 0; y < 3; y++) {
    for (int x = 0; x < 3; x++) {
      auto& sec = loaded_map.get(Coordinates{x, y});
      sec.improve_efficiency(10);  // Increase efficiency by 10
      sec.add_popn(500);           // Add population
    }
  }

  map_saved = repo.save_map(loaded_map);
  test::expect_true(map_saved, "Failed to save updated map");

  // Reload and verify updates
  SectorMap updated_map = repo.load_map(small_planet);
  for (int y = 0; y < 3; y++) {
    for (int x = 0; x < 3; x++) {
      const auto& original = test_map.get(Coordinates{x, y});
      const auto& reloaded = updated_map.get(Coordinates{x, y});
      test::expect_eq(reloaded.get_eff(), original.get_eff() + 10);
      test::expect_eq(reloaded.get_popn(), original.get_popn() + 500);
    }
  }
  std::println(std::cout, "  ✓ SectorMap updates saved and verified");

  // Domain-typed find_sector() after SectorMap partial updates
  std::println(std::cout, "find_sector() after SectorMap partial updates...");
  const auto loaded_sector = repo.find_sector(test_planet.id(), 5, 7);
  test::expect_true(loaded_sector.has_value());
  if (!loaded_sector) {
    return 1;
  }
  test::expect_eq(loaded_sector->coords().x, 5);
  test::expect_eq(loaded_sector->coords().y, 7);
  test::expect_eq(loaded_sector->get_eff(), 90);        // From Test 5 update
  test::expect_eq(loaded_sector->get_popn(), 15000);    // From Test 5 update
  test::expect_eq(loaded_sector->get_crystals(), 150);  // From Test 5 update

  // Domain-typed save_sector() and find_sector() round-trip
  std::println(std::cout, "save_sector() and find_sector() round-trip...");
  const Sector new_sec(Coordinates{9, 9}, Percentage{95}, Percentage{85},
                       Percentage{30}, 200, 750, 20000, 500, player_t{2},
                       SectorType::SEC_LAND, SectorType::SEC_LAND);
  test::expect_true(repo.save_sector(new_sec, test_planet.id(), 9, 9));

  const auto verified = repo.find_sector(test_planet.id(), 9, 9);
  test::expect_true(verified.has_value());
  if (!verified) {
    return 1;
  }
  test::expect_eq(verified->coords(), new_sec.coords());
  test::expect_eq(verified->get_eff(), new_sec.get_eff());
  test::expect_eq(verified->get_fert(), new_sec.get_fert());
  test::expect_eq(verified->get_mobilization(), new_sec.get_mobilization());
  test::expect_eq(verified->get_crystals(), new_sec.get_crystals());
  test::expect_eq(verified->get_resource(), new_sec.get_resource());
  test::expect_eq(verified->get_popn(), new_sec.get_popn());
  test::expect_eq(verified->get_troops(), new_sec.get_troops());
  test::expect_eq(verified->owner(), new_sec.owner());
  test::expect_eq(verified->get_type(), new_sec.get_type());
  test::expect_eq(verified->get_condition(), new_sec.get_condition());

  // Non-existent sector lookup returns std::nullopt
  const auto missing = repo.find_sector(test_planet.id(), 99, 99);
  test::expect_false(missing.has_value());

  // Verify unowned Sector stores SQL NULL owner and round-trips as
  // std::nullopt, and coordinates derive from the (xpos, ypos) primary key
  Sector unowned_sec{};
  unowned_sec.set_coords({9, 9});
  test::expect_true(repo.save_sector(unowned_sec, test_planet.id(), 0, 0));
  {
    auto owner_stmt = ctx.db.prepare(
        "SELECT owner FROM tbl_sector "
        "WHERE star_id = 5 AND planet_order = 1 AND xpos = 0 AND ypos = 0");
    test::expect_true(owner_stmt.step());
    test::expect_true(owner_stmt.is_null(0));
  }
  auto reloaded_unowned =
      test::require_value(repo.find_sector(test_planet.id(), 0, 0));
  test::expect_eq(reloaded_unowned.owner(), std::nullopt);
  test::expect_eq(reloaded_unowned.coords(), Coordinates{0, 0});

  // Round-trip via save_sector and find_sector
  const Sector roundtrip(Coordinates{1, 1}, Percentage{42}, Percentage{73},
                         Percentage{0}, 0, 0, 12345, 0, player_t{3},
                         SectorType::SEC_FOREST, SectorType::SEC_SEA);
  test::expect_true(repo.save_sector(roundtrip, test_planet.id(), 1, 1));
  const auto retrieved_rt = repo.find_sector(test_planet.id(), 1, 1);
  test::expect_true(retrieved_rt.has_value());
  if (!retrieved_rt) {
    return 1;
  }
  test::expect_eq(retrieved_rt->coords(), roundtrip.coords());
  test::expect_eq(retrieved_rt->get_eff(), roundtrip.get_eff());
  test::expect_eq(retrieved_rt->get_fert(), roundtrip.get_fert());
  test::expect_eq(retrieved_rt->get_popn(), roundtrip.get_popn());
  test::expect_eq(retrieved_rt->owner(), roundtrip.owner());
  test::expect_eq(retrieved_rt->get_type(), roundtrip.get_type());

  // Test SectorMap dirty tracking and partial save
  std::println(std::cout, "Test SectorMap dirty tracking and partial save...");
  Planet dp_planet{PlanetId{9, 1}, PlanetType::EARTH, Coordinates{4, 4}};

  // Initialize and save 4x4 (16 sectors) map
  SectorMap dirty_test_map(dp_planet);
  for (auto& sec : dirty_test_map) {
    sec.set_popn_exact(100);
    sec.set_owner(2);
  }
  test::expect_eq(dirty_test_map.dirty_count(), 16);
  test::expect_true(dirty_test_map.is_any_dirty());
  repo.save_map(dirty_test_map);
  test::expect_eq(dirty_test_map.dirty_count(), 0);

  // Load map back from DB -> dirty count should be 0
  SectorMap fresh_map = repo.load_map(dp_planet);
  test::expect_eq(fresh_map.dirty_count(), 0);
  test::expect_false(fresh_map.is_any_dirty());
  test::expect_false(fresh_map.is_dirty(Coordinates{2, 2}));

  // Mutate only 1 sector at (2, 2)
  fresh_map.get(Coordinates{2, 2}).set_popn_exact(9999);
  test::expect_eq(fresh_map.dirty_count(), 1);
  test::expect_true(fresh_map.is_any_dirty());
  test::expect_true(fresh_map.is_dirty(Coordinates{2, 2}));
  test::expect_false(fresh_map.is_dirty(Coordinates{0, 0}));

  // Save map with out_saved tracking -> only the dirty sector (2, 2) is written
  std::flat_set<Coordinates> saved_coords;
  repo.save_map(fresh_map, &saved_coords);
  test::expect_eq(fresh_map.dirty_count(), 0);
  test::expect_eq(saved_coords.size(), 1);
  test::expect_true(saved_coords.contains(Coordinates{2, 2}));

  // Immediate subsequent save should save nothing and yield empty out_saved
  std::flat_set<Coordinates> saved_coords2;
  repo.save_map(fresh_map, &saved_coords2);
  test::expect_true(saved_coords2.empty());

  // Reload and verify
  SectorMap reloaded_map = repo.load_map(dp_planet);
  test::expect_eq(reloaded_map.get(Coordinates{2, 2}).get_popn(), 9999);
  test::expect_eq(reloaded_map.get(Coordinates{0, 0}).get_popn(), 100);
  std::println(std::cout,
               "  ✓ SectorMap dirty bitmask and partial save verified");

  // CHECK, STRICT, WITHOUT ROWID, and ReadOnlyScope enforcement on tbl_sector
  // (SectorPersistence::from_struct hydration guards are in sector_test.cc).
  {
    test::expect_throws<SqliteError>(
        [&]() { (void)ctx.db.prepare("SELECT rowid FROM tbl_sector"); });
    test::expect_throws<SqliteError>(
        [&]() { (void)ctx.db.prepare("SELECT data FROM tbl_sector"); });

    for (const std::string_view bad_sql : {
             "UPDATE tbl_sector SET type = 99 WHERE star_id = 5 AND "
             "planet_order = 1 AND xpos = 5 AND ypos = 7",
             "UPDATE tbl_sector SET type = -1 WHERE star_id = 5 AND "
             "planet_order = 1 AND xpos = 5 AND ypos = 7",
             "UPDATE tbl_sector SET condition = 99 WHERE star_id = 5 AND "
             "planet_order = 1 AND xpos = 5 AND ypos = 7",
             "UPDATE tbl_sector SET eff = 101 WHERE star_id = 5 AND "
             "planet_order = 1 AND xpos = 5 AND ypos = 7",
             "UPDATE tbl_sector SET eff = -1 WHERE star_id = 5 AND "
             "planet_order = 1 AND xpos = 5 AND ypos = 7",
             "UPDATE tbl_sector SET crystals = -1 WHERE star_id = 5 AND "
             "planet_order = 1 AND xpos = 5 AND ypos = 7",
             "UPDATE tbl_sector SET popn = 'bad' WHERE star_id = 5 AND "
             "planet_order = 1 AND xpos = 5 AND ypos = 7",
         }) {
      test::expect_throws<SqliteError>(
          [&]() { ctx.db.prepare(bad_sql).execute(); });
    }

    auto ro = ctx.db.create_read_only_scope();
    test::expect_throws<ReadOnlyError>(
        [&]() { (void)repo.save_sector(test_sector, test_planet.id(), 5, 7); });
    // ReadOnlyScope allows load_map and clean save_map, but blocks dirty saves
    SectorMap clean_map = repo.load_map(dp_planet);
    test::expect_eq(clean_map.dirty_count(), 0);
    test::expect_true(repo.save_map(clean_map));
    clean_map.get(Coordinates{0, 0}).set_popn_exact(123);
    test::expect_throws<ReadOnlyError>(
        [&]() { (void)repo.save_map(clean_map); });
    test::expect_eq(
        test::require_value(repo.find_sector(dp_planet.id(), 0, 0)).get_popn(),
        100);
  }

  // Batched load_map populates sparse persisted rows, isolates other planets,
  // supports MAX_X x MAX_Y, and rejects out-of-bounds sector coordinates.
  {
    const SectorMap sparse_map = repo.load_map(test_planet);
    test::expect_eq(sparse_map.dirty_count(), 0);
    test::expect_eq(sparse_map.get(5, 7).get_owner(), 2);
    test::expect_eq(sparse_map.get(5, 7).get_eff(), 90);
    test::expect_eq(sparse_map.get(3, 4).get_eff(), 60);
    test::expect_eq(sparse_map.get(8, 2).get_type(), SectorType::SEC_MOUNT);
    test::expect_eq(sparse_map.get(4, 4).coords(), Coordinates{4, 4});
    test::expect_eq(sparse_map.get(4, 4).owner(), std::nullopt);
    test::expect_eq(sparse_map.get(4, 4).get_type(), SectorType::SEC_SEA);

    const Sector oob_sector = make_test_sector({.coords = {10, 0}});
    test::expect_true(repo.save_sector(oob_sector, test_planet.id(), 10, 0));
    test::expect_throws<std::out_of_range>(
        [&]() { (void)repo.load_map(test_planet); });
    auto del = ctx.db.prepare(
        "DELETE FROM tbl_sector "
        "WHERE star_id = ? AND planet_order = ? AND xpos = ? AND ypos = ?");
    del.bind_id(1, test_planet.star_id());
    del.bind_id(2, test_planet.planet_order());
    del.bind_int(3, 10);
    del.bind_int(4, 0);
    del.execute();

    const Planet max_planet{PlanetId{10, 4}, PlanetType::GASGIANT,
                            Coordinates{MAX_X, MAX_Y}};
    test::expect_true(planets.save(max_planet));
    const Sector corner = make_test_sector(
        {.coords = {MAX_X - 1, MAX_Y - 1}, .type = SectorType::SEC_GAS});
    test::expect_true(
        repo.save_sector(corner, PlanetId{10, 4}, MAX_X - 1, MAX_Y - 1));
    const SectorMap max_map = repo.load_map(max_planet);
    test::expect_eq(max_map.dimensions(), Coordinates{MAX_X, MAX_Y});
    test::expect_eq(max_map.num_sectors(), MAX_X * MAX_Y);
    test::expect_eq(max_map.dirty_count(), 0);
    test::expect_eq(max_map.get(MAX_X - 1, MAX_Y - 1).get_type(),
                    SectorType::SEC_GAS);
  }

  static_assert(!std::is_copy_constructible_v<SectorRepository>);
  static_assert(!std::is_copy_assignable_v<SectorRepository>);
  static_assert(std::is_move_constructible_v<SectorRepository>);
  static_assert(!std::is_move_assignable_v<SectorRepository>);

  std::println(std::cout, "\nAll SectorRepository tests passed!");
  return 0;
}
