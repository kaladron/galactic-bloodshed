// SPDX-License-Identifier: Apache-2.0

/// \file autoreport_test.cc
/// \brief Unit tests for autoreport command and database persistence.

import dallib;
import gb.entities;
import gb.services;
import test;
import commands;
import std;

namespace {

void test_autoreport_dispatch() {
  std::println(std::cout, "Test: autoreport command dispatch and persistence");

  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // 1. Happy path: toggle autoreport ON at planet scope without args
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_success(g, "autoreport");
  test::expect_contains(g.out.str(), "has been set");

  // Verify persistence in DB
  ctx.em.clear_cache();
  const auto* p_on = ctx.em.peek_planet(1, 1);
  test::expect_ne(p_on, nullptr);
  test::expect_eq(p_on->colony(races.empire).autorep(), TELEG_MAX_AUTO);
  std::println(std::cout, "    ✓ Autoreport toggled ON and persisted");

  // 2. Happy path: toggle autoreport OFF at planet scope without args
  g.out.str("");
  ctx.assert_dispatch_success(g, "autoreport");
  test::expect_contains(g.out.str(), "has been unset");

  ctx.em.clear_cache();
  const auto* p_off = ctx.em.peek_planet(1, 1);
  test::expect_ne(p_off, nullptr);
  test::expect_eq(p_off->colony(races.empire).autorep(), 0);
  std::println(std::cout, "    ✓ Autoreport toggled OFF and persisted");

  // 3. Happy path: toggle autoreport with explicit planet argument from star
  // scope
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_success(g, "autoreport Earth");
  test::expect_contains(g.out.str(), "has been set");

  ctx.em.clear_cache();
  const auto* p_arg = ctx.em.peek_planet(1, 1);
  test::expect_ne(p_arg, nullptr);
  test::expect_eq(p_arg->colony(races.empire).autorep(), TELEG_MAX_AUTO);
  std::println(std::cout,
               "    ✓ Autoreport toggled with explicit planet argument");

  // 4. Star scope without args rejected
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "autoreport");
  test::expect_contains(g.out.str(), "Scope must be a planet.");
  std::println(std::cout, "    ✓ Star scope without planet argument rejected");

  // 5. Explicit argument resolving to non-planet rejected
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "autoreport /Sol");
  test::expect_contains(g.out.str(), "Scope must be a planet.");
  std::println(std::cout, "    ✓ Non-planet target argument rejected");

  // 6. Invalid number of arguments (> 2) rejected
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "autoreport 1 extra_arg");
  test::expect_contains(g.out.str(), "Syntax: autoreport [<planet>]");
  std::println(std::cout, "    ✓ Extra arguments rejected");

  // 7. Regression test: unexplored planet or invalid sub-path from planet scope
  // must be rejected (place.err check when place.level == LEVEL_PLAN)
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.clear_explored_by(races.empire);
    p.ensure_colony(races.empire).set_autorep(0);
  });
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "autoreport Earth");
  test::expect_contains(g.out.str(), "You have not explored Earth yet.");
  test::expect_eq(ctx.em.peek_planet(1, 1)->colony(races.empire).autorep(), 0);
  ctx.em.mutate_planet(1, 1,
                       [&](Planet& p) { p.mark_explored_by(races.empire); });
  std::println(std::cout, "    ✓ Unexplored planet rejected in autoreport");

  // 8. Cross-star governor authorization: governor controlling Sol cannot
  // toggle autoreport on a planet in Vega (controlled by Governor 1)
  ctx.em.mutate_race(
      races.empire, [](Race& r) { r.appoint_governor(2, {.name = "SubGov"}); });
  ctx.em.mutate_star(1, [&](Star& s) { s.set_governor(races.empire, 2); });
  g.set_governor(2);
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "autoreport /Vega/Vega-Prime");
  test::expect_contains(g.out.str(),
                        "You are not authorized to do that in this system.");
  test::expect_eq(ctx.em.peek_planet(2, 1)->colony(races.empire).autorep(), 0);
  // Governor standing in uncontrolled Vega cannot toggle Vega-Prime directly,
  // but CAN target controlled /Sol/Earth explicitly
  g.set_scope_planet(PlanetId{2, 1});
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "autoreport");
  test::expect_contains(g.out.str(),
                        "You are not authorized to do that in this system.");
  ctx.assert_dispatch_success(g, "autoreport /Sol/Earth");
  ctx.assert_dispatch_success(g, "autoreport /Sol/Earth");
  ctx.em.mutate_star(
      1, [&](Star& s) { s.set_governor(races.empire, Race::leader_id); });
  ctx.em.mutate_race(races.empire, [](Race& r) { r.revoke_governor(2); });
  g.set_governor(1);

  // 9. UiMode::JSON output
  g.set_ui_mode(UiMode::JSON);
  g.set_scope_planet(PlanetId{1, 1});
  g.out.str("");
  ctx.assert_dispatch_success(g, "autoreport");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(),
                        R"("message":"Autoreport on Earth has been set.\n")");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("autoreport":true)");

  g.out.str("");
  ctx.assert_dispatch_success(g, "autoreport");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(),
                        R"("message":"Autoreport on Earth has been unset.\n")");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("autoreport":false)");
  g.set_ui_mode(UiMode::ASCII);

  // 10. Command matrix validation (roles, guests, governor, scopes)
  TestCommandMatrix(ctx, "autoreport")
      .with_valid_command("autoreport")
      .with_invalid_command("autoreport 1 extra")
      .run_matrix(g);

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_autoreport_dispatch();
  std::println(std::cout, "\n✅ All autoreport tests passed!");
  return 0;
}
