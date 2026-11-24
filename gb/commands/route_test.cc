// SPDX-License-Identifier: Apache-2.0

/// \file route_test.cc
/// \brief Unit tests for route command

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

TestRaces setup_test_world(TestContext& ctx) {
  return ctx.with_races();
}

void test_route_persistence() {
  TestContext ctx;
  const auto races = setup_test_world(ctx);

  // Test: Set route destination
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.configure_route(races.empire, 1,
                      {
                          .active = true,
                          .destination = PlanetTarget{2, 1},
                          .load = {.fuel = true, .resources = true},
                          .unload = {.destruct = true},
                          .landing_coords = {5, 5},
                      });
  });
  ctx.em.clear_cache();

  // Verify: Route was saved
  {
    const auto* saved = ctx.em.peek_planet(1, 1);
    test::expect_ne(saved, nullptr);
    const auto rt = saved->colony(races.empire).find_route(1);
    test::expect_true(rt.has_value());
    if (rt) {
      test::expect_true(rt->active());
      test::expect_eq(rt->destination(),
                      std::optional<PlanetTarget>{PlanetTarget{2, 1}});
      test::expect_eq(rt->landing_coords(), Coordinates(5, 5));
      test::expect_true(rt->load().fuel);
      test::expect_true(rt->load().resources);
      test::expect_false(rt->load().destruct);
      test::expect_true(rt->unload().destruct);
    }
    std::println(std::cout, "✓ Route destination saved correctly");
  }

  // Test: Deactivate route
  ctx.em.mutate_planet(1, 1,
                       [&](Planet& p) { p.deactivate_route(races.empire, 1); });
  ctx.em.clear_cache();

  // Verify: Route deactivated
  {
    const auto* saved = ctx.em.peek_planet(1, 1);
    test::expect_ne(saved, nullptr);
    const auto rt = saved->colony(races.empire).find_route(1);
    test::expect_true(rt.has_value());
    if (rt) {
      test::expect_false(rt->active());
    }
    std::println(std::cout, "✓ Route deactivation saved correctly");
  }

  // Test: Multiple routes
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    for (int r = 1; r <= MAX_ROUTES; ++r) {
      p.configure_route(races.empire, r,
                        {
                            .active = true,
                            .destination = PlanetTarget{2, 1},
                            .load = {.fuel = true},
                        });
    }
  });
  ctx.em.clear_cache();

  // Verify: All routes saved
  {
    const auto* saved = ctx.em.peek_planet(1, 1);
    test::expect_ne(saved, nullptr);
    for (int r = 1; r <= MAX_ROUTES; ++r) {
      const auto rt = saved->colony(races.empire).find_route(r);
      test::expect_true(rt.has_value());
      if (rt) {
        test::expect_true(rt->active());
        test::expect_true(rt->load().fuel);
      }
    }
    std::println(std::cout, "✓ Multiple routes saved correctly");
  }
}

void test_route_command_dispatch() {
  TestContext ctx;
  const auto races = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);

  // 1. Scope rejection at UNIV scope
  g.set_scope_univ();
  ctx.assert_dispatch_rejected(g, {"route"});
  test::expect_contains(g.out.str(), "Invalid scope for this command");

  // 2. Command dispatch happy paths at PLAN scope
  g.set_scope_planet(1, 1);

  // Viewing all routes when none are active emits Done without a table
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route"});
  test::expect_eq(g.out.str(), std::string_view{"Done.\n"});

  // Activate route 1
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1", "activate"});
  {
    const auto rt1 =
        ctx.em.peek_planet(1, 1)->colony(races.empire).find_route(1);
    test::expect_true(rt1.has_value());
    if (rt1) {
      test::expect_true(rt1->active());
    }
  }

  // Viewing an active route before a destination is configured displays ???/???
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route"});
  test::expect_contains(g.out.str(), R"(???/???)");

  // Set destination
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1", "/Vega/Vega Prime"});
  test::expect_contains(g.out.str(), "Set");

  // Set land coords
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1", "land", "3,3"});
  test::expect_contains(g.out.str(), "Set");

  // Set load commodities
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1", "load", "fr"});
  test::expect_contains(g.out.str(), "Set");

  // View routes
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route"});
  test::expect_contains(g.out.str(), "Done");

  // 3. Domain error: Bad route number (below 1, above MAX_ROUTES, non-numeric)
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "0"});
  test::expect_contains(g.out.str(), "Bad route number");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "99"});
  test::expect_contains(g.out.str(), "Bad route number");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "abc"});
  test::expect_contains(g.out.str(), "Bad route number");

  // 4. Domain error: Bad coordinates (unparseable and out-of-bounds)
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "1", "land", "invalid"});
  test::expect_contains(g.out.str(), "Bad sector coordinates");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "1", "land", "99,99"});
  test::expect_contains(g.out.str(), "Bad sector coordinates");

  // 5. Unload commodities and single route inspection
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1", "unload", "fdx"});
  test::expect_contains(g.out.str(), "Set");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1", "load", "fdrx"});
  test::expect_contains(g.out.str(), "Set");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1"});
  test::expect_contains(g.out.str(), "load: fdrx");
  test::expect_contains(g.out.str(), "unload: fdx");
  test::expect_contains(g.out.str(), "Done");

  // Inspecting an inactive route prints Done without route details
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "2"});
  test::expect_eq(g.out.str(), std::string_view{"Done.\n"});

  // 6. Deactivate route and verify
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1", "deactivate"});
  test::expect_contains(g.out.str(), "Set");
  {
    const auto rt1 =
        ctx.em.peek_planet(1, 1)->colony(races.empire).find_route(1);
    test::expect_true(rt1.has_value());
    if (rt1) {
      test::expect_false(rt1->active());
    }
  }

  // Inactive configured route is not displayed
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route"});
  test::expect_eq(g.out.str(), std::string_view{"Done.\n"});

  // Multiple active routes with single-route filter (exercises non-matching
  // route branch); deactivating an otherwise unconfigured route prunes it
  ctx.assert_dispatch_success(g, {"route", "1", "activate"});
  ctx.assert_dispatch_success(g, {"route", "2", "activate"});
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1"});
  test::expect_contains(g.out.str(), "Done");
  ctx.assert_dispatch_success(g, {"route", "1", "deactivate"});
  ctx.assert_dispatch_success(g, {"route", "2", "deactivate"});
  test::expect_false(
      ctx.em.peek_planet(1, 1)->colony(races.empire).has_route(2));

  // Deactivating a non-existent route slot is a non-inserting no-op
  ctx.assert_dispatch_success(g, {"route", "3", "deactivate"});
  test::expect_false(
      ctx.em.peek_planet(1, 1)->colony(races.empire).has_route(3));

  // 7. Destination validation errors, unknown 4-arg subcommand, and >4 args
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "1", "/NoSuchStar"});
  test::expect_contains(g.out.str(), "Illegal destination");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "1", "/Vega"});
  test::expect_contains(g.out.str(), "You have to designate a planet");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "1", "bogus", "fr"});
  test::expect_contains(g.out.str(), "What are you trying to do?");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "1", "load", "f", "r"});
  test::expect_contains(g.out.str(), "What are you trying to do?");

  // 8. Unexplored planet route view & deactivate safety (no null optional
  // dereference and zero Colony map insertion on Mars)
  g.set_scope_planet(1, 2);
  test::expect_false(ctx.em.peek_planet(1, 2)->has_colony(races.empire));
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route"});
  test::expect_eq(g.out.str(),
                  std::string_view{"You have not explored Mars yet.\n"});
  test::expect_false(ctx.em.peek_planet(1, 2)->has_colony(races.empire));

  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1", "deactivate"});
  test::expect_false(ctx.em.peek_planet(1, 2)->has_colony(races.empire));

  // 9. Fog-of-war exploration checks prevent unexplored star/planet probing,
  // while Deity retains omniscient targeting
  g.set_scope_planet(1, 1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "1", "/Antares/Antares Prime"});
  const std::string unexp_real = g.out.str();
  test::expect_contains(unexp_real, "You have not explored Antares yet.");
  test::expect_contains(unexp_real, "Illegal destination");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "1", "/Antares/NoSuchPlanet"});
  test::expect_eq(g.out.str(), unexp_real);

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"route", "1", "/Sol/Mars"});
  test::expect_contains(g.out.str(), "You have not explored Mars yet.");
  test::expect_contains(g.out.str(), "Illegal destination");

  ctx.setup_game_obj(g, races.deity, 1);
  g.set_scope_planet(1, 1);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "1", "/Antares/Antares Prime"});
  {
    const auto god_rt =
        ctx.em.peek_planet(1, 1)->colony(races.deity).find_route(1);
    test::expect_true(god_rt.has_value());
    if (god_rt) {
      test::expect_eq(god_rt->destination(),
                      std::optional<PlanetTarget>{PlanetTarget{3, 1}});
    }
  }
}

void test_route_json_mode() {
  TestContext ctx;
  const auto races = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_planet(1, 1);
  g.set_ui_mode(UiMode::JSON);

  g.out.str("");
  ctx.assert_dispatch_success(g, {"route"});
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("routes":[])");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "2", "activate"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("message":"Set.\n")");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("route_number":2)");
  test::expect_contains(g.out.str(), R"("active":true)");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "2", "/Vega/Vega Prime"});
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("destination":{"star":2,"planet":1})");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "2", "land", "2,4"});
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "2", "load", "fr"});
  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "2", "unload", "d"});

  g.out.str("");
  ctx.assert_dispatch_success(g, {"route", "2"});
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("landing_coords":{"x":2,"y":4})");
  test::expect_contains(g.out.str(), R"("fuel":true)");
  test::expect_contains(g.out.str(), R"("resources":true)");
  test::expect_contains(g.out.str(), R"("destruct":true)");
  test::expect_contains(g.out.str(), R"("dest_star_name":"Vega")");
  test::expect_contains(g.out.str(), R"("dest_planet_name":"Vega Prime")");

  // Subordinate governor without star control can view routes, but cannot
  // mutate routes
  g.set_ui_mode(GB::presentation::UiMode::ASCII);
  ctx.em.mutate_race(races.empire, [](Race& r) { r.appoint_governor(2); });
  ctx.setup_game_obj(g, races.empire, 2);
  g.set_scope_planet(1, 1);
  ctx.assert_dispatch_success(g, {"route", "2"});
  ctx.assert_dispatch_rejected(g, {"route", "2", "deactivate"});
  test::expect_contains(g.out.str(), "not authorized");
}

}  // namespace

int main() {
  test_route_persistence();
  test_route_command_dispatch();
  test_route_json_mode();

  std::println(std::cout, "All route tests passed!");
  return 0;
}
