// SPDX-License-Identifier: Apache-2.0

/// \file motto_test.cc
/// \brief Test motto command database persistence

import gb.entities;
import gb.services;
import test;
import commands;
import std;

void test_motto_database_persistence() {
  std::println(std::cout, "Test: motto command database persistence");

  // Create in-memory database and seed a mortal race (plus its Block/Power)
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2, .name = "TestRace"}));

  // Setup: Ensure block has initial empty motto
  ctx.em.mutate_block(player_t{2}, [](Block& b) {
    b.set_name("Test Alliance");
    b.set_motto("");
  });

  // Create GameObj for command execution
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2});
  ctx.setup_game_obj(g, player_t{2});
  g.set_governor(1);  // Must be governor 1 to set motto

  // TEST 1: Set a motto
  std::println(std::cout, "  Testing: Set motto");
  {
    ctx.assert_dispatch_success(g, "motto For the Empire!");

    // Verify output message
    std::string out_str = g.out.str();
    test::expect_contains(out_str, "Done");
    std::println(std::cout, "    ✓ Output message correct");
    g.out.str("");  // Clear output

    // Verify database: motto should be set without trailing space
    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_block(2);
    test::expect_eq(saved->motto(), "For the Empire!");
    std::println(std::cout, "    ✓ Database: motto = '{}'", saved->motto());
  }

  // TEST 2: Change the motto in JSON mode
  std::println(std::cout, "  Testing: Change motto");
  {
    g.set_ui_mode(UiMode::JSON);
    ctx.assert_dispatch_success(g, "motto Victory or Death");
    test::expect_contains(g.out.str(), R"("type":"message")");
    test::expect_contains(g.out.str(), "Done.");
    test::expect_contains(g.out.str(), R"("type":"block")");
    test::expect_contains(g.out.str(), R"("motto":"Victory or Death")");
    g.set_ui_mode(UiMode::ASCII);

    // Verify database: motto should be changed
    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_block(2);
    test::expect_eq(saved->motto(), "Victory or Death");
    std::println(std::cout, "    ✓ Database: motto = '{}'", saved->motto());
  }

  // TEST 3: Reject whitespace-only motto and preserve internal double spaces
  std::println(std::cout,
               "  Testing: Whitespace trimming and internal spacing in motto");
  {
    g.out.str("");
    test::expect_false(GB::commands::dispatch_command(g, "motto   \t "));
    test::expect_contains(g.out.str(), "Syntax: motto <motto text>");

    g.out.str("");
    test::expect_true(
        GB::commands::dispatch_command(g, "motto   Live  free  \t"));
    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_block(2);
    test::expect_eq(saved->motto(), "Live  free");
    std::println(std::cout, "    ✓ Database: motto = '{}'", saved->motto());
  }

  // TEST 4: Non-governor should be rejected
  std::println(std::cout, "  Testing: Non-governor authorization check");
  {
    ctx.em.mutate_race(2, [](Race& r) { r.appoint_governor(2); });
    g.set_governor(2);  // Change to non-leader governor
    ctx.assert_dispatch_rejected(g, "motto Should Fail");

    test::expect_contains(g.out.str(), "Only the leader");
    std::println(std::cout, "    ✓ Authorization check works");
    g.out.str("");
  }

  ctx.verify_universe_invariants();
  std::println(std::cout, "  ✅ All motto database persistence tests passed!");
}

int main() {
  test_motto_database_persistence();
  std::println(std::cout, "\n✅ All tests passed!");
  return 0;
}
