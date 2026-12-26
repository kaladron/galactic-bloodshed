// SPDX-License-Identifier: Apache-2.0

/// \file distance_test.cc
/// \brief Unit tests for distance command

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

struct DistanceShips {
  player_t owner;
  shipnum_t ship1;
  shipnum_t ship2;
  shipnum_t ship3;
};

DistanceShips setup_distance_ships(TestContext& ctx) {
  const auto races = ctx.with_races();

  // Set Earth to (60, 80) system coordinates for standard 3-4-5 Pythagorean
  // tests
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.set_system_coordinates(SystemCoordinates{60.0, 80.0});
  });

  // Ship 1: Imperium at (0, 0)
  const auto s1 = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                      .owned_by(races.empire, 1)
                      .in_star_orbit(1, UniverseCoordinates{0.0, 0.0})
                      .build();

  // Ship 2: Imperium at (30, 40) -> distance to ship 1 should be 50
  const auto s2 = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                      .owned_by(races.empire, 1)
                      .in_star_orbit(1, UniverseCoordinates{30.0, 40.0})
                      .build();

  // Ship 3: Newcomers (enemy)
  const auto s3 = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                      .owned_by(races.newcomer, 1)
                      .in_star_orbit(1, UniverseCoordinates{100.0, 100.0})
                      .build();

  return {races.empire, s1, s2, s3};
}

void test_distance_dispatch() {
  TestContext ctx;
  const auto [owner, ship1, ship2, ship3] = setup_distance_ships(ctx);
  const std::string s1_arg = std::format("#{}", ship1);
  const std::string s2_arg = std::format("#{}", ship2);
  const std::string s3_arg = std::format("#{}", ship3);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, owner, governor_t{1});
  ctx.setup_game_obj(g, owner, 1);
  g.set_scope_univ();

  // 1. Min args check: rejected when fewer than 3 args
  ctx.assert_dispatch_rejected(g, "distance");
  test::expect_contains(g.out.str(), "Syntax: distance <from> <to>");
  std::println(std::cout,
               "    ✓ distance rejected with insufficient arguments");

  // 2. Happy path: distance between two stars (0,0) and (300,400) -> 500
  g.out.str("");
  ctx.assert_dispatch_success(g, "distance /Sol /Vega");
  test::expect_contains(g.out.str(), "Distance = 500");
  std::println(std::cout, "    ✓ distance between stars calculated accurately");

  // 3. Happy path: alias dist
  g.out.str("");
  ctx.assert_dispatch_success(g, "dist /Sol /Vega");
  test::expect_contains(g.out.str(), "Distance = 500");
  std::println(std::cout, "    ✓ dist alias succeeded");

  // 4. Happy path: distance between two ships (0,0) and (30,40) -> 50
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("distance {} {}", s1_arg, s2_arg));
  test::expect_contains(g.out.str(), "Distance = 50");
  std::println(std::cout, "    ✓ distance between ships calculated accurately");

  // 5. Happy path: distance from planet to its host star (60,80) to (0,0) ->
  // 100
  g.out.str("");
  ctx.assert_dispatch_success(g, "distance /Sol/Earth /Sol");
  test::expect_contains(g.out.str(), "Distance = 100");
  std::println(std::cout,
               "    ✓ distance from planet to host star calculated accurately");

  // 6. Happy path: distance from planet to ship (60,80) to (0,0) -> 100
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("distance /Sol/Earth {}", s1_arg));
  test::expect_contains(g.out.str(), "Distance = 100");
  std::println(std::cout,
               "    ✓ distance from planet to ship calculated accurately");

  // 7. Happy path: distance from planet to another star (60,80) to (300,400) ->
  // 400
  g.out.str("");
  ctx.assert_dispatch_success(g, "distance /Sol/Earth /Vega");
  test::expect_contains(g.out.str(), "Distance = 400");
  std::println(
      std::cout,
      "    ✓ cross-system distance from planet to star calculated accurately");

  // 8. Happy path: distance from ship to planet (30,40) to (60,80) -> 50
  g.out.str("");
  ctx.assert_dispatch_success(g, std::format("distance {} /Sol/Earth", s2_arg));
  test::expect_contains(g.out.str(), "Distance = 50");
  std::println(std::cout,
               "    ✓ distance from ship to planet calculated accurately");

  // 9. Domain error: Foreign ship probe rejected when foreign ship is <to>
  g.out.str("");
  ctx.assert_dispatch_rejected(g,
                               std::format("distance {} {}", s1_arg, s3_arg));
  test::expect_contains(g.out.str(), "Nice try");
  std::println(
      std::cout,
      "    ✓ distance rejected query when foreign ship is destination");

  // 10. Domain error: Foreign ship probe rejected when foreign ship is <from>
  g.out.str("");
  ctx.assert_dispatch_rejected(g,
                               std::format("distance {} {}", s3_arg, s1_arg));
  test::expect_contains(g.out.str(), "Nice try");
  std::println(std::cout,
               "    ✓ distance rejected query when foreign ship is origin");

  // 11. Domain error: Bad origin scope
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "distance /NonExistentStar /Sol");
  test::expect_true(g.out.str().contains("Bad scope") ||
                    g.out.str().contains("No such star"));
  std::println(std::cout, "    ✓ distance rejected invalid origin scope");

  // 12. Domain error: Bad destination scope
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "distance /Sol /NonExistentStar");
  test::expect_true(g.out.str().contains("Bad scope") ||
                    g.out.str().contains("No such star"));
  std::println(std::cout, "    ✓ distance rejected invalid destination scope");

  // 13. Happy path: Cross-quadrant negative coordinates (300,400) to
  // (-300,-400) -> 1000 (even when Antares is unexplored, while unexplored
  // planets do not leak coordinates or planet names to mortals)
  g.out.str("");
  ctx.assert_dispatch_success(g, "distance /Vega /Antares");
  test::expect_contains(g.out.str(), "Distance = 1000");
  ctx.assert_dispatch_rejected(g, "distance /Vega /Antares/GuessPlanetName");
  test::expect_contains(g.out.str(), "You have not explored Antares yet.");
  g.set_god(true);
  ctx.assert_dispatch_success(g, std::format("distance {} {}", s1_arg, s3_arg));
  g.set_god(false);
  std::println(
      std::cout,
      "    ✓ cross-quadrant negative coordinates calculated accurately");

  // 14. Domain error: Universe root scope has no spatial coordinates
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "distance / /Sol");
  test::expect_contains(g.out.str(), "Scope has no spatial coordinates.");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "distance /Sol /");
  test::expect_contains(g.out.str(), "Scope has no spatial coordinates.");

  // 15. Domain error: Extra trailing arguments and deleted current ship scope
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "distance /Sol /Vega extra");
  test::expect_contains(g.out.str(), "Syntax: distance <from> <to>");

  const auto doomed_ship = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                               .owned_by(owner, 1)
                               .in_deep_space()
                               .build();
  g.set_scope_ship(doomed_ship);
  ctx.em.mutate_ship(doomed_ship, [&](Ship& s) { ctx.em.destroy_ship(s); });
  const auto dot_res = Place::resolve_visible(ctx.em, g.scope_context(), ".");
  test::expect_false(dot_res.has_value());
  test::expect_eq(dot_res.error().kind, PlaceErrorKind::ShipNotFound);
  const auto up_res = Place::resolve_visible(ctx.em, g.scope_context(), "..");
  test::expect_false(up_res.has_value());
  test::expect_eq(up_res.error().kind, PlaceErrorKind::ShipNotFound);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "distance . /Sol");
  test::expect_contains(
      g.out.str(),
      std::format("Ship #{} no longer exists; scope reset", doomed_ship));

  // 16. UiMode::JSON output
  g.set_scope_univ();
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "distance /Sol /Vega");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"(Distance = 500)");
}

void test_distance_matrix() {
  TestContext ctx;
  const auto ships = setup_distance_ships(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, ships.owner, governor_t{1});
  ctx.setup_game_obj(g, ships.owner, 1);
  g.set_scope_univ();

  TestCommandMatrix(ctx, "distance")
      .with_valid_command("distance /Sol /Vega")
      .with_invalid_command("distance /NonExistentStar /Sol")
      .with_expected_star_ap(0)
      .run_matrix(g);
}

}  // namespace

int main() {
  test_distance_matrix();
  test_distance_dispatch();

  std::println(std::cout, "All distance tests passed!");
  return 0;
}
