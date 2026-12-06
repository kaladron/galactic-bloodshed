// SPDX-License-Identifier: Apache-2.0

/// \file quit_test.cc
/// \brief Unit tests for quit command

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

// Test disconnecting from the server via quit command
void test_quit_command() {
  TestContext ctx;
  Race race = make_test_race({.player = 1, .name = "TestRace"});
  {
    JsonStore store(ctx.db);
    RaceRepository races(store);
    races.save(race);
  }

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g);

  // Happy Path: Player requests quit in ASCII and JSON modes
  ctx.assert_dispatch_rejected(g, {"quit", "extra"});
  test::expect_contains(g.out.str(), "Syntax: quit");
  ctx.assert_dispatch_success(g, {"quit"});
  test::expect_contains(g.out.str(), "Goodbye!");
  test::expect_true(g.disconnect_requested());
  g.set_disconnect_requested(false);
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"quit"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("message":"Goodbye!\n")");
  test::expect_true(g.disconnect_requested());
}

}  // namespace

int main() {
  test_quit_command();

  std::println(std::cout, "✓ quit_test passed!");
  return 0;
}
