// SPDX-License-Identifier: Apache-2.0

/// \file treasury_test.cc
/// \brief Unit tests for the treasury command.

import gb.entities;
import gb.services;
import test;
import commands;
import std;

namespace {

void setup_test_world(TestContext& ctx) {
  TestWorldBuilder(ctx).add_race("Bankers", 100.0, false, player_t{1});

  ctx.em.mutate_race(1, [](Race& r) {
    r.leader().money = 50000;
    r.leader().income = 1000;
    r.leader().profit_market = 250;
    r.leader().maintain = 300;
    r.leader().cost_tech = 150;
    r.leader().cost_market = 50;
  });
}

void test_treasury_dispatch() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g);

  // Test treasury output at universe level
  g.set_scope_univ();
  ctx.assert_dispatch_success(g, {"treasury"});
  test::expect_contains(g.out.str(), "Income");
  test::expect_contains(g.out.str(), "Costs");
  test::expect_contains(g.out.str(), "1250");  // Total income: 1000 + 250
  test::expect_contains(g.out.str(), "500");   // Total costs: 300 + 150 + 50
  test::expect_contains(g.out.str(), "You have: 50000");

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"treasury"});
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("name":"Bankers")");
  g.set_ui_mode(UiMode::ASCII);

  // Verify 64-bit saturating totals do not overflow near INT64_MAX
  constexpr money_t max_money = std::numeric_limits<money_t>::max();
  ctx.em.mutate_race(1, [](Race& r) {
    r.leader().income = max_money - 5;
    r.leader().profit_market = 100;
    r.leader().maintain = max_money - 5;
    r.leader().cost_tech = 50;
    r.leader().cost_market = 50;
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"treasury"});
  test::expect_contains(g.out.str(), std::format("{}", max_money));

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_treasury_dispatch();

  std::println(std::cout, "✓ treasury_test passed!");
  return 0;
}
