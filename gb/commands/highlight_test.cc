// SPDX-License-Identifier: Apache-2.0

/// \file highlight_test.cc
/// \brief Test highlight command database persistence

import gb.entities;
import gb.services;
import test;
import commands;
import std;

void test_highlight_database_persistence() {
  std::println(std::cout, "Test: highlight command database persistence");

  // Create in-memory database
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t self_id = races.empire;
  ctx.em.mutate_race(self_id, [](Race& r) { r.leader().toggle.highlight = 0; });

  // Create GameObj for command execution
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, self_id, 1);
  // TEST 1: Set highlight to player 2
  std::println(std::cout, "  Testing: Set highlight to player 2");
  {
    ctx.assert_dispatch_success(g, {"highlight", "2"});

    // Verify database: highlight should be set to 2
    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_race(self_id);
    test::expect_eq(saved->leader().toggle.highlight, 2);
    std::println(std::cout, "    ✓ Database: highlight = {}",
                 saved->leader().toggle.highlight);
  }

  // TEST 2: Change highlight to self
  std::println(std::cout, "  Testing: Change highlight to self");
  {
    ctx.assert_dispatch_success(
        g, {"highlight", std::format("{}", self_id.value)});

    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_race(self_id);
    test::expect_eq(saved->leader().toggle.highlight, self_id);
    std::println(std::cout, "    ✓ Database: highlight = {}",
                 saved->leader().toggle.highlight);
  }

  // TEST 3: Change back to player 2
  std::println(std::cout, "  Testing: Change back to player 2");
  {
    ctx.assert_dispatch_success(g, {"highlight", "2"});

    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_race(self_id);
    test::expect_eq(saved->leader().toggle.highlight, 2);
    std::println(std::cout, "    ✓ Database: highlight = {}",
                 saved->leader().toggle.highlight);
  }

  // TEST 4: Invalid player number
  std::println(std::cout, "  Testing: Invalid player number");
  {
    ctx.assert_dispatch_rejected(g, {"highlight", "999"});

    std::string out_str = g.out.str();
    test::expect_contains(out_str, "No such player");
    std::println(std::cout, "    ✓ Error message for invalid player");
    g.out.str("");

    // Verify highlight wasn't changed
    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_race(self_id);
    test::expect_eq(saved->leader().toggle.highlight,
                    2);  // Should still be 2
  }

  // TEST 5: Extra arguments rejected and JSON output mode
  ctx.assert_dispatch_rejected(g, {"highlight", "2", "extra"});
  test::expect_contains(g.out.str(), "Syntax: highlight <player>");
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g,
                              {"highlight", std::format("{}", self_id.value)});
  test::expect_eq(ctx.em.peek_race(self_id)->leader().toggle.highlight,
                  self_id);
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_not_contains(g.out.str(), R"("type":"session")");

  std::println(std::cout,
               "  ✅ All highlight database persistence tests passed!");
}

int main() {
  test_highlight_database_persistence();
  std::println(std::cout, "\n✅ All tests passed!");
  return 0;
}
