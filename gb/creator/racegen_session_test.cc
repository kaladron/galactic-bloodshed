// SPDX-License-Identifier: Apache-2.0

/// \file racegen_session_test.cc
/// \brief Unit tests for RacegenSession command parsing, modifications, and
/// interactive execution.

import std;
import dallib;
import gb.creator;
import gb.entities;
import gb.repositories;
import gb.services;
import test;

namespace {

void test_default_session_state() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.spec().name.empty(), "default name must be empty");
  test::expect_eq(session.spec().home_planet_type, PlanetType::EARTH,
                  "default planet must be Earth");
  test::expect_false(session.spec().metamorph, "default race must be Normal");
  test::expect_eq(session.cost().points_remaining, 1225,
                  "default race points remaining must be 1225");
  test::expect_false(session.should_quit(),
                     "quit must not be requested initially");
}

void test_modify_attributes() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.execute_command("modify mass 1.5"));
  test::expect_eq(session.spec().mass, 1.5, "mass must update to 1.5");

  test::expect_true(session.execute_command("modify birthrate 0.8"));
  test::expect_eq(session.spec().birthrate, 0.8,
                  "birthrate must update to 0.8");

  test::expect_true(session.execute_command("modify fighters 12"));
  test::expect_eq(session.spec().fighters, 12, "fighters must update to 12");

  test::expect_true(session.execute_command("modify metabolism 2.0"));
  test::expect_eq(session.spec().metabolism, 2.0,
                  "metabolism must update to 2.0");

  test::expect_true(session.execute_command("modify fertilize 25%"));
  test::expect_eq(session.spec().fertilize, 25, "fertilize must update to 25%");

  test::expect_true(session.cost().points_remaining < 1225,
                    "points remaining must decrease after buffing attributes");
}

void test_modify_attribute_bounds_rejection() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  // 1. Below minimum: Adventurism minimum is 0.05
  bool ok = session.modify_field("adventurism", "0.01");
  test::expect_false(ok, "must reject adventurism below 0.05");
  test::expect_eq(session.spec().adventurism, 0.4,
                  "adventurism must roll back to 0.4");
  test::expect_true(out.str().contains("Adventurism must be at least 0.05"),
                    "output must contain error message");

  // 2. Bounded integer attributes reject values outside domain/racegen bounds
  // without throwing or mutating spec_
  const auto expect_rejected = [&](std::string_view field, std::string_view val,
                                   std::string_view expected_err) {
    out.str("");
    test::expect_false(session.modify_field(field, val),
                       std::format("must reject {} = {}", field, val));
    test::expect_contains(out.str(), expected_err);
  };
  expect_rejected("fighters", "50", "Fight may be at most 20.00");
  expect_rejected("fighters", "-1", "Fight must be at least 1.00");
  expect_rejected("fighters", "0", "Fight must be at least 1.00");
  test::expect_eq(session.spec().fighters, 4, "fighters must roll back to 4");

  expect_rejected("iq", "-5", "IQ must be at least 50.00");
  expect_rejected("iq", "300", "IQ may be at most 220.00");
  test::expect_eq(session.spec().iq, 150);
  expect_rejected("iq_limit", "-5", "IQ Limit must be at least 0.00");
  expect_rejected("iq_limit", "300", "IQ Limit may be at most 220.00");
  test::expect_eq(session.spec().iq_limit, 0);

  expect_rejected("sexes", "0", "Sexes must be at least 1.00");
  expect_rejected("sexes", "54", "Sexes may be at most 53.00");
  test::expect_eq(session.spec().number_sexes, 2);

  test::expect_true(session.modify_field("collective", "yes"));
  expect_rejected("iq", "-5", "IQ Limit must be at least 50.00");
  expect_rejected("iq_limit", "-5", "IQ Limit must be at least 50.00");
  expect_rejected("iq", "300", "IQ Limit may be at most 220.00");
  test::expect_eq(session.spec().iq_limit, 150);
  test::expect_eq(session.spec().iq, 0);
}

void test_modify_metadata() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_false(session.modify_field("name", "Terran Republic"));
  test::expect_true(session.spec().name.empty());
  test::expect_true(session.execute_command("modify name Terran-Republic"));
  test::expect_eq(session.spec().name, "Terran-Republic",
                  "valid single-token race name must be preserved");

  test::expect_true(session.execute_command("modify password securepass"));
  test::expect_eq(session.spec().password, "securepass");
  test::expect_false(session.modify_field("password", "has space"));
  test::expect_false(session.modify_field("password", ""));
  test::expect_eq(session.spec().password, "securepass");

  test::expect_true(session.execute_command("modify gov_password govpass123"));
  test::expect_eq(session.spec().governor_password, "govpass123");
  test::expect_false(session.modify_field("gov_password", "gov space"));
  test::expect_false(session.modify_field("gov_password", ""));
  test::expect_eq(session.spec().governor_password, "govpass123");

  test::expect_true(
      session.execute_command("modify address emperor@galaxy.org"));
  test::expect_eq(session.spec().address, "emperor@galaxy.org");
}

void test_modify_race_type() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  // Switch to metamorph
  test::expect_true(session.execute_command("modify race metamorph"));
  test::expect_true(session.spec().metamorph, "metamorph flag must be true");
  test::expect_true(session.spec().absorb, "absorb must be enabled");
  test::expect_true(session.spec().pods, "pods must be enabled");
  test::expect_true(session.spec().collective_iq,
                    "collective_iq must be enabled");
  test::expect_eq(session.spec().iq, 0, "metamorph active IQ must be 0");
  test::expect_eq(session.spec().iq_limit, 150,
                  "metamorph IQ limit must be 150");

  // Toggling collective_iq swaps iq and iq_limit cleanly
  test::expect_true(session.execute_command("modify col no"));
  test::expect_false(session.spec().collective_iq);
  test::expect_eq(session.spec().iq, 150);
  test::expect_eq(session.spec().iq_limit, 0);

  test::expect_true(session.execute_command("modify col yes"));
  test::expect_true(session.spec().collective_iq);
  test::expect_eq(session.spec().iq, 0);
  test::expect_eq(session.spec().iq_limit, 150);

  // Switch back to normal
  test::expect_true(session.execute_command("modify race normal"));
  test::expect_false(session.spec().metamorph, "metamorph flag must be false");
  test::expect_false(session.spec().absorb, "absorb must be disabled");
  test::expect_false(session.spec().pods, "pods must be disabled");
  test::expect_false(session.spec().collective_iq,
                     "collective_iq must be disabled");
  test::expect_eq(session.spec().iq, 150, "normal IQ must be restored");
  test::expect_eq(session.spec().iq_limit, 0, "normal IQ limit must be 0");
}

void test_modify_planet_and_gas_restrictions() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  // Switch to Jovian
  test::expect_true(session.execute_command("modify planet jovian"));
  test::expect_eq(session.spec().home_planet_type, PlanetType::GASGIANT);
  test::expect_eq(session.spec().preferred_sector, SectorType::SEC_GAS);
  test::expect_eq(session.spec().sector_compatibilities.gas, 1.0,
                  "Jovian home planet must set gas compatibility to 100%");
  test::expect_eq(session.spec().sector_compatibilities.plated, 0.0,
                  "Jovian home planet must clear plated compatibility");

  // Switch to Water (verify case-insensitive planet names work in racegen)
  test::expect_true(session.execute_command("modify planet Water"));
  test::expect_eq(session.spec().home_planet_type, PlanetType::WATER);
  test::expect_false(session.spec().preferred_sector.has_value(),
                     "switching away from Jovian must clear gas preferred");
  test::expect_eq(session.spec().sector_compatibilities.gas, 0.0,
                  "non-Jovian home planet must clear gas compatibility");
  test::expect_eq(session.spec().sector_compatibilities.plated, 1.0,
                  "non-Jovian home planet must restore plated compatibility");
  test::expect_true(session.execute_command("modify planet EARTH"));
  test::expect_eq(session.spec().home_planet_type, PlanetType::EARTH);
}

void test_modify_sector_compatibilities() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  // Set Land to 100% and select it as preferred (case-insensitive in racegen),
  // then verify lowering Land below 100% clears the stale preferred_sector
  test::expect_true(session.execute_command("modify LAND 100"));
  test::expect_eq(session.spec().sector_compatibilities.land, 1.0);
  test::expect_true(session.execute_command("modify preferred Land"));
  test::expect_eq(session.spec().preferred_sector, SectorType::SEC_LAND);
  test::expect_true(session.execute_command("modify land 80%"));
  test::expect_false(session.spec().preferred_sector.has_value());
  test::expect_true(session.execute_command("modify land 100"));

  // Set Mountain to 50%
  test::expect_true(session.execute_command("modify mountain 50%"));
  test::expect_eq(session.spec().sector_compatibilities.mount, 0.5);

  // Plated sector compatibility is immutable
  out.str("");
  bool ok = session.modify_field("plated", "50");
  test::expect_false(ok, "plated sector modification must be rejected");
  test::expect_true(out.str().contains("Plated sector compatibility is fixed"),
                    "output must explain plated compatibility is fixed");
  test::expect_false(session.modify_field("preferred", "plated"));
}

void test_print_output() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.execute_command("print"));
  const std::string text = out.str();
  test::expect_true(text.contains("=== Race Specification ==="),
                    "must contain header");
  test::expect_true(text.contains("Earth"), "must show Earth planet");
  test::expect_true(text.contains("=== Attributes ==="),
                    "must show Attributes");
  test::expect_true(text.contains("=== Sector Compatibilities ==="),
                    "must show Sector Compatibilities");
  test::expect_true(text.contains("Points Remaining: 1225"),
                    "must show Points Remaining");
}

void test_help_command() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.execute_command("help"));
  test::expect_true(
      out.str().contains("Galactic Bloodshed Race Generator Commands"),
      "help must show general commands");

  out.str("");
  test::expect_true(session.execute_command("help fields"));
  test::expect_true(out.str().contains("Modifiable Fields"),
                    "help fields must show modifiable fields list");
}

void test_unknown_command_and_missing_arguments() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.execute_command("unknowncmd"));
  test::expect_true(out.str().contains("Unknown command 'unknowncmd'"));

  out.str("");
  test::expect_true(session.execute_command("modify"));
  test::expect_true(out.str().contains("Usage: modify <field> <value>"));

  out.str("");
  test::expect_true(session.execute_command("modify mass"));
  test::expect_true(out.str().contains("Missing value for field 'mass'"));
}

void test_interactive_run_loop() {
  std::istringstream in("modify mass 2.0\nmodify fighters 8\nquit\n");
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  session.run();

  test::expect_true(session.should_quit(), "quit must be flagged");
  test::expect_eq(session.spec().mass, 2.0, "mass modification must persist");
  test::expect_eq(session.spec().fighters, 8,
                  "fighters modification must persist");
  test::expect_true(out.str().contains("racegen> "), "prompt must be printed");
}

void test_eof_handling() {
  std::istringstream in("modify birthrate 0.75\n");
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  session.run();

  test::expect_false(session.should_quit(),
                     "quit is not set if stream simply reaches EOF");
  test::expect_eq(session.spec().birthrate, 0.75,
                  "birthrate modification must persist before EOF");
}

void test_save_and_load_roundtrip() {
  const auto tmp_file =
      std::filesystem::temp_directory_path() / "test_race_roundtrip.json";
  std::filesystem::remove(tmp_file);

  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.modify_field("name", "Vulcan"));
  test::expect_true(session.modify_field("mass", "1.5"));
  test::expect_true(session.modify_field("birthrate", "0.85"));
  test::expect_true(session.modify_field("fighters", "14"));
  test::expect_true(session.modify_field("iq", "150"));
  test::expect_true(session.modify_field("planet", "Desert"));
  test::expect_true(session.modify_field("preferred", "desert"));

  test::expect_true(session.save_to_file(tmp_file),
                    "save_to_file must succeed");
  test::expect_true(std::filesystem::exists(tmp_file),
                    "file must exist on disk");

  // Load into a separate fresh session
  std::istringstream in2;
  std::ostringstream out2;
  GB::creator::RacegenSession session2(in2, out2);

  test::expect_true(session2.load_from_file(tmp_file),
                    "load_from_file must succeed");
  test::expect_eq(session2.spec().name, "Vulcan");
  test::expect_eq(session2.spec().mass, 1.5);
  test::expect_eq(session2.spec().birthrate, 0.85);
  test::expect_eq(session2.spec().fighters, 14);
  test::expect_eq(session2.spec().iq, 150);
  test::expect_eq(session2.spec().home_planet_type, PlanetType::DESERT);
  test::expect_eq(session2.spec().preferred_sector, SectorType::SEC_DESERT);
  test::expect_eq(session2.cost().points_remaining,
                  session.cost().points_remaining,
                  "recalculated cost must match");

  std::filesystem::remove(tmp_file);
}

void test_save_load_via_commands() {
  const auto tmp_file =
      std::filesystem::temp_directory_path() / "test_cmd_race.json";
  std::filesystem::remove(tmp_file);

  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.execute_command("modify name Romulan"));
  test::expect_true(session.execute_command("modify fighters 16"));
  test::expect_true(
      session.execute_command(std::format("save {}", tmp_file.string())));
  test::expect_true(out.str().contains("Specification saved to"),
                    "save output must confirm save");
  test::expect_true(std::filesystem::exists(tmp_file), "saved file must exist");

  // Mutate session state
  test::expect_true(session.execute_command("modify name Klingon"));
  test::expect_true(session.execute_command("modify fighters 8"));
  test::expect_eq(session.spec().name, "Klingon");

  // Reload saved spec via command
  out.str("");
  test::expect_true(
      session.execute_command(std::format("load {}", tmp_file.string())));
  test::expect_true(out.str().contains("Specification loaded from"),
                    "load output must confirm load");
  test::expect_eq(session.spec().name, "Romulan");
  test::expect_eq(session.spec().fighters, 16);

  std::filesystem::remove(tmp_file);
}

void test_load_corrupted_file() {
  const auto tmp_file =
      std::filesystem::temp_directory_path() / "test_corrupted.json";
  {
    std::ofstream out_f(tmp_file);
    out_f << "{ corrupted json data: [ invalid ]";
  }

  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);
  const auto initial_spec = session.spec();

  test::expect_false(session.load_from_file(tmp_file),
                     "loading corrupt json must fail");
  test::expect_eq(session.spec().name, initial_spec.name,
                  "spec must not change on load failure");

  std::filesystem::remove(tmp_file);
}

void test_load_nonexistent_file() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_false(
      session.load_from_file("/path/to/definitely/nonexistent/file.json"),
      "loading missing file must fail");
}

void test_enroll_without_service() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.execute_command("enroll"));
  test::expect_true(out.str().contains(
      "Cannot enroll: no active universe database connected"));
  test::expect_false(session.should_quit());
}

void test_enroll_rejected_when_over_budget() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out, &service);

  // Force cost to exceed 1400 points
  test::expect_true(session.execute_command("modify mass 3.0"));
  test::expect_true(session.execute_command("modify birthrate 1.0"));
  test::expect_true(session.execute_command("modify fighters 20"));
  test::expect_true(session.execute_command("modify iq 220"));
  test::expect_true(session.execute_command("modify metabolism 4.0"));
  test::expect_true(session.cost().points_remaining < 0,
                    "points remaining must be negative");

  auto res = session.enroll();
  test::expect_false(res.success, "enrollment must fail when over budget");
  test::expect_true(res.message.contains("exceeds point budget"),
                    "error message must mention exceeding point budget");
}

void test_enroll_with_service_success() {
  Database db(":memory:");
  initialize_schema(db);
  JsonStore store(db);

  Universe us{};
  UniverseRepository(store).save(us);

  EntityManager em(db);
  TestStarBuilder(em, db, "Sol", 1)
      .with_planet_names({"Earth", "Mars"})
      .build();
  TestPlanetBuilder(em, db, 1, PlanetType::EARTH, Coordinates{5, 5}, 1)
      .named("Earth")
      .with_temperature(20)
      .with_all_sectors(SectorType::SEC_LAND)
      .build();

  GB::creator::EnrollmentService service(em);
  service.seed_deity("deitypass", "deitygov");

  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out, &service);

  test::expect_true(session.execute_command("modify name Terran"));
  test::expect_true(session.execute_command("modify password secret"));
  test::expect_true(session.execute_command("modify address user@example.com"));

  // Enrolling without any natural sector compatibility must fail rigorous check
  test::expect_true(session.execute_command("enroll"));
  test::expect_false(session.should_quit());
  test::expect_contains(out.str(), "besides plated");

  out.str("");
  // Both ocean (SEC_SEA = 0) and land (SEC_LAND = 1) are 100% compatible;
  // setting `preferred land` overrides the enum-order scan (which would pick
  // SEC_SEA).
  test::expect_true(session.execute_command("modify ocean 100"));
  test::expect_true(session.execute_command("modify land 100"));
  test::expect_true(session.execute_command("modify preferred land"));
  test::expect_false(
      session.execute_command("enroll"),
      "enroll must return false to request session quit on success");
  test::expect_true(session.should_quit(),
                    "quit must be flagged on enrollment");
  test::expect_true(out.str().contains("Enrollment successful!"),
                    "output must report enrollment success");
  test::expect_true(out.str().contains("Player ID    : 2"),
                    "output must report player ID 2");
  test::expect_eq(em.peek_race(2)->likesbest(), SectorType::SEC_LAND);
  test::expect_gt(em.peek_planet(1, 1)->maxpopn(), 0);
}

void test_standalone_save_and_load_race_spec() {
  const auto tmp_file =
      std::filesystem::temp_directory_path() / "test_standalone_spec.json";
  std::filesystem::remove(tmp_file);

  GB::creator::RacegenEngine engine;
  auto spec = engine.create_default_spec(false);
  spec.name = "Andorian";
  spec.mass = 1.25;
  spec.fighters = 11;
  spec.home_planet_type = PlanetType::ICEBALL;

  auto save_res = GB::creator::save_race_spec(spec, tmp_file);
  test::expect_true(save_res.has_value(), "save_race_spec must succeed");

  auto load_res = GB::creator::load_race_spec(tmp_file);
  test::expect_true(load_res.has_value(), "load_race_spec must succeed");
  if (load_res) {
    test::expect_eq(load_res->name, "Andorian");
    test::expect_eq(load_res->mass, 1.25);
    test::expect_eq(load_res->fighters, 11);
    test::expect_eq(load_res->home_planet_type, PlanetType::ICEBALL);
    test::expect_false(load_res->target_planet.has_value());
  }

  // Round-trip explicit target_planet and reject zero/omitted PlanetId fields
  spec.target_planet = PlanetId{starnum_t{3}, planetnum_t{2}};
  test::expect_true(GB::creator::save_race_spec(spec, tmp_file).has_value(),
                    "save_race_spec with target_planet must succeed");
  const auto loaded_target = GB::creator::load_race_spec(tmp_file);
  test::expect_true(loaded_target.has_value(),
                    "load_race_spec with target_planet must succeed");
  test::expect_eq(test::require_value(loaded_target.value().target_planet),
                  PlanetId{starnum_t{3}, planetnum_t{2}});

  std::ifstream json_in(tmp_file);
  const std::string valid_json((std::istreambuf_iterator<char>(json_in)),
                               std::istreambuf_iterator<char>());
  const std::string_view valid_needle = R"({"star":3,"planet":2})";
  const auto pos = valid_json.find(valid_needle);
  test::expect_ne(pos, std::string::npos);
  for (const std::string_view bad :
       {R"({"star":0,"planet":2})", R"({"star":3,"planet":0})", R"({})"}) {
    std::string bad_json = valid_json;
    bad_json.replace(pos, valid_needle.size(), bad);
    {
      std::ofstream json_out(tmp_file);
      json_out << bad_json;
    }
    test::expect_false(GB::creator::load_race_spec(tmp_file).has_value());
  }

  // Out-of-range Bounded and Percentage values return std::unexpected instead
  // of throwing std::out_of_range.
  for (const auto& [needle, bad] :
       std::array<std::pair<std::string_view, std::string_view>, 4>{{
           {R"("fighters":11)", R"("fighters":999)"},
           {R"("iq":150)", R"("iq":-5)"},
           {R"("number_sexes":2)", R"("number_sexes":0)"},
           {R"("fertilize":0)", R"("fertilize":101)"},
       }}) {
    const auto field_pos = valid_json.find(needle);
    test::expect_ne(field_pos, std::string::npos);
    std::string bad_json = valid_json;
    bad_json.replace(field_pos, needle.size(), bad);
    {
      std::ofstream json_out(tmp_file);
      json_out << bad_json;
    }
    test::expect_false(GB::creator::load_race_spec(tmp_file).has_value());
  }

  // Test error on nonexistent file
  auto missing_res =
      GB::creator::load_race_spec("/path/to/missing/racegen.json");
  test::expect_false(missing_res.has_value(),
                     "load_race_spec must fail on missing file");

  std::filesystem::remove(tmp_file);
}

void test_default_racegen_json_filename() {
  const auto default_path =
      std::filesystem::current_path() / GB::creator::DEFAULT_RACEGEN_FILENAME;
  std::filesystem::remove(default_path);

  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.execute_command("modify name Cardassian"));
  test::expect_true(session.execute_command("modify fighters 13"));
  test::expect_true(session.execute_command("save"));
  test::expect_true(out.str().contains("Specification saved to 'racegen.json'"),
                    "save without argument must default to racegen.json");
  test::expect_true(std::filesystem::exists(default_path),
                    "racegen.json must exist in current directory");

  test::expect_true(session.execute_command("modify name Bajoran"));
  test::expect_eq(session.spec().name, "Bajoran");

  out.str("");
  test::expect_true(session.execute_command("load"));
  test::expect_true(
      out.str().contains("Specification loaded from 'racegen.json'"),
      "load without argument must default to racegen.json");
  test::expect_eq(session.spec().name, "Cardassian");
  test::expect_eq(session.spec().fighters, 13);

  std::filesystem::remove(default_path);
}

void test_archetype_lookup_and_command() {
  // 1. Direct lookup via find_archetype()
  const auto* by_index = GB::creator::find_archetype("3");
  test::expect_true(by_index != nullptr, "find_archetype('3') must succeed");
  test::expect_eq(by_index->name, "Metamorphic Colossus");

  const auto* by_name = GB::creator::find_archetype("colossus");
  test::expect_true(by_name != nullptr,
                    "find_archetype('colossus') substring must succeed");
  test::expect_eq(by_name->name, "Metamorphic Colossus");

  const auto* jovian = GB::creator::find_archetype("11");
  test::expect_true(jovian != nullptr, "find_archetype('11') must succeed");
  test::expect_eq(jovian->name, "Jovian Gas Floater");

  test::expect_true(GB::creator::find_archetype("0") == nullptr,
                    "find_archetype('0') must return nullptr");
  test::expect_true(GB::creator::find_archetype("99") == nullptr,
                    "find_archetype('99') must return nullptr");
  test::expect_true(GB::creator::find_archetype("nonexistent") == nullptr,
                    "find_archetype('nonexistent') must return nullptr");

  // 2. Interactive archetype command with no args lists presets
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  test::expect_true(session.execute_command("archetype"));
  test::expect_true(
      out.str().contains("Available Preset Evolutionary Archetypes"),
      "archetype with no args must print preset table");
  test::expect_true(out.str().contains("Jovian Gas Floater"),
                    "preset table must include Jovian Gas Floater");

  // 2.5. Loading an archetype when name is still empty adopts archetype name,
  // and 'rand' suffix is supported
  test::expect_true(GB::creator::find_archetype("3x") == nullptr,
                    "trailing non-digits in numeric index must return nullptr");
  test::expect_true(session.execute_command("archetype 3 rand"));
  test::expect_eq(session.spec().name, "Colossi",
                  "empty default name must be replaced by archetype name");

  // 2.6. Invalid race names (spaces / bad chars / overlong) are rejected
  test::expect_false(session.modify_field("name", "Star Empire"));
  out.str("");
  test::expect_true(session.execute_command("modify name Star Empire"));
  test::expect_true(out.str().contains("contain no whitespace"),
                    "modify name must reject spaces in race name");
  test::expect_eq(session.spec().name, "Colossi",
                  "rejected modify name must preserve existing name");
  test::expect_true(session.execute_command("modify name Star-Empire"));
  test::expect_eq(session.spec().name, "Star-Empire");

  // 3. Preserve customized identity/credentials when loading an archetype
  session.execute_command("modify name CustomEmpire");
  session.execute_command("modify password secretpass");
  session.execute_command("modify address leader@empire.org");

  out.str("");
  test::expect_true(session.execute_command("archetype 3"));
  test::expect_true(
      out.str().contains("Loaded base archetype 'Metamorphic Colossus'"),
      "must confirm loading base archetype");

  // Identity fields must be preserved
  test::expect_eq(session.spec().name, "CustomEmpire");
  test::expect_eq(session.spec().password, "secretpass");
  test::expect_eq(session.spec().address, "leader@empire.org");

  // Biological attributes must match Metamorphic Colossus deterministic base
  test::expect_true(session.spec().metamorph, "must be metamorphic");
  test::expect_eq(session.spec().mass, 2.50, "must have base mass 2.50");
  test::expect_eq(session.spec().fighters, 12, "must have base fighters 12");
  test::expect_eq(session.spec().home_planet_type, PlanetType::MARS,
                  "must have home planet MARS");

  // 4. 'preset' alias and optional 'random' keyword
  out.str("");
  test::expect_true(session.execute_command("preset jovian random"));
  test::expect_true(
      out.str().contains("Loaded randomized archetype 'Jovian Gas Floater'"),
      "preset alias with random keyword must load randomized Jovian");
  test::expect_eq(session.spec().home_planet_type, PlanetType::GASGIANT);
}

void test_modify_field_abbreviations_and_input_validation() {
  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out);

  // Fractional, percentage, and out-of-range fertilize inputs
  test::expect_true(session.execute_command("modify fert 0.5"));
  test::expect_eq(session.spec().fertilize, 50);
  test::expect_true(session.execute_command("modify fert 0"));
  test::expect_eq(session.spec().fertilize, 0);
  test::expect_true(session.execute_command("modify fert 1%"));
  test::expect_eq(session.spec().fertilize, 1);
  test::expect_true(session.execute_command("modify fert 25"));
  test::expect_eq(session.spec().fertilize, 25);
  test::expect_false(session.modify_field("fert", "-5"));
  test::expect_eq(session.spec().fertilize, 25);
  test::expect_false(session.modify_field("fert", "150"));
  test::expect_eq(session.spec().fertilize, 25);

  // Explicit '%' suffix on sector compatibility divides by 100 even when <= 1,
  // while unit-fraction inputs without '%' stay in [0, 1]
  test::expect_true(session.modify_field("land", "1%"));
  test::expect_true(
      std::abs(session.spec().sector_compatibilities.land - 0.01) < 1e-9);
  test::expect_true(session.modify_field("land", "0.5"));
  test::expect_true(std::abs(session.spec().sector_compatibilities.land - 0.5) <
                    1e-9);

  // Invalid numeric, non-finite, and trailing-character inputs for double/int
  test::expect_false(session.modify_field("mass", "abc"));
  test::expect_false(session.modify_field("mass", "nan"));
  test::expect_false(session.modify_field("mass", "1.5kg"));
  test::expect_false(session.modify_field("fight", "abc"));
  test::expect_false(session.modify_field("fight", "10x"));

  // Switching home planet clears preferred_sector when its compatibility < 1.0
  test::expect_true(session.modify_field("land", "100%"));
  test::expect_true(session.modify_field("pref", "land"));
  session.mutable_spec().sector_compatibilities.land = 0.5;
  test::expect_true(session.modify_field("planet", "mars"));
  test::expect_false(session.spec().preferred_sector.has_value());
}

void test_enroll_guest_and_validation_failure() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  GB::creator::EnrollmentService service(em);

  std::istringstream in;
  std::ostringstream out;
  GB::creator::RacegenSession session(in, out, &service);

  // Normal player with an invalid spec fails validation on enroll
  session.mutable_spec().home_planet_type = PlanetType::ASTEROID;
  auto fail_res = session.enroll();
  test::expect_false(fail_res.success);
  test::expect_true(fail_res.message.contains("validation errors"));
  session.mutable_spec().home_planet_type = PlanetType::EARTH;

  // Guest race with valid fields passes validation check inside enroll
  session.mutable_spec().is_guest = true;
  session.modify_field("name", "Visitors");
  session.modify_field("pass", "guestpass");
  session.modify_field("addr", "guest@galaxy.org");
  session.modify_field("land", "100%");
  auto guest_res = session.enroll();
  test::expect_false(
      guest_res.success,
      "enrollment fails when no suitable home planet exists in DB");
}

}  // namespace

int main() {
  test_default_session_state();
  test_modify_attributes();
  test_modify_attribute_bounds_rejection();
  test_modify_metadata();
  test_modify_race_type();
  test_modify_planet_and_gas_restrictions();
  test_modify_sector_compatibilities();
  test_print_output();
  test_help_command();
  test_unknown_command_and_missing_arguments();
  test_interactive_run_loop();
  test_eof_handling();
  test_save_and_load_roundtrip();
  test_save_load_via_commands();
  test_load_corrupted_file();
  test_load_nonexistent_file();
  test_enroll_without_service();
  test_enroll_rejected_when_over_budget();
  test_enroll_with_service_success();
  test_standalone_save_and_load_race_spec();
  test_default_racegen_json_filename();
  test_archetype_lookup_and_command();
  test_modify_field_abbreviations_and_input_validation();
  test_enroll_guest_and_validation_failure();

  std::println(std::cout, "✅ All RacegenSession tests passed!");
  return 0;
}
