// SPDX-License-Identifier: Apache-2.0

/// \file rst_test.cc
/// \brief Unit tests for ship reporting commands (report, ship, stats, stock,
/// weapons, factories)

import commands;
import gb.entities;
import gb.presentation;
import gb.services;
import test;
import std;

namespace {

void setup_test_world(TestContext& ctx) {
  TestWorldBuilder(ctx).add_race("Admirals").add_race("Rivals");

  ctx.create_star("Sol", 1)
      .with_explored(1)
      .with_inhabited(1)
      .with_planet_name(1, "Earth")
      .build();

  ctx.create_planet(1, PlanetType::EARTH, {10, 10}, 1)
      .with_explored(player_t{1})
      .build();

  // Ship 1: Shuttle in orbit of Sol
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(1)
      .named("Hermes")
      .in_star_orbit(1)
      .with_crew(10, 0)
      .with_fuel(50.0)
      .with_max_fuel(100)
      .with_resource(20)
      .with_max_resource(100)
      .with_armor(5)
      .with_guns(guntype_t::HEAVY, 5)
      .with_destruct(10)
      .with_max_destruct(50)
      .build();

  // Ship 2: Factory ship on Earth
  TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
      .owned_by(1)
      .named("Forge")
      .in_planet_orbit(1, 1)
      .with_build_type(ShipType::STYPE_FIGHTER)
      .with_build_cost(100)
      .with_crew(50, 0)
      .with_fuel(200.0)
      .with_max_fuel(500)
      .with_on(true)
      .build();
}

void test_rst_dispatch() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_star(1);

  // 1. report command: summary of ships
  ctx.assert_dispatch_success(g, {"report"});
  std::string output = g.out.str();
  test::expect_true(output.contains("Hermes") && output.contains("Forge"));
  std::println(std::cout, "    ✓ report command succeeded");

  // 2. ship command: full report
  g.out.str("");
  ctx.assert_dispatch_success(g, {"ship"});
  output = g.out.str();
  test::expect_contains(output, "Hermes");
  std::println(std::cout, "    ✓ ship command succeeded");

  // 3. stats command: stats report
  g.out.str("");
  ctx.assert_dispatch_success(g, {"stats"});
  output = g.out.str();
  test::expect_contains(output, "Hermes");
  std::println(std::cout, "    ✓ stats command succeeded");

  // 4. stock command: cargo and inventory report
  g.out.str("");
  ctx.assert_dispatch_success(g, {"stock"});
  output = g.out.str();
  test::expect_true(output.contains("res") && output.contains("fuel"));
  test::expect_contains(output, "hangar");
  std::println(std::cout, "    ✓ stock command succeeded");

  // 5. weapons command: weapons report
  g.out.str("");
  ctx.assert_dispatch_success(g, {"weapons"});
  output = g.out.str();
  test::expect_true(output.contains("guns") && output.contains("Hermes"));
  std::println(std::cout, "    ✓ weapons command succeeded");

  // 6. factories command: factory report
  g.out.str("");
  g.set_scope_planet(1, 1);
  ctx.assert_dispatch_success(g, {"factories"});
  output = g.out.str();
  test::expect_true(output.contains("Cost") && output.contains("Weapons") &&
                    output.contains("100"));
  std::println(std::cout, "    ✓ factories command succeeded");

  // 7. Specific ship target: report #1 and numeric "1"
  g.out.str("");
  ctx.assert_dispatch_success(g, {"report", "#1"});
  test::expect_contains(g.out.str(), "Hermes");
  g.out.str("");
  ctx.assert_dispatch_success(g, {"report", "1"});
  test::expect_contains(g.out.str(), "Hermes");
  std::println(std::cout, "    ✓ report specific ship #1 succeeded");

  // 8. Specific ship letter filter: report s (shuttle)
  g.out.str("");
  g.set_scope_star(1);
  ctx.assert_dispatch_success(g, {"report", "s"});
  test::expect_contains(g.out.str(), "Hermes");
  std::println(std::cout, "    ✓ report shiptype filter succeeded");

  // 9. Error cases: non-existent ship number, #0, invalid scan, invalid letter
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"report", "#999"});
  test::expect_contains(g.out.str(), "no such ship");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"report", "#0"});
  test::expect_contains(g.out.str(), "no such ship");

  for (const auto& bad : {"#abc", "#12abc", "#99999999999999999999", "#"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"report", bad});
    test::expect_contains(g.out.str(), "invalid ship argument");
  }

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"report", "?"});
  test::expect_contains(g.out.str(), "no valid ship letters found");

  // Variadic explicit ship list succeeds while shiptype-letter mode rejects
  // surplus trailing tokens.
  g.out.str("");
  ctx.assert_dispatch_success(g, {"report", "#1", "#2"});
  test::expect_contains(g.out.str(), "Hermes");
  test::expect_contains(g.out.str(), "Forge");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"report", "s", "extra"});
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(g.out.str(), "Syntax: report ");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"stock", "s", "extra"});
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(g.out.str(), "Syntax: stock ");
  std::println(std::cout, "    ✓ report error cases rejected");

  // 10. Spore Pod temperature suffix & sparse ship table (ship #2 deleted
  // while higher ID pod_id exists: pod_id > num_ships() succeeds, #2 rejects)
  const auto pod_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                          .owned_by(1)
                          .named("PodAlpha")
                          .in_star_orbit(1)
                          .with_size(10)
                          .with_pod(88)
                          .build();
  g.out.str("");
  ctx.assert_dispatch_success(g, {"stats", std::format("#{}", pod_id)});
  test::expect_contains(g.out.str(), "10 (88)");

  g.set_scope_ship(2);
  ctx.em.mutate_ship(2, [&](Ship& s) { ctx.em.destroy_ship(s); });
  ctx.assert_dispatch_rejected(g, {"report"});
  test::expect_contains(g.out.str(), "Ship #2 no longer exists; scope reset");
  ctx.assert_dispatch_rejected(g, {"report", "#2"});
  test::expect_contains(g.out.str(), "no such ship");
  std::println(std::cout, "    ✓ pod temperature suffix displayed");
}

void test_rst_filters_scopes_and_json() {
  TestContext ctx;
  setup_test_world(ctx);

  // Add ships covering Terra, Plow, unconfigured factories, canisters,
  // greenhouses, dead/foreign/governor-restricted ships, and carrier cargo.
  const auto terra_id = TestShipBuilder(ctx.em, ShipType::OTYPE_TERRA)
                            .owned_by(1)
                            .named("Terraformer")
                            .in_deep_space({5.0, 5.0})
                            .build();
  const auto plow_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PLOW)
                           .owned_by(1)
                           .named("SpacePlow")
                           .in_star_orbit(1)
                           .build();
  const auto fac1_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                           .owned_by(1)
                           .named("UnconfPod")
                           .in_star_orbit(1)
                           .with_build_type(ShipType::STYPE_POD)
                           .build();
  const auto fac2_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                           .owned_by(1)
                           .named("UnconfFac")
                           .in_star_orbit(1)
                           .with_build_type(ShipType::OTYPE_FACTORY)
                           .build();
  TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
      .owned_by(1)
      .named("LandedCan")
      .landed_on(1, 1, {3, 4})
      .build();
  TestShipBuilder(ctx.em, ShipType::OTYPE_GREEN)
      .owned_by(1)
      .named("DockedGreen")
      .docked_to(1, 1)
      .build();
  TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
      .owned_by(1)
      .named("IrradiatedShip")
      .with_active(false)
      .with_radiation(50)
      .in_star_orbit(1)
      .build();
  TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
      .owned_by(2)
      .named("EnemyShip")
      .in_star_orbit(1)
      .build();
  const auto other_gov_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                .owned_by(1, 3)
                                .named("OtherGovShip")
                                .in_star_orbit(1)
                                .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);

  // Universe scope report for governor 1 (skips EnemyShip; includes
  // Terraformer, LandedCan, INACTIVE(50)).
  g.set_scope_univ();
  ctx.assert_dispatch_success(g, {"report"});
  const std::string univ_out = g.out.str();
  test::expect_contains(univ_out, "Terraformer");
  test::expect_contains(univ_out, "LandedCan");
  test::expect_contains(univ_out, "L3,4");
  test::expect_contains(univ_out, "INACTIVE(50)");
  test::expect_true(!univ_out.contains("EnemyShip"));

  // Subordinate governor 2 skips governor 3's ship
  ctx.em.mutate_race(1, [](Race& r) { r.appoint_governor(2); });
  g.out.str("");
  g.set_governor(2);
  ctx.assert_dispatch_success(g, {"report", std::format("#{}", other_gov_id)});
  test::expect_true(!g.out.str().contains("OtherGovShip"));
  g.set_governor(1);

  // Weapons and factories on Terra, Plow, and unconfigured factories
  g.out.str("");
  ctx.assert_dispatch_success(g, {"weapons", std::format("#{}", terra_id),
                                  std::format("#{}", plow_id)});
  test::expect_contains(g.out.str(), "Standard");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"factories", std::format("#{}", fac1_id),
                                  std::format("#{}", fac2_id)});
  test::expect_contains(g.out.str(), "(No ship type specified yet)");

  // Ship scope: destroyed ship resets scope; scoped to #1 reports #1 + #10
  const auto doomed_ship = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                               .owned_by(1, 1)
                               .in_star_orbit(1)
                               .build();
  g.set_scope_ship(doomed_ship);
  ctx.em.mutate_ship(doomed_ship, [&](Ship& s) { ctx.em.destroy_ship(s); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"report"});
  test::expect_contains(g.out.str(), "no longer exists; scope reset");

  g.out.str("");
  g.set_scope_ship(1);
  ctx.assert_dispatch_success(g, {"report"});
  test::expect_contains(g.out.str(), "Hermes");
  test::expect_contains(g.out.str(), "DockedGreen");

  // JSON mode output + Factory hull vs blueprint stock/factories isolation
  const auto carrier_fac_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                                  .owned_by(1)
                                  .named("CarrierPlant")
                                  .landed_on(1, 1, {2, 2})
                                  .with_build_type(ShipType::STYPE_CARRIER)
                                  .with_on(true)
                                  .build();
  const auto carrier_ref =
      ShipFactory::create_from_template(ShipType::STYPE_CARRIER, 1);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"stock", std::format("#{}", carrier_fac_id)});
  test::expect_contains(g.out.str(), "0:0");
  test::expect_not_contains(g.out.str(), "0:200");

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"factories", std::format("#{}", carrier_fac_id)});
  test::expect_contains(g.out.str(), std::format("{}", carrier_ref->size()));
  test::expect_contains(g.out.str(), "200");

  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(
      g, {"report", "#1", std::format("#{}", carrier_fac_id)});
  const std::string json_out = g.out.str();
  test::expect_contains(json_out, R"("type":"ship")");
  test::expect_contains(json_out, R"("name":"Hermes")");
  test::expect_contains(json_out, R"("max_hangar":0)");
  test::expect_contains(json_out, R"("max_hangar":200)");
  test::expect_contains(json_out, R"("max_crew":30)");
  g.set_ui_mode(UiMode::ASCII);

  // Command-specific diagnostic prefixes (not hardcoded "rst:")
  ctx.assert_dispatch_rejected(g, {"report", "#9999"});
  test::expect_contains(g.out.str(), "report: no such ship #9999");
  ctx.assert_dispatch_rejected(g, {"stock", "#bad"});
  test::expect_contains(g.out.str(), "stock: invalid ship argument #bad");
  ctx.assert_dispatch_rejected(g, {"factories", "#9999"});
  test::expect_contains(g.out.str(), "factories: no such ship #9999");

  // Foreign ship explicit ID is rejected identically to non-existent ship for
  // mortals (no existence oracle), while visible to Deity; and mortal's own
  // ship at an unexplored star/planet is still reported.
  const auto enemy_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                            .owned_by(2)
                            .named("SecretRival")
                            .in_star_orbit(1)
                            .build();
  g.set_scope_univ();
  ctx.assert_dispatch_rejected(g, {"report", std::format("#{}", enemy_id)});
  test::expect_contains(g.out.str(),
                        std::format("report: no such ship #{}", enemy_id));
  g.set_god(true);
  ctx.assert_dispatch_success(g, {"report", std::format("#{}", enemy_id)});
  test::expect_contains(g.out.str(), "SecretRival");
  g.set_god(false);

  ctx.create_star("Unexplored", 2).with_planet_name(1, "Mystery").build();
  ctx.create_planet(2, PlanetType::MARS, {5, 5}, 1).build();
  TestShipBuilder(ctx.em, ShipType::STYPE_POD)
      .owned_by(1, 1)
      .named("UnexploredPod")
      .with_crew(0, 0)
      .landed_on(2, 1, {1, 1})
      .build();
  g.out.str("");
  ctx.assert_dispatch_success(g, {"report"});
  test::expect_contains(g.out.str(), "UnexploredPod");
}

}  // namespace

int main() {
  test_rst_dispatch();
  test_rst_filters_scopes_and_json();

  std::println(std::cout, "All rst tests passed!");
  return 0;
}
