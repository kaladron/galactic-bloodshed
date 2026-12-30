// SPDX-License-Identifier: Apache-2.0

/// \file make_test.cc
/// \brief Unit tests for the make command (factory blueprint configuration and
/// specification inspection).

import dallib;
import gb.entities;
import gb.presentation;
import gb.services;
import test;
import commands;
import std;

namespace {

void test_make_command_matrix() {
  TestContext ctx;
  const auto races = ctx.with_races();

  shipnum_t factory_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                             .owned_by(races.empire, 1)
                             .named("Factory")
                             .in_star_orbit(1)
                             .with_fuel(100.0)
                             .with_resource(1000)
                             .with_crew(50, 0)
                             .with_on(false)
                             .with_size(100)
                             .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);

  TestCommandMatrix(ctx, GB::commands::make_cmd)
      .with_invalid_scopes(
          {Place::universe(), Place::star(1), Place::planet(PlanetId{1, 1})})
      .with_valid_command("make f")
      .with_invalid_command("make z")
      .run_matrix(g);

  std::println(std::cout, "✓ make command matrix tests passed");
}

void test_make_designations_and_errors() {
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_tech(100.0);
    r.set_pods(false);
    r.set_discoveries({
        .hyperdrive = true,
        .laser = true,
        .cew = true,
        .cloak = true,
        .crystal = true,
    });
  });

  shipnum_t factory_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                             .owned_by(races.empire, 1)
                             .named("Factory")
                             .in_star_orbit(1)
                             .with_fuel(100.0)
                             .with_resource(1000)
                             .with_crew(50, 0)
                             .with_on(false)
                             .with_size(100)
                             .build();

  shipnum_t non_factory_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .with_crew(10, 0)
                                 .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // 1. Non-factory ship rejected
  g.set_scope_ship(non_factory_id);
  ctx.assert_dispatch_rejected(g, "make f");
  test::expect_contains(g.out.str(), "That is not a factory.");

  // 2. Make with 0 args before build_type is set, or > 2 args
  g.set_scope_ship(factory_id);
  ctx.assert_dispatch_rejected(g, "make");
  test::expect_contains(g.out.str(), "No ship type specified.");
  ctx.assert_dispatch_rejected(g, "make f extra");
  test::expect_contains(g.out.str(), "Syntax: make [<shiptype>]");

  // 3. Illegal ship letter
  ctx.assert_dispatch_rejected(g, "make z");
  test::expect_contains(g.out.str(), "Illegal ship letter.");

  // 4. Pod without pod technology vs with pod technology (MC/DC)
  ctx.assert_dispatch_rejected(g, "make p");
  test::expect_contains(g.out.str(), "Illegal ship letter.");

  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_pods(true); });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);
  ctx.assert_dispatch_rejected(g, "make p");
  test::expect_contains(g.out.str(),
                        "This kind of ship does not require a factory");
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_pods(false); });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);

  // 5. Non-factory-built ship (probe ':')
  ctx.assert_dispatch_rejected(g, "make :");
  test::expect_contains(g.out.str(),
                        "This kind of ship does not require a factory");

  // 6. Removed '!' letter and non-player-buildable 'V' rejected for both mortal
  // and Deity, and non-free blueprint cost for Deity
  ctx.assert_dispatch_rejected(g, "make !");
  test::expect_contains(g.out.str(), "Illegal ship letter.");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "make V");
  test::expect_contains(g.out.str(), "Nice try!");

  // Interim Deity-owned factory checks until Step 4.4 adds `no_gods` to `make`
  {
    const auto suppress = ctx.suppress_auto_invariants();
    shipnum_t deity_factory_id =
        TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
            .owned_by(races.deity, 1)
            .named("DeityFactory")
            .in_star_orbit(1)
            .with_crew(50, 0)
            .with_on(false)
            .build();
    GameObj god_g(ctx.em, registry, races.deity, governor_t{1});
    ctx.setup_game_obj(god_g, races.deity, 1);
    god_g.set_scope_ship(deity_factory_id);
    ctx.assert_dispatch_rejected(god_g, "make !");
    test::expect_contains(god_g.out.str(), "Illegal ship letter.");
    god_g.out.str("");
    ctx.assert_dispatch_rejected(god_g, "make V");
    test::expect_contains(god_g.out.str(), "Nice try!");
    ctx.assert_dispatch_success(god_g, "make C");
    test::expect_gt(ctx.em.peek_ship(deity_factory_id)
                        ->as<FactoryShip>()
                        ->blueprint()
                        .build_cost,
                    0);
    ctx.em.mutate_ship(deity_factory_id,
                       [&](Ship& s) { ctx.em.destroy_ship(s); });
  }

  // 7. Designate cruiser ('C') and inspect with 0 args
  ctx.assert_dispatch_success(g, "make C");
  test::expect_contains(g.out.str(), "Factory designated to produce Cruisers.");

  ctx.assert_dispatch_success(g, "make");
  test::expect_contains(g.out.str(),
                        "--- Current Production Specifications ---");
  test::expect_contains(g.out.str(), "Cruiser");

  // 8. Low tech warning on display and designate
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(1.0); });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);
  ctx.assert_dispatch_success(g, "make C");
  test::expect_contains(g.out.str(), "You can't produce this design yet!");
  ctx.assert_dispatch_success(g, "make");
  test::expect_contains(g.out.str(),
                        "Your engineering capability is not advanced enough");

  // Restore tech
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(100.0); });
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(factory_id);

  // 9. Print specs for simple ship (Space Mine '+') without guns/mount/cew
  ctx.assert_dispatch_success(g, "make +");
  ctx.assert_dispatch_success(g, "make");
  test::expect_contains(g.out.str(), "Space Mine");
  test::expect_contains(g.out.str(), "Hangar:");

  // 10. UiMode::JSON verification for make and 0-arg make
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  ctx.assert_dispatch_success(g, "make f");
  test::expect_contains(g.out.str(), R"("type":"message")");
  ctx.assert_dispatch_success(g, "make");
  test::expect_contains(g.out.str(), R"("type":"message")");
  g.set_ui_mode(GB::presentation::UiMode::ASCII);

  // 11. Ground-only blueprint (OTYPE_AFV 'R') is allowed on surface and
  // landable-carrier factories, but rejected inside non-landable carriers
  // (e.g. Habitats), while spaceflight blueprints still work inside Habitats
  ctx.assert_dispatch_success(g, "make R");
  test::expect_contains(g.out.str(), "Factory designated to produce Mechs.");

  const shipnum_t lander_id = TestShipBuilder(ctx.em, ShipType::STYPE_LANDER)
                                  .owned_by(races.empire, 1)
                                  .in_planet_orbit(1, 1)
                                  .with_max_hangar(200)
                                  .build();
  const shipnum_t hab_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                               .owned_by(races.empire, 1)
                               .in_planet_orbit(1, 1)
                               .with_max_hangar(200)
                               .build();
  ctx.em.mutate_ship(factory_id,
                     [&](Ship& f) { f.dock_into_carrier(lander_id); });
  ctx.assert_dispatch_success(g, "make R");
  test::expect_contains(g.out.str(), "Factory designated to produce Mechs.");

  ctx.em.mutate_ship(factory_id, [&](Ship& f) { f.dock_into_carrier(hab_id); });
  ctx.assert_dispatch_success(g, "make f");
  test::expect_contains(g.out.str(),
                        "Factory designated to produce Fighter Groups.");
  ctx.assert_dispatch_rejected(g, "make R");
  test::expect_contains(
      g.out.str(),
      "Ground-only units can only be produced by planetary surface factories.");
  ctx.em.mutate_ship(factory_id, [](Ship& f) { f.enter_star_orbit(1); });

  // 12. Factory already online allows 0-arg inspection but rejects make <type>
  ctx.em.mutate_ship(factory_id, [](Ship& s) { s.power_on(); });
  ctx.assert_dispatch_success(g, "make");
  test::expect_contains(g.out.str(), "Online");
  ctx.assert_dispatch_rejected(g, "make f");
  test::expect_contains(g.out.str(), "This factory is already online.");

  ctx.verify_universe_invariants();
  std::println(std::cout, "✓ make designations and error paths passed");
}

}  // namespace

int main() {
  test_make_command_matrix();
  test_make_designations_and_errors();

  std::println(std::cout, "\n✅ All make tests passed!");
  return 0;
}
