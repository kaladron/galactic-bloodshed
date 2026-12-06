// SPDX-License-Identifier: Apache-2.0

/// \file segment_test.cc
/// \brief Unit tests for @@segment command.

import commands;
import dallib;
import gb.entities;
import gb.presentation;
import gb.services;
import test;
import std;

namespace {

void test_segment_matrix() {
  TestContext ctx;
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);

  Race deity_race{};
  deity_race.Playernum = 1;
  deity_race.name = "DeityRace";
  deity_race.set_role(RaceRole::God);

  Race mortal_race{};
  mortal_race.Playernum = 2;
  mortal_race.name = "MortalRace";
  mortal_race.set_role(RaceRole::Mortal);

  {
    JsonStore store(ctx.db);
    RaceRepository races(store);
    races.save(deity_race);
    races.save(mortal_race);

    ServerStateRepository state_repo(store);
    ServerState state{};
    state.segments = 4;
    state.update_time_minutes = 60;
    state_repo.save(state);

    UniverseRepository(store).save(Universe{});
  }

  // --- Case 1: Happy Path (God user runs @@segment without arg) ---
  ctx.setup_game_obj(g, 1, 1);
  g.set_god(true);
  g.out.str("");

  test::expect_true(GB::commands::dispatch_command(g, GB::commands::segment_cmd,
                                                   {"@@segment"}));
  std::string out = g.out.str();
  test::expect_contains(out, "Starting segment movement...");
  test::expect_contains(out, "Segment completed.");

  // --- Case 1b: Happy Path with explicit segment number (and 0 = no reanchor)
  // ---
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, GB::commands::segment_cmd,
                                                   {"@@segment", "2"}));
  out = g.out.str();
  test::expect_contains(out, "Starting segment movement...");
  test::expect_contains(out, "Segment completed.");
  const std::time_t anchored_update =
      ctx.em.peek_server_state()->next_update_time;
  ctx.assert_dispatch_success(g, {"@@segment", "0"});
  test::expect_eq(ctx.em.peek_server_state()->next_update_time,
                  anchored_update);

  // --- Case 2: Role Rejection (Mortal player cannot run @@segment) ---
  ctx.setup_game_obj(g, 2, 1);
  g.set_god(false);
  g.out.str("");

  test::expect_false(GB::commands::dispatch_command(
      g, GB::commands::segment_cmd, {"@@segment"}));
  test::expect_contains(g.out.str(), "Only deity can use this command.");

  // --- Case 3: Domain Error (Invalid segment argument and extra args) ---
  ctx.setup_game_obj(g, 1, 1);
  g.set_god(true);
  for (std::string_view bad : {"invalid", "2abc", "-1", "5"}) {
    ctx.assert_dispatch_rejected(g, {"@@segment", std::string(bad)});
    test::expect_contains(g.out.str(), "Invalid segment number.");
  }
  ctx.assert_dispatch_rejected(g, {"@@segment", "1", "extra"});
  test::expect_contains(g.out.str(), "Syntax: @@segment [seg_num]");

  // --- Case 4: Scope Testing and JSON mode ---
  const auto probe_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                            .owned_by(1, 1)
                            .in_deep_space()
                            .build();
  for (const Place& place : {Place::universe(), Place::star(1),
                             Place::planet(1, 1), Place::ship(probe_id)}) {
    g.set_scope(place);
    g.out.str("");
    test::expect_true(GB::commands::dispatch_command(
        g, GB::commands::segment_cmd, {"@@segment"}));
  }
  test::expect_eq(ctx.em.peek_server_state()->nsegments_done, 4U);
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"@@segment", "2"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(),
                        "Starting segment movement...\\nSegment completed.\\n");
  test::expect_contains(GB::presentation::do_prompt(g),
                        R"("race_name":"DeityRace")");
}

}  // namespace

int main() {
  test_segment_matrix();
  std::println(std::cout, "✓ segment_test passed!");
  return 0;
}
