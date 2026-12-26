// SPDX-License-Identifier: Apache-2.0

/// \file production_test.cc
/// \brief Test production command functionality and reporting via
/// CommandDescriptor.

import gb.entities;
import gb.services;
import test;
import commands;
import std;

namespace {

constexpr player_t p1 = 2;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder(ctx).add_race("Federation", 100.0, false, p1);
  ctx.with_populated_planet(1, 1, p1, 1000);

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(p1);
    s.mark_inhabited_by(p1);
  });
  ctx.em.mutate_star(3, [](Star& s) { s.mark_explored_by(p1); });

  ctx.em.mutate_planet(1, 1, [](Planet& planet) {
    planet.admin_override_colony_demographics(p1, {.numsectsowned = 10});
    auto& col = planet.ensure_colony(p1);
    col.set_explored(true);
    col.set_last_production(TurnProduction{
        .commodities =
            {.resources = 100, .destruct = 20, .fuel = 50, .crystals = 5},
        .estimated_capacity = 175.0,
    });
  });

  TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
      .owned_by(p1)
      .in_deep_space()
      .build();
}

void test_production_dispatch() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, p1, governor_t{1});
  ctx.setup_game_obj(g, p1, 1);

  // 1. Production report for all stars (no args)
  ctx.assert_dispatch_success(g, "production");
  test::expect_contains(g.out.str(), "Production Report");
  test::expect_contains(g.out.str(), "Sol/Eart");

  // 2. Planet-scoped argument filters to only that planet
  ctx.with_populated_planet(1, 2, p1, 500);
  ctx.em.mutate_planet(1, 2,
                       [](Planet& planet) { planet.mark_explored_by(p1); });
  g.out.str("");
  ctx.assert_dispatch_success(g, "production /Sol/Earth");
  test::expect_contains(g.out.str(), "Sol/Eart");
  test::expect_false(g.out.str().contains("Sol/Mars"));

  // Star-scoped argument includes all colonies under that star
  g.out.str("");
  ctx.assert_dispatch_success(g, "production /Sol");
  test::expect_contains(g.out.str(), "Sol/Eart");

  // Non-controlling governor filters out colonies
  ctx.em.mutate_race(p1, [](Race& r) { r.appoint_governor(2); });
  g.set_governor(governor_t{2});
  g.out.str("");
  ctx.assert_dispatch_success(g, "production /Sol");
  test::expect_false(g.out.str().contains("Sol/Eart"));
  g.set_governor(governor_t{1});

  // 3. Bad location warnings (no duplicate PlaceError text) and ship places
  g.out.str("");
  ctx.assert_dispatch_success(g, "production /InvalidStar / #1");
  test::expect_contains(g.out.str(), "Bad location `/InvalidStar`.");
  test::expect_contains(g.out.str(), "Bad location `/`.");
  test::expect_contains(g.out.str(), "Bad location `#1`.");
  test::expect_false(g.out.str().contains("No such star"));

  // Regression for libc++ 22 __container_inserter_buffer 256-byte overflow on
  // std::format_to(std::back_inserter(out), ...).
  for (const std::size_t len : {256uz, 512uz}) {
    const std::string long_loc(len, 'A');
    g.out.str("");
    ctx.assert_dispatch_success(g, std::format("production {}", long_loc));
    test::expect_contains(g.out.str(),
                          std::format("Bad location `{}`.", long_loc));
  }

  // 4. Unexplored star handling (all stars and specific planet via god)
  ctx.em.mutate_star(3, [](Star& s) { s.clear_explored_by(p1); });
  g.out.str("");
  ctx.assert_dispatch_success(g, "production");
  g.set_god(true);
  g.out.str("");
  ctx.assert_dispatch_success(g, "production /Antares/Antares-Prime");
  g.set_god(false);

  // 5. UiMode::JSON output (including bad_locations error stanzas)
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "production /Sol/Earth /InvalidStar");
  test::expect_contains(g.out.str(), R"("type":"error")");
  test::expect_contains(g.out.str(), R"("code":"bad_location")");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("name":"Earth")");
  test::expect_contains(g.out.str(), R"("resources":100)");

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_production_dispatch();

  std::println(std::cout, "✓ production_test passed!");
  return 0;
}
