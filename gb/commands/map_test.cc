// SPDX-License-Identifier: Apache-2.0

/// \file map_test.cc
/// \brief Unit tests for map command

import commands;
import gb.entities;
import gb.mechanics;
import gb.presentation.planet_views;
import gb.services;
import test;
import std;

namespace {

void setup_test_world(TestContext& ctx) {
  // Create test race
  Race race = make_test_race({.player = 2, .name = "TestRace", .tech = 50.0});
  race.leader().toggle.geography = false;
  race.leader().toggle.inverse = false;
  race.leader().toggle.double_digits = false;
  race.leader().toggle.highlight = 2;
  race.set_discovery(&TechDiscoveries::crystal);

  ctx.em.create_race(race);

  Race race2 = make_test_race({.player = 3, .name = "EnemyRace"});
  ctx.em.create_race(race2);

  Race race3 = make_test_race({.player = 4, .name = "NeutralRace"});
  ctx.em.create_race(race3);

  // Create stable star
  Star star0{1, "TestStar", {100.0, 200.0}};
  star0.set_stability(40);  // Stable star (< 50)
  star0.mark_explored_by(2);
  star0.set_planet_name(1, "TestPlanet");
  ctx.em.create_star(star0);

  // Create planet on star 1
  Planet planet0{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5}};
  planet0.set_explored(true);
  planet0.mark_explored_by(2);
  planet0.admin_override_colony_demographics(2, {.popn = 5000,
                                                 .troops = 200,
                                                 .numsectsowned = 3,
                                                 .mob_points = 100,
                                                 .comread = 50,
                                                 .guns = 10});
  planet0.ensure_colony(2).set_mob_set(75);
  planet0.ensure_colony(2).deposit_stockpile(
      {.resources = 1000, .destruct = 25, .fuel = 500, .crystals = 10});
  planet0.ensure_colony(2).set_tax(10);
  planet0.ensure_colony(2).set_newtax(12);
  planet0.ensure_colony(2).add_estimated_capacity(150.5);
  planet0.set_toxic(25);

  // Create sectormap for planet 1
  SectorMap smap(planet0);
  for (auto [coord, s] : smap.indexed_sectors()) {
    if (coord.x == 0 && coord.y == 0) {
      s.set_condition(SectorType::SEC_LAND);
      s.set_owner(2);
      s.set_popn_exact(100);
    } else if (coord.x == 1 && coord.y == 1) {
      s.set_condition(SectorType::SEC_SEA);
      s.set_owner(0);
      s.set_popn_exact(0);
    } else if (coord.x == 2 && coord.y == 2) {
      s.set_condition(SectorType::SEC_ICE);
      s.set_owner(3);
      s.set_popn_exact(50);
    } else if (coord.x == 3 && coord.y == 3) {
      s.set_condition(SectorType::SEC_LAND);
      s.set_owner(2);
      s.set_crystals(true);
      s.set_popn_exact(200);
    } else {
      s.set_condition(SectorType::SEC_LAND);
      s.set_owner(0);
      s.set_popn_exact(0);
    }
  }
  planet0.sync_demographics(smap);
  ctx.em.create_planet(std::move(planet0), std::move(smap));

  // Create unstable star
  Star star1{2, "UnstableStar", {300.0, 400.0}};
  star1.set_stability(75);  // Unstable (> 50)
  star1.mark_explored_by(2);
  star1.set_planet_name(1, "UnstablePlanet");
  ctx.em.create_star(star1);

  // Create planet on star 2
  Planet planet1{PlanetId{2, 1}, PlanetType::EARTH, Coordinates{3, 3}};
  planet1.set_explored(true);
  planet1.admin_override_colony_demographics(2, {.numsectsowned = 1});

  SectorMap usmap(planet1);
  for (Sector& s : usmap) {
    s.set_condition(SectorType::SEC_LAND);
  }
  ctx.em.create_planet(std::move(planet1), std::move(usmap));
}

void test_map_dispatch() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);

  // 1. Happy path: Map at planet scope (stable star, ASCII mode)
  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_success(g, "map");
  test::expect_contains(g.out.str(), "     TestPlanet\n");
  test::expect_contains(g.out.str(), "   01234\n");
  test::expect_contains(g.out.str(), "00 2****\n");
  test::expect_false(g.out.str().contains("$TestPlanet"));
  test::expect_false(
      g.out.str().contains("WARNING! This planet's primary is unstable."));
  std::println(std::cout, "    ✓ Map at planet scope (stable star) succeeded");

  // 1b. JSON mode at planet scope
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "map");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("name":"TestPlanet")");
  test::expect_contains(g.out.str(), R"("type":"sectors")");

  // 1c. JSON mode on unseen planet without sight -> sectors is nullopt
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.clear_explored_by(2);
    p.admin_override_colony_demographics(2, {.numsectsowned = 0});
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, "map");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_false(g.out.str().contains(R"("type":"sectors")"));
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.mark_explored_by(2);
    p.admin_override_colony_demographics(2, {.numsectsowned = 3});
  });
  g.set_ui_mode(UiMode::ASCII);
  std::println(std::cout, "    ✓ Map in JSON mode succeeded");

  // 2. Happy path: Map at planet scope (unstable star warning requires
  // TECH_SEE_STABILITY or Deity)
  g.set_scope_planet(PlanetId{2, 1});
  g.out.str("");
  ctx.assert_dispatch_success(g, "map");
  test::expect_contains(g.out.str(),
                        "WARNING! This planet's primary is unstable.");
  ctx.em.mutate_race(2, [](Race& r) { r.set_tech(0.0); });
  g.out.str("");
  ctx.assert_dispatch_success(g, "map");
  test::expect_false(
      g.out.str().contains("WARNING! This planet's primary is unstable."));
  g.set_god(true);
  g.out.str("");
  ctx.assert_dispatch_success(g, "map");
  test::expect_contains(g.out.str(),
                        "WARNING! This planet's primary is unstable.");
  g.set_god(false);
  ctx.em.mutate_race(2, [](Race& r) { r.set_tech(50.0); });
  std::println(std::cout, "    ✓ Map displayed unstable star warning");

  // 3. Happy path: Map at universe level falls back to orbit
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_success(g, "map");
  std::println(std::cout, "    ✓ Map at universe level fell back to orbit");

  // 4. Bad scope: Map at ship level
  const auto probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                            .owned_by(2, 1)
                            .in_planet_orbit(1, 1)
                            .build();
  g.set_scope_ship(probe_id);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "map");
  test::expect_contains(g.out.str(), "Bad scope");
  std::println(std::cout, "    ✓ Map rejected at ship scope");

  // 5. Explicit planet path argument and invalid path error reporting
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_success(g, "map /TestStar/TestPlanet");
  test::expect_contains(g.out.str(), "TestPlanet");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "map /TestStar/NoSuchPlanet");
  test::expect_contains(g.out.str(), "No such planet NoSuchPlanet.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "map /NoSuchStar");
  test::expect_contains(g.out.str(), "No such star NoSuchStar.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "map /TestStar/TestPlanet extra");
  test::expect_contains(g.out.str(), "Syntax: map [<path>]");
}

void test_sector_char_and_desshow_branches() {
  // 1. All 9 terrain characters + fail-fast on invalid SectorType
  test::expect_eq(get_sector_char(SectorType::SEC_SEA), CHAR_SEA);
  test::expect_eq(get_sector_char(SectorType::SEC_LAND), CHAR_LAND);
  test::expect_eq(get_sector_char(SectorType::SEC_MOUNT), CHAR_MOUNT);
  test::expect_eq(get_sector_char(SectorType::SEC_GAS), CHAR_GAS);
  test::expect_eq(get_sector_char(SectorType::SEC_ICE), CHAR_ICE);
  test::expect_eq(get_sector_char(SectorType::SEC_FOREST), CHAR_FOREST);
  test::expect_eq(get_sector_char(SectorType::SEC_DESERT), CHAR_DESERT);
  test::expect_eq(get_sector_char(SectorType::SEC_PLATED), CHAR_PLATED);
  test::expect_eq(get_sector_char(SectorType::SEC_WASTED), CHAR_WASTED);

  bool threw_on_invalid_sector = false;
  try {
    (void)get_sector_char(static_cast<SectorType>(99));
  } catch (const std::domain_error&) {
    threw_on_invalid_sector = true;
  }
  test::expect_true(threw_on_invalid_sector);

  // 2. desshow() troop symbols (own, allied, war, neutral) and geography toggle
  Race r{};
  r.set_player_id(2);
  r.declare_alliance_with(player_t{3});
  r.declare_war_on(player_t{4});

  Sector s{};
  s.set_type(SectorType::SEC_MOUNT);
  s.set_condition(SectorType::SEC_LAND);
  test::expect_eq(s.type_symbol(), CHAR_MOUNT);
  test::expect_eq(s.condition_symbol(), CHAR_LAND);
  s.set_troops_exact(10);

  const Actor viewer{
      .player = player_t{2}, .governor = governor_t{1}, .god = false};
  const Actor god_viewer{
      .player = player_t{1}, .governor = governor_t{1}, .god = true};

  s.set_owner(2);
  test::expect_eq(desshow(viewer, r, s), CHAR_MY_TROOPS);
  s.set_owner(3);
  test::expect_eq(desshow(viewer, r, s), CHAR_ALLIED_TROOPS);
  s.set_owner(4);
  test::expect_eq(desshow(viewer, r, s), CHAR_ATWAR_TROOPS);
  s.set_owner(5);
  test::expect_eq(desshow(viewer, r, s), CHAR_NEUTRAL_TROOPS);

  // Geography toggle hides both troops and owner digits
  r.leader().toggle.geography = true;
  test::expect_eq(desshow(viewer, r, s), CHAR_LAND);
  s.set_troops_exact(0);
  test::expect_eq(desshow(viewer, r, s), CHAR_LAND);
  r.leader().toggle.geography = false;

  // 3. desshow() owned digits (single digit, double digits on even/odd x,
  // owner_val < 10 with double_digits, inverse highlight)
  s.set_owner(12);
  r.leader().toggle.double_digits = false;
  test::expect_eq(desshow(viewer, r, s), '2');

  r.leader().toggle.double_digits = true;
  s.set_coords({0, 0});  // Even x, owner 12 >= 10 -> tens digit ('1')
  test::expect_eq(desshow(viewer, r, s), '1');
  s.set_coords({1, 0});  // Odd x, owner 12 >= 10 -> ones digit ('2')
  test::expect_eq(desshow(viewer, r, s), '2');

  // Even x, owner_val < 10 with double_digits -> ones digit ('4')
  s.set_coords({0, 0});
  s.set_owner(4);
  test::expect_eq(desshow(viewer, r, s), '4');

  // Inverse = true, but owner (4) != highlight (12) -> still shows digit '4'
  r.leader().toggle.inverse = true;
  r.leader().toggle.highlight = 12;
  test::expect_eq(desshow(viewer, r, s), '4');

  // Inverse highlight on owner 12 falls through to crystal / terrain char;
  // crystal visibility follows actor.god, not RaceRole::God.
  s.set_owner(12);
  s.set_crystals(true);
  r.set_discovery(&TechDiscoveries::crystal, true);
  r.set_role(RaceRole::Mortal);
  test::expect_eq(desshow(viewer, r, s), CHAR_CRYSTAL);
  r.set_discovery(&TechDiscoveries::crystal, false);
  Race god_r =
      make_test_race({.player = 1, .name = "Deity", .role = RaceRole::God});
  god_r.leader().toggle.inverse = true;
  god_r.leader().toggle.highlight = 12;
  test::expect_eq(desshow(viewer, god_r, s), CHAR_LAND);
  test::expect_eq(desshow(god_viewer, r, s), CHAR_CRYSTAL);
  test::expect_eq(desshow(viewer, r, s), CHAR_LAND);
}

void test_show_map_rendering_options() {
  TestContext ctx;
  setup_test_world(ctx);

  // Land a probe on planet 1 at (0,0) and configure high toxicity, Metamorph,
  // enslaved status, and alien war/peace presence
  const auto probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                            .owned_by(2, 1)
                            .landed_on(1, 1, Coordinates{0, 0})
                            .build();
  (void)probe_id;

  ctx.em.mutate_race(2, [](Race& r) {
    r.set_metamorph(true);
    r.declare_war_on(player_t{3});
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.set_toxic(75);
    p.enslave_to(player_t{3});
    p.admin_override_colony_demographics(3, {.numsectsowned = 1});
    p.admin_override_colony_demographics(4, {.numsectsowned = 1});
  });

  const auto* race1 = ctx.em.peek_race(2);
  const auto* planet1 = ctx.em.peek_planet(1, 1);
  const auto vm1 = build_planet_map(ctx.em, *planet1, 2, 1, *race1, false);
  const std::string out1 = GB::presentation::render_ascii_planet_map(vm1);
  test::expect_contains(out1, "Tons of biomass");
  test::expect_contains(out1, "(75% TOXIC)");
  test::expect_contains(out1, "ENSLAVED to player 3;");
  test::expect_contains(out1, "*3 4");
  // Probe ':' at (0, 0) is shown because player has visual IQ
  test::expect_contains(out1, "00 :****\n");

  // Test inverse highlight (ANSI SGR reverse video \x1b[7m...\x1b[27m) and
  // unexplored planet with low tech ("Aliens:???")
  ctx.em.mutate_race(2, [](Race& r) {
    r.leader().toggle.inverse = true;
    r.leader().toggle.highlight = 2;
    r.set_tech(0.0);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.set_explored(false); });

  const auto vm2 = build_planet_map(ctx.em, *ctx.em.peek_planet(1, 1), 2, 1,
                                    *ctx.em.peek_race(2), false);
  const std::string out2 = GB::presentation::render_ascii_planet_map(vm2);
  test::expect_contains(out2, "Aliens:???");
  // Sector (0,0) and (3,3) are owned by player 2 (highlight=2, inverse=true)
  test::expect_contains(out2, "00 \x1b[7m:\x1b[27m****\n");
  test::expect_contains(out2, "03 ***\x1b[7mx\x1b[27m*\n");

  // build_planet_map honors the explicit god parameter rather than
  // RaceRole::God for both alien presence and crystal glyphs.
  Race god_race = make_test_race(
      {.player = 1, .name = "Deity", .role = RaceRole::God, .tech = 0.0});
  god_race.leader().toggle.inverse = true;
  god_race.leader().toggle.highlight = 2;
  ctx.em.create_race(god_race);
  const auto vm_god_race_mortal_session = build_planet_map(
      ctx.em, *ctx.em.peek_planet(1, 1), 1, 1, *ctx.em.peek_race(1), false);
  test::expect_true(vm_god_race_mortal_session.aliens_unknown);
  test::expect_eq(vm_god_race_mortal_session.sectors[3 * 5 + 3].glyph,
                  CHAR_LAND);
  ctx.em.mutate_race(
      2, [](Race& r) { r.set_discovery(&TechDiscoveries::crystal, false); });
  const auto vm_mortal_race_god_session = build_planet_map(
      ctx.em, *ctx.em.peek_planet(1, 1), 2, 1, *ctx.em.peek_race(2), true);
  test::expect_false(vm_mortal_race_god_session.aliens_unknown);
  test::expect_eq(vm_mortal_race_god_session.sectors[3 * 5 + 3].glyph,
                  CHAR_CRYSTAL);
  ctx.em.mutate_race(
      2, [](Race& r) { r.set_discovery(&TechDiscoveries::crystal, true); });

  // Unexplored planet with high tech (>= TECH_EXPLORE) still reveals aliens
  ctx.em.mutate_race(2, [](Race& r) { r.set_tech(TECH_EXPLORE); });
  const auto vm3 = build_planet_map(ctx.em, *ctx.em.peek_planet(1, 1), 2, 1,
                                    *ctx.em.peek_race(2), false);
  test::expect_false(vm3.aliens_unknown);
  test::expect_eq(vm3.aliens.size(), 2UZ);
}

void test_ship_visual_iq_and_wide_map() {
  TestContext ctx;
  setup_test_world(ctx);

  // Create a wide planet (12x2) on star 1, planet 2 where player 2 owns 0
  // sectors
  ctx.em.mutate_star(1, [](Star& s) { s.set_planet_name(2, "WidePlanet"); });
  Planet wide{PlanetId{1, 2}, PlanetType::EARTH, Coordinates{12, 2}};
  wide.set_explored(true);
  wide.admin_override_colony_demographics(2, {.numsectsowned = 0});
  SectorMap wide_smap(wide);
  for (Sector& s : wide_smap) {
    s.set_condition(SectorType::SEC_LAND);
  }
  ctx.em.create_planet(std::move(wide), std::move(wide_smap));

  // 1. Enemy probe, unauthorized governor probe (owned by gov 2 when queried by
  // subordinate gov 3), and unmanned landed pod do NOT grant visual IQ
  ctx.em.mutate_race(2, [](Race& r) {
    r.appoint_governor(2);
    auto& gov3 = r.appoint_governor(3);
    gov3.toggle.inverse = false;
  });
  (void)TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
      .owned_by(3, 1)
      .landed_on(1, 2, Coordinates{1, 0})
      .build();
  (void)TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
      .owned_by(2, 2)
      .landed_on(1, 2, Coordinates{2, 0})
      .build();
  // Unmanned non-probe ship landed at (3, 0) and another at out-of-bounds (99,
  // 99)
  (void)TestShipBuilder(ctx.em, ShipType::STYPE_POD)
      .owned_by(2, 3)
      .with_crew(0, 0)
      .landed_on(1, 2, Coordinates{3, 0})
      .build();
  (void)TestShipBuilder(ctx.em, ShipType::STYPE_POD)
      .owned_by(2, 3)
      .with_crew(0, 0)
      .landed_on(1, 2, Coordinates{99, 99})
      .build();

  const auto vm_no_iq = build_planet_map(ctx.em, *ctx.em.peek_planet(1, 2), 2,
                                         3, *ctx.em.peek_race(2), false);
  // Without visual IQ, landed ships at (1,0), (2,0), (3,0) are hidden ('*')
  test::expect_eq(vm_no_iq.sectors[1].glyph, CHAR_LAND);
  test::expect_eq(vm_no_iq.sectors[2].glyph, CHAR_LAND);
  test::expect_eq(vm_no_iq.sectors[3].glyph, CHAR_LAND);

  // Wide map (>= 10 columns) renders tens-digit and ones-digit X coordinate
  // headers
  const std::string wide_ascii =
      GB::presentation::render_ascii_planet_map(vm_no_iq);
  test::expect_contains(wide_ascii, "   000000000011\n   012345678901\n");

  // 2. Orbiting crewed ship owned by player 2, governor 3 grants visual IQ
  (void)TestShipBuilder(ctx.em, ShipType::STYPE_POD)
      .owned_by(2, 3)
      .with_crew(5, 0)
      .in_planet_orbit(1, 2)
      .build();
  const auto vm_with_iq = build_planet_map(ctx.em, *ctx.em.peek_planet(1, 2), 2,
                                           3, *ctx.em.peek_race(2), false);
  // Now landed ships at (1,0), (2,0), (3,0) are visible
  test::expect_eq(vm_with_iq.sectors[1].glyph, ':');
  test::expect_eq(vm_with_iq.sectors[2].glyph, ':');
  test::expect_eq(vm_with_iq.sectors[3].glyph, 'p');

  // 3. Geography toggle skips ship scanning entirely
  ctx.em.mutate_race(2, [](Race& r) { r.governor(3).toggle.geography = true; });
  const auto vm_geo = build_planet_map(ctx.em, *ctx.em.peek_planet(1, 2), 2, 3,
                                       *ctx.em.peek_race(2), false);
  test::expect_eq(vm_geo.sectors[1].glyph, CHAR_LAND);
}

}  // namespace

int main() {
  test_map_dispatch();
  test_sector_char_and_desshow_branches();
  test_show_map_rendering_options();
  test_ship_visual_iq_and_wide_map();

  std::println(std::cout, "\n✅ All map tests passed!");
  return 0;
}
