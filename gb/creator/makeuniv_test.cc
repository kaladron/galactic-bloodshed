// SPDX-License-Identifier: Apache-2.0

/// \file makeuniv_test.cc
/// \brief Invariant and end-to-end tests for UniverseGenerator.

import dallib;
import gb.entities;
import gb.services;
import gb.repositories;
import gb.creator;
import test;
import std;

namespace {

void test_universe_generator_in_memory() {
  std::println(std::cout, "Test: UniverseGenerator in-memory generation");

  Database db(":memory:");

  GB::creator::UniverseConfig config{
      .num_stars = 5,
      .min_planets = 2,
      .max_planets = 4,
      .planetless_chance_percent = 0,
      .auto_name_stars = true,
      .auto_name_planets = true,
      .print_star_info = false,
      .print_planet_info = false,
      .deity_password = "godpass",
      .deity_gov_password = "govpass",
  };

  GB::creator::UniverseGenerator generator(config);
  auto result = generator.generate(db);

  // Verify result statistics
  test::expect_eq(result.num_stars, 5);
  test::expect_gt(result.planet_count, 0);
  test::expect_gt(result.total_resources, 0);

  JsonStore store(db);
  UniverseRepository universe_repo(store);
  auto universe_opt = universe_repo.get_global_data();
  test::expect_true(universe_opt.has_value());
  test::expect_eq(db.count_non_asteroid_planets(), result.planet_count);
  EntityManager em(db);
  test::expect_eq(em.num_stars(), 5);
  test::expect_eq(em.max_star_id(), starnum_t{5});
  test::expect_eq(em.count_non_asteroid_planets(), result.planet_count);

  // Verify each star was persisted with valid properties
  StarRepository star_repo(store);
  PlanetRepository planet_repo(store);
  SectorRepository sector_repo(store);

  for (starnum_t snum = 1; snum <= 5; ++snum) {
    auto star_opt = star_repo.find_by_number(snum);
    test::expect_true(star_opt.has_value());
    if (!star_opt) {
      return;
    }
    test::expect_eq(star_opt->star_id(), snum);
    test::expect_false(star_opt->get_name().empty());
    test::expect_true(star_opt->gravity() > 0.0);
    test::expect_true(star_opt->temperature() > 0);

    const auto& pnames = star_opt->planet_names();
    test::expect_true(pnames.size() >= 2);
    test::expect_true(pnames.size() <= 4);

    // Verify each planet of the star was persisted
    for (planetnum_t pnum = 1; pnum <= star_opt->numplanets(); ++pnum) {
      auto planet = test::require_value(
          planet_repo.find_by_location(PlanetId{snum, pnum}));
      test::expect_eq(planet.star_id(), snum);
      test::expect_eq(planet.planet_order(), pnum);
      test::expect_gt(planet.dimensions().x, 0);
      test::expect_gt(planet.dimensions().y, 0);

      if (planet.type() != PlanetType::GASGIANT) {
        auto smap = sector_repo.load_map(planet);
        test::expect_gt(smap.num_sectors(), 0);
      }
    }
  }

  // Verify Player 1 was seeded as the disembodied Deity
  const auto* race = em.peek_race(player_t{1});
  test::expect_true(race != nullptr);
  if (race) {
    test::expect_true(race->is_deity_race());
    test::expect_false(race->guest());
    test::expect_false(race->gov_ship().has_value());
    test::expect_eq(race->leader().default_level(), ScopeLevel::LEVEL_UNIV);
    test::expect_eq(race->leader().homesystem, starnum_t{0});
    test::expect_eq(race->leader().homeplanetnum, planetnum_t{0});
    test::expect_eq(race->password(), "godpass");
    test::expect_eq(race->leader().password, "govpass");
  }

  // Verify victory/player tables: Player 1 seeded, mortal player rows not
  // pre-populated
  BlockRepository block_repo(store);
  PowerRepository power_repo(store);
  test::expect_true(block_repo.find_by_id(player_t{1}).has_value());
  test::expect_true(power_repo.find_by_id(player_t{1}).has_value());
  for (player_t p : all_players()) {
    if (p == 1) continue;
    test::expect_false(block_repo.find_by_id(p).has_value());
    test::expect_false(power_repo.find_by_id(p).has_value());
  }

  std::println(
      std::cout,
      "  ✓ In-memory universe generation passed (5 stars, {} planets, {} res)",
      result.planet_count, result.total_resources);
}

void test_universe_generator_planetless_stars() {
  std::println(std::cout, "Test: UniverseGenerator planetless stars option");

  Database db(":memory:");

  GB::creator::UniverseConfig config{
      .num_stars = 10,
      .min_planets = 1,
      .max_planets = 5,
      .planetless_chance_percent = 100,  // All stars must be planetless
      .deity_password = "godpass",
      .deity_gov_password = "govpass",
  };

  GB::creator::UniverseGenerator generator(config);
  auto result = generator.generate(db);

  test::expect_eq(result.num_stars, 10);
  test::expect_eq(result.planet_count, 0);

  JsonStore store(db);
  StarRepository star_repo(store);
  for (starnum_t snum = 1; snum <= 10; ++snum) {
    auto star_opt = star_repo.find_by_number(snum);
    test::expect_true(star_opt.has_value());
    if (!star_opt) {
      return;
    }
    test::expect_eq(star_opt->planet_names().size(), 0zu);
  }

  std::println(std::cout,
               "  ✓ 100% planetless chance verified across 10 stars");
}

void test_universe_generator_custom_names() {
  std::println(std::cout, "Test: UniverseGenerator custom name injection");

  Database db(":memory:");

  GB::creator::UniverseConfig config{
      .num_stars = 3,
      .min_planets = 1,
      .max_planets = 1,
      .planetless_chance_percent = 0,
      .deity_password = "godpass",
      .deity_gov_password = "govpass",
  };

  GB::creator::UniverseGenerator generator(config);
  generator.set_star_names({"Sol", "Alpha Centauri", "Sirius"});
  generator.set_planet_names({"Earth"});

  auto result = generator.generate(db);
  test::expect_eq(result.num_stars, 3);

  JsonStore store(db);
  StarRepository star_repo(store);
  std::set<std::string> expected_names{"Sol", "Alpha Centauri", "Sirius"};
  for (starnum_t snum = 1; snum <= 3; ++snum) {
    auto star = test::require_value(star_repo.find_by_number(snum));
    test::expect_true(expected_names.contains(star.get_name()));
  }

  std::println(std::cout, "  ✓ Custom star and planet name injection passed");
}

void test_universe_generator_partial_planetless_and_name_cap() {
  std::println(std::cout,
               "Test: UniverseGenerator partial planetless chance & name cap");

  const auto tmp_names =
      std::filesystem::temp_directory_path() / "test_1005_names.json";
  {
    std::ofstream out(tmp_names);
    out << "[";
    for (int i = 1; i <= 1005; ++i) {
      if (i > 1) out << ",";
      out << "\"StarName-" << i << "\"";
    }
    out << "]";
  }

  Database db(":memory:");
  GB::creator::UniverseConfig config{
      .num_stars = 5,
      .min_planets = 1,
      .max_planets = 2,
      .planetless_chance_percent = 1,
      .auto_name_stars = true,
      .auto_name_planets = false,
      .star_names_file = tmp_names.string(),
      .deity_password = "godpass",
      .deity_gov_password = "govpass",
  };

  GB::creator::UniverseGenerator generator(config);
  auto result = generator.generate(db);
  test::expect_eq(result.num_stars, 5);
  EntityManager em(db);
  for (starnum_t snum = 1; snum <= 5; ++snum) {
    test::expect_true(
        is_valid_addressable_name(em.peek_star(snum)->get_name()));
  }

  std::filesystem::remove(tmp_names);
}

void test_universe_generator_json_catalogs_and_validation() {
  std::println(std::cout,
               "Test: UniverseGenerator JSON catalog validation (MC/DC)");

  const auto tmp_dir = std::filesystem::temp_directory_path();
  auto expect_invalid_name_catalog = [&](std::string_view suffix,
                                         std::string_view payload) {
    const auto tmp_file = tmp_dir / std::format("makeuniv_bad_{}.json", suffix);
    {
      std::ofstream out(tmp_file);
      out << payload;
    }
    Database db(":memory:");
    GB::creator::UniverseConfig cfg{
        .num_stars = 1,
        .auto_name_stars = true,
        .auto_name_planets = false,
        .star_names_file = tmp_file.string(),
        .deity_password = "godpass",
        .deity_gov_password = "govpass",
    };
    GB::creator::UniverseGenerator gen(cfg);
    test::expect_throws<std::runtime_error>([&]() { gen.generate(db); });
    std::filesystem::remove(tmp_file);
  };

  // 1. Missing name catalog throws std::runtime_error
  {
    Database db(":memory:");
    GB::creator::UniverseConfig cfg{
        .num_stars = 1,
        .auto_name_stars = true,
        .auto_name_planets = false,
        .star_names_file = "/nonexistent/stars.json",
        .deity_password = "godpass",
        .deity_gov_password = "govpass",
    };
    GB::creator::UniverseGenerator gen(cfg);
    test::expect_throws<std::runtime_error>([&]() { gen.generate(db); });
  }

  // 2. Malformed JSON, empty array, overlong (>19), and invalid chars throw
  expect_invalid_name_catalog("syntax", R"(["Abel", )");
  expect_invalid_name_catalog("empty", R"([])");
  expect_invalid_name_catalog("too_long", R"(["12345678901234567890"])");
  expect_invalid_name_catalog("bad_char", R"(["Star_One"])");
  expect_invalid_name_catalog("bad_lead", R"(["-Star"])");
  expect_invalid_name_catalog("space", R"(["Star One"])");

  // 3. Invalid planet catalog path throws too
  {
    Database db(":memory:");
    GB::creator::UniverseConfig cfg{
        .num_stars = 1,
        .auto_name_stars = false,
        .auto_name_planets = true,
        .planet_names_file = "/nonexistent/planets.json",
        .deity_password = "godpass",
        .deity_gov_password = "govpass",
    };
    GB::creator::UniverseGenerator gen(cfg);
    test::expect_throws<std::runtime_error>([&]() { gen.generate(db); });
  }

  std::println(std::cout, "  ✓ JSON name catalog validation passed");
}

void test_universe_generator_deity_password_validation() {
  std::println(std::cout,
               "Test: UniverseGenerator deity password validation (MC/DC)");

  // 1. Empty deity_password
  {
    Database db(":memory:");
    GB::creator::UniverseConfig cfg{
        .num_stars = 1,
        .deity_password = "",
        .deity_gov_password = "govpass",
    };
    GB::creator::UniverseGenerator gen(cfg);
    test::expect_throws<std::invalid_argument>([&]() { gen.generate(db); });
  }

  // 2. Whitespace in deity_password
  {
    Database db(":memory:");
    GB::creator::UniverseConfig cfg{
        .num_stars = 1,
        .deity_password = "god pass",
        .deity_gov_password = "govpass",
    };
    GB::creator::UniverseGenerator gen(cfg);
    test::expect_throws<std::invalid_argument>([&]() { gen.generate(db); });
  }

  // 3. Empty deity_gov_password
  {
    Database db(":memory:");
    GB::creator::UniverseConfig cfg{
        .num_stars = 1,
        .deity_password = "godpass",
        .deity_gov_password = "",
    };
    GB::creator::UniverseGenerator gen(cfg);
    test::expect_throws<std::invalid_argument>([&]() { gen.generate(db); });
  }

  // 4. Whitespace in deity_gov_password
  {
    Database db(":memory:");
    GB::creator::UniverseConfig cfg{
        .num_stars = 1,
        .deity_password = "godpass",
        .deity_gov_password = "gov pass",
    };
    GB::creator::UniverseGenerator gen(cfg);
    test::expect_throws<std::invalid_argument>([&]() { gen.generate(db); });
  }

  // 5. Missing/invalid exam_file fails fast instead of seeding empty exams
  {
    Database db(":memory:");
    GB::creator::UniverseConfig cfg{
        .num_stars = 1,
        .exam_file = "/nonexistent/exam.dat",
        .deity_password = "godpass",
        .deity_gov_password = "govpass",
    };
    GB::creator::UniverseGenerator gen(cfg);
    test::expect_throws<std::runtime_error>([&]() { gen.generate(db); });
    // Failed generation rolls back all seeded rows atomically.
    test::expect_false(db.is_in_transaction());
    JsonStore store(db);
    test::expect_eq(store.count_where("tbl_universe"), 0);
    test::expect_eq(store.count_where("tbl_race"), 0);
    test::expect_eq(store.count_where("tbl_star"), 0);
    test::expect_eq(store.count_where("tbl_sector"), 0);
  }

  std::println(std::cout, "  ✓ Deity password validation (MC/DC) passed");
}

void test_inspect_database_path() {
  std::println(std::cout,
               "Test: inspect_database_path prior-DB and sidecar checks");

  const auto tmp_dir =
      std::filesystem::temp_directory_path() / "gb_makeuniv_db_check_test";
  std::filesystem::remove_all(tmp_dir);
  std::filesystem::create_directories(tmp_dir);

  auto touch = [](const std::filesystem::path& path) {
    std::ofstream out(path);
    out << "x";
  };

  // 1. Empty path and in-memory database
  {
    const auto empty_check = GB::creator::inspect_database_path("");
    test::expect_eq(empty_check.status,
                    GB::creator::DatabasePathStatus::EmptyPath);
    test::expect_false(empty_check.error_message.empty());

    const auto mem_check = GB::creator::inspect_database_path(":memory:");
    test::expect_eq(mem_check.status,
                    GB::creator::DatabasePathStatus::Available);
    test::expect_true(mem_check.existing_files.empty());
  }

  // 2. Sidecar naming appends to full filename without replacing extension
  const auto db_path = tmp_dir / "gb.db";
  const auto paths = GB::creator::database_file_paths(db_path);
  test::expect_eq(paths[0], db_path);
  test::expect_eq(paths[1], std::filesystem::path(db_path.string() + "-wal"));
  test::expect_eq(paths[2], std::filesystem::path(db_path.string() + "-shm"));
  test::expect_eq(paths[3],
                  std::filesystem::path(db_path.string() + "-journal"));

  // 3. Missing path (must not create any file)
  {
    const auto check = GB::creator::inspect_database_path(db_path.string());
    test::expect_eq(check.status, GB::creator::DatabasePathStatus::Available);
    test::expect_false(std::filesystem::exists(db_path));
  }

  // 4. Primary file and each SQLite sidecar detected individually & together
  for (const auto& candidate : paths) {
    touch(candidate);
    const auto check = GB::creator::inspect_database_path(db_path.string());
    test::expect_eq(check.status, GB::creator::DatabasePathStatus::Exists);
    test::expect_eq(check.existing_files.size(), 1zu);
    test::expect_eq(check.existing_files.front(), candidate);
    std::filesystem::remove(candidate);
  }
  touch(paths[0]);
  touch(paths[1]);
  touch(paths[2]);
  {
    const auto check = GB::creator::inspect_database_path(db_path.string());
    test::expect_eq(check.status, GB::creator::DatabasePathStatus::Exists);
    test::expect_eq(check.existing_files.size(), 3zu);
  }
  std::filesystem::remove(paths[0]);
  std::filesystem::remove(paths[1]);
  std::filesystem::remove(paths[2]);

  // 5. Dangling symlink at database path is reported as Exists
  const auto dangling_db = tmp_dir / "dangling.db";
  std::filesystem::create_symlink(tmp_dir / "missing_target.db", dangling_db);
  {
    const auto check = GB::creator::inspect_database_path(dangling_db.string());
    test::expect_eq(check.status, GB::creator::DatabasePathStatus::Exists);
    test::expect_eq(check.existing_files.size(), 1zu);
  }
  std::filesystem::remove(dangling_db);

  // 6. Directory and symlink-to-directory are rejected as IsDirectory
  const auto dir_db = tmp_dir / "dir.db";
  std::filesystem::create_directory(dir_db);
  {
    const auto check = GB::creator::inspect_database_path(dir_db.string());
    test::expect_eq(check.status, GB::creator::DatabasePathStatus::IsDirectory);
  }
  const auto link_dir_db = tmp_dir / "link_dir.db";
  std::filesystem::create_directory_symlink(dir_db, link_dir_db);
  {
    const auto check = GB::creator::inspect_database_path(link_dir_db.string());
    test::expect_eq(check.status, GB::creator::DatabasePathStatus::IsDirectory);
  }

  // 7. Non-directory parent component produces AccessError (ENOTDIR)
  const auto blocking_file = tmp_dir / "not_a_dir";
  touch(blocking_file);
  {
    const auto check =
        GB::creator::inspect_database_path((blocking_file / "gb.db").string());
    test::expect_eq(check.status, GB::creator::DatabasePathStatus::AccessError);
    test::expect_false(check.error_message.empty());
  }

  std::filesystem::remove_all(tmp_dir);
  std::println(std::cout, "  ✓ inspect_database_path checks passed");
}

void test_remove_database_files() {
  std::println(std::cout,
               "Test: remove_database_files removes DB and sidecars safely");

  const auto tmp_dir =
      std::filesystem::temp_directory_path() / "gb_makeuniv_db_remove_test";
  std::filesystem::remove_all(tmp_dir);
  std::filesystem::create_directories(tmp_dir);

  auto touch = [](const std::filesystem::path& path) {
    std::ofstream out(path);
    out << "x";
  };

  // 1. In-memory and missing paths are no-ops returning 0
  const auto db_path = tmp_dir / "gb.db";
  {
    const auto mem_res = GB::creator::remove_database_files(":memory:");
    test::expect_true(mem_res.has_value());
    test::expect_eq(*mem_res, 0zu);

    const auto missing_res =
        GB::creator::remove_database_files(db_path.string());
    test::expect_true(missing_res.has_value());
    test::expect_eq(*missing_res, 0zu);
  }

  // 2. Removes primary DB and all sidecars while leaving unrelated files intact
  const auto paths = GB::creator::database_file_paths(db_path);
  const auto unrelated = tmp_dir / "gb.db.bak";
  for (const auto& candidate : paths) {
    touch(candidate);
  }
  touch(unrelated);
  {
    const auto res = GB::creator::remove_database_files(db_path.string());
    test::expect_true(res.has_value());
    test::expect_eq(*res, 4zu);
    for (const auto& candidate : paths) {
      test::expect_false(std::filesystem::exists(candidate));
    }
    test::expect_true(std::filesystem::exists(unrelated));
  }

  // 3. Removes an orphaned sidecar file and a dangling symlink
  touch(paths[1]);
  {
    const auto res = GB::creator::remove_database_files(db_path.string());
    test::expect_true(res.has_value());
    test::expect_eq(*res, 1zu);
    test::expect_false(std::filesystem::exists(paths[1]));
  }
  const auto dangling = tmp_dir / "dangling.db";
  std::filesystem::create_symlink(tmp_dir / "missing.db", dangling);
  {
    const auto res = GB::creator::remove_database_files(dangling.string());
    test::expect_true(res.has_value());
    test::expect_eq(*res, 1zu);
    std::error_code ec;
    test::expect_eq(std::filesystem::symlink_status(dangling, ec).type(),
                    std::filesystem::file_type::not_found);
  }

  // 4. Rejects empty path, directory, symlink-to-directory, and ENOTDIR
  test::expect_false(GB::creator::remove_database_files("").has_value());

  const auto dir_db = tmp_dir / "dir.db";
  std::filesystem::create_directory(dir_db);
  test::expect_false(
      GB::creator::remove_database_files(dir_db.string()).has_value());
  test::expect_true(std::filesystem::is_directory(dir_db));

  const auto link_dir = tmp_dir / "link_dir.db";
  std::filesystem::create_directory_symlink(dir_db, link_dir);
  test::expect_false(
      GB::creator::remove_database_files(link_dir.string()).has_value());
  test::expect_true(std::filesystem::is_directory(dir_db));

  test::expect_false(
      GB::creator::remove_database_files((unrelated / "gb.db").string())
          .has_value());

  // 5. Reports filesystem error when removing from a read-only directory
  const auto ro_dir = tmp_dir / "readonly";
  std::filesystem::create_directory(ro_dir);
  const auto ro_db = ro_dir / "gb.db";
  touch(ro_db);
  std::filesystem::permissions(ro_dir,
                               std::filesystem::perms::owner_read |
                                   std::filesystem::perms::owner_exec,
                               std::filesystem::perm_options::replace);
  if (!std::ofstream(ro_dir / "probe").is_open()) {
    const auto res = GB::creator::remove_database_files(ro_db.string());
    test::expect_false(res.has_value());
    test::expect_true(std::filesystem::exists(ro_db));
  }
  std::filesystem::permissions(ro_dir, std::filesystem::perms::owner_all,
                               std::filesystem::perm_options::replace);

  std::filesystem::remove_all(tmp_dir);
  std::println(std::cout, "  ✓ remove_database_files checks passed");
}

}  // namespace

int main() {
  test_universe_generator_in_memory();
  test_universe_generator_planetless_stars();
  test_universe_generator_custom_names();
  test_universe_generator_partial_planetless_and_name_cap();
  test_universe_generator_json_catalogs_and_validation();
  test_universe_generator_deity_password_validation();
  test_inspect_database_path();
  test_remove_database_files();

  std::println(std::cout, "\n✅ All UniverseGenerator tests passed!");
  return 0;
}
