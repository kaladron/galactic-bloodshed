// SPDX-License-Identifier: Apache-2.0

/// \file center_test.cc
/// \brief Unit tests for center command

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_center_matrix() {
  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_univ();

  TestCommandMatrix(ctx, "center")
      .with_valid_command("center /Sol")
      .with_invalid_command("center /NonexistentStar")
      .with_expected_star_ap(0)
      .run_matrix(g);
}

void test_center_happy_path() {
  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_univ();
  // center requires explored targets for mortal empires
  ctx.em.mutate_star(3, [&](Star& s) { s.mark_explored_by(races.empire); });
  ctx.em.mutate_planet(1, 2,
                       [&](Planet& p) { p.mark_explored_by(races.empire); });

  // 1. Center on Sol at (0, 0)
  ctx.assert_dispatch_success(g, "center /Sol");
  test::expect_eq(g.universe_center(), UniverseCoordinates(0.0, 0.0));

  // 2. Center on Vega at (300, 400)
  ctx.assert_dispatch_success(g, "center /Vega");
  test::expect_eq(g.universe_center(), UniverseCoordinates(300.0, 400.0));

  // 3. Center on Antares at (-300, -400)
  ctx.assert_dispatch_success(g, "center /Antares");
  test::expect_eq(g.universe_center(), UniverseCoordinates(-300.0, -400.0));

  // 4. Planet path centers both universe_center on host star and system_center
  // on the planet, and UiMode::JSON does not emit a duplicate session envelope
  // inside dispatch_command
  const SystemCoordinates earth_coords =
      ctx.em.peek_planet(1, 1)->system_coordinates();
  const SystemCoordinates mars_coords =
      ctx.em.peek_planet(1, 2)->system_coordinates();
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "center /Sol/Earth");
  test::expect_eq(g.universe_center(), UniverseCoordinates(0.0, 0.0));
  test::expect_eq(g.system_center(), earth_coords);
  test::expect_eq(g.out.str(), "");

  // 5. Star target resets system_center back to (0, 0)
  ctx.assert_dispatch_success(g, "center /Sol");
  test::expect_eq(g.universe_center(), UniverseCoordinates(0.0, 0.0));
  test::expect_eq(g.system_center(), SystemCoordinates(0.0, 0.0));

  // 6. Relative planet targeting & "centre" alias inside star scope
  test::expect_eq(GB::commands::find_command_descriptor("centre"),
                  &GB::commands::center_cmd);
  g.set_ui_mode(UiMode::ASCII);
  g.set_scope_star(1);
  ctx.assert_dispatch_success(g, "center Mars");
  test::expect_eq(g.universe_center(), UniverseCoordinates(0.0, 0.0));
  test::expect_eq(g.system_center(), mars_coords);

  ctx.assert_dispatch_success(g, "centre Earth");
  test::expect_eq(g.system_center(), earth_coords);

  ctx.assert_dispatch_success(g, "centre /Sol");
  test::expect_eq(g.system_center(), SystemCoordinates(0.0, 0.0));

  // 7. Bare current-star name inside star and planet scopes
  g.set_scope_star(1);
  ctx.assert_dispatch_success(g, "center /Sol/Earth");
  test::expect_eq(g.system_center(), earth_coords);
  ctx.assert_dispatch_success(g, "center Sol");
  test::expect_eq(g.universe_center(), UniverseCoordinates(0.0, 0.0));
  test::expect_eq(g.system_center(), SystemCoordinates(0.0, 0.0));

  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_success(g, "center Earth");
  test::expect_eq(g.system_center(), earth_coords);
  ctx.assert_dispatch_success(g, "center Sol");
  test::expect_eq(g.universe_center(), UniverseCoordinates(0.0, 0.0));
  test::expect_eq(g.system_center(), SystemCoordinates(0.0, 0.0));

  // 8. No-arg center across all 4 scope levels and '.' / '..' targets
  g.set_scope_planet(PlanetId{1, 1});
  g.set_universe_center({99.0, 99.0});
  g.set_system_center({88.0, 88.0});
  ctx.assert_dispatch_success(g, "center");
  test::expect_eq(g.universe_center(), UniverseCoordinates(0.0, 0.0));
  test::expect_eq(g.system_center(), earth_coords);

  g.set_scope_star(2);
  ctx.assert_dispatch_success(g, "center");
  test::expect_eq(g.universe_center(), UniverseCoordinates(300.0, 400.0));
  test::expect_eq(g.system_center(), SystemCoordinates(0.0, 0.0));

  g.set_scope_univ();
  ctx.assert_dispatch_success(g, "center");
  test::expect_eq(g.universe_center(), UniverseCoordinates(0.0, 0.0));
  test::expect_eq(g.system_center(), SystemCoordinates(0.0, 0.0));

  g.set_scope_ship(races.empire_gov_ship);
  g.set_universe_center({10.0, 20.0});
  g.set_system_center({30.0, 40.0});
  ctx.assert_dispatch_success(g, "center");
  test::expect_eq(g.universe_center(), UniverseCoordinates(0.0, 0.0));
  test::expect_eq(g.system_center(), SystemCoordinates(0.0, 0.0));

  g.set_scope_planet(PlanetId{1, 1});
  g.set_system_center({0.0, 0.0});
  ctx.assert_dispatch_success(g, "center .");
  test::expect_eq(g.system_center(), earth_coords);
  ctx.assert_dispatch_success(g, "center ..");
  test::expect_eq(g.system_center(), SystemCoordinates(0.0, 0.0));
}

void test_center_domain_errors() {
  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_univ();

  // 1. Extra args check (> 2 args)
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "center /Sol extra");
  test::expect_contains(g.out.str(), "Syntax: center [<star|planet>]");

  // 2. Ship scope rejection (Imperium Government Center)
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("center #{}", races.empire_gov_ship));
  test::expect_contains(g.out.str(), "CHEATER!!!");

  // 3. Universe scope rejection
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "center /");
  test::expect_contains(g.out.str(), "center: bad scope.");

  // 4. Non-existent star
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "center /NonexistentStar");
  test::expect_contains(g.out.str(), "center: bad scope.");

  // 5. Bare foreign star name and '..' from star scope are rejected
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "center Vega");
  test::expect_contains(g.out.str(), "center: bad scope.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "center /NonexistentFromStar");
  test::expect_contains(g.out.str(), "center: bad scope.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "center ..");
  test::expect_contains(g.out.str(), "center: bad scope.");

  g.set_scope_planet(PlanetId{1, 1});
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "center Vega");
  test::expect_contains(g.out.str(), "center: bad scope.");

  g.set_scope_ship(races.empire_gov_ship);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "center Sol");
  test::expect_contains(g.out.str(), "center: bad scope.");
}

void test_center_rejects_unexplored_and_foreign_ships() {
  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_univ();

  const UniverseCoordinates sentinel_univ{12.0, 34.0};
  const SystemCoordinates sentinel_sys{56.0, 78.0};
  const auto reset_center = [&] {
    g.set_universe_center(sentinel_univ);
    g.set_system_center(sentinel_sys);
    g.out.str("");
  };

  // Unexplored planet in explored star fails identically to nonexistent planet
  reset_center();
  ctx.assert_dispatch_rejected(g, "center /Sol/Pluto");
  const std::string nonexistent_planet_out = g.out.str();
  test::expect_eq(nonexistent_planet_out, "center: bad scope.\n");

  reset_center();
  ctx.assert_dispatch_rejected(g, "center /Sol/Mars");
  test::expect_eq(g.out.str(), nonexistent_planet_out);
  test::expect_eq(g.universe_center(), sentinel_univ);
  test::expect_eq(g.system_center(), sentinel_sys);

  // Relative unexplored planet from explored star scope is also rejected
  g.set_scope_star(1);
  reset_center();
  ctx.assert_dispatch_rejected(g, "center Mars");
  test::expect_eq(g.out.str(), nonexistent_planet_out);
  test::expect_eq(g.universe_center(), sentinel_univ);
  test::expect_eq(g.system_center(), sentinel_sys);

  // Unexplored star and planet inside it fail identically to nonexistent star
  g.set_scope_univ();
  reset_center();
  ctx.assert_dispatch_rejected(g, "center /NonexistentStar");
  const std::string nonexistent_star_out = g.out.str();
  test::expect_eq(nonexistent_star_out, "center: bad scope.\n");

  for (const std::string_view cmd :
       {"center /Antares", "center /Antares/Antares-Prime",
        "center /Antares/NoSuchPlanet"}) {
    reset_center();
    ctx.assert_dispatch_rejected(g, cmd);
    test::expect_eq(g.out.str(), nonexistent_star_out);
    test::expect_eq(g.universe_center(), sentinel_univ);
    test::expect_eq(g.system_center(), sentinel_sys);
  }

  // Foreign ship returns DontOwnShip (same pattern as missing ship, not
  // CHEATER!!!) and leaves center coordinates untouched
  const shipnum_t foreign_ship =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(races.nomad, 1)
          .in_star_orbit(1)
          .build();
  reset_center();
  ctx.assert_dispatch_rejected(g,
                               std::format("center #{}", foreign_ship.value));
  test::expect_eq(g.out.str(),
                  std::format("You don't own ship #{}.\ncenter: bad scope.\n",
                              foreign_ship.value));
  test::expect_eq(g.universe_center(), sentinel_univ);
  test::expect_eq(g.system_center(), sentinel_sys);

  // Deity still centers on unexplored stars and planets
  GameObj god_g(ctx.em, registry, races.deity, governor_t{1});
  ctx.setup_game_obj(god_g, races.deity, 1);
  god_g.set_scope_univ();
  const UniverseCoordinates antares_coords = ctx.em.peek_star(3)->coordinates();
  const SystemCoordinates antares_prime_coords =
      ctx.em.peek_planet(3, 1)->system_coordinates();
  const SystemCoordinates mars_coords =
      ctx.em.peek_planet(1, 2)->system_coordinates();

  ctx.assert_dispatch_success(god_g, "center /Antares");
  test::expect_eq(god_g.universe_center(), antares_coords);
  test::expect_eq(god_g.system_center(), SystemCoordinates(0.0, 0.0));

  ctx.assert_dispatch_success(god_g, "center /Antares/Antares-Prime");
  test::expect_eq(god_g.universe_center(), antares_coords);
  test::expect_eq(god_g.system_center(), antares_prime_coords);

  ctx.assert_dispatch_success(god_g, "center /Sol/Mars");
  test::expect_eq(god_g.universe_center(), UniverseCoordinates(0.0, 0.0));
  test::expect_eq(god_g.system_center(), mars_coords);
}

}  // namespace

int main() {
  test_center_matrix();
  test_center_happy_path();
  test_center_domain_errors();
  test_center_rejects_unexplored_and_foreign_ships();

  std::println(std::cout, "✓ center_test passed!");
  return 0;
}
