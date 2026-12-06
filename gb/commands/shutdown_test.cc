// SPDX-License-Identifier: Apache-2.0

/// \file shutdown_test.cc
/// \brief Unit tests for @@shutdown command

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

// Test shutdown execution by deity
void test_shutdown_as_god() {
  TestContext ctx;
  Race god_race{};
  god_race.Playernum = 1;
  god_race.name = "DeityRace";
  god_race.set_role(RaceRole::God);
  {
    JsonStore store(ctx.db);
    RaceRepository races(store);
    races.save(god_race);
  }

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);
  g.set_god(true);

  // 1. Happy Path: Deity triggers shutdown in ASCII and JSON modes
  ctx.assert_dispatch_rejected(g, {"@@shutdown", "extra"});
  test::expect_contains(g.out.str(), "Syntax: @@shutdown");
  ctx.assert_dispatch_success(g, {"@@shutdown"});
  test::expect_true(g.shutdown_requested());
  test::expect_contains(g.out.str(), "Doing shutdown.");
  g.set_shutdown_requested(false);
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"@@shutdown"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("message":"Doing shutdown.\n")");
  test::expect_true(g.shutdown_requested());
}

// Test shutdown rejection for mortal player
void test_shutdown_as_mortal() {
  TestContext ctx;
  Race mortal_race{};
  mortal_race.Playernum = 2;
  mortal_race.name = "MortalRace";
  mortal_race.set_role(RaceRole::Mortal);
  {
    JsonStore store(ctx.db);
    RaceRepository races(store);
    races.save(mortal_race);
  }

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 2, 1);
  g.set_god(false);

  // 2. Role Rejection: Mortal player is rejected
  ctx.assert_dispatch_rejected(g, {"@@shutdown"});
  test::expect_false(g.shutdown_requested());
  test::expect_contains(g.out.str(), "Only deity can use this command.");
}

}  // namespace

int main() {
  test_shutdown_as_god();
  test_shutdown_as_mortal();

  std::println(std::cout, "✓ shutdown_test passed!");
  return 0;
}
