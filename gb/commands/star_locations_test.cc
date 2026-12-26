// SPDX-License-Identifier: Apache-2.0

/// \file star_locations_test.cc
/// \brief Unit tests for stars (star_locations) command

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

player_t setup_test_world(TestContext& ctx) {
  return ctx.with_races().empire;
}

void test_stars_dispatch() {
  TestContext ctx;
  const player_t p = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, p, governor_t{1});
  ctx.setup_game_obj(g, p, 1);
  g.set_scope_univ();
  g.set_universe_center({0.0, 0.0});

  // 1. Happy path: stars without distance argument (lists all stars)
  ctx.assert_dispatch_success(g, "stars");
  std::string output = g.out.str();
  test::expect_contains(output, "Sol");
  test::expect_contains(output, "Vega");
  std::println(std::cout, "    ✓ stars listed all stellar positions");

  // 2. Happy path: stars with radius filter (should only include Sol)
  g.out.str("");
  ctx.assert_dispatch_success(g, "stars 100");
  output = g.out.str();
  test::expect_contains(output, "Sol");
  test::expect_false(output.contains("Vega"));
  std::println(std::cout, "    ✓ stars radius filter matched proximate star");

  // 3. Radius filter matching no stars if player is far away
  g.set_universe_center({10000.0, 10000.0});
  g.out.str("");
  ctx.assert_dispatch_success(g, "stars 10");
  test::expect_contains(g.out.str(),
                        "No stars found within specified distance.");

  // 4. Domain errors: non-numeric, trailing garbage, negative radius, extra arg
  g.set_universe_center({0.0, 0.0});
  for (std::string bad : {"abc", "100abc", "-5"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, std::format("stars {}", bad));
    test::expect_contains(g.out.str(),
                          "Invalid radius: expected a non-negative integer.");
  }

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "stars 100 extra");
  test::expect_contains(g.out.str(), "Syntax: stars [<radius>]");

  // 5. UiMode::JSON output
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "stars 100");
  test::expect_contains(g.out.str(), R"("type":"star")");
  test::expect_contains(g.out.str(), R"("name":"Sol")");
  g.set_ui_mode(UiMode::ASCII);

  // 6. Matrix runner
  TestCommandMatrix(ctx, "stars")
      .with_valid_command("stars")
      .with_invalid_command("stars abc")
      .run_matrix(g);
}

}  // namespace

int main() {
  test_stars_dispatch();

  std::println(std::cout, "All stars tests passed!");
  return 0;
}
