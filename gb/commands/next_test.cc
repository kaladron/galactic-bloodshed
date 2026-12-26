// SPDX-License-Identifier: Apache-2.0

/// \file next_test.cc
/// \brief Unit tests for @@next command.

import commands;
import dallib;
import gb.entities;
import gb.presentation;
import gb.services;
import test;
import std;

namespace {

void test_next_cadence_and_matrix() {
  TestContext ctx;
  const auto races = ctx.with_races();

  ctx.em.mutate_server_state([](ServerState& state) {
    state.segments = 3;
    state.update_time_minutes = 60;  // 1200s per segment
    state.nsegments_done = 1;
    state.nupdates_done = 0;
    state.next_segment_time = 1'000;
    state.next_update_time = 3'400;
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.deity, governor_t{1});
  ctx.setup_game_obj(g, races.deity, 1);

  // 1. Multi-segment cadence cycle: Segment 2/3 -> Segment 3/3 -> Update 1 ->
  // Segment 2/3, re-anchoring both timers and persisting to SQLite.
  const std::time_t before = std::time(nullptr);
  ctx.assert_dispatch_success(g, "@@next");
  test::expect_contains(g.out.str(), "Starting segment movement...");
  test::expect_contains(g.out.str(), "Segment 2/3 completed.");
  ctx.em.clear_cache();
  {
    const auto* st = ctx.em.peek_server_state();
    test::expect_eq(st->nsegments_done, 2);
    test::expect_eq(st->nupdates_done, 0);
    test::expect_ge(st->next_segment_time, before + 1200);
    test::expect_ge(st->next_update_time, before + 2400);
    test::expect_lt(st->next_segment_time, st->next_update_time);
  }

  ctx.assert_dispatch_success(g, "@@next");
  test::expect_contains(g.out.str(), "Segment 3/3 completed.");
  {
    const auto* st = ctx.em.peek_server_state();
    test::expect_eq(st->nsegments_done, 3);
    test::expect_eq(st->nupdates_done, 0);
    test::expect_eq(st->next_segment_time, st->next_update_time);
  }

  ctx.assert_dispatch_success(g, "@@next");
  test::expect_contains(g.out.str(), "Starting update...");
  test::expect_contains(g.out.str(), "Update 1 completed.");
  ctx.em.clear_cache();
  {
    const auto* st = ctx.em.peek_server_state();
    test::expect_eq(st->nsegments_done, 1);
    test::expect_eq(st->nupdates_done, 1);
    test::expect_lt(st->next_segment_time, st->next_update_time);
  }

  ctx.assert_dispatch_success(g, "@@next");
  test::expect_contains(g.out.str(), "Segment 2/3 completed.");
  test::expect_eq(ctx.em.peek_server_state()->nsegments_done, 2);

  // 2. Excess @@segment clamps at segments; the next @@next runs an update.
  ctx.assert_dispatch_success(g, "@@segment");
  ctx.assert_dispatch_success(g, "@@segment");
  test::expect_eq(ctx.em.peek_server_state()->nsegments_done, 3);
  ctx.assert_dispatch_success(g, "@@next");
  test::expect_contains(g.out.str(), "Update 2 completed.");
  test::expect_eq(ctx.em.peek_server_state()->nupdates_done, 2);
  test::expect_eq(ctx.em.peek_server_state()->nsegments_done, 1);

  // 3. Single-segment game always advances via full update (even from 0).
  ctx.em.mutate_server_state([](ServerState& state) {
    state.segments = 1;
    state.nsegments_done = 0;
  });
  ctx.assert_dispatch_success(g, "@@next");
  test::expect_contains(g.out.str(), "Update 3 completed.");
  test::expect_eq(ctx.em.peek_server_state()->nupdates_done, 3);
  test::expect_eq(ctx.em.peek_server_state()->nsegments_done, 1);

  // 4. Role rejection (mortal cannot run @@next) and extra-arg syntax error.
  ctx.setup_game_obj(g, races.empire, 1);
  ctx.assert_dispatch_rejected(g, "@@next");
  test::expect_contains(g.out.str(), "Only deity can use this command.");
  test::expect_eq(ctx.em.peek_server_state()->nupdates_done, 3);

  ctx.setup_game_obj(g, races.deity, 1);
  ctx.assert_dispatch_rejected(g, "@@next extra");
  test::expect_contains(g.out.str(), "Syntax: @@next");
  test::expect_eq(ctx.em.peek_server_state()->nupdates_done, 3);

  // 5. Scope coverage across all 4 scopes + UiMode::JSON clock prompt parity.
  ctx.em.mutate_server_state([](ServerState& state) {
    state.segments = 3;
    state.nsegments_done = 1;
  });
  const shipnum_t probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                                 .owned_by(races.deity, 1)
                                 .in_deep_space()
                                 .build();
  for (const Place& place : {Place::universe(), Place::star(1),
                             Place::planet(1, 1), Place::ship(probe_id)}) {
    g.set_scope(place);
    ctx.assert_dispatch_success(g, "@@next");
  }

  g.set_scope_univ();
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, "@@next");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "completed.");
  const std::string prompt = GB::presentation::do_prompt(g);
  test::expect_contains(prompt, R"("race_name":"Deity")");
  test::expect_contains(prompt, R"("updates_done":)");

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_next_cadence_and_matrix();
  std::println(std::cout, "✓ next_test passed!");
  return 0;
}
