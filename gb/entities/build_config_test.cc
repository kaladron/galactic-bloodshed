// SPDX-License-Identifier: Apache-2.0

/// \file build_config_test.cc
/// \brief Unit tests for CMake-configured version and directory path constants.

import gb.entities;
import test;
import std;

static_assert(!GB_VERSION.empty());
static_assert(!PKG_DATA_DIR.empty());
static_assert(!PKG_STATE_DIR.empty());
static_assert(!HELP_DIR.empty());
static_assert(is_valid_entity_name("Chi'ih-yu"));
static_assert(is_valid_entity_name("St. Jude 2"));
static_assert(is_valid_entity_name("1234567890123456789"));
static_assert(!is_valid_entity_name(""));
static_assert(!is_valid_entity_name("-Hyphen"));
static_assert(!is_valid_entity_name("Bad_Name"));
static_assert(!is_valid_entity_name("12345678901234567890"));
static_assert(is_valid_addressable_name("Chi'ih-yu"));
static_assert(is_valid_addressable_name("Vega-Prime"));
static_assert(is_valid_addressable_name("St.Jude"));
static_assert(is_valid_addressable_name("1234567890123456789"));
static_assert(!is_valid_addressable_name(""));
static_assert(!is_valid_addressable_name("-Hyphen"));
static_assert(!is_valid_addressable_name("Vega Prime"));
static_assert(!is_valid_addressable_name("Bad_Name"));
static_assert(!is_valid_addressable_name("12345678901234567890"));

extern "C" {
int setenv(const char* name, const char* value, int overwrite) noexcept;
int unsetenv(const char* name) noexcept;
}

namespace {

void test_configured_constants_and_path_helpers() {
  // 0. When CTest sets GB_DATADIR (including Release pre-install builds),
  // static JSON assets resolve cleanly on disk.
  if (const char* env_datadir = std::getenv("GB_DATADIR");
      env_datadir != nullptr && *env_datadir != '\0') {
    test::expect_true(
        std::filesystem::is_regular_file(pkg_data_path("stars.json")));
    test::expect_true(
        std::filesystem::is_regular_file(pkg_data_path("planets.json")));
  }

  // 1. Unset environment falls back to compiled PKG_DATA_DIR / PKG_STATE_DIR
  unsetenv("GB_DATADIR");
  unsetenv("GB_STATEDIR");

  const auto stars_json = pkg_data_path("stars.json");
  test::expect_eq(stars_json.filename().string(), "stars.json");
  test::expect_eq(stars_json,
                  std::filesystem::path{PKG_DATA_DIR} / "stars.json");
  test::expect_not_contains(stars_json.string(), "//");
  if (std::filesystem::is_directory(PKG_DATA_DIR)) {
    test::expect_true(std::filesystem::is_regular_file(stars_json));
  }

  const auto planets_json = pkg_data_path("planets.json");
  test::expect_eq(planets_json.filename().string(), "planets.json");
  test::expect_eq(planets_json,
                  std::filesystem::path{PKG_DATA_DIR} / "planets.json");
  if (std::filesystem::is_directory(PKG_DATA_DIR)) {
    test::expect_true(std::filesystem::is_regular_file(planets_json));
  }

  const auto nogo = pkg_state_path("nogo");
  test::expect_eq(nogo.filename().string(), "nogo");
  test::expect_eq(nogo, std::filesystem::path{PKG_STATE_DIR} / "nogo");
  test::expect_not_contains(nogo.string(), "//");

  const auto db = default_db_path();
  test::expect_eq(db.filename().string(), "gb.db");
  test::expect_eq(db, pkg_state_path("gb.db"));
  test::expect_not_contains(db.string(), "//");

  // 2. Empty environment variables also fall back to compiled defaults
  setenv("GB_DATADIR", "", 1);
  setenv("GB_STATEDIR", "", 1);
  test::expect_eq(pkg_data_path("exam.dat"),
                  std::filesystem::path{PKG_DATA_DIR} / "exam.dat");
  test::expect_eq(pkg_state_path("nogo"),
                  std::filesystem::path{PKG_STATE_DIR} / "nogo");

  // 3. Non-empty GB_DATADIR / GB_STATEDIR override compiled install paths
  setenv("GB_DATADIR", "/tmp/gb-test-data", 1);
  setenv("GB_STATEDIR", "/tmp/gb-test-state", 1);
  test::expect_eq(pkg_data_path("exam.dat"),
                  std::filesystem::path{"/tmp/gb-test-data/exam.dat"});
  test::expect_eq(pkg_state_path("nogo"),
                  std::filesystem::path{"/tmp/gb-test-state/nogo"});
  test::expect_eq(default_db_path(),
                  std::filesystem::path{"/tmp/gb-test-state/gb.db"});

  const std::filesystem::path help_dir{HELP_DIR};
  test::expect_false(help_dir.empty());
}

void test_entity_name_validation_mcdc() {
  // Exercise ASCII alphanumeric ranges, allowed punctuation, and boundary
  // chars.
  test::expect_true(is_ascii_alnum('a'));
  test::expect_true(is_ascii_alnum('z'));
  test::expect_false(is_ascii_alnum('`'));
  test::expect_false(is_ascii_alnum('{'));
  test::expect_true(is_ascii_alnum('A'));
  test::expect_true(is_ascii_alnum('Z'));
  test::expect_false(is_ascii_alnum('@'));
  test::expect_false(is_ascii_alnum('['));
  test::expect_true(is_ascii_alnum('0'));
  test::expect_true(is_ascii_alnum('9'));
  test::expect_false(is_ascii_alnum('/'));
  test::expect_false(is_ascii_alnum(':'));

  test::expect_true(is_valid_entity_name_char(' '));
  test::expect_true(is_valid_entity_name_char('.'));
  test::expect_true(is_valid_entity_name_char('-'));
  test::expect_true(is_valid_entity_name_char('\''));
  test::expect_false(is_valid_entity_name_char('_'));

  test::expect_true(is_valid_addressable_name_char('.'));
  test::expect_true(is_valid_addressable_name_char('-'));
  test::expect_true(is_valid_addressable_name_char('\''));
  test::expect_false(is_valid_addressable_name_char(' '));
  test::expect_false(is_valid_addressable_name_char('_'));

  test::expect_false(is_valid_entity_name(""));
  test::expect_false(is_valid_entity_name("12345678901234567890"));
  test::expect_false(is_valid_entity_name("-LeadingHyphen"));
  test::expect_false(is_valid_entity_name("Bad_Char"));
  test::expect_true(is_valid_entity_name("Chi'ih-yu"));
  test::expect_true(is_valid_entity_name("St. Jude 2"));
  test::expect_true(is_valid_entity_name("1234567890123456789"));

  test::expect_false(is_valid_addressable_name(""));
  test::expect_false(is_valid_addressable_name("12345678901234567890"));
  test::expect_false(is_valid_addressable_name("-LeadingHyphen"));
  test::expect_false(is_valid_addressable_name("Vega Prime"));
  test::expect_false(is_valid_addressable_name("Bad_Char"));
  test::expect_true(is_valid_addressable_name("Chi'ih-yu"));
  test::expect_true(is_valid_addressable_name("Vega-Prime"));
  test::expect_true(is_valid_addressable_name("St.Jude"));
  test::expect_true(is_valid_addressable_name("1234567890123456789"));
}

}  // namespace

int main() {
  test_configured_constants_and_path_helpers();
  test_entity_name_validation_mcdc();
  std::println(std::cout, "✓ build_config_test passed!");
  return 0;
}
