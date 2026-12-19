// SPDX-License-Identifier: Apache-2.0

/// \file pay_test.cc
/// \brief Test pay command functionality, treasury transfers, and role
/// validation.

import dallib;
import gb.entities;
import gb.services;
import test;
import commands;
import std;

namespace {

void test_pay_dispatch() {
  std::println(std::cout, "Test: pay command dispatch and treasury transfer");
  TestContext ctx;

  // Create payer and payee races via EntityManager so Block/Power records exist
  Race payer = make_test_race({.player = 1, .name = "Payer", .money = 10000});
  Race payee = make_test_race({.player = 2, .name = "Payee", .money = 1000});
  ctx.em.create_race(payer);
  ctx.em.create_race(payee);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);

  // 1. Pay 500 from player 1 to player 2
  ctx.assert_dispatch_success(g, {"pay", "2", "500"});
  const auto* saved_payer = ctx.em.peek_race(1);
  const auto* saved_payee = ctx.em.peek_race(2);
  test::expect_ne(saved_payer, nullptr);
  test::expect_ne(saved_payee, nullptr);
  test::expect_eq(saved_payer->leader().money(), 9500);
  test::expect_eq(saved_payee->leader().money(), 1500);
  std::println(std::cout, "    ✓ Money transfer saved correctly");

  // 2. Role check: Governor != 1 cannot pay
  ctx.em.mutate_race(1, [](Race& r) { r.appoint_governor(2); });
  g.set_governor(2);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"pay", "2", "500"});
  test::expect_contains(g.out.str(),
                        "Only the leader (Governor 1) may use this command.");
  std::println(std::cout, "    ✓ Governor rejection verified");

  // 3. Insufficient funds rejection
  g.set_governor(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"pay", "2", "999999"});
  test::expect_contains(g.out.str(), "You don't have that much money to give!");
  std::println(std::cout, "    ✓ Insufficient funds rejection verified");

  // 4. Negative, zero, and non-numeric amount rejection
  for (const std::string_view bad : {"-100", "0", "abc", "100abc"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"pay", "2", std::string{bad}});
    test::expect_contains(g.out.str(),
                          "Invalid amount: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: pay <race> <amount>");
  }
  std::println(
      std::cout,
      "    ✓ Negative, zero, and non-numeric amount rejection verified");

  // 5. Missing/dissolved player (no Syntax suffix) and extra-arg rejection
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"pay", "99", "100"});
  test::expect_contains(g.out.str(), "No such player.");
  test::expect_false(g.out.str().contains("Syntax:"));

  ctx.em.mutate_race(2, [](Race& r) { r.set_dissolved(true); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"pay", "2", "100"});
  test::expect_contains(g.out.str(), "That player has dissolved.");
  test::expect_false(g.out.str().contains("Syntax:"));
  ctx.em.mutate_race(2, [](Race& r) { r.set_dissolved(false); });

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"pay", "2", "100", "extra"});
  test::expect_contains(g.out.str(), "Syntax: pay <race> <amount>");
  test::expect_eq(ctx.em.peek_race(1)->leader().money(), 9500);
  test::expect_eq(ctx.em.peek_race(2)->leader().money(), 1500);
  std::println(
      std::cout,
      "    ✓ Missing/dissolved player and extra-arg rejection verified");

  // 6. Cumulative transfer check (in UiMode::JSON)
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"pay", "2", "1000"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "1000 payed to Payee [2].");
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("name":"Payer")");
  saved_payer = ctx.em.peek_race(1);
  saved_payee = ctx.em.peek_race(2);
  test::expect_ne(saved_payer, nullptr);
  test::expect_ne(saved_payee, nullptr);
  test::expect_eq(saved_payer->leader().money(), 8500);
  test::expect_eq(saved_payee->leader().money(), 2500);
  std::println(std::cout,
               "    ✓ Cumulative transfer verified (payer: 8500, payee: 2500)");
}

}  // namespace

int main() {
  test_pay_dispatch();
  std::println(std::cout, "\n✅ All pay command tests passed!");
  return 0;
}
