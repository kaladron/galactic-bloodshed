// SPDX-License-Identifier: Apache-2.0

/// \file explore_test.cc
/// \brief Unit tests for explore command

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

shipnum_t setup_test_world(TestContext& ctx) {
  TestWorldBuilder(ctx)
      .add_race("Explorers", 60.0, false, player_t{1})
      .add_race("Aliens", 50.0, false, player_t{2});

  ctx.em.mutate_universe([](Universe& univ) { univ.set_AP(player_t{1}, 50); });

  // Star 1 (explored): Planet 1 (explored, inhabited, autorep, enslaved, toxic,
  // alien owner) and Planet 2 (unexplored)
  ctx.create_star("Sol", starnum_t{1})
      .with_position(UniverseCoordinates{0.0, 0.0})
      .with_stability(45)
      .with_explored(player_t{1})
      .with_ap(player_t{1}, 20)
      .with_planet_names({"Earth", "Mars"})
      .build();

  ctx.create_planet(starnum_t{1}, PlanetType::EARTH, Coordinates{10, 10},
                    planetnum_t{1})
      .named("Earth")
      .with_explored(player_t{1}, true)
      .with_enslaved_to(player_t{2})
      .with_toxicity(80)
      .with_colony(player_t{1}, 1000, Coordinates{0, 0})
      .with_sector(Coordinates{1, 0}, SectorType::SEC_LAND, 100, 100, 100,
                   player_t{2}, 500)
      .build();

  ctx.em.mutate_planet(starnum_t{1}, planetnum_t{1}, [&](Planet& earth) {
    earth.ensure_colony(player_t{1}).set_autorep(1);
    earth.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  ctx.create_planet(starnum_t{1}, PlanetType::MARS, Coordinates{10, 10},
                    planetnum_t{2})
      .named("Mars")
      .with_explored(player_t{1}, false)
      .build();

  ctx.em.mutate_planet(starnum_t{1}, planetnum_t{2}, [](Planet& mars) {
    mars.admin_override_colony_demographics(2, {.numsectsowned = 0});
  });

  // Star 2 (unexplored)
  ctx.create_star("Centauri", starnum_t{2})
      .with_position(UniverseCoordinates{500.0, 500.0})
      .with_stability(20)
      .build();

  return TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
      .owned_by(player_t{1}, governor_t{1})
      .in_star_orbit(starnum_t{1})
      .build();
}

void test_explore_dispatch() {
  TestContext ctx;
  const auto ship_id = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_univ();

  // 1. Happy path: explore without arguments (all explored stars, high tech)
  ctx.assert_dispatch_success(g, {"explore"});
  std::string output = g.out.str();
  test::expect_contains(output, "Exploration Report");
  test::expect_contains(output, "Sol (45)[20]");
  test::expect_contains(output, "Earth");
  test::expect_contains(output, "Ex Rep Inhab SLAVED 2 TOXIC");
  test::expect_contains(output, "Mars");
  test::expect_contains(output, "No Data");
  test::expect_false(output.contains("Centauri"));
  std::println(std::cout, "    ✓ explore global census succeeded");

  // 2. Low tech: stability hidden as (/?/?) for mortals, visible with
  // unexplored stars for Deity
  ctx.em.mutate_race(player_t{1}, [](Race& race) { race.set_tech(10.0); });
  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_univ();
  ctx.assert_dispatch_success(g, {"explore", "/Sol"});
  output = g.out.str();
  test::expect_contains(output, "Sol (/?/?)[20]");
  test::expect_contains(output, "Earth");
  g.set_god(true);
  ctx.assert_dispatch_success(g, {"explore"});
  test::expect_contains(g.out.str(), "Centauri (20)");
  g.set_god(false);
  std::println(std::cout, "    ✓ explore /Sol low-tech stability succeeded");

  // 3. JSON mode rendering
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"explore", "/Sol"});
  output = g.out.str();
  test::expect_contains(output, R"("type":"star")");
  test::expect_contains(output, R"("name":"Sol")");
  test::expect_contains(output, R"("type":"planet")");
  test::expect_contains(output, R"("name":"Earth")");
  g.set_ui_mode(UiMode::ASCII);
  std::println(std::cout, "    ✓ explore JSON mode succeeded");

  // 4. Bad scope rejection (non-existent star, universe scope '/', ship '#1')
  ctx.assert_dispatch_rejected(g, {"explore", "/NonExistentStar"});
  test::expect_true(g.out.str().contains("bad scope") ||
                    g.out.str().contains("No such star"));

  ctx.assert_dispatch_rejected(g, {"explore", "/"});
  test::expect_contains(g.out.str(), "Bad scope '/'");

  ctx.assert_dispatch_rejected(g, {"explore", std::format("#{}", ship_id)});
  test::expect_contains(g.out.str(), std::format("Bad scope '#{}'", ship_id));

  ctx.assert_dispatch_rejected(g, {"explore", "/Sol", "extra"});
  test::expect_contains(g.out.str(), "Syntax: explore [<where>]");
  std::println(std::cout, "    ✓ explore rejected invalid scopes");
}

}  // namespace

int main() {
  test_explore_dispatch();

  std::println(std::cout, "All explore tests passed!");
  return 0;
}
