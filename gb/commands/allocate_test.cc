// SPDX-License-Identifier: Apache-2.0

/// \file allocate_test.cc
/// \brief Unit tests for the allocate action points command.

import dallib;
import gb.entities;
import gb.services;
import test;
import commands;
import std;

int main() {
  TestContext ctx;
  TestWorldBuilder(ctx).add_race("Spenders").add_star("Sol", 20);

  // Setup Universe APs
  ctx.em.mutate_universe([](Universe& u) { u.set_AP(1, 50); });

  // Create GameObj
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, player_t{1}, governor_t{1});

  // 1. Scope rejection at universe level and deep-space ship scope (snum == 0)
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate", "10"});
  test::expect_contains(g.out.str(), "Invalid scope for this command.");

  const shipnum_t deep_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                  .owned_by(1, 1)
                                  .in_deep_space()
                                  .build();
  ctx.assert_dispatch_success(g, {"cs", std::format("#{}", deep_ship)});
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate", "10"});
  test::expect_contains(g.out.str(), "Invalid scope for this command.");
  std::println(std::cout, "    ✓ Scope rejection at universe level verified");

  // Switch to star scope
  g.set_scope_star(1);

  // 2. Syntax / argument rejection
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate"});
  test::expect_contains(g.out.str(), "Syntax: allocate <action points>");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate", "10", "extra"});
  test::expect_contains(g.out.str(), "Syntax: allocate <action points>");
  std::println(std::cout,
               "    ✓ Missing and extra argument syntax errors verified");

  // 3. Non-positive and non-numeric allocation rejection
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate", "0"});
  test::expect_contains(
      g.out.str(), "You must specify a positive amount of APs to allocate.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate", "-5"});
  test::expect_contains(
      g.out.str(), "You must specify a positive amount of APs to allocate.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate", "abc"});
  test::expect_contains(
      g.out.str(), "You must specify a positive amount of APs to allocate.");
  ctx.assert_dispatch_rejected(g, {"allocate", "15abc"});
  test::expect_contains(
      g.out.str(), "You must specify a positive amount of APs to allocate.");
  std::println(std::cout, "    ✓ Non-positive/invalid allocation rejected");

  // 4. Over-allocation rejection (more than universe has)
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate", "100"});
  test::expect_contains(g.out.str(), "Illegal value (100) - maximum = 50");
  std::println(std::cout, "    ✓ Over-allocation rejected");

  // 5. Successful allocation
  g.out.str("");
  ctx.assert_dispatch_success(g, {"allocate", "15"});
  test::expect_contains(g.out.str(), "Allocated");
  {
    ctx.em.clear_cache();
    const auto* u = ctx.em.peek_universe();
    const auto* s = ctx.em.peek_star(1);
    test::expect_eq(u->get_AP(1), 35);
    test::expect_eq(s->AP(1), 35);
  }
  std::println(std::cout, "    ✓ Successful allocation verified");

  // 6. JSON UI mode allocation
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"allocate", "5"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("message":"Allocated\n")");
  test::expect_contains(g.out.str(), R"("type":"star")");
  test::expect_contains(g.out.str(), R"("ap":40)");
  g.set_ui_mode(UiMode::ASCII);

  // 6b. Deity-blessed star AP above LIMIT_APs yields maximum = 0 (not negative)
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(1, LIMIT_APs + 45); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate", "10"});
  test::expect_contains(g.out.str(), "Illegal value (10) - maximum = 0");
  test::expect_eq(ctx.em.peek_star(1)->AP(1), LIMIT_APs + 45);
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(1, 40); });

  // 7. Guest race rejection
  ctx.em.mutate_race(1, [](Race& r) { r.set_role(RaceRole::Guest); });
  ctx.setup_game_obj(g, player_t{1}, governor_t{1});
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"allocate", "5"});
  test::expect_contains(g.out.str(), "Guest races cannot use this command.");
  std::println(std::cout, "    ✓ Guest race rejection verified");

  std::println(std::cout, "allocate_test passed!");
  return 0;
}
