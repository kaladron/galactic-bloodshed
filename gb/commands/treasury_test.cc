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
  TestWorldBuilder(ctx).add_race("Bankers", 100.0, false, player_t{2});

  ctx.em.mutate_race(2, [](Race& r) {
    r.leader().set_money(50000);
    r.leader().record_tax_income(1000);
    r.leader().record_market_profit(250);
    r.leader().record_maintenance(300);
    r.leader().record_tech_cost(150);
    r.leader().record_market_cost(50);
  });
}

void test_treasury_dispatch() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2});
  ctx.setup_game_obj(g, player_t{2});

  // Test treasury output at universe level and reject extra args
  g.set_scope_univ();
  ctx.assert_dispatch_rejected(g, "treasury extra");
  test::expect_contains(g.out.str(), "Syntax: treasury");
  ctx.assert_dispatch_success(g, "treasury");
  test::expect_contains(g.out.str(), "Income");
  test::expect_contains(g.out.str(), "Costs");
  test::expect_contains(g.out.str(), "1250");  // Total income: 1000 + 250
  test::expect_contains(g.out.str(), "500");   // Total costs: 300 + 150 + 50
  test::expect_contains(g.out.str(), "You have: 50000");

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "treasury");
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("name":"Bankers")");
  g.set_ui_mode(UiMode::ASCII);

  // Verify 64-bit saturating totals do not overflow near INT64_MAX
  constexpr money_t max_money = std::numeric_limits<money_t>::max();
  ctx.em.mutate_race(2, [](Race& r) {
    r.leader().reset_turn_ledgers();
    r.leader().record_tax_income(max_money - 5);
    r.leader().record_market_profit(100);
    r.leader().record_maintenance(max_money - 5);
    r.leader().record_tech_cost(50);
    r.leader().record_market_cost(50);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, "treasury");
  test::expect_contains(g.out.str(), std::format("{}", max_money));

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_treasury_dispatch();

  std::println(std::cout, "✓ treasury_test passed!");
  return 0;
}
