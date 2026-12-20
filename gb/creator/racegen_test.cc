// SPDX-License-Identifier: Apache-2.0

/// \file racegen_test.cc
/// \brief Unit tests for RacegenEngine point calculations, covariances, and
/// validation.

import std;
import gb.creator;
import gb.entities;
import test;

namespace {

void test_default_race_costs() {
  GB::creator::RacegenEngine engine;
  auto default_spec = engine.create_default_spec(false);
  auto breakdown = engine.calculate_cost(default_spec);

  // All baseline attributes must cost exactly 0
  for (std::size_t i = 0; i < GB::creator::num_race_attributes; ++i) {
    test::expect_eq(breakdown.attribute_costs[i], 0,
                    "default attribute cost must be 0");
  }

  // Planet cost: Earth = 75
  test::expect_eq(breakdown.planet_cost, 75, "Earth planet cost must be 75");

  // Sector costs: Plated (100%) = 100
  test::expect_eq(breakdown.sector_costs.plated, 100,
                  "100% plated sector cost must be 100");

  // Sector count penalty: 1 type = 0
  test::expect_eq(breakdown.sector_count_cost, 0,
                  "1 sector type count cost must be 0");

  // Default spec leaves preferred natural terrain unset until configured
  test::expect_false(default_spec.preferred_sector.has_value());

  // Shared planet/sector alias parsers in gb.entities are strictly lowercase,
  // while creator CLI wrappers fold ASCII case for enrol and racegen.
  static_assert(parse_planet_type("earth") == PlanetType::EARTH);
  static_assert(!parse_planet_type("Earth").has_value());
  static_assert(parse_planet_type("a") == PlanetType::MARS);
  static_assert(parse_planet_type("j") == PlanetType::GASGIANT);
  static_assert(!parse_planet_type("asteroid").has_value());
  static_assert(parse_sector_type("ocean") == SectorType::SEC_SEA);
  static_assert(!parse_sector_type("Ocean").has_value());
  static_assert(parse_sector_type("mountainous") == SectorType::SEC_MOUNT);
  static_assert(!parse_sector_type("wasted").has_value());
  static_assert(GB::creator::parse_planet_type_icase("Earth") ==
                PlanetType::EARTH);
  static_assert(GB::creator::parse_planet_type_icase("JOVIAN") ==
                PlanetType::GASGIANT);
  static_assert(GB::creator::parse_sector_type_icase("Ocean") ==
                SectorType::SEC_SEA);
  static_assert(GB::creator::parse_sector_type_icase("MOUNTAINOUS") ==
                SectorType::SEC_MOUNT);
  // Runtime call exercises ASCII characters below 'A' (' '), within 'A'..'Z',
  // and above 'Z' for full MC/DC on to_lower_ascii_char.
  test::expect_eq(GB::creator::parse_planet_type_icase("Class M"),
                  PlanetType::EARTH);
  test::expect_eq(GB::creator::parse_sector_type_icase("Ocean"),
                  SectorType::SEC_SEA);

  // Total cost: 75 (Earth) + 100 (Plated) = 175
  test::expect_eq(breakdown.total_cost, 175,
                  "default race total cost must be 175");
  test::expect_eq(breakdown.points_remaining, 1400 - 175,
                  "default race points remaining must be 1225");
}

void test_planet_costs() {
  GB::creator::RacegenEngine engine;
  auto spec = engine.create_default_spec(false);

  spec.home_planet_type = PlanetType::EARTH;
  test::expect_eq(engine.calculate_cost(spec).planet_cost, 75);

  spec.home_planet_type = PlanetType::FOREST;
  test::expect_eq(engine.calculate_cost(spec).planet_cost, 50);

  spec.home_planet_type = PlanetType::DESERT;
  test::expect_eq(engine.calculate_cost(spec).planet_cost, 50);

  spec.home_planet_type = PlanetType::WATER;
  test::expect_eq(engine.calculate_cost(spec).planet_cost, 50);

  spec.home_planet_type = PlanetType::MARS;
  test::expect_eq(engine.calculate_cost(spec).planet_cost, -25);

  spec.home_planet_type = PlanetType::ICEBALL;
  test::expect_eq(engine.calculate_cost(spec).planet_cost, -25);

  spec.home_planet_type = PlanetType::GASGIANT;
  test::expect_eq(engine.calculate_cost(spec).planet_cost, 600);
}

void test_normal_vs_metamorph_covariances() {
  GB::creator::RacegenEngine engine;

  auto normal_spec = engine.create_default_spec(false);
  auto morph_spec = engine.create_default_spec(true);

  // Baseline default attributes cost 0 in normal race
  auto normal_cost = engine.calculate_cost(normal_spec);
  test::expect_eq(normal_cost.iq(), 0);

  // In Metamorphs, pod, absorb, and collective IQ are enabled
  test::expect_true(morph_spec.metamorph,
                    "morph spec must be marked metamorph");
  test::expect_true(morph_spec.absorb);
  test::expect_true(morph_spec.pods);
  test::expect_true(morph_spec.collective_iq);

  // Increase mass and IQ together
  normal_spec.mass = 2.5;
  normal_spec.iq = 200;
  morph_spec.mass = 2.5;
  morph_spec.iq_limit = 200;

  auto normal_high = engine.calculate_cost(normal_spec);
  auto morph_high = engine.calculate_cost(morph_spec);

  // In normal races, high mass reduces IQ cost via negative covariance (-0.25 /
  // range). In metamorphs, IQ on mass covariance is 0.0.
  test::expect_true(normal_high.iq() < morph_high.iq(),
                    "normal high mass should yield lower IQ cost than "
                    "metamorph due to covariance");
}

void test_sector_compatibility_costs() {
  GB::creator::RacegenEngine engine;
  auto spec = engine.create_default_spec(false);
  spec.home_planet_type = PlanetType::WATER;

  // Add Water (SectorType::SEC_SEA = 0) at 100%
  spec.sector_compatibilities.sea = 1.0;

  auto breakdown = engine.calculate_cost(spec);
  // Sector count jumps from 1 (cost 0) to 2 (cost 50)
  test::expect_eq(breakdown.sector_count_cost, 50,
                  "2 sector types cost penalty must be 50");

  // Water on Water planet has planet_compat_cov == 1.00 (not > 1.01), so no
  // penalty multiplier
  test::expect_eq(breakdown.sector_costs.sea, 100,
                  "100% sea cost on water planet must be 100");

  // Desert on Water planet has planet_compat_cov == 3.00, costing 3x as much!
  spec.sector_compatibilities.desert = 0.5;
  auto desert_breakdown = engine.calculate_cost(spec);
  test::expect_true(desert_breakdown.sector_costs.desert > 100,
                    "desert on water world must be heavily penalized by planet "
                    "compatibility covariance");
}

void test_validation_rules() {
  GB::creator::RacegenEngine engine;
  auto spec = engine.create_default_spec(false);
  spec.name = "Terrans";
  spec.password = "secretpass";
  spec.address = "admin@earth.gov";
  // Add 100% Land compatibility (common on Earth)
  spec.sector_compatibilities.land = 1.0;

  // Standard non-rigorous validation should pass cleanly
  auto errors = engine.validate(spec, /*is_player=*/true, /*rigorous=*/false);
  test::expect_true(errors.empty(), "valid race should produce no errors");

  // Rigorous validation should also pass
  auto rigorous_errors =
      engine.validate(spec, /*is_player=*/true, /*rigorous=*/true);
  test::expect_true(rigorous_errors.empty(),
                    "valid complete race should pass rigorous validation");

  // 1. Attribute bounds check
  spec.adventurism = 0.01;  // Below minimum 0.05
  errors = engine.validate(spec, true, false);
  test::expect_true(!errors.empty() &&
                        errors[0].contains("Adventurism must be at least 0.05"),
                    "should reject adventurism below minimum");
  spec.adventurism = 0.4;

  // 2. Metamorph traits on normal race
  spec.absorb = true;
  errors = engine.validate(spec, true, false);
  test::expect_true(!errors.empty() &&
                        errors[0].contains("Normal races do not absorb"),
                    "should reject absorb on normal race");
  spec.absorb = false;

  // 3. Non-habitable planet (Asteroid)
  spec.home_planet_type = PlanetType::ASTEROID;
  errors = engine.validate(spec, true, false);
  test::expect_true(
      !errors.empty() &&
          errors[0].contains("Home planet type out of valid range"),
      "should reject asteroid as home planet");
  spec.home_planet_type = PlanetType::EARTH;

  // 4. Jovian sector restrictions
  spec.sector_compatibilities.gas = 0.5;
  errors = engine.validate(spec, true, false);
  test::expect_true(
      !errors.empty() &&
          errors[0].contains(
              "Non-jovian races may never have gas compatibility"),
      "should reject gas compatibility on non-Jovian planet");
  spec.sector_compatibilities.gas = 0.0;

  // 5. Name rules: empty (rigorous), spaces, and overlong (>19)
  spec.name = "";
  errors = engine.validate(spec, true, true);
  test::expect_true(!errors.empty() &&
                        errors[0].contains("Use a non-empty name"),
                    "should reject empty name in rigorous mode");
  spec.name = "Star Empire";
  errors = engine.validate(spec, true, false);
  test::expect_true(std::ranges::any_of(errors,
                                        [](const std::string& e) {
                                          return e.contains(
                                              "contain no whitespace");
                                        }),
                    "should reject spaces in race name in non-rigorous mode");
  spec.name = "12345678901234567890";
  errors = engine.validate(spec, true, true);
  test::expect_true(std::ranges::any_of(errors,
                                        [](const std::string& e) {
                                          return e.contains(
                                              "contain no whitespace");
                                        }),
                    "should reject overlong race name in rigorous mode");
  spec.name = "Terrans";

  // 6. Rigorous: short/empty/whitespace passwords
  spec.password = "";
  errors = engine.validate(spec, true, true);
  test::expect_true(
      !errors.empty() &&
          errors[0].contains("Passwords are required to be at least"),
      "should reject empty password in rigorous mode");
  spec.password = "bad pass";
  errors = engine.validate(spec, true, false);
  test::expect_true(!errors.empty() &&
                        errors[0].contains("cannot contain whitespace"),
                    "should reject whitespace in race password");
  spec.password = "validpass";
  spec.governor_password = "";
  errors = engine.validate(spec, true, true);
  test::expect_true(!errors.empty() &&
                        errors[0].contains("Governor password must be"),
                    "should reject empty governor password in rigorous mode");
  spec.governor_password = "0";

  // 6b. Preferred sector must be natural and 100% compatible
  spec.preferred_sector = SectorType::SEC_PLATED;
  errors = engine.validate(spec, true, false);
  test::expect_true(!errors.empty() &&
                        errors[0].contains("natural habitable terrain"),
                    "should reject plated preferred sector");
  spec.preferred_sector = SectorType::SEC_SEA;
  errors = engine.validate(spec, true, true);
  test::expect_true(
      std::ranges::any_of(errors,
                          [](const std::string& e) {
                            return e.contains("must have 100% compatibility");
                          }),
      "should reject preferred sector without 100% compatibility");
  spec.preferred_sector = std::nullopt;

  // 7. Rigorous: empty address
  spec.address = "";
  errors = engine.validate(spec, true, true);
  test::expect_true(!errors.empty() &&
                        errors[0].contains("change your email address"),
                    "should reject empty address in rigorous mode");
  spec.address = "player@game.org";

  // 8. Rigorous: negative points remaining
  spec.iq = 220;
  spec.fighters = 20;
  spec.birthrate = 1.0;
  spec.metabolism = 4.0;
  spec.mass = 3.0;
  spec.sector_compatibilities = {.sea = 1.0,
                                 .land = 1.0,
                                 .mount = 1.0,
                                 .ice = 1.0,
                                 .forest = 1.0,
                                 .desert = 1.0,
                                 .plated = 1.0};
  errors = engine.validate(spec, true, true);
  test::expect_true(
      !errors.empty() &&
          errors[0].contains("You can't have negative points left"),
      "should reject negative remaining points in rigorous mode");

  // 9. Rigorous: uncommon (1.01x) sectors on Iceball, Forest, and Desert must
  // not satisfy the common-sector homeworld requirement.
  spec = GB::creator::race_archetypes[0].to_enrollment_spec(
      PlanetType::ICEBALL, /*randomize=*/false);
  spec.password = "validpass";
  spec.address = "player@game.org";
  spec.metabolism = 0.5;
  spec.sector_compatibilities = {.land = 1.0, .plated = 1.0};
  errors = engine.validate(spec, true, true);
  test::expect_true(
      std::ranges::any_of(errors,
                          [](const std::string& e) {
                            return e.contains("common on your home planet");
                          }),
      "Iceball race with only 100% Land must fail common-sector check");

  spec.home_planet_type = PlanetType::FOREST;
  spec.sector_compatibilities = {.sea = 1.0, .plated = 1.0};
  errors = engine.validate(spec, true, true);
  test::expect_true(
      std::ranges::any_of(errors,
                          [](const std::string& e) {
                            return e.contains("common on your home planet");
                          }),
      "Forest race with only 100% Ocean must fail common-sector check");

  spec.home_planet_type = PlanetType::DESERT;
  spec.sector_compatibilities = {.land = 1.0, .mount = 1.0, .plated = 1.0};
  errors = engine.validate(spec, true, true);
  test::expect_true(
      std::ranges::any_of(errors,
                          [](const std::string& e) {
                            return e.contains("common on your home planet");
                          }),
      "Desert race without 100% Desert must fail common-sector check");
}

void test_archetypes_valid_and_within_budget() {
  GB::creator::RacegenEngine engine;
  test::expect_eq(
      GB::creator::race_archetypes.size(), 11u,
      "must have 11 preset archetypes including Jovian Gas Floater");

  for (std::size_t i = 0; i < GB::creator::race_archetypes.size(); ++i) {
    const auto& arch = GB::creator::race_archetypes[i];

    // 1. Default planet base spec: must pass validation and use >= 950 points
    auto default_spec =
        arch.to_enrollment_spec(arch.default_planet, /*randomize=*/false);
    default_spec.password = "validpass";
    default_spec.address = "player@galaxy.org";

    auto default_errors =
        engine.validate(default_spec, /*is_player=*/true, /*rigorous=*/true);
    test::expect_true(default_errors.empty(),
                      std::format("Archetype {} ({}) default base spec must "
                                  "pass rigorous validation",
                                  i + 1, arch.name));

    auto default_cost = engine.calculate_cost(default_spec);
    test::expect_ge(
        default_cost.total_cost, 900,
        std::format(
            "Archetype {} ({}) on default planet {} must spend at least "
            "900 points (spent: {})",
            i + 1, arch.name, arch.default_planet, default_cost.total_cost));
    test::expect_ge(
        default_cost.points_remaining, 0,
        std::format("Archetype {} ({}) on default planet {} must not exceed "
                    "1400 points (remaining: {})",
                    i + 1, arch.name, arch.default_planet,
                    default_cost.points_remaining));

    // 2. Worst-case maximum random roll (+max_rand on every attribute) on
    // default planet
    auto max_spec = default_spec;
    max_spec.mass = std::clamp(arch.base_mass + 0.025, 0.10, 3.00);
    max_spec.birthrate = std::clamp(arch.base_birthrate + 0.10, 0.20, 1.00);
    max_spec.fighters = std::clamp(arch.base_fighters + 1, 1, 20);
    if (arch.is_metamorphic) {
      max_spec.iq_limit = static_cast<iq_t>(
          std::clamp(static_cast<int>(arch.base_iq_limit) + 10, 50, 220));
    } else {
      max_spec.iq = static_cast<iq_t>(
          std::clamp(static_cast<int>(arch.base_iq) + 10, 50, 220));
    }
    max_spec.adventurism = std::clamp(arch.base_adventurism + 0.10, 0.05, 0.99);
    max_spec.metabolism = std::clamp(arch.base_metabolism + 0.15, 0.10, 4.00);

    auto max_errors =
        engine.validate(max_spec, /*is_player=*/true, /*rigorous=*/true);
    auto max_cost = engine.calculate_cost(max_spec);
    test::expect_true(
        max_errors.empty(),
        std::format("Archetype {} ({}) max roll on default planet {} must "
                    "pass rigorous validation (rem: {})",
                    i + 1, arch.name, arch.default_planet,
                    max_cost.points_remaining));
    test::expect_ge(
        max_cost.points_remaining, 0,
        std::format("Archetype {} ({}) max roll on default planet {} must not "
                    "exceed 1400 points (remaining: {})",
                    i + 1, arch.name, arch.default_planet,
                    max_cost.points_remaining));

    // 3. Planet overrides across all habitable planet types (base and random)
    for (PlanetType ptype : habitable_planet_types) {
      auto base_spec = arch.to_enrollment_spec(ptype, /*randomize=*/false);
      base_spec.password = "validpass";
      base_spec.address = "player@galaxy.org";

      auto errors =
          engine.validate(base_spec, /*is_player=*/true, /*rigorous=*/true);
      test::expect_true(errors.empty(),
                        std::format("Archetype {} ({}) base spec on {} must "
                                    "pass rigorous validation",
                                    i + 1, arch.name, ptype));

      auto cost = engine.calculate_cost(base_spec);
      test::expect_ge(
          cost.points_remaining, 0,
          std::format("Archetype {} ({}) base spec on {} must not exceed 1400 "
                      "points (remaining: {})",
                      i + 1, arch.name, ptype, cost.points_remaining));

      for (int sample = 0; sample < 5; ++sample) {
        auto rand_spec = arch.to_enrollment_spec(ptype, /*randomize=*/true);
        rand_spec.password = "validpass";
        rand_spec.address = "player@galaxy.org";

        auto rand_errors =
            engine.validate(rand_spec, /*is_player=*/true, /*rigorous=*/true);
        test::expect_true(
            rand_errors.empty(),
            std::format("Archetype {} ({}) random roll on {} must "
                        "pass rigorous validation",
                        i + 1, arch.name, ptype));
        auto rand_cost = engine.calculate_cost(rand_spec);
        test::expect_ge(rand_cost.points_remaining, 0,
                        std::format("Archetype {} ({}) random roll on {} must "
                                    "not exceed 1400 points",
                                    i + 1, arch.name, ptype));
      }
    }
  }
}

void test_player_privilege_validation() {
  GB::creator::RacegenEngine engine;
  auto spec = engine.create_default_spec(false);
  spec.name = "Olympians";
  spec.sector_compatibilities.land = 1.0;

  // MC/DC coverage for `if (is_player && spec.is_guest)`:
  // 1. is_player == true, spec.is_guest == true -> rejected
  spec.is_guest = true;
  auto errors = engine.validate(spec, /*is_player=*/true, /*rigorous=*/false);
  test::expect_true(
      !errors.empty() &&
          errors[0].contains("Players may not create non-normal races"),
      "player validation must reject Guest race");

  // 2. is_player == false, spec.is_guest == true -> allowed
  test::expect_true(
      engine.validate(spec, /*is_player=*/false, /*rigorous=*/false).empty(),
      "admin validation must allow Guest race");

  // 3. is_player == true, spec.is_guest == false -> allowed
  spec.is_guest = false;
  test::expect_true(
      engine.validate(spec, /*is_player=*/true, /*rigorous=*/false).empty(),
      "player validation must allow normal race");
}

void test_jovian_and_terrestrial_sector_validation() {
  GB::creator::RacegenEngine engine;

  // 1. Jovian race with non-gas sector compatibility is rejected
  auto jovian = engine.create_default_spec(false);
  jovian.name = "Jovians";
  jovian.home_planet_type = PlanetType::GASGIANT;
  jovian.sector_compatibilities = {.land = 0.5, .gas = 1.0, .plated = 0.0};
  auto errors = engine.validate(jovian, /*is_player=*/true, /*rigorous=*/false);
  test::expect_true(
      !errors.empty() &&
          errors[0].contains(
              "Jovian races may have no compatibility other than gas"),
      "Jovian race must reject non-gas sector compatibility");

  // 2. Terrestrial race with only plated compatibility is rejected in rigorous
  // validation
  auto terran = engine.create_default_spec(false);
  terran.name = "Terrans";
  terran.password = "validpass";
  terran.address = "player@game.org";
  errors = engine.validate(terran, /*is_player=*/true, /*rigorous=*/true);
  test::expect_true(
      std::ranges::any_of(errors,
                          [](const std::string& e) {
                            return e.contains(
                                "at least one sector type besides plated");
                          }),
      "rigorous validation must reject terrestrial race with only plated "
      "compatibility");

  // 3. SEC_WASTED preferred_sector, whitespace governor_password, short valid
  // password, and <100% preferred_sector compatibility toggles
  terran.sector_compatibilities = {.land = 1.0, .forest = 0.5, .plated = 1.0};
  terran.preferred_sector = SectorType::SEC_WASTED;
  test::expect_false(engine.validate(terran, true, false).empty());
  terran.preferred_sector = SectorType::SEC_FOREST;
  terran.governor_password = "bad gov";
  test::expect_false(engine.validate(terran, true, false).empty());
  terran.governor_password = "govpass";
  terran.password = "ab";
  errors = engine.validate(terran, true, true);
  test::expect_true(std::ranges::any_of(
      errors, [](const std::string& e) { return e.contains("at least"); }));
  test::expect_true(std::ranges::any_of(errors, [](const std::string& e) {
    return e.contains("Preferred sector must have 100% compatibility");
  }));
}

}  // namespace

int main() {
  test_default_race_costs();
  test_planet_costs();
  test_normal_vs_metamorph_covariances();
  test_sector_compatibility_costs();
  test_validation_rules();
  test_archetypes_valid_and_within_budget();
  test_player_privilege_validation();
  test_jovian_and_terrestrial_sector_validation();

  std::println(std::cout, "✅ All RacegenEngine tests passed!");
  return 0;
}
