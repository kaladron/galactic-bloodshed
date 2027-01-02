// SPDX-License-Identifier: Apache-2.0

/// \file race_repository_test.cc
/// \brief Unit tests for RaceRepository CRUD operations and SQLite JSON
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

  // Create JsonStore and RaceRepository
  JsonStore store(db);
  RaceRepository repo(store);

  // Create a test race
  Race test_race = make_test_race({
      .player = 2,
      .name = "Test Race",
      .password = "secret123",
      .info = "A test civilization",
      .motto = "Testing is believing",
      .role = RaceRole::Mortal,
      .dissolved = true,
      .metamorph = true,
      .absorb = true,
      .collective_iq = false,
      .pods = true,
      .morale = 1000,
      .mass = 1.0,
      .metabolism = 1.0,
      .birthrate = 0.15,
      .adventurism = 0.5,
      .number_sexes = 2,
      .fertilize = 10,
      .iq = 150,
      .iq_limit = 200,
      .fighters = 15,
      .likesbest = SectorType::SEC_SEA,
  });
  test_race.set_gov_ship(100);
  test_race.set_controlled_planets(5);
  test_race.set_victory_turns(0);
  test_race.set_turn(42);
  test_race.set_tech(25.5);
  test_race.set_victory_score(5000);
  test_race.set_vote(true);
  test_race.set_planet_points(100);
  test_race.set_translation(player_t{3}, 75);
  test_race.declare_alliance_with(player_t{3});
  test_race.declare_alliance_with(player_t{6});
  test_race.declare_war_on(player_t{4});
  test_race.set_discoveries({
      .hyperdrive = true,
      .laser = true,
      .crystal = true,
  });

  // Initialize conditions and sector compatibilities
  test_race.set_temp(22);
  for (AtmosphereConditions c : all_atmosphere_conditions) {
    test_race.set_condition(c, 50 + static_cast<int>(c));
  }
  for (SectorType st : all_sector_types) {
    test_race.set_like(st, 0.1 + (static_cast<int>(st) * 0.1));
  }

  // Initialize governor data
  test_race.leader().name = "Governor One";
  test_race.leader().password = "gov1pass";
  test_race.leader().set_money(10000);
  test_race.leader().record_tax_income(5000);
  test_race.leader().set_default_scope_planet(PlanetId{3, 2});
  test_race.leader().newspos = {
      .announce = 10, .combat = 20, .declaration = 30, .transfer = 40};

  // Save race and seed Gov_ship #100
  std::println(std::cout, "Save race...");
  test_race.clear_gov_ship();
  bool saved = repo.save(test_race);
  test::expect_true(saved, "Failed to save race");
  auto gov_ship = TestShipBuilder(ShipType::OTYPE_GOV)
                      .numbered(100)
                      .owned_by(2)
                      .build_in_memory();
  ShipRepository(store).save(*gov_ship);
  test_race.set_gov_ship(100);
  saved = repo.save(test_race);
  test::expect_true(saved, "Failed to save race with Gov_ship");
  auto race_json = store.retrieve("tbl_race", 2);
  test::expect_true(race_json.has_value());
  if (!race_json.has_value()) {
    std::abort();
  }
  test::expect_true(
      race_json->find("\"conditions\":{\"methane\":50,\"oxygen\":51") !=
          std::string::npos,
      "Race::conditions must serialize as a named ConditionValues JSON object");
  test::expect_true(race_json->find("\"likes\":{\"sea\":0.1,\"land\":0.2") !=
                        std::string::npos,
                    "Race::likes must serialize as a named "
                    "SectorCompatibilities JSON object");
  test::expect_true(
      race_json->find("\"newspos\":{\"announce\":10,\"combat\":20,"
                      "\"declaration\":30,\"transfer\":40}") !=
          std::string::npos,
      "Race::gov::newspos must serialize as a named NewsValues JSON object");
  test::expect_true(
      race_json->find("\"atwar\":[4],\"allied\":[3,6]") != std::string::npos,
      "Race::atwar and Race::allied must serialize as sorted JSON player ID "
      "arrays");
  std::println(std::cout, "  ✓ Race saved successfully");

  // Retrieve by player number
  std::println(std::cout, "Retrieve race by player number...");
  auto retrieved = repo.find_by_player(2);
  test::expect_true(retrieved.has_value(), "Failed to retrieve race");
  if (!retrieved) return 1;
  std::println(std::cout, "  ✓ Race retrieved successfully");

  // Verify data integrity
  std::println(std::cout, "Verify data integrity...");
  test::expect_eq(retrieved->player_id(), test_race.player_id());
  test::expect_eq(retrieved->name(), test_race.name());
  test::expect_eq(retrieved->password(), test_race.password());
  test::expect_eq(retrieved->info(), test_race.info());
  test::expect_eq(retrieved->motto(), test_race.motto());
  test::expect_eq(retrieved->absorb(), test_race.absorb());
  test::expect_eq(retrieved->collective_iq(), test_race.collective_iq());
  test::expect_eq(retrieved->pods(), test_race.pods());
  test::expect_eq(retrieved->fighters(), test_race.fighters());
  test::expect_eq(retrieved->iq(), test_race.iq());
  test::expect_eq(retrieved->iq_limit(), test_race.iq_limit());
  test::expect_eq(retrieved->number_sexes(), test_race.number_sexes());
  test::expect_eq(retrieved->fertilize(), test_race.fertilize());
  test::expect_eq(retrieved->likesbest(), test_race.likesbest());
  test::expect_eq(retrieved->mass(), test_race.mass());
  test::expect_eq(retrieved->metabolism(), test_race.metabolism());
  test::expect_eq(retrieved->birthrate(), test_race.birthrate());
  test::expect_eq(retrieved->adventurism(), test_race.adventurism());
  test::expect_eq(retrieved->role(), test_race.role());
  test::expect_eq(retrieved->dissolved(), test_race.dissolved());
  test::expect_eq(retrieved->metamorph(), test_race.metamorph());
  test::expect_eq(retrieved->gov_ship(), test_race.gov_ship());
  test::expect_eq(retrieved->tech(), test_race.tech());
  test::expect_eq(retrieved->morale(), test_race.morale());
  test::expect_eq(retrieved->controlled_planets(),
                  test_race.controlled_planets());
  test::expect_eq(retrieved->victory_turns(), test_race.victory_turns());
  test::expect_eq(retrieved->turn(), test_race.turn());
  test::expect_eq(retrieved->victory_score(), test_race.victory_score());
  test::expect_eq(retrieved->votes(), test_race.votes());
  test::expect_eq(retrieved->planet_points(), test_race.planet_points());
  test::expect_eq(retrieved->temp(), test_race.temp());

  // C0 control characters serialize as valid RFC 8259 JSON for SQLite
  // json_valid() CHECK constraints and round-trip intact.
  test_race.set_info("ctrl:\x06\x01\x1b");
  test::expect_true(repo.save(test_race));
  const std::string ctrl_json =
      test::require_value(store.retrieve("tbl_race", 2));
  test::expect_false(ctrl_json.contains('\x06'));
  const Race ctrl_round = test::require_value(repo.find_by_player(2));
  test::expect_eq(ctrl_round.info(), "ctrl:\x06\x01\x1b");
  test::expect_eq(retrieved->discoveries(), test_race.discoveries());
  test::expect_true(retrieved->conditions() == test_race.conditions());
  test::expect_true(retrieved->likes() == test_race.likes());
  test::expect_true(retrieved->at_war_players() == test_race.at_war_players());
  test::expect_true(retrieved->allied_players() == test_race.allied_players());
  test::expect_eq(retrieved->translation_for(player_t{2}),
                  test_race.translation_for(player_t{2}));
  test::expect_eq(retrieved->translation_for(player_t{3}),
                  test_race.translation_for(player_t{3}));
  test::expect_true(retrieved->translations() == test_race.translations());
  test::expect_eq(retrieved->leader().name, test_race.leader().name);
  test::expect_eq(retrieved->leader().money(), test_race.leader().money());
  test::expect_eq(retrieved->leader().income(), test_race.leader().income());
  test::expect_eq(retrieved->leader().default_level(), ScopeLevel::LEVEL_PLAN);
  test::expect_eq(retrieved->leader().default_star(), starnum_t{3});
  test::expect_eq(retrieved->leader().default_planet(), planetnum_t{2});
  test::expect_true(retrieved->leader().newspos == test_race.leader().newspos);
  std::println(std::cout, "  ✓ All fields match original");

  // Update race
  std::println(std::cout, "Update race...");
  retrieved->set_tech(50.0);
  retrieved->set_morale(2000);
  saved = repo.save(*retrieved);
  test::expect_true(saved, "Failed to update race");
  std::println(std::cout, "  ✓ Race updated successfully");

  // Retrieve updated race
  std::println(std::cout, "Retrieve updated race...");
  auto updated = repo.find_by_player(2);
  test::expect_true(updated.has_value(), "Failed to retrieve updated race");
  if (!updated) return 1;
  test::expect_eq(updated->tech(), 50.0);
  test::expect_eq(updated->morale(), 2000);
  std::println(std::cout, "  ✓ Updated values verified");

  // Multiple races and list_ids
  std::println(std::cout, "Multiple races and listing IDs...");
  Race race2 = make_test_race({
      .player = 1,
      .name = "Vulcans",
      .password = "vulcanpass",
      .role = RaceRole::God,
      .tech = 100.0,
  });
  test::expect_true(repo.save(race2));
  auto loaded_god = repo.find_by_player(1);
  test::expect_true(loaded_god.has_value());
  if (loaded_god) {
    test::expect_true(loaded_god->is_deity_race());
    test::expect_false(loaded_god->guest());
  }

  Race race3 = make_test_race({
      .player = 5,  // Sparse ID
      .name = "Andorians",
      .password = "andorianpass",
      .role = RaceRole::Guest,
      .tech = 40.0,
  });
  test::expect_true(repo.save(race3));
  auto loaded_guest = repo.find_by_player(5);
  test::expect_true(loaded_guest.has_value());
  if (loaded_guest) {
    test::expect_false(loaded_guest->is_deity_race());
    test::expect_true(loaded_guest->guest());
  }

  // Reject missing, empty, or whitespace serialized passwords and invalid
  // Role combinations in either key order
  store.store("tbl_race", 9, R"({"Playernum":9,"God":true,"Guest":true})");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.find_by_player(9); });
  store.store("tbl_race", 9,
              R"({"Playernum":9,"password":"ok","God":true,"Guest":true})");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.find_by_player(9); });
  store.store("tbl_race", 9,
              R"({"Playernum":9,"password":"ok","Guest":true,"God":true})");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.find_by_player(9); });
  store.store("tbl_race", 9, R"({"Playernum":9})");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.find_by_player(9); });
  store.store("tbl_race", 9, R"({"Playernum":9,"password":""})");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.find_by_player(9); });
  store.store("tbl_race", 9, R"({"Playernum":9,"password":"bad pass"})");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.find_by_player(9); });
  store.store("tbl_race", 9, R"({"Playernum":"bad"})");
  test::expect_throws<std::runtime_error>(
      [&]() { (void)repo.find_by_player(9); });
  // Round-trip bounded racial stats at min/max and reject out-of-range JSON
  for (const auto& [fighters, iq, iq_limit, sexes, planet_points] :
       std::array<std::tuple<int, int, int, int, int>, 2>{{
           {fighters_t::min(), iq_t::min(), iq_t::min(), sexes_t::min(),
            ap_t::min()},
           {fighters_t::max(), iq_t::max(), iq_t::max(), sexes_t::max(),
            ap_t::max()},
       }}) {
    Race bounded_race{};
    bounded_race.set_player_id(9);
    bounded_race.set_name("Bounds");
    bounded_race.set_password("boundspw");
    bounded_race.set_fighters(fighters);
    bounded_race.set_iq(iq);
    bounded_race.set_iq_limit(iq_limit);
    bounded_race.set_number_sexes(sexes);
    bounded_race.set_planet_points(planet_points);
    test::expect_true(repo.save(bounded_race));
    const auto reloaded = repo.find_by_player(9);
    test::expect_true(reloaded.has_value());
    if (reloaded) {
      test::expect_eq(reloaded->fighters(), fighters);
      test::expect_eq(reloaded->iq(), iq);
      test::expect_eq(reloaded->iq_limit(), iq_limit);
      test::expect_eq(reloaded->number_sexes(), sexes);
      test::expect_eq(reloaded->planet_points(), planet_points);
    }
  }
  for (const std::string_view bad_field : {
           R"("fighters":-1)",
           R"("fighters":21)",
           R"("IQ":-1)",
           R"("IQ":221)",
           R"("IQ_limit":-1)",
           R"("IQ_limit":221)",
           R"("number_sexes":0)",
           R"("number_sexes":54)",
           R"("planet_points":-1)",
           R"("planet_points":256)",
           R"("fertilize":-1)",
           R"("fertilize":101)",
           R"("temp":-274)",
       }) {
    store.store(
        "tbl_race", 9,
        std::format(R"({{"Playernum":9,"password":"ok",{}}})", bad_field));
    test::expect_throws<std::runtime_error>(
        [&]() { (void)repo.find_by_player(9); });
  }
  store.remove("tbl_race", 9);

  Race invalid_race{};
  invalid_race.set_player_id(10);
  invalid_race.set_name("NoPassword");
  test::expect_throws<std::invalid_argument>(
      [&]() { (void)repo.save(invalid_race); });

  auto player_ids = repo.list_ids();
  test::expect_eq(player_ids.size(), 3);
  test::expect_eq(player_ids[0], 1);
  test::expect_eq(player_ids[1], 2);
  test::expect_eq(player_ids[2], 5);
  std::println(std::cout, "  ✓ list_ids returns all player IDs in order");

  // Remove race (Guest race 5 has no ships referencing it)
  std::println(std::cout, "Remove race...");
  test::expect_true(repo.remove(5));
  test::expect_false(repo.find_by_player(player_t{5}).has_value());
  auto remaining = repo.list_ids();
  test::expect_eq(remaining.size(), 2);
  test::expect_eq(remaining[0], 1);
  test::expect_eq(remaining[1], 2);
  std::println(std::cout, "  ✓ Race removal successfully deleted entity");

  std::println(std::cout, "\nAll RaceRepository tests passed!");
  return 0;
}
