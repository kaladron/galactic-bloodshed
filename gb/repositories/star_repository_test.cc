// SPDX-License-Identifier: Apache-2.0

/// \file star_repository_test.cc
/// \brief Unit tests for StarRepository CRUD operations and SQLite JSON
/// persistence.

import dallib;
import gb.entities;
import gb.repositories;
import test;
import std;

int main() {
  // Create in-memory database and initialize schema
  Database db(":memory:");
  initialize_schema(db);

  // Create JsonStore and StarRepository
  JsonStore store(db);
  StarRepository repo(store);

  const auto make_test_star = [](starnum_t id, std::string_view name,
                                 UniverseCoordinates coords) {
    Star star{id, name, coords};
    star.set_stability(10);
    star.set_nova_stage(0);
    star.set_temperature(15);
    star.set_gravity(1.0);
    for (player_t p : {player_t{2}, player_t{4}, player_t{6}}) {
      star.mark_explored_by(p);
    }
    for (player_t p : {player_t{2}, player_t{3}, player_t{5}, player_t{6}}) {
      star.mark_inhabited_by(p);
    }
    for (player_t p : all_players()) {
      star.set_governor(p, static_cast<governor_t>(p.value));
      star.set_AP(p, (p.value - 1) * 2);
    }
    planetnum_t pnum{1};
    for (std::string_view pname : {"Mercury", "Venus", "Earth", "Mars",
                                   "Jupiter", "Saturn", "Uranus", "Neptune"}) {
      star.set_planet_name(pnum++, pname);
    }
    return star;
  };

  Star test_star = make_test_star(starnum_t{1}, "Sol", {100.5, 200.75});

  // Save star
  std::println(std::cout, "Save star...");
  bool saved = repo.save(test_star);
  test::expect_true(saved, "Failed to save star");
  auto star_json = test::require_value(store.retrieve("tbl_star", 1));
  test::expect_true(
      star_json.find("\"coordinates\":{\"x\":100.5,\"y\":200.75}") !=
          std::string::npos,
      "star_struct::coordinates must serialize as a UniverseCoordinates "
      "object");
  test::expect_true(
      star_json.find("\"explored\":[2,4,6]") != std::string::npos,
      "star_struct::explored must serialize as a sorted JSON player ID array");
  test::expect_true(
      star_json.find("\"inhabited\":[2,3,5,6]") != std::string::npos,
      "star_struct::inhabited must serialize as a sorted JSON player ID array");
  std::println(std::cout, "  ✓ Star saved successfully");

  // Retrieve by star number
  std::println(std::cout, "Retrieve star by number...");
  auto retrieved = repo.find_by_number(1);
  test::expect_true(retrieved.has_value(), "Failed to retrieve star");
  if (!retrieved) {
    return 1;
  }
  std::println(std::cout, "  ✓ Star retrieved successfully");

  // Verify data integrity using Star accessor methods
  std::println(std::cout, "Verify data integrity...");
  test::expect_eq(retrieved->get_name(), "Sol");
  test::expect_eq(retrieved->coordinates(), UniverseCoordinates(100.5, 200.75));
  test::expect_eq(retrieved->numplanets(), 8);
  test::expect_eq(retrieved->stability(), 10);
  test::expect_eq(retrieved->nova_stage(), 0);
  test::expect_eq(retrieved->temperature(), 15);
  test::expect_eq(retrieved->gravity(), 1.0);
  test::expect_true(retrieved->explored() == test_star.explored());
  test::expect_true(retrieved->inhabited() == test_star.inhabited());

  // Verify governor map using accessor (player_t is 1-indexed)
  for (player_t p : all_players()) {
    test::expect_eq(retrieved->governor(p), static_cast<governor_t>(p.value));
  }

  // Verify AP map using accessor
  for (player_t p : all_players()) {
    test::expect_eq(retrieved->AP(p), (p.value - 1) * 2);
  }

  // Verify planet names
  for (planetnum_t i = 1; i <= 8; ++i) {
    test::expect_eq(retrieved->get_planet_name(i),
                    test_star.get_planet_name(i));
  }
  std::println(std::cout, "  ✓ All fields match original");

  // Update star using Star methods
  std::println(std::cout, "Update star...");
  retrieved->set_temperature(20);
  retrieved->set_stability(8);
  saved = repo.save(*retrieved);
  test::expect_true(saved, "Failed to update star");
  std::println(std::cout, "  ✓ Star updated successfully");

  // Retrieve updated star
  std::println(std::cout, "Retrieve updated star...");
  auto updated = test::require_value(repo.find_by_number(1),
                                     "Failed to retrieve updated star");
  test::expect_eq(updated.temperature(), 20);
  test::expect_eq(updated.stability(), 8);
  std::println(std::cout, "  ✓ Updated values verified");

  // Save multiple stars
  std::println(std::cout, "Save multiple stars...");
  repo.save(make_test_star(starnum_t{2}, "Alpha Centauri", {50.0, 75.0}));
  repo.save(
      make_test_star(starnum_t{5}, "Proxima", {200.0, 150.0}));  // Gap 3, 4

  std::println(std::cout, "  ✓ Multiple stars saved");

  // Retrieve second star
  std::println(std::cout, "Retrieve second star...");
  auto star2_retrieved = test::require_value(repo.find_by_number(2));
  test::expect_eq(star2_retrieved.get_name(), "Alpha Centauri");
  test::expect_eq(star2_retrieved.coordinates(),
                  UniverseCoordinates(50.0, 75.0));
  std::println(std::cout, "  ✓ Second star retrieved correctly");

  // Retrieve third star
  std::println(std::cout, "Retrieve third star...");
  auto star3_retrieved = test::require_value(repo.find_by_number(5));
  test::expect_eq(star3_retrieved.get_name(), "Proxima");
  test::expect_eq(star3_retrieved.coordinates(),
                  UniverseCoordinates(200.0, 150.0));
  std::println(std::cout, "  ✓ Third star retrieved correctly");

  // Next available star number (monotonic max + 1)
  std::println(std::cout, "Next available star number...");
  const auto next_id = repo.next_available_id();
  test::expect_eq(next_id, 6, "Should return 6 (max + 1)");
  std::println(std::cout, "  ✓ Next star number is: {}", next_id);

  // Remove a star
  std::println(std::cout, "Remove star...");
  repo.remove(2);
  auto deleted = repo.find_by_number(2);
  test::expect_false(deleted.has_value(), "Star should be deleted");
  std::println(std::cout, "  ✓ Star removed successfully");

  // Find non-existent star
  std::println(std::cout, "Find non-existent star...");
  auto not_found = repo.find_by_number(999);
  test::expect_false(not_found.has_value(),
                     "Should not find non-existent star");
  std::println(std::cout,
               "  ✓ Correctly returns nullopt for non-existent star");

  // List all star IDs
  std::println(std::cout, "List all star IDs...");
  auto ids = repo.list_ids();
  test::expect_eq(ids.size(), 2, "Should have 2 stars after deletion");
  std::println(std::cout, "  ✓ Star count correct: {}", ids.size());

  // Corrupt JSON hydration fails fast with std::invalid_argument
  std::println(std::cout, "Reject corrupt JSON on Star hydration...");
  store.store("tbl_star", 99, R"({"star_id":99,"name":"Bad","gravity":-1.0})");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.find_by_number(99); });
  store.store("tbl_star", 99, R"({"star_id":99,"name":"Bad","stability":150})");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.find_by_number(99); });
  store.store("tbl_star", 99, R"({"star_id":99,"name":"Bad","explored":[0]})");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.find_by_number(99); });
  Star max_ap_star{99};
  max_ap_star.set_name("MaxAP");
  max_ap_star.set_AP(player_t{2}, LIMIT_APs);
  test::expect_true(repo.save(max_ap_star));
  test::expect_eq(test::require_value(repo.find_by_number(99)).AP(player_t{2}),
                  LIMIT_APs);
  for (const std::string_view bad_ap :
       {R"({"star_id":99,"name":"Bad","AP":{"2":-5}})",
        R"({"star_id":99,"name":"Bad","AP":{"2":256}})"}) {
    store.store("tbl_star", 99, bad_ap);
    test::expect_throws<std::runtime_error>(
        [&]() { (void)repo.find_by_number(99); });
  }
  store.store("tbl_star", 99, R"({"star_id":"bad"})");
  test::expect_throws<std::runtime_error>(
      [&]() { (void)repo.find_by_number(99); });
  std::println(std::cout, "  ✓ Corrupt JSON rejected on Star hydration");

  std::println(std::cout, "\nAll StarRepository tests passed!");
  return 0;
}
