// SPDX-License-Identifier: Apache-2.0

/// \file vote_test.cc
/// \brief Unit tests for vote command

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void setup_test_world(TestContext& ctx) {
  ctx.em.create_race(
      make_test_race({.player = 1, .name = "Deity", .role = RaceRole::God}));
  TestWorldBuilder(ctx).add_race("Democracy", 100.0, false, player_t{2});

  ctx.em.mutate_race(2, [](Race& r) { r.set_vote(false); });
}

void test_vote_dispatch() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);

  // 1. Inspect current vote status (no args)
  ctx.assert_dispatch_success(g, "vote");
  test::expect_contains(g.out.str(), "Your vote on updates is wait");
  test::expect_contains(g.out.str(), "Total votes = 1");

  // 2. Cast vote 'go'
  ctx.assert_dispatch_success(g, "vote update go");
  const auto* updated_race = ctx.em.peek_race(2);
  test::expect_true(updated_race != nullptr);
  test::expect_eq(updated_race->votes(), true);

  // 3. Cast vote 'wait'
  ctx.assert_dispatch_success(g, "vote update wait");
  updated_race = ctx.em.peek_race(2);
  test::expect_true(updated_race != nullptr);
  test::expect_eq(updated_race->votes(), false);

  // 4. Reject invalid vote topic
  ctx.assert_dispatch_rejected(g, "vote invalid go");
  test::expect_contains(g.out.str(), "No such vote");

  // 5. Reject invalid update choice, incomplete args, and surplus args
  ctx.assert_dispatch_rejected(g, "vote update maybe");
  test::expect_contains(g.out.str(), "No such update choice");
  ctx.assert_dispatch_rejected(g, "vote bogus");
  test::expect_contains(g.out.str(), "No such vote 'bogus'");
  ctx.assert_dispatch_rejected(g, "vote update");
  test::expect_contains(g.out.str(), "Missing vote choice.");
  test::expect_contains(g.out.str(), "Syntax: vote ");
  ctx.assert_dispatch_rejected(g, "vote update go extra");
  test::expect_contains(g.out.str(), "Syntax: vote ");
  test::expect_eq(ctx.em.peek_race(2)->votes(), false);

  // 6. Deity vote message (with both 'wait' and 'go' votes, plus arg checks)
  g.set_god(true);
  g.out.str("");
  ctx.assert_dispatch_success(g, "vote");
  test::expect_contains(g.out.str(),
                        "Your vote doesn't count, however, here is the count.");
  test::expect_contains(g.out.str(), "Democracy voted wait.");
  g.out.str("");
  ctx.assert_dispatch_success(g, "vote update go");
  test::expect_contains(g.out.str(),
                        "Your vote doesn't count, however, here is the count.");
  test::expect_eq(ctx.em.peek_race(2)->votes(), false);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "vote update");
  test::expect_contains(g.out.str(), "Missing vote choice.");

  ctx.em.mutate_race(2, [](Race& r) { r.set_vote(true); });
  g.out.str("");
  ctx.assert_dispatch_success(g, "vote");
  test::expect_contains(g.out.str(), "Democracy voted go.");
  g.set_god(false);

  // 7. JSON mode for query and vote cast
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "vote");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("type":"race")");
  g.out.str("");
  ctx.assert_dispatch_success(g, "vote update go");
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("vote_update_go":true)");
  g.set_ui_mode(UiMode::ASCII);

  // 8. Guest vote message (and total_votes == 0 when only Guest race exists)
  ctx.em.mutate_race(2, [](Race& r) { r.set_role(RaceRole::Guest); });
  g.out.str("");
  ctx.assert_dispatch_success(g, "vote");
  test::expect_contains(g.out.str(),
                        "You are not allowed to vote, but, here is the count.");
  g.out.str("");
  ctx.assert_dispatch_success(g, "vote update go");
  test::expect_contains(g.out.str(),
                        "You are not allowed to vote, but, here is the count.");

  ctx.verify_universe_invariants();
}

void test_unanimous_vote_lifecycle() {
  TestContext ctx;
  TestWorldBuilder(ctx)
      .add_race("GodRace", 100.0, false, player_t{1})
      .add_race("MortalOne", 100.0, false, player_t{2})
      .add_race("MortalTwo", 100.0, false, player_t{3})
      .add_race("GuestRace", 100.0, false, player_t{4})
      .add_race("DissolvedRace", 100.0, false, player_t{5});

  ctx.em.mutate_race(1, [](Race& r) { r.set_role(RaceRole::God); });
  ctx.em.mutate_race(4, [](Race& r) { r.set_role(RaceRole::Guest); });
  ctx.em.mutate_race(5, [](Race& r) { r.set_dissolved(true); });

  ctx.em.mutate_server_state([](ServerState& state) {
    state.segments = 1;
    state.nsegments_done = 1;
    state.update_time_minutes = 60;
  });

  auto& registry = get_test_session_registry();
  registry.clear_pending_turn();
  GameObj g1(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g1, 2, 1);

  GameObj g2(ctx.em, registry, player_t{3}, governor_t{1});
  ctx.setup_game_obj(g2, 3, 1);

  // 1. Initial inspection: both mortals are in 'wait' state
  ctx.assert_dispatch_success(g1, "vote");
  test::expect_contains(g1.out.str(), "Total votes = 2, Go = 0, Wait = 2");

  // 2. Player 2 votes 'go' (partial - no update triggered yet)
  ctx.assert_dispatch_success(g1, "vote update go");
  test::expect_true(ctx.em.peek_race(2)->votes());
  test::expect_false(ctx.em.peek_race(3)->votes());
  test::expect_false(registry.has_pending_turn());

  // 3. Player 3 votes 'go' (now unanimous across mortal races: 2/2)
  // This sets the pending turn request flag on the session registry.
  ctx.assert_dispatch_success(g2, "vote update go");
  test::expect_true(ctx.em.peek_race(3)->votes());
  test::expect_true(registry.has_pending_turn());

  // 4. Server tick processes the pending turn request cleanly
  if (registry.has_pending_turn()) {
    do_next_thing(ctx.em, registry);
    registry.clear_pending_turn();
  }
  test::expect_false(registry.has_pending_turn());

  // After full update execution, votes are automatically reset to false
  test::expect_false(ctx.em.peek_race(2)->votes());
  test::expect_false(ctx.em.peek_race(3)->votes());
}

}  // namespace

int main() {
  test_vote_dispatch();
  test_unanimous_vote_lifecycle();
  std::println(std::cout, "✓ vote_test passed!");
  return 0;
}
