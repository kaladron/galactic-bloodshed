// SPDX-License-Identifier: Apache-2.0

/// \file log_test.cc
/// \brief Unit tests for the deity-only in-memory log command.

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_log_role_rejections() {
  TestContext ctx;
  const TestRaces races = ctx.with_races();
  NullSessionRegistry registry;
  registry.set_command_log_policy(CommandLogPolicy::all());

  // Mortal is rejected and cannot alter the active policy.
  GameObj mortal(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(mortal, races.empire, 1);
  ctx.assert_dispatch_rejected(mortal, "log off");
  test::expect_contains(mortal.out.str(), "Only deity can use this command.");
  test::expect_eq(registry.command_log_policy(), CommandLogPolicy::all());

  // Guest is rejected.
  ctx.em.mutate_race(races.newcomer,
                     [](Race& r) { r.set_role(RaceRole::Guest); });
  GameObj guest(ctx.em, registry, races.newcomer, governor_t{1});
  ctx.setup_game_obj(guest, races.newcomer, 1);
  ctx.assert_dispatch_rejected(guest, "log status");
  test::expect_contains(guest.out.str(), "Only deity can use this command.");

  // A Deity actively emulating a mortal is also rejected.
  GameObj emulated(ctx.em, registry, player_t{1}, governor_t{1});
  ctx.setup_game_obj(emulated, 1, 1);
  emulated.emulate(races.empire, 1);
  ctx.assert_dispatch_rejected(emulated, "log off");
  test::expect_contains(emulated.out.str(), "Only deity can use this command.");
  test::expect_eq(registry.command_log_policy(), CommandLogPolicy::all());
}

void test_log_status_all_and_off() {
  TestContext ctx;
  ctx.with_races();
  NullSessionRegistry registry;
  GameObj g(ctx.em, registry, player_t{1}, governor_t{1});
  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_star(1);

  ctx.assert_dispatch_success(g, "log");
  test::expect_contains(g.out.str(),
                        "Command logging: off (in-memory; resets on restart).");

  ctx.assert_dispatch_success(g, "log status");
  test::expect_contains(g.out.str(), "Command logging: off");

  ctx.assert_dispatch_success(g, "log all");
  test::expect_contains(g.out.str(), "Command logging enabled for all players");
  test::expect_eq(registry.command_log_policy(), CommandLogPolicy::all());

  ctx.assert_dispatch_success(g, "log status");
  test::expect_contains(
      g.out.str(),
      "Command logging: all players (in-memory; resets on restart).");

  // Extra arguments and unknown actions display syntax.
  ctx.assert_dispatch_rejected(g, "log status extra");
  test::expect_contains(g.out.str(), "Syntax: log [status | all | off");
  ctx.assert_dispatch_rejected(g, "log all extra");
  test::expect_contains(g.out.str(), "Syntax: log [status | all | off");
  ctx.assert_dispatch_rejected(g, "log off extra");
  test::expect_contains(g.out.str(), "Syntax: log [status | all | off");
  ctx.assert_dispatch_rejected(g, "log bogus");
  test::expect_contains(g.out.str(), "Unknown log action 'bogus'.");
  test::expect_contains(g.out.str(), "Syntax: log [status | all | off");

  // JSON mode wraps output cleanly in a message envelope.
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, "log off");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(),
                        R"("message":"Command logging disabled.\n")");
  test::expect_eq(registry.command_log_policy(), CommandLogPolicy::off());
}

void test_log_add_and_remove() {
  TestContext ctx;
  const TestRaces races = ctx.with_races();
  ctx.em.mutate_race(races.nomad, [](Race& r) { r.set_dissolved(true); });

  NullSessionRegistry registry;
  GameObj g(ctx.em, registry, player_t{1}, governor_t{1});
  ctx.setup_game_obj(g, 1, 1);

  // Removing while off is rejected; missing player argument shows syntax.
  ctx.assert_dispatch_rejected(g, "log remove 2");
  test::expect_contains(g.out.str(), "Command logging is already off.");
  ctx.assert_dispatch_rejected(g, "log add");
  test::expect_contains(g.out.str(), "Syntax: log [status | all | off");
  ctx.assert_dispatch_rejected(g, "log remove");
  test::expect_contains(g.out.str(), "Syntax: log [status | all | off");

  // Adding missing or dissolved players is rejected.
  ctx.assert_dispatch_rejected(g, "log add NoSuchRace");
  test::expect_contains(g.out.str(), "No such player.");
  ctx.assert_dispatch_rejected(g, "log add Nomads");
  test::expect_contains(g.out.str(), "That player has dissolved.");

  // Adding by name and ID works; duplicates are rejected.
  ctx.assert_dispatch_success(g, "log add Newcomers");
  test::expect_contains(g.out.str(),
                        "Command logging enabled for Newcomers [2].");
  ctx.assert_dispatch_rejected(g, "log add 2");
  test::expect_contains(
      g.out.str(), "Command logging is already enabled for Newcomers [2].");
  ctx.assert_dispatch_success(g, std::format("log add {}", races.empire.value));
  test::expect_eq(
      registry.command_log_policy(),
      CommandLogPolicy::for_players({races.newcomer, races.empire}));

  ctx.assert_dispatch_success(g, "log status");
  test::expect_contains(g.out.str(),
                        "Command logging: players Newcomers [2], Imperium [4]");

  // While `all` is active, both `add` and `remove` direct deity to `log off`.
  ctx.assert_dispatch_success(g, "log all");
  ctx.assert_dispatch_rejected(g, "log add 2");
  test::expect_contains(g.out.str(), "run 'log off' first");
  ctx.assert_dispatch_rejected(g, "log remove 2");
  test::expect_contains(g.out.str(), "run 'log off' first");

  // Dissolved players and numeric IDs without a race row (e.g. from
  // --log-commands) remain visible in status and removable.
  registry.set_command_log_policy(CommandLogPolicy::for_players(
      {races.newcomer, races.nomad, player_t{99}}));
  ctx.assert_dispatch_success(g, "log status");
  test::expect_contains(
      g.out.str(),
      "Command logging: players Newcomers [2], Nomads [3] (dissolved), [99]");

  ctx.assert_dispatch_rejected(g, "log remove Imperium");
  test::expect_contains(g.out.str(),
                        "Command logging is not enabled for Imperium [4].");
  ctx.assert_dispatch_rejected(g, "log remove NoSuchRace");
  test::expect_contains(g.out.str(), "No such player.");
  ctx.assert_dispatch_rejected(g, "log remove 0");
  test::expect_contains(g.out.str(), "No such player.");
  ctx.assert_dispatch_rejected(g, "log remove 98");
  test::expect_contains(g.out.str(), "No such player.");

  ctx.assert_dispatch_success(g, "log remove Nomads");
  test::expect_contains(g.out.str(),
                        "Command logging disabled for Nomads [3] (dissolved).");
  ctx.assert_dispatch_success(g, "log remove 99");
  test::expect_contains(g.out.str(), "Command logging disabled for [99].");
  test::expect_eq(registry.command_log_policy().scope(),
                  CommandLogScope::Selected);

  // Removing the final selected player transitions the policy back to Off.
  ctx.assert_dispatch_success(g, "log remove 2");
  test::expect_contains(
      g.out.str(), "Command logging disabled for Newcomers [2] (now off).");
  test::expect_eq(registry.command_log_policy(), CommandLogPolicy::off());

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_log_role_rejections();
  test_log_status_all_and_off();
  test_log_add_and_remove();

  std::println(std::cout, "✓ log_command_test passed!");
  return 0;
}
