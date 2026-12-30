// SPDX-License-Identifier: Apache-2.0

/// \file enrollment_test.cc
/// \brief Unit tests for canonical EnrollmentService in gb.creator module.

import std;
import dallib;
import gb.entities;
import gb.services;
import gb.repositories;
import gb.creator;
import test;

namespace {

void setup_test_universe(Database& db) {
  initialize_schema(db);
  JsonStore store(db);

  Universe us{};
  UniverseRepository univ_repo(store);
  univ_repo.save(us);

  EntityManager em(db);

  // Star 1: 2 planets (Earth, Gas Giant)
  TestStarBuilder(em, db, "Sol", 1).build();
  TestPlanetBuilder(em, db, 1, PlanetType::EARTH, Coordinates{5, 5}, 1)
      .named("Earth")
      .with_temperature(20)
      .with_condition(AtmosphereConditions::OXYGEN, 21)
      .with_all_sectors(SectorType::SEC_LAND)
      .build();
  TestPlanetBuilder(em, db, 1, PlanetType::GASGIANT, Coordinates{5, 5}, 2)
      .named("Jupiter")
      .with_temperature(-80)
      .with_condition(AtmosphereConditions::METHANE, 90)
      .with_all_sectors(SectorType::SEC_GAS)
      .build();

  // Star 2: 1 planet (Mars) -> single planet star should be skipped
  TestStarBuilder(em, db, "Alpha", 2).build();
  TestPlanetBuilder(em, db, 2, PlanetType::MARS, Coordinates{5, 5}, 1)
      .named("Mars")
      .build();

  // Star 3: 2 planets (Iceball, Desert)
  TestStarBuilder(em, db, "Vega", 3).build();
  TestPlanetBuilder(em, db, 3, PlanetType::ICEBALL, Coordinates{5, 5}, 1)
      .named("Hoth")
      .with_temperature(-120)
      .with_all_sectors(SectorType::SEC_ICE)
      .build();
  TestPlanetBuilder(em, db, 3, PlanetType::DESERT, Coordinates{5, 5}, 2)
      .named("Dune")
      .with_temperature(140)
      .with_all_sectors(SectorType::SEC_DESERT)
      .build();

  // Universe initialization seeds the disembodied Deity as Player 1
  GB::creator::EnrollmentService(em).seed_deity("deitypass", "deitygov");
}

void test_seed_deity_and_first_mortal_enrollment() {
  std::println(std::cout, "Test: seed_deity and first mortal enrollment");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  // 1. Verify Player 1 seeded as disembodied Deity by setup_test_universe
  const auto* deity = em.peek_race(player_t{1});
  test::expect_true(deity != nullptr);
  if (deity) {
    test::expect_true(deity->is_deity_race());
    test::expect_false(deity->guest());
    test::expect_false(deity->gov_ship().has_value());
    test::expect_eq(deity->leader().default_level(), ScopeLevel::LEVEL_UNIV);
  }

  // 2. Enroll player -> enrolled_race->is_deity_race() is false
  GB::creator::RaceEnrollmentSpec spec{
      .name = "MortalRace",
      .password = "pass",
      .address = "mortal@sol.org",
      .home_planet_type = PlanetType::EARTH,
      .sector_compatibilities = {.land = 1.0, .plated = 1.0},
  };

  auto result = service.enroll_player(spec);
  test::expect_true(result.success);
  test::expect_eq(result.player_num, player_t{2});

  const auto* enrolled_race = em.peek_race(player_t{2});
  test::expect_true(enrolled_race != nullptr);
  if (enrolled_race) {
    test::expect_false(enrolled_race->is_deity_race());
    const auto* home = em.peek_planet(test::require_value(result.home_planet));
    test::expect_eq(home->colony(player_t{2}).sectors_owned(), 1U);
    test::expect_eq(home->colony(player_t{2}).popn(),
                    enrolled_race->number_sexes());
  }

  std::println(std::cout,
               "  ✓ seed_deity and mortal-only enroll_player passed");
}

void test_unbounded_players_allowed() {
  std::println(std::cout, "Test: Unbounded players beyond 64 allowed");

  Database db(":memory:");
  setup_test_universe(db);
  JsonStore store(db);
  RaceRepository races(store);

  // Create existing mortal races 2..64 (Player 1 is seeded Deity)
  for (int i = 2; i <= 64; ++i) {
    races.save(make_test_race(
        {.player = player_t{i}, .name = std::format("Empire{}", i)}));
  }

  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  GB::creator::RaceEnrollmentSpec spec{
      .name = "Empire65",
      .password = "pass",
      .address = "empire65@sol.org",
      .home_planet_type = PlanetType::EARTH,
      .sector_compatibilities = {.land = 1.0, .plated = 1.0},
  };

  auto result = service.enroll_player(spec);
  test::expect_true(result.success);
  test::expect_eq(result.player_num, player_t{65});

  std::println(std::cout, "  ✓ Unbounded players enrollment passed");
}

void test_no_free_planet_rejected() {
  std::println(std::cout, "Test: No free planet of requested type rejection");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  // Request FOREST planet (none exist in test universe)
  GB::creator::RaceEnrollmentSpec spec{
      .name = "ForestDwellers",
      .password = "pass",
      .address = "forest@sol.org",
      .home_planet_type = PlanetType::FOREST,
      .sector_compatibilities = {.forest = 1.0, .plated = 1.0},
  };

  auto result = service.enroll_player(spec);
  test::expect_false(result.success);
  test::expect_contains(result.message, "Didn't find any free Forest");

  std::println(std::cout, "  ✓ No free planet type rejection passed");
}

void test_enroll_first_race_mortal_success() {
  std::println(std::cout, "Test: Enroll first race as Mortal on Earth");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  GB::creator::RaceEnrollmentSpec spec{
      .name = "Terrans",
      .password = "secret",
      .governor_password = "gov",
      .address = "Earthling",
      .home_planet_type = PlanetType::EARTH,
      .preferred_sector = SectorType::SEC_LAND,
      .mass = 1.0,
      .birthrate = 1.0,
      .fighters = 10,
      .iq = 100,
      .number_sexes = 2,
      .metabolism = 1.0,
      .sector_compatibilities = {.sea = 0.5,
                                 .land = 1.0,
                                 .forest = 0.8,
                                 .plated = 1.0},
  };

  auto result = service.enroll_player(spec);
  test::expect_true(result.success);
  test::expect_eq(result.player_num, player_t{2});
  test::expect_eq(test::require_value(result.home_planet),
                  PlanetId{starnum_t{1}, planetnum_t{1}});
  test::expect_gt(result.gov_ship, shipnum_t{0});

  // Verify Race entity
  const auto* race = em.peek_race(player_t{2});
  test::expect_true(race != nullptr);
  if (race) {
    test::expect_eq(race->name(), std::string("Terrans"));
    test::expect_false(race->is_deity_race());
    test::expect_eq(race->player_id(), player_t{2});
    test::expect_eq(race->gov_ship(), result.gov_ship);
    test::expect_eq(race->number_sexes(), 2u);
    test::expect_eq(race->temp(), 20);
    test::expect_eq(race->conditions(AtmosphereConditions::OXYGEN), 21);
    test::expect_eq(race->likesbest(), SectorType::SEC_LAND);
    test::expect_eq(race->sector_compatibility(SectorType::SEC_LAND), 1.0);
    test::expect_eq(race->leader().homesystem, starnum_t{1});
    test::expect_eq(race->leader().homeplanetnum, planetnum_t{1});
    test::expect_true(race->has_governor(Race::leader_id));
    test::expect_eq(race->translation_for(player_t{2}), 100);
  }

  // Verify Block and Power entities created on race enrollment with
  // self-membership immediately active
  const auto* blk = em.peek_block(2);
  test::expect_true(blk != nullptr);
  test::expect_eq(blk->name(), std::string("Terrans"));
  test::expect_true(blk->is_member(player_t{2}));
  test::expect_eq(blk->members(), 1u);
  const auto* pwr = em.peek_power(2);
  test::expect_true(pwr != nullptr);

  // Verify Capital Ship entity initialized via shared Ship construction path
  const auto* ship = em.peek_ship(result.gov_ship);
  test::expect_true(ship != nullptr);
  if (ship) {
    test::expect_eq(ship->type(), ShipType::OTYPE_GOV);
    test::expect_eq(ship->owner(), player_t{2});
    test::expect_eq(ship->governor(), Race::leader_id);
    test::expect_eq(ship->damage(), 0);
    test::expect_gt(ship->retaliate(), 0);
    test::expect_true(ship->protect().retaliate);
    test::expect_true(std::holds_alternative<Landed>(ship->location()));
    test::expect_true(
        ship->location() ==
        ShipLocation{Landed{.planet = PlanetId{starnum_t{1}, planetnum_t{1}},
                            .sector = result.capital_coords}});
    test::expect_eq(ship->orbited_planet_id(),
                    PlanetId{starnum_t{1}, planetnum_t{1}});
    test::expect_eq(ship->land_coords(), result.capital_coords);
  }

  // Verify Planet entity
  const auto* planet = em.peek_planet(starnum_t{1}, planetnum_t{1});
  test::expect_true(planet != nullptr);
  if (planet) {
    test::expect_eq(planet->popn(), 2);
    test::expect_eq(planet->sectors_owned_by(player_t{2}), 1u);
    test::expect_true(planet->is_explored_by(player_t{2}));
  }

  // Verify SectorMap
  em.with_sectormap(starnum_t{1}, planetnum_t{1}, [&](const SectorMap& smap) {
    const auto& capital_sect = smap.get(result.capital_coords);
    test::expect_eq(capital_sect.get_owner(), player_t{2});
    test::expect_eq(capital_sect.get_popn(), 2);
    test::expect_eq(capital_sect.get_fert(), 100);
    test::expect_eq(capital_sect.get_eff(), 10);
  });

  // Verify Star entity
  const auto* star = em.peek_star(starnum_t{1});
  test::expect_true(star != nullptr);
  if (star) {
    test::expect_true(star->is_explored_by(player_t{2}));
    test::expect_true(star->is_inhabited_by(player_t{2}));
    test::expect_eq(star->AP(player_t{2}), 5);
  }

  std::println(std::cout, "  ✓ Enroll first race mortal success passed");
}

void test_enroll_second_race_mortal_success() {
  std::println(std::cout, "Test: Enroll second race as Mortal on Vega Desert");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  // First enroll Player 2 (first mortal empire)
  GB::creator::RaceEnrollmentSpec first_spec{
      .name = "Terrans",
      .password = "terranpass",
      .address = "terrans@sol.org",
      .home_planet_type = PlanetType::EARTH,
      .sector_compatibilities = {.land = 1.0, .plated = 1.0},
  };
  auto first_result = service.enroll_player(first_spec);
  test::expect_true(first_result.success);
  test::expect_eq(first_result.player_num, player_t{2});

  // Now enroll mortal race on DESERT (Star 3, Planet 2)
  GB::creator::RaceEnrollmentSpec mortal_spec{
      .name = "DesertFolk",
      .password = "mortalpass",
      .address = "desert@vega.org",
      .home_planet_type = PlanetType::DESERT,
      .preferred_sector = SectorType::SEC_DESERT,
      .mass = 0.8,
      .birthrate = 0.8,
      .fighters = 8,
      .iq = 120,
      .number_sexes = 1,
      .metabolism = 1.1,
      .sector_compatibilities = {.desert = 1.0, .plated = 1.0},
  };

  auto mortal_result = service.enroll_player(mortal_spec);
  test::expect_true(mortal_result.success);
  test::expect_eq(mortal_result.player_num, player_t{3});
  test::expect_eq(test::require_value(mortal_result.home_planet),
                  PlanetId{starnum_t{3}, planetnum_t{2}});

  const auto* mortal_race = em.peek_race(player_t{3});
  test::expect_true(mortal_race != nullptr);
  if (mortal_race) {
    test::expect_eq(mortal_race->name(), std::string("DesertFolk"));
    test::expect_false(mortal_race->is_deity_race());
    test::expect_eq(mortal_race->temp(), 140);
  }

  std::println(std::cout, "  ✓ Enroll second race mortal success passed");
}

void test_enroll_guest_race_success() {
  std::println(std::cout, "Test: Enroll guest race");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  GB::creator::RaceEnrollmentSpec guest_spec{
      .name = "GuestTraveler",
      .password = "guestpass",
      .address = "guest@sol.org",
      .home_planet_type = PlanetType::EARTH,
      .is_guest = true,
      .sector_compatibilities = {.land = 1.0, .plated = 1.0},
  };
  auto res = service.enroll_player(guest_spec);
  test::expect_true(res.success);
  test::expect_eq(res.player_num, player_t{2});

  const auto* guest_race = em.peek_race(player_t{2});
  test::expect_true(guest_race != nullptr);
  if (guest_race) {
    test::expect_eq(guest_race->name(), std::string("GuestTraveler"));
    test::expect_true(guest_race->guest());
    test::expect_false(guest_race->is_deity_race());
  }

  std::println(std::cout, "  ✓ Enroll guest race success passed");
}

void test_enroll_gas_giant_cold_success() {
  std::println(std::cout, "Test: Enroll race on cryogenic Gas Giant (-80C)");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  GB::creator::RaceEnrollmentSpec spec{
      .name = "Jovians",
      .password = "jovpass",
      .address = "jovians@sol.org",
      .home_planet_type = PlanetType::GASGIANT,
      .preferred_sector = SectorType::SEC_GAS,
      .number_sexes = 1,
      .sector_compatibilities = {.gas = 1.0, .plated = 0.0},
  };

  auto result = service.enroll_player(spec);
  test::expect_true(result.success);
  test::expect_eq(result.player_num, player_t{2});
  test::expect_eq(test::require_value(result.home_planet),
                  PlanetId{starnum_t{1}, planetnum_t{2}});

  const auto* race = em.peek_race(player_t{2});
  test::expect_true(race != nullptr);
  if (race) {
    test::expect_eq(race->temp(), -80);
    test::expect_eq(race->conditions(AtmosphereConditions::METHANE), 90);
    test::expect_eq(race->likesbest(), SectorType::SEC_GAS);
  }

  std::println(std::cout, "  ✓ Enroll gas giant cold success passed");
}

void test_enroll_explicit_capital_coords() {
  std::println(std::cout, "Test: Enroll with explicit capital coordinates");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  Coordinates explicit_coords{3, 4};
  GB::creator::RaceEnrollmentSpec spec{
      .name = "Terrans",
      .password = "pass",
      .address = "terrans@sol.org",
      .home_planet_type = PlanetType::EARTH,
      .capital_coords = explicit_coords,
      .sector_compatibilities = {.land = 1.0, .plated = 1.0},
  };

  auto result = service.enroll_player(spec);
  test::expect_true(result.success);
  test::expect_eq(result.player_num, player_t{2});
  test::expect_eq(result.capital_coords, explicit_coords);

  const auto* ship = em.peek_ship(result.gov_ship);
  test::expect_true(ship != nullptr);
  if (ship) {
    test::expect_eq(ship->land_coords(), explicit_coords);
  }

  em.with_sectormap(
      test::require_value(result.home_planet), [&](const SectorMap& smap) {
        test::expect_eq(smap.get(explicit_coords).get_owner(), player_t{2});
      });

  std::println(std::cout, "  ✓ Explicit capital coordinates passed");
}

void test_find_suitable_planet_shuffle() {
  std::println(std::cout, "Test: find_suitable_planet with default shuffle");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  // Sol (star 1) has Earth and Gas Giant, Vega (star 3) has Iceball and Desert.
  // Star 2 has Mars, but only 1 planet, so it is skipped.
  const auto found_earth =
      test::require_value(service.find_suitable_planet(PlanetType::EARTH));
  test::expect_eq(found_earth, PlanetId{starnum_t{1}, planetnum_t{1}});

  const auto found_desert =
      test::require_value(service.find_suitable_planet(PlanetType::DESERT));
  test::expect_eq(found_desert, PlanetId{starnum_t{3}, planetnum_t{2}});

  // Single planet star (Mars on star 2) should not be found
  auto found_mars = service.find_suitable_planet(PlanetType::MARS);
  test::expect_true(!found_mars.has_value());

  std::println(std::cout, "  ✓ find_suitable_planet shuffle passed");
}

void test_archetypes_table() {
  std::println(std::cout, "Test: Archetypes table generation and structure");

  // Verify all 11 archetypes are defined and valid
  test::expect_eq(GB::creator::race_archetypes.size(), 11zu);
  for (std::size_t i = 0; i < GB::creator::race_archetypes.size(); ++i) {
    const auto& arch = GB::creator::race_archetypes[i];
    test::expect_false(arch.name.empty());
    test::expect_true(arch.base_mass > 0.0);
    test::expect_true(arch.base_birthrate > 0.0);
    test::expect_true(arch.base_fighters > 0);
    test::expect_true(arch.base_metabolism > 0.0);
    test::expect_true(arch.min_sexes >= 1);
    test::expect_true(arch.max_sexes >= arch.min_sexes);
  }

  // Generate rendered archetypes table string
  const std::string output = GB::creator::create_archetypes_table();
  // 1 header row + 11 data rows
  test::expect_true(output.contains("Archetype"));
  test::expect_true(output.contains("Metamorphic Predator"));
  test::expect_true(output.contains("Militaristic Legionnaire"));
  test::expect_true(output.contains("Cerebral Researcher"));
  test::expect_true(output.contains("Jovian Gas Floater"));

  std::println(std::cout,
               "  ✓ Archetypes table generation and structure passed");
}

void test_enroll_validation_and_budget_rejection() {
  std::println(std::cout, "Test: EnrollmentService rejects invalid attributes "
                          "and budget overflows");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  // 1. Reject attribute out of bounds (birthrate > 1.0)
  GB::creator::RaceEnrollmentSpec bad_birthrate{
      .name = "IllegalBirthrate",
      .password = "pass",
      .home_planet_type = PlanetType::EARTH,
      .birthrate = 1.5,
  };
  auto res_birthrate = service.enroll_player(bad_birthrate);
  test::expect_false(res_birthrate.success);
  test::expect_false(res_birthrate.home_planet.has_value());
  test::expect_contains(res_birthrate.message, "Birthrate");

  // 2. Reject Metamorph with IQ Limit < 50
  GB::creator::RaceEnrollmentSpec bad_morph{
      .name = "BrainDeadMorph",
      .password = "pass",
      .home_planet_type = PlanetType::EARTH,
      .iq = 0,
      .iq_limit = 0,
      .metamorph = true,
      .absorb = true,
      .collective_iq = true,
      .pods = true,
  };
  auto res_morph = service.enroll_player(bad_morph);
  test::expect_false(res_morph.success);
  test::expect_contains(res_morph.message, "IQ");

  // 3. Reject non-Jovian without 100% plated sector compatibility
  GB::creator::RaceEnrollmentSpec bad_plated{
      .name = "NoPlated",
      .password = "pass",
      .home_planet_type = PlanetType::EARTH,
      .sector_compatibilities = {.land = 1.0, .plated = 0.0},
  };
  auto res_plated = service.enroll_player(bad_plated);
  test::expect_false(res_plated.success);
  test::expect_contains(res_plated.message, "plated");

  // 4. Reject over-budget specification (points_remaining < 0)
  GB::creator::RaceEnrollmentSpec over_budget{
      .name = "MaxStats",
      .password = "pass",
      .home_planet_type = PlanetType::EARTH,
      .mass = 3.0,
      .birthrate = 1.0,
      .fighters = 20,
      .iq = 220,
      .adventurism = 0.99,
      .metabolism = 4.0,
      .fertilize = 1,
      .sector_compatibilities = {.sea = 1.0,
                                 .land = 1.0,
                                 .mount = 1.0,
                                 .ice = 1.0,
                                 .forest = 1.0,
                                 .desert = 1.0,
                                 .plated = 1.0},
  };
  auto res_budget = service.enroll_player(over_budget);
  test::expect_false(res_budget.success);
  test::expect_contains(res_budget.message, "negative points left");

  // 5. Reject plated-only terrestrial spec and whitespace passwords
  GB::creator::RaceEnrollmentSpec plated_only{
      .name = "Pavers",
      .password = "validpass",
      .address = "pavers@sol.org",
      .home_planet_type = PlanetType::EARTH,
      .sector_compatibilities = {.plated = 1.0},
  };
  auto res_plated_only = service.enroll_player(plated_only);
  test::expect_false(res_plated_only.success);
  test::expect_contains(res_plated_only.message, "besides plated");

  GB::creator::RaceEnrollmentSpec space_pass{
      .name = "BadPass",
      .password = "bad pass",
      .address = "bad@sol.org",
      .home_planet_type = PlanetType::EARTH,
  };
  test::expect_false(service.enroll_player(space_pass).success);

  // 6. Capital sector converts to race.likesbest when planet lacks matching
  // natural terrain (e.g. Ocean-loving Earth race on all-Land Earth)
  GB::creator::RaceEnrollmentSpec sea_terran{
      .name = "Atlanteans",
      .password = "aquapass",
      .address = "atlantis@sol.org",
      .home_planet_type = PlanetType::EARTH,
      .sector_compatibilities = {.sea = 1.0, .plated = 1.0},
  };
  auto res_sea = service.enroll_player(sea_terran);
  test::expect_true(res_sea.success);
  test::expect_eq(em.peek_race(res_sea.player_num)->likesbest(),
                  SectorType::SEC_SEA);
  const PlanetId sea_home = test::require_value(res_sea.home_planet);
  em.with_sectormap(sea_home, [&](const SectorMap& smap) {
    test::expect_eq(smap.get(res_sea.capital_coords).get_condition(),
                    SectorType::SEC_SEA);
  });
  test::expect_gt(em.peek_planet(sea_home)->maxpopn(), 0);

  std::println(std::cout,
               "  ✓ EnrollmentService validation and budget rejection passed");
}

void test_quickstart_archetype_json_roundtrip_and_enroll() {
  std::println(
      std::cout,
      "Test: Quickstart archetype -> racegen.json roundtrip -> enroll_player");

  Database db(":memory:");
  setup_test_universe(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  const auto& archetype = GB::creator::race_archetypes[0];
  auto spec = archetype.to_enrollment_spec(PlanetType::EARTH, false);
  spec.name = "Xenomorphs";
  spec.password = "queenpass";
  spec.governor_password = "hivepass";
  spec.address = "hive@lv426.org";

  const auto tmp_file =
      std::filesystem::temp_directory_path() / "test_quickstart_racegen.json";
  std::filesystem::remove(tmp_file);

  auto save_res = GB::creator::save_race_spec(spec, tmp_file);
  test::expect_true(save_res.has_value());

  auto load_res = GB::creator::load_race_spec(tmp_file);
  test::expect_true(load_res.has_value());
  if (load_res) {
    auto enroll_res = service.enroll_player(*load_res);
    test::expect_true(enroll_res.success);
    test::expect_eq(enroll_res.player_num, player_t{2});

    const auto* race = em.peek_race(player_t{2});
    test::expect_true(race != nullptr);
    if (race) {
      test::expect_eq(race->name(), std::string("Xenomorphs"));
      test::expect_true(race->metamorph());
      test::expect_eq(race->iq_limit(), archetype.base_iq_limit);
      test::expect_eq(race->sector_compatibility(SectorType::SEC_PLATED), 1.0);
    }
  }

  std::filesystem::remove(tmp_file);
  std::println(std::cout,
               "  ✓ Quickstart archetype JSON roundtrip and enrollment passed");
}

void test_preferred_sector_tiebreak_and_uncommon_preference() {
  std::println(std::cout,
               "Test: preferred_sector tie-breaking and uncommon preference");

  Database db(":memory:");
  initialize_schema(db);
  JsonStore store(db);
  UniverseRepository(store).save(Universe{});

  EntityManager em(db);
  // Star 1 & Star 2: mixed ocean/land Earth worlds (rows 0..1 ocean, 2..4 land)
  for (starnum_t s : {starnum_t{1}, starnum_t{2}}) {
    TestStarBuilder(em, db, std::format("Mixed{}", s.value), s).build();
    TestPlanetBuilder(em, db, s, PlanetType::EARTH, Coordinates{5, 5}, 1)
        .named("Gaia")
        .with_all_sectors(SectorType::SEC_LAND)
        .build();
    TestPlanetBuilder(em, db, s, PlanetType::MARS, Coordinates{5, 5}, 2)
        .named("Companion")
        .build();
    em.mutate_sectormap(s, 1, [](SectorMap& smap) {
      for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 5; ++x) {
          smap.get({x, y}).set_condition(SectorType::SEC_SEA);
        }
      }
    });
  }
  // Star 3: all-Land Earth world to test uncommon 100% preferred_sector
  TestStarBuilder(em, db, "Sylvan", 3).build();
  TestPlanetBuilder(em, db, 3, PlanetType::EARTH, Coordinates{5, 5}, 1)
      .named("Midgard")
      .with_all_sectors(SectorType::SEC_LAND)
      .build();
  TestPlanetBuilder(em, db, 3, PlanetType::MARS, Coordinates{5, 5}, 2)
      .named("Companion3")
      .with_all_sectors(SectorType::SEC_LAND)
      .build();

  GB::creator::EnrollmentService service(em);
  service.seed_deity("deitypass", "deitygov");

  // 1. Without preferred_sector, enum-order scan selects SEC_SEA (0) over
  // SEC_LAND (1) when both are 100% compatible on Earth
  GB::creator::RaceEnrollmentSpec default_tie{
      .name = "Pelagics",
      .password = "pelagic1",
      .address = "sea@gaia.org",
      .home_planet_type = PlanetType::EARTH,
      .candidate_stars = {starnum_t{1}},
      .sector_compatibilities = {.sea = 1.0, .land = 1.0, .plated = 1.0},
  };
  auto res1 = service.enroll_player(default_tie);
  test::expect_true(res1.success, res1.message);
  test::expect_eq(em.peek_race(res1.player_num)->likesbest(),
                  SectorType::SEC_SEA);
  em.with_sectormap(
      test::require_value(res1.home_planet), [&](const SectorMap& smap) {
        test::expect_eq(smap.get(res1.capital_coords).get_condition(),
                        SectorType::SEC_SEA);
      });

  // 2. Explicit preferred_sector = SEC_LAND overrides SEC_SEA on an identical
  // mixed ocean/land Earth world
  GB::creator::RaceEnrollmentSpec explicit_land{
      .name = "Continentals",
      .password = "landpass",
      .address = "land@gaia.org",
      .home_planet_type = PlanetType::EARTH,
      .preferred_sector = SectorType::SEC_LAND,
      .candidate_stars = {starnum_t{2}},
      .sector_compatibilities = {.sea = 1.0, .land = 1.0, .plated = 1.0},
  };
  auto res2 = service.enroll_player(explicit_land);
  test::expect_true(res2.success, res2.message);
  test::expect_eq(em.peek_race(res2.player_num)->likesbest(),
                  SectorType::SEC_LAND);
  em.with_sectormap(
      test::require_value(res2.home_planet), [&](const SectorMap& smap) {
        test::expect_eq(smap.get(res2.capital_coords).get_condition(),
                        SectorType::SEC_LAND);
      });

  // 3. Explicit uncommon 100% preferred_sector = SEC_FOREST on Earth (with
  // 100% SEC_LAND satisfying the homeworld common-sector requirement) sets
  // likesbest = SEC_FOREST and converts the founding sector to SEC_FOREST
  GB::creator::RaceEnrollmentSpec forest_pref{
      .name = "Arboreals",
      .password = "treepass",
      .address = "trees@midgard.org",
      .home_planet_type = PlanetType::EARTH,
      .preferred_sector = SectorType::SEC_FOREST,
      .candidate_stars = {starnum_t{3}},
      .sector_compatibilities = {.land = 1.0, .forest = 1.0, .plated = 1.0},
  };
  auto res3 = service.enroll_player(forest_pref);
  test::expect_true(res3.success, res3.message);
  test::expect_eq(em.peek_race(res3.player_num)->likesbest(),
                  SectorType::SEC_FOREST);
  em.with_sectormap(
      test::require_value(res3.home_planet), [&](const SectorMap& smap) {
        test::expect_eq(smap.get(res3.capital_coords).get_condition(),
                        SectorType::SEC_FOREST);
      });

  // 4. Default preferred_sector on Mars skips uncommon SEC_SEA and selects
  // common SEC_LAND
  GB::creator::RaceEnrollmentSpec mars_default{
      .name = "Aresians",
      .password = "marspass",
      .address = "ares@olympus.org",
      .home_planet_type = PlanetType::MARS,
      .target_planet = PlanetId{starnum_t{3}, planetnum_t{2}},
      .sector_compatibilities = {.land = 1.0, .mount = 1.0, .plated = 1.0},
  };
  auto res4 = service.enroll_player(mars_default);
  test::expect_true(res4.success, res4.message);
  test::expect_eq(em.peek_race(res4.player_num)->likesbest(),
                  SectorType::SEC_LAND);

  std::println(
      std::cout,
      "  ✓ preferred_sector tie-breaking and uncommon preference passed");
}

}  // namespace

int main() {
  test_seed_deity_and_first_mortal_enrollment();
  test_unbounded_players_allowed();
  test_no_free_planet_rejected();
  test_enroll_first_race_mortal_success();
  test_enroll_second_race_mortal_success();
  test_enroll_guest_race_success();
  test_enroll_gas_giant_cold_success();
  test_enroll_explicit_capital_coords();
  test_find_suitable_planet_shuffle();
  test_archetypes_table();
  test_enroll_validation_and_budget_rejection();
  test_quickstart_archetype_json_roundtrip_and_enroll();
  test_preferred_sector_tiebreak_and_uncommon_preference();

  std::println(std::cout, "\n✅ All EnrollmentService unit tests passed!");
  return 0;
}
