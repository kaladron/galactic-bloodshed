// SPDX-License-Identifier: Apache-2.0

/// \file block_test.cc
/// \brief Unit tests for block command

import commands;
import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

namespace {

void test_block_dispatch() {
  TestContext ctx;
  JsonStore store(ctx.db);

  // Create test races
  Race race1 = make_test_race({.player = 1, .name = "TestRace1"});
  race1.set_translation(player_t{2}, 50);
  race1.set_translation(player_t{3}, 75);

  Race race2 = make_test_race({.player = 2, .name = "TestRace2"});

  Race race3 =
      make_test_race({.player = 3, .name = "TestRace3", .dissolved = true});

  RaceRepository races(store);
  races.save(race1);
  races.save(race2);
  races.save(race3);

  PowerRepository powers(store);
  powers.save(make_test_power(player_t{1}, {.troops = 100,
                                            .popn = 1000,
                                            .ships_owned = 5,
                                            .planets_owned = 2,
                                            .money = 500}));
  powers.save(Power{player_t{2}});
  powers.save(Power{player_t{3}});

  Block block1{player_t{1}, "ZeroVPBlock"};
  block1.set_motto("We have no VPs yet");
  block1.add_member(player_t{1});
  block1.add_member(player_t{2});
  block1.add_member(player_t{3});
  block1.accumulate_member_power(make_test_power(
      player_t{1}, {.popn = 10000, .ships_owned = 5, .money = 1000}));

  // Block 2: Has VPs and members, plus player 1 invited-only
  Block block2{player_t{2}, "HasVPsBlock"};
  block2.set_motto("We are winning");
  block2.invite(player_t{1});
  block2.add_member(player_t{2});
  block2.set_systems_owned(5);
  block2.accumulate_member_power(make_test_power(
      player_t{2}, {.popn = 50000, .ships_owned = 20, .money = 5000}));

  // Block 3: Has VPs but NO members, plus player 1 pledged-only
  Block block3{player_t{3}, "EmptyBlock"};
  block3.set_motto("Nobody home");
  block3.pledge(player_t{1});
  block3.set_systems_owned(1);
  block3.accumulate_member_power(make_test_power(player_t{1}, {.money = 500}));

  BlockRepository blocks(store);
  blocks.save(block1);
  blocks.save(block2);
  blocks.save(block3);

  ctx.em.mutate_server_state(
      [](ServerState& state) { state.last_update_time = std::time(nullptr); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_univ();

  // 1. List all alliance blocks
  ctx.assert_dispatch_success(g, {"block"});
  std::string output = g.out.str();
  test::expect_contains(output, "ZeroVPBlock");
  test::expect_contains(output, "HasVPsBlock");
  test::expect_false(output.contains("EmptyBlock"));
  std::println(std::cout, "    ✓ All alliance blocks listing succeeded");

  // 2. Query player block membership (member, invited-only, pledged-only)
  g.out.str("");
  ctx.assert_dispatch_success(g, {"block", "player", "1"});
  test::expect_contains(g.out.str(), "TestRace1");
  test::expect_contains(g.out.str(), "has been invited to join  2");
  test::expect_contains(g.out.str(), "has pledged  3");
  std::println(std::cout, "    ✓ Player block membership query succeeded");

  // 3. Query specific block power report and modal/arity rejections
  g.out.str("");
  ctx.assert_dispatch_success(g, {"block", "1"});
  test::expect_contains(g.out.str(), "ZeroVPBlock");
  test::expect_contains(g.out.str(), "TestRace1");
  test::expect_false(g.out.str().contains("TestRace3"));
  std::println(std::cout, "    ✓ Specific block report query succeeded");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"block", "1", "extra"});
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(g.out.str(),
                        "Syntax: block [<player>|player <player>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"block", "player"});
  test::expect_contains(g.out.str(), "Missing player.");
  test::expect_contains(g.out.str(),
                        "Syntax: block [<player>|player <player>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"block", "player", "1", "extra"});
  test::expect_contains(g.out.str(),
                        "Syntax: block [<player>|player <player>]");

  // 4. Error paths and JSON mode
  ctx.assert_dispatch_rejected(g, {"block", "player", "99"});
  ctx.assert_dispatch_rejected(g, {"block", "99"});

  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"block"});
  test::expect_contains(g.out.str(), R"("type":"block")");
  test::expect_contains(g.out.str(), R"("name":"ZeroVPBlock")");
  g.out.str("");
  ctx.assert_dispatch_success(g, {"block", "player", "1"});
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("name":"TestRace1")");
  g.out.str("");
  ctx.assert_dispatch_success(g, {"block", "1"});
  test::expect_contains(g.out.str(), R"("type":"block")");
  test::expect_contains(g.out.str(), R"("name":"ZeroVPBlock")");
  test::expect_contains(g.out.str(), R"("type":"race")");
  g.set_ui_mode(UiMode::ASCII);

  // 5. Intentional missing-Block row defensive path
  {
    const auto suppress = ctx.suppress_auto_invariants();
    races.save(make_test_race({.player = 4, .name = "NoBlockRace"}));
    powers.save(Power{player_t{4}});
    ctx.assert_dispatch_rejected(g, {"block", "4"});
  }
}

}  // namespace

int main() {
  test_block_dispatch();
  std::println(std::cout, "\n✅ All block tests passed!");
  return 0;
}
