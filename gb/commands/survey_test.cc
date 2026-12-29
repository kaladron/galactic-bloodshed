// SPDX-License-Identifier: Apache-2.0

/// \file survey_test.cc
/// \brief Unit tests for survey command

import commands;
import dallib;
import gb.entities;
import gb.presentation.planet_views;
import gb.services;
import test;
import std;

namespace {

TestRaces setup_test_world(TestContext& ctx) {
  return ctx.with_races();
}

void test_survey_no_args_planet_scope() {
  std::println(std::cout, "Test: survey (no args) at planet scope");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_success(g, "survey");

  std::string out_str = g.out.str();
  test::expect_contains(out_str, "======== Planetary conditions: ========");
  test::expect_contains(out_str, "atmosphere concentrations");
  std::println(std::cout, "    ✓ Output contains planet survey information");
}

void test_survey_sector_range_with_header() {
  std::println(std::cout,
               "Test: survey command with sector range shows header");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_success(g, "survey 0:2,0:2");

  std::string out_str = g.out.str();
  test::expect_contains(out_str, "x,y");
  test::expect_contains(out_str, "cond/type");
  test::expect_contains(out_str, "owner");
  test::expect_contains(out_str, "xtals");
  test::expect_contains(out_str, "0,0");
  std::println(std::cout, "    ✓ Output contains header and sector data");
}

void test_survey_star_scope() {
  std::println(std::cout, "Test: survey command at star scope");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_star(2);

  ctx.assert_dispatch_success(g, "survey");

  std::string out_str = g.out.str();
  test::expect_contains(out_str, "Star Vega");
  test::expect_contains(out_str, "300,400");
  test::expect_contains(out_str, "Gravity");
  test::expect_contains(out_str, "Instability");
  test::expect_contains(out_str, "45%");
  test::expect_contains(out_str, "planets are");
  std::println(std::cout, "    ✓ Output contains star information");
}

void test_survey_universe_scope() {
  std::println(std::cout, "Test: survey command at universe scope");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_univ();

  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(g.out.str(), "It's just _there_, you know?");
  std::println(std::cout, "    ✓ Universe scope survey succeeded");
}

void test_survey_sectors_json_and_landed_ships() {
  std::println(std::cout,
               "Test: survey sectors JSON envelope and landed ship visibility");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  // Land a probe owned by Imperium, governor 3 on planet (2, 2) at (0, 0),
  // where Imperium owns 0 sectors so ship sight governs planetary presence.
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.appoint_governor(2);
    r.appoint_governor(3);
  });
  // Land an enemy ship on explored planet (2, 2) before Imperium has local
  // sight: JSON survey and map must omit it until Imperium's probe arrives.
  ctx.em.mutate_planet(2, 2,
                       [&](Planet& p) { p.mark_explored_by(races.empire); });
  const auto enemy_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                 .owned_by(races.newcomer, 1)
                                 .landed_on(2, 2, {0, 0})
                                 .build();
  const std::string enemy_id_json =
      std::format(R"("id":{},)", enemy_ship_id.value);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{2});
  ctx.setup_game_obj(g, races.empire, 2);
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  g.set_scope_planet(PlanetId{2, 2});

  ctx.assert_dispatch_success(g, "survey 0:0,0:0");
  test::expect_contains(g.out.str(), R"("type":"sectors")");
  test::expect_not_contains(g.out.str(), enemy_id_json);
  g.out.str("");
  ctx.assert_dispatch_success(g, "map");
  test::expect_contains(g.out.str(), R"("type":"sectors")");
  test::expect_not_contains(g.out.str(), enemy_id_json);
  g.out.str("");

  // Clear explored flag so ship sight alone still governs planetary presence
  // for the remaining probe-based survey assertions.
  ctx.em.mutate_planet(2, 2,
                       [&](Planet& p) { p.clear_explored_by(races.empire); });
  const auto probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                            .owned_by(races.empire, 3)
                            .landed_on(2, 2, {0, 0})
                            .build();

  // Sector survey in JSON mode with coordinate range
  ctx.assert_dispatch_success(g, "survey 0:0,0:0");
  std::string range_json = g.out.str();
  test::expect_contains(range_json, R"("type":"planet")");
  test::expect_contains(range_json, R"("type":"sectors")");
  test::expect_contains(range_json, R"("partial":true)");
  test::expect_contains(range_json, std::format(R"("id":{})", probe_id));
  test::expect_contains(range_json, enemy_id_json);

  // Map in JSON mode also reveals the enemy ship once probe sight is present
  g.out.str("");
  ctx.assert_dispatch_success(g, "map");
  test::expect_contains(g.out.str(), enemy_id_json);

  // Sector survey in JSON mode with all sectors ("-")
  g.out.str("");
  g.out.clear();
  g.set_governor(1);
  ctx.assert_dispatch_success(g, "survey -");
  std::string all_json = g.out.str();
  test::expect_contains(all_json, R"("type":"planet")");
  test::expect_contains(all_json, R"("type":"sectors")");
  test::expect_contains(all_json, R"("partial":false)");
  test::expect_contains(all_json, std::format(R"("id":{})", probe_id));
  std::println(std::cout, "    ✓ JSON sector survey and landed ships verified");
}

void test_survey_planet_star_and_universe_json() {
  std::println(std::cout,
               "Test: survey planet overview, star, and universe JSON");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_ui_mode(GB::presentation::UiMode::JSON);

  // Planet overview in JSON mode
  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_success(g, "survey");
  std::string planet_json = g.out.str();
  test::expect_contains(planet_json, R"("type":"planet")");
  test::expect_contains(planet_json, R"("name":"Earth")");
  test::expect_contains(planet_json, R"("star_name":"Sol")");

  // Star survey in JSON mode
  g.out.str("");
  g.out.clear();
  g.set_scope_star(2);
  ctx.assert_dispatch_success(g, "survey");
  std::string star_json = g.out.str();
  test::expect_contains(star_json, R"("type":"star")");
  test::expect_contains(star_json, R"("name":"Vega")");
  test::expect_contains(star_json, R"("stability":45)");

  // Universe survey in JSON mode
  g.out.str("");
  g.out.clear();
  g.set_scope_univ();
  ctx.assert_dispatch_success(g, "survey");
  std::string univ_json = g.out.str();
  test::expect_contains(univ_json, R"("type":"message")");
  test::expect_contains(univ_json, "It's just _there_, you know?");
  std::println(
      std::cout,
      "    ✓ JSON planet overview, star, and universe surveys verified");
}

void test_survey_location_and_scope_errors() {
  std::println(std::cout,
               "Test: survey location parsing, empty arg, and scope errors");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  const auto probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                            .owned_by(races.empire, 1)
                            .in_planet_orbit(1, 1)
                            .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // No-arg survey at universe scope
  g.set_scope_univ();
  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(g.out.str(), "It's just _there_, you know?");

  // Sector range or '-' outside planet scope fails
  g.out.str("");
  g.out.clear();
  g.set_scope_star(1);
  ctx.assert_dispatch_rejected(g, "survey -");
  test::expect_contains(g.out.str(), "There are no sectors here.");

  // Argument starting with digit but no comma is parsed as a named place
  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_rejected(g, "survey 1invalid");

  // High-bit unsigned byte in place argument does not cause UB in isdigit
  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_rejected(g, "survey \x80");

  // Explicit ship place is rejected
  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_rejected(g, std::format("survey #{}", probe_id));

  // No-arg survey while scoped to a ship hits default Illegal scope branch
  g.out.str("");
  g.out.clear();
  g.set_scope_ship(probe_id);
  ctx.assert_dispatch_rejected(g, "survey");
  test::expect_contains(g.out.str(), "Illegal scope.");

  // Named star and planet locations succeed from universe scope
  g.out.str("");
  g.out.clear();
  g.set_scope_univ();
  ctx.assert_dispatch_success(g, "survey /Sol");
  test::expect_contains(g.out.str(), "Star Sol");

  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_success(g, "survey /Sol/Earth");
  test::expect_contains(g.out.str(), "Earth:");

  // Invalid coordinate range format at planet scope
  g.out.str("");
  g.out.clear();
  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_success(g, "survey 0,bad");
  test::expect_contains(g.out.str(), "Invalid coordinate format.");

  // Surplus trailing arguments rejected by max_args
  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_rejected(g, "survey /Sol extra");
  test::expect_contains(g.out.str(),
                        "Syntax: survey [<coords>|<range>|<place>]");
  std::println(std::cout, "    ✓ Location and scope error branches verified");
}

void test_survey_sector_presence_crystals_and_cloaking() {
  std::println(
      std::cout,
      "Test: survey sector ship sight, crystals, and cloaking branches");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  // Planet (2, 2): Imperium owns 0 sectors and has not explored it initially.
  // Place foreign ship and sightless ship (canister) on planet (2, 2).
  TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
      .owned_by(races.newcomer, 1)
      .landed_on(2, 2, {0, 0})
      .build();
  TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
      .owned_by(races.empire, 1)
      .landed_on(2, 2, {0, 0})
      .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  g.set_scope_planet(PlanetId{2, 2});

  // Survey sectors in JSON mode on unexplored planet with no sight returns
  // nullopt grid
  ctx.em.mutate_planet(2, 2,
                       [&](Planet& p) { p.clear_explored_by(races.empire); });
  ctx.assert_dispatch_success(g, "survey 0:0,0:0");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_false(g.out.str().contains(R"("type":"sectors")"));

  // Restore explored status on planet (2, 2) -> grid present in JSON mode
  ctx.em.mutate_planet(2, 2,
                       [&](Planet& p) { p.mark_explored_by(races.empire); });
  g.out.str("");
  ctx.assert_dispatch_success(g, "survey 0:0,0:0");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("type":"sectors")");

  // Add an orbiting probe owned by Imperium: grants planetary presence
  // via has_sight() while skipped as not Landed in sector ship list
  TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
      .owned_by(races.empire, 1)
      .in_planet_orbit(2, 2)
      .build();

  // Add 11 landed probes on (0, 0) to exercise MAX_SHIPS_PER_SECTOR (10) cap
  shipnum_t last_probe_id = 0;
  for (int i = 0; i < 11; ++i) {
    last_probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                        .owned_by(races.empire, 1)
                        .landed_on(2, 2, {0, 0})
                        .build();
  }

  // Add crystals to sector (0, 0) on planet (1, 1)
  ctx.em.mutate_sectormap(
      1, 1, [](SectorMap& smap) { smap.get({0, 0}).set_crystals(5); });

  // Without crystal discovery or God, crystals are hidden; with discovery or
  // God, shown
  g.set_ui_mode(GB::presentation::UiMode::ASCII);
  g.set_scope_planet(PlanetId{1, 1});
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_discovery(&TechDiscoveries::crystal, false);
    r.set_metamorph(true);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(2); });

  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(g.out.str(), "Crystal sectors: 0");
  test::expect_contains(g.out.str(), "biomass");
  test::expect_contains(g.out.str(), "This planet ENSLAVED to player 2!");

  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_success(g, "survey 0:0,0:0");
  test::expect_false(g.out.str().contains("yes"));

  // Enable crystal discovery -> crystals shown in overview and sector table
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_discovery(&TechDiscoveries::crystal, true);
  });
  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(g.out.str(), "Crystal sectors: 1");

  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_success(g, "survey 0:0,0:0");
  test::expect_contains(g.out.str(), "yes");

  // God without crystal discovery also sees crystals, and all 11 ships on (2,
  // 2) are included in SectorGridView
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_discovery(&TechDiscoveries::crystal, false);
  });
  g.set_god(true);
  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(g.out.str(), "Crystal sectors: 1");

  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_success(g, "survey 0:0,0:0");
  test::expect_contains(g.out.str(), "yes");

  g.set_scope_planet(PlanetId{2, 2});
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  g.out.str("");
  g.out.clear();
  ctx.assert_dispatch_success(g, "survey 0:0,0:0");
  test::expect_contains(g.out.str(), std::format(R"("id":{})", last_probe_id));

  // Foreign sector mobilization is redacted for mortals and visible to Deity
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    smap.get({1, 0}).set_owner(races.newcomer);
    smap.get({1, 0}).set_mobilization(77);
  });
  g.set_god(false);
  g.set_scope_planet(PlanetId{1, 1});
  g.set_ui_mode(GB::presentation::UiMode::ASCII);
  g.out.str("");
  ctx.assert_dispatch_success(g, "survey 1:1,0:0");
  test::expect_false(g.out.str().contains("77"));
  g.set_god(true);
  g.out.str("");
  ctx.assert_dispatch_success(g, "survey 1:1,0:0");
  test::expect_contains(g.out.str(), "77");

  // Cloaked sector rendering branch in render_survey_sectors
  GB::presentation::SurveySectorViewModel cloaked_vm{
      .sectors = {{.coords = {0, 0}, .desshow_char = CHAR_CLOAKED}},
  };
  test::expect_contains(GB::presentation::render_survey_sectors(cloaked_vm),
                        "?  (    ?)");
  std::println(std::cout,
               "    ✓ Sector presence, crystals, and ship cap verified");
}

void test_survey_star_stability_and_god_branches() {
  std::println(std::cout, "Test: survey star stability thresholds and God");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_star(2);

  // Low tech and non-God cannot determine stability
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(0.0); });
  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(g.out.str(), "(cannot determine)");

  // Low tech with God sees stability and quoted planet names
  ctx.setup_game_obj(g, races.deity, 1);
  g.set_god(true);
  constexpr std::array<std::pair<int, std::string_view>, 5> kStages = {{
      {10, "stable"},
      {30, "unstable"},
      {45, "dangerous"},
      {80, "WARNING! Nova iminent!"},
      {100, "undergoing nova"},
  }};
  for (const auto& [stab, label] : kStages) {
    ctx.em.mutate_star(2, [stab](Star& s) { s.set_stability(stab); });
    g.out.str("");
    g.out.clear();
    ctx.assert_dispatch_success(g, "survey");
    test::expect_contains(g.out.str(), label);
    test::expect_contains(g.out.str(), "\"Vega-Prime\"");
  }
  std::println(std::cout, "    ✓ Star stability thresholds and God verified");
}

void test_survey_atmospheric_effects_ascii_and_json() {
  std::println(std::cout,
               "Test: survey atmospheric effects ASCII alignment and JSON");

  TestContext ctx;
  const auto races = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. No active atmospheric effects -> omitted in both ASCII and JSON
  ctx.assert_dispatch_success(g, "survey");
  test::expect_false(g.out.str().contains("Atmospheric effects"));
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "survey");
  test::expect_false(g.out.str().contains("atmospheric_effects"));
  g.set_ui_mode(GB::presentation::UiMode::ASCII);

  // 2. Dust only -> aligned above Toxicity with negative modifier
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.add_atmospheric_effect(AtmosphericEffectKind::Dust);
    p.add_atmospheric_effect(AtmosphericEffectKind::Dust);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(g.out.str(),
                        "          Atmospheric effects: 2 dust (-20 temp)\n"
                        "                     Toxicity:");

  // 3. Mixed cancelling (2 dust + 2 greenhouse -> 0 temp)
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
    p.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(
      g.out.str(),
      "          Atmospheric effects: 2 dust, 2 greenhouse (0 temp)\n"
      "                     Toxicity:");

  // 4. Greenhouse only (+30 temp) on planet (2, 1) and JSON output
  ctx.em.mutate_planet(2, 1, [](Planet& p) {
    p.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
    p.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
    p.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
  });
  g.set_scope_planet(PlanetId{2, 1});
  g.out.str("");
  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(
      g.out.str(), "          Atmospheric effects: 3 greenhouse (+30 temp)\n"
                   "                     Toxicity:");

  g.set_ui_mode(GB::presentation::UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "survey");
  test::expect_contains(
      g.out.str(),
      R"("atmospheric_effects":{"dust_count":0,"greenhouse_count":3,"temp_modifier":30})");
  test::expect_false(g.out.str().contains(R"("age")"));

  // 5. Fog-of-war: mortal without visibility of planet (2, 1) sees no
  // atmospheric_effects in JSON
  ctx.setup_game_obj(g, races.newcomer, 1);
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  g.set_scope_planet(PlanetId{2, 1});
  g.out.str("");
  ctx.assert_dispatch_success(g, "survey");
  test::expect_false(g.out.str().contains("atmospheric_effects"));

  std::println(std::cout, "    ✓ Atmospheric effects survey output verified");
}

}  // namespace

int main() {
  test_survey_no_args_planet_scope();
  test_survey_sector_range_with_header();
  test_survey_star_scope();
  test_survey_universe_scope();
  test_survey_sectors_json_and_landed_ships();
  test_survey_planet_star_and_universe_json();
  test_survey_location_and_scope_errors();
  test_survey_sector_presence_crystals_and_cloaking();
  test_survey_star_stability_and_god_branches();
  test_survey_atmospheric_effects_ascii_and_json();

  std::println(std::cout, "\n✅ All survey tests passed!");
  return 0;
}
