// SPDX-License-Identifier: Apache-2.0

/// \file dispatch_pipeline_test.cc
/// \brief Unit tests for dispatch_command preconditions, transactions, and
/// Guest read-only enforcement.

import commands;
import gb.entities;
import gb.presentation;
import gb.services;
import test;
import std;

namespace {

bool mock_success_handler(GB::commands::CommandArgs, GameObj& g) {
  g.out << "handler executed successfully\n";
  return true;
}

bool mock_failure_handler(GB::commands::CommandArgs, GameObj& g) {
  g.out << "handler failed\n";
  return false;
}

shipnum_t g_vis_sid{0};
shipnum_t g_invis_sid{0};
shipnum_t g_del_sid{0};
shipnum_t g_del_invis_sid{0};
commodnum_t g_c1_id{0};
commodnum_t g_c2_id{0};

void test_role_god_only() {
  TestContext ctx;
  ctx.em.create_race(
      make_test_race({.player = 1, .name = "Deity", .role = RaceRole::God}));
  ctx.em.create_race(make_test_race({.player = 2, .name = "Mortal"}));
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2});
  ctx.setup_game_obj(g, player_t{2});

  GB::commands::CommandDescriptor desc{
      .name = "mock_god",
      .roles = {.god_only = true},
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = &mock_success_handler,
  };

  // Mortal cannot run god command
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, desc, "mock_god"));
  test::expect_contains(g.out.str(), "Only deity can use this command");

  // God can run god command
  ctx.setup_game_obj(g, player_t{1});
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, desc, "mock_god"));
  test::expect_contains(g.out.str(), "handler executed successfully");

  ctx.verify_universe_invariants();
}

void test_role_no_guests() {
  TestContext ctx;

  Race guest_race = make_test_race({.player = 2, .role = RaceRole::Guest});
  ctx.em.create_race(guest_race);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2});
  ctx.setup_game_obj(g, player_t{2});

  GB::commands::CommandDescriptor desc{
      .name = "mock_no_guests",
      .roles = {.no_guests = true},
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = &mock_success_handler,
  };

  // Guest race is rejected
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, desc, "mock_no_guests"));
  test::expect_contains(g.out.str(), "Guest races cannot use this command");

  // Non-guest race is allowed
  ctx.em.mutate_race(g.player(), [](Race& r) { r.set_role(RaceRole::Mortal); });

  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, desc, "mock_no_guests"));
  test::expect_contains(g.out.str(), "handler executed successfully");

  ctx.verify_universe_invariants();
}

void test_role_leader_only() {
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2, .name = "TestRace"}));
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{2});
  ctx.setup_game_obj(g, 2, 2);

  GB::commands::CommandDescriptor desc{
      .name = "mock_leader",
      .roles = {.leader_only = true},
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = &mock_success_handler,
  };

  // Governor 2 is rejected
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, desc, "mock_leader"));
  test::expect_contains(g.out.str(),
                        "Only the leader (Governor 1) may use this command");

  // Governor 1 is allowed
  g.set_governor(1);
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, desc, "mock_leader"));
  test::expect_contains(g.out.str(), "handler executed successfully");

  ctx.verify_universe_invariants();
}

void test_role_star_control() {
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2, .name = "TestRace"}));

  Star star{1};
  star.set_governor(player_t{2},
                    governor_t{1});  // controlled by player 2 gov 1
  ctx.em.create_star(star);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{2});
  ctx.setup_game_obj(g, 2, 2);
  g.set_scope_star(1);

  GB::commands::CommandDescriptor desc{
      .name = "mock_star_control",
      .roles = {.star_control = true},
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = &mock_success_handler,
  };

  // Gov 2 does not control system (or universe / deep-space); Deity bypasses
  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, desc, "mock_star_control"));
  test::expect_contains(g.out.str(),
                        "You are not authorized to do that in this system");

  g.set_scope_univ();
  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, desc, "mock_star_control"));
  test::expect_contains(g.out.str(),
                        "You are not authorized to do that in this system");

  g.set_god(true);
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, desc, "mock_star_control"));
  g.set_god(false);
  g.set_scope_star(1);

  // Gov 1 controls system
  g.set_governor(1);
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, desc, "mock_star_control"));
  test::expect_contains(g.out.str(), "handler executed successfully");

  // Declarative forbid_enslaved_planet check (foreign enslaver rejected,
  // enslaver itself and Deity allowed)
  Race r2 = make_test_race({.player = 3, .name = "Enslaver"});
  ctx.em.create_race(r2);
  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, {4, 4}};
  planet.enslave_to(player_t{3});
  planet.mark_explored_by(player_t{2});
  planet.mark_explored_by(player_t{3});
  star.set_planet_name(1, "Earth");
  star.mark_explored_by(player_t{2});
  star.mark_explored_by(player_t{3});
  ctx.em.create_star(star);
  SectorMap smap(planet);
  ctx.em.create_planet(std::move(planet), std::move(smap));
  ctx.em.clear_cache();

  GB::commands::CommandDescriptor enslaved_desc{
      .name = "mock_enslaved",
      .roles = {.forbid_enslaved_planet = true},
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = &mock_success_handler,
  };
  // At star scope on a star with an enslaved planet, planet-only slavery
  // check does not reject
  g.set_scope_star(1);
  test::expect_true(
      GB::commands::dispatch_command(g, enslaved_desc, "mock_enslaved"));

  g.set_scope_planet(PlanetId{1, 1});
  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, enslaved_desc, "mock_enslaved"));
  test::expect_contains(g.out.str(), "This planet is enslaved to player 3.");

  g.set_god(true);
  test::expect_true(
      GB::commands::dispatch_command(g, enslaved_desc, "mock_enslaved"));
  g.set_god(false);

  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(player_t{2}); });
  test::expect_true(
      GB::commands::dispatch_command(g, enslaved_desc, "mock_enslaved"));

  ctx.verify_universe_invariants();
}

void test_scope_validation() {
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2, .name = "TestRace"}));
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2});
  ctx.setup_game_obj(g, player_t{2});

  GB::commands::CommandDescriptor desc{
      .name = "mock_plan_only",
      .scopes = GB::commands::AllowedScopes::planet_only(),
      .handler = &mock_success_handler,
  };

  // Rejected at UNIV
  g.set_scope_univ();
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, desc, "mock_plan_only"));
  test::expect_contains(g.out.str(), "Invalid scope for this command");

  // Allowed at PLAN
  g.set_scope_planet(PlanetId{1, 1});
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, desc, "mock_plan_only"));
  test::expect_contains(g.out.str(), "handler executed successfully");

  ctx.verify_universe_invariants();
}

void test_argument_validation() {
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2, .name = "TestRace"}));
  ctx.create_star("Sol", 1).build();
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2});
  ctx.setup_game_obj(g, player_t{2});
  g.set_scope_star(1);

  GB::commands::CommandDescriptor desc{
      .name = "mock_args",
      .scopes = GB::commands::AllowedScopes::any(),
      .min_args = 3,
      .syntax = "mock_args <arg1> <arg2>",
      .handler = &mock_success_handler,
  };

  // Too few arguments
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, desc, "mock_args foo"));
  test::expect_contains(g.out.str(), "Syntax: mock_args <arg1> <arg2>");

  // Sufficient arguments (unbounded max_args)
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, desc, "mock_args foo bar"));
  test::expect_contains(g.out.str(), "handler executed successfully");

  // Bounded max_args rejects surplus tokens before Fixed-AP check and handler
  static int bounded_calls = 0;
  bounded_calls = 0;
  GB::commands::CommandDescriptor bounded_desc{
      .name = "mock_bounded",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(5),
      .min_args = 2,
      .max_args = 3,
      .syntax = "mock_bounded <arg1> [<arg2>]",
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        ++bounded_calls;
        game.out << "bounded ok\n";
        return true;
      },
  };

  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, bounded_desc,
                                                    "mock_bounded a b extra"));
  test::expect_eq(g.out.str(), "Syntax: mock_bounded <arg1> [<arg2>]\n");
  test::expect_eq(bounded_calls, 0);

  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(player_t{2}, 10); });
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, bounded_desc, "mock_bounded a"));
  test::expect_contains(g.out.str(), "bounded ok");
  test::expect_eq(bounded_calls, 1);
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 5);

  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, bounded_desc, "mock_bounded a b"));
  test::expect_contains(g.out.str(), "bounded ok");
  test::expect_eq(bounded_calls, 2);
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 0);

  ctx.verify_universe_invariants();
}

void test_fixed_star_ap_transactions() {
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2, .name = "TestRace"}));

  Star star{1};
  star.set_AP(player_t{2}, 10);
  ctx.em.create_star(star);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);
  g.set_scope_star(1);

  GB::commands::CommandDescriptor success_desc{
      .name = "mock_cost",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(15),
      .handler = &mock_success_handler,
  };

  // Case 1: Insufficient AP (have 10, need 15) -> Rejected, AP unchanged
  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, success_desc, "mock_cost"));
  test::expect_contains(g.out.str(), "You don't have 15 action points there");
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 10);

  // Case 1b: FixedStar in universe scope (no enclosing star) -> Rejected
  g.set_scope_univ();
  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, success_desc, "mock_cost"));
  test::expect_contains(g.out.str(), "You don't have 15 action points there");
  g.set_scope_star(1);

  // Set AP to 20
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(player_t{2}, 20); });

  // Case 2: Sufficient AP, Handler returns false -> Rejected, AP unchanged
  GB::commands::CommandDescriptor fail_desc{
      .name = "mock_fail",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(15),
      .handler = &mock_failure_handler,
  };
  g.out.str("");
  test::expect_false(GB::commands::dispatch_command(g, fail_desc, "mock_fail"));
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 20);

  // Case 3: Sufficient AP, Handler returns true -> Success, 15 AP deducted
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, success_desc, "mock_cost"));
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 5);

  // Case 4: If handler drains AP before Step 6 deduction, dispatch rolls back
  // the transaction and truncates tentative output instead of going negative
  GB::commands::CommandDescriptor drain_desc{
      .name = "mock_drain",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(5),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.out << "Tentative output.\n";
        return game.deduct_ap(starnum_t{1}, 5);
      },
  };
  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, drain_desc, "mock_drain"));
  test::expect_false(g.out.str().contains("Tentative output."));
  test::expect_contains(g.out.str(), "You don't have 5 action points there");
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 5);

  ctx.verify_universe_invariants();
}

void test_fixed_univ_ap_transactions() {
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2, .name = "TestRace"}));

  ctx.em.mutate_universe([](Universe& u) { u.set_AP(player_t{2}, 10); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);

  GB::commands::CommandDescriptor success_desc{
      .name = "mock_univ_cost",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_univ(15),
      .handler = &mock_success_handler,
  };

  // Case 1: Insufficient Univ AP (have 10, need 15) -> Rejected, AP unchanged
  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, success_desc, "mock_univ_cost"));
  test::expect_contains(g.out.str(), "You need 15 universe action points");
  test::expect_eq(ctx.em.peek_universe()->get_AP(2), 10);

  // Set Univ AP to 20
  ctx.em.mutate_universe([](Universe& u) { u.set_AP(2, 20); });

  // Case 2: Handler returns false -> AP unchanged (still 20)
  GB::commands::CommandDescriptor fail_desc{
      .name = "mock_univ_fail",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_univ(15),
      .handler = &mock_failure_handler,
  };
  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, fail_desc, "mock_univ_fail"));
  test::expect_eq(ctx.em.peek_universe()->get_AP(2), 20);

  // Case 3: Handler returns true -> Success, 15 AP deducted
  g.out.str("");
  test::expect_true(
      GB::commands::dispatch_command(g, success_desc, "mock_univ_cost"));
  test::expect_eq(ctx.em.peek_universe()->get_AP(2), 5);

  ctx.verify_universe_invariants();
}

void test_dispatch_by_command_name() {
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2, .name = "TestRace"}));
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2});
  ctx.setup_game_obj(g, player_t{2});

  // Empty or whitespace-only line returns false
  test::expect_false(GB::commands::dispatch_command(g, ""));
  test::expect_false(GB::commands::dispatch_command(g, " \t\r\n"));

  // Unknown command name returns false
  test::expect_false(GB::commands::dispatch_command(g, "nonexistent_command"));

  // Known command ("treasury") dispatches through registry and succeeds
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(g, "treasury"));
  test::expect_contains(g.out.str(), "You have:");

  ctx.verify_universe_invariants();
}

void test_edge_cases_and_socket_outbox() {
  TestContext ctx;
  const auto races = ctx.with_races();

  RecordingSessionRegistry registry;
  registry.sessions = {
      SessionInfo{.player = races.empire, .governor = 1, .connected = true},
      SessionInfo{.player = races.nomad, .governor = 1, .connected = true},
      SessionInfo{.player = races.nomad, .governor = 2, .connected = false},
  };
  ctx.em.mutate_race(races.nomad, [](Race& r) { r.appoint_governor(2); });

  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // 1. Non-positive and missing player IDs are rejected by GameObj's
  //    constructor and set_player(), leaving g.player() unchanged.
  for (const player_t bad_player : {player_t{0}, player_t{-1}}) {
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)GameObj(ctx.em, registry, bad_player); });
    test::expect_throws<std::invalid_argument>(
        [&]() { g.set_player(bad_player); });
  }
  test::expect_throws<EntityNotFoundError>(
      [&]() { (void)GameObj(ctx.em, registry, player_t{999}); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { g.set_player(player_t{999}); });
  test::expect_eq(g.player(), races.empire);

  // 2. Missing star in star_control and FixedStar catches EntityNotFoundError
  g.set_scope_star(999);
  GB::commands::CommandDescriptor star_ctrl_desc{
      .name = "mock_star_ctrl_missing",
      .roles = {.star_control = true},
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = &mock_success_handler,
  };
  test::expect_false(GB::commands::dispatch_command(g, star_ctrl_desc,
                                                    "mock_star_ctrl_missing"));

  GB::commands::CommandDescriptor fixed_star_desc{
      .name = "mock_fixed_star_missing",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(1),
      .handler = &mock_success_handler,
  };
  test::expect_false(GB::commands::dispatch_command(g, fixed_star_desc,
                                                    "mock_fixed_star_missing"));
  g.set_scope_star(1);

  // 3. Null handler returns false
  GB::commands::CommandDescriptor null_handler_desc{
      .name = "mock_null",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = nullptr,
  };
  test::expect_false(
      GB::commands::dispatch_command(g, null_handler_desc, "mock_null"));

  // 4. Failed command rolls back both SQLite telegrams and staged SocketOutbox
  GB::commands::CommandDescriptor fail_outbox_desc{
      .name = "mock_fail_outbox",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        d_broadcast(game.session_registry, game.entity_manager, 4, 1,
                    "Leaked broadcast!\n");
        warn_player(game.session_registry, game.entity_manager, 3, 1,
                    "Leaked online warning!\n");
        // Disconnect (3, 1) temporarily to force an offline telegram for (3, 2)
        push_telegram(game.entity_manager, 3, 2, "Leaked offline telegram!\n");
        return false;
      },
  };
  registry.clear_notifications();
  test::expect_false(
      GB::commands::dispatch_command(g, fail_outbox_desc, "mock_fail_outbox"));
  test::expect_true(registry.notifications.empty());
  test::expect_eq(ctx.em.get_telegrams(races.nomad, 2).size(), 0u);

  // 5. Throwing command (transactional and non-transactional) rolls back outbox
  GB::commands::CommandDescriptor throw_txn_desc{
      .name = "mock_throw_txn",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        warn_player(game.session_registry, game.entity_manager, 3, 1,
                    "Leaked on exception!\n");
        throw std::runtime_error("boom");
      },
  };
  test::expect_throws<std::runtime_error>([&]() {
    GB::commands::dispatch_command(g, throw_txn_desc, "mock_throw_txn");
  });
  test::expect_true(registry.notifications.empty());

  GB::commands::CommandDescriptor throw_nontxn_desc{
      .name = "mock_throw_nontxn",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj&) -> bool {
        throw std::runtime_error("nontxn boom");
      },
      .transactional = false,
  };
  test::expect_throws<std::runtime_error>([&]() {
    GB::commands::dispatch_command(g, throw_nontxn_desc, "mock_throw_nontxn");
  });

  // 6. Successful command flushes outbox after commit and falls back to
  // push_telegram if a recipient disconnected before commit_outbox()
  GB::commands::CommandDescriptor commit_outbox_desc{
      .name = "mock_commit_outbox",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        warn_player(game.session_registry, game.entity_manager, 4, 1,
                    "Delivered live!\n");
        warn_player(game.session_registry, game.entity_manager, 3, 1,
                    "Fallback after disconnect!\n");
        static_cast<RecordingSessionRegistry&>(game.session_registry)
            .sessions[1]
            .connected = false;
        return true;
      },
  };
  test::expect_true(GB::commands::dispatch_command(g, commit_outbox_desc,
                                                   "mock_commit_outbox"));
  test::expect_true(registry.has_received(races.empire, "Delivered live!"));
  test::expect_eq(ctx.em.get_telegrams(races.nomad, 1).size(), 1u);

  ctx.verify_universe_invariants();
}

void test_json_dirty_entity_auto_emission() {
  TestContext ctx;
  const auto races = ctx.with_races();
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_star(1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. ASCII mode: mutations are not tracked or emitted as JSON
  g.set_ui_mode(UiMode::ASCII);
  GB::commands::CommandDescriptor ascii_cmd{
      .name = "ascii_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.entity_manager.mutate_star(1, [](Star& s) { s.set_gravity(2.0); });
        return true;
      },
  };
  g.out.clear();
  test::expect_true(GB::commands::dispatch_command(g, ascii_cmd, "ascii_cmd"));
  test::expect_true(g.out.str().empty());

  // 2. JSON mode with no mutations: dirty is empty, nothing emitted
  g.set_ui_mode(UiMode::JSON);
  GB::commands::CommandDescriptor noop_cmd{
      .name = "noop_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj&) -> bool {
        return true;
      },
  };
  g.out.clear();
  test::expect_true(GB::commands::dispatch_command(g, noop_cmd, "noop_cmd"));
  test::expect_true(g.out.str().empty());

  // 3. Command returns false: dirty entities cleared, nothing emitted
  GB::commands::CommandDescriptor fail_cmd{
      .name = "fail_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.entity_manager.mutate_star(1, [](Star& s) { s.set_gravity(3.0); });
        return false;
      },
  };
  g.out.clear();
  test::expect_false(GB::commands::dispatch_command(g, fail_cmd, "fail_cmd"));
  test::expect_true(g.out.str().empty());

  // 4. Exception handling:
  // 4a. UiMode::JSON with exception cleans up dirty entities and stops tracking
  GB::commands::CommandDescriptor throw_json_cmd{
      .name = "throw_json",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.entity_manager.mutate_star(1, [](Star& s) { s.set_gravity(4.0); });
        throw std::runtime_error("json boom");
      },
  };
  test::expect_throws<std::runtime_error>([&]() {
    GB::commands::dispatch_command(g, throw_json_cmd, "throw_json");
  });

  // 4b. UiMode::ASCII with exception (track_json_deltas == false)
  g.set_ui_mode(UiMode::ASCII);
  test::expect_throws<std::runtime_error>([&]() {
    GB::commands::dispatch_command(g, throw_json_cmd, "throw_json");
  });
  g.set_ui_mode(UiMode::JSON);

  // 5. Explored vs Unexplored Star and Planet
  // Make Star 2 and Planet 2,1 unexplored by races.empire
  ctx.em.mutate_star(2, [&](Star& s) { s.clear_explored_by(races.empire); });
  ctx.em.mutate_planet_and_sectors(2, 1, [&](Planet& p, SectorMap& smap) {
    smap.get({0, 0}).clear_owner();
    smap.get({0, 0}).set_popn_exact(0);
    p.sync_demographics(smap);
    p.clear_explored_by(races.empire);
  });

  GB::commands::CommandDescriptor star_planet_cmd{
      .name = "star_planet_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        // Star 1 (explored) and Star 2 (unexplored)
        game.entity_manager.mutate_star(1, [](Star& s) { s.set_gravity(1.1); });
        game.entity_manager.mutate_star(2, [](Star& s) { s.set_gravity(1.2); });
        // Planet 1,1 (explored) and Planet 2,1 (unexplored)
        game.entity_manager.mutate_planet(1, 1,
                                          [](Planet& p) { p.set_toxic(25); });
        game.entity_manager.mutate_planet(2, 1,
                                          [](Planet& p) { p.set_toxic(30); });
        return true;
      },
  };
  g.out.clear();
  test::expect_true(
      GB::commands::dispatch_command(g, star_planet_cmd, "star_planet_cmd"));
  std::string out = g.out.str();
  test::expect_contains(out, R"("type":"star")");
  test::expect_contains(out, R"("name":"Sol")");
  test::expect_false(out.contains(R"("name":"Vega")"));
  test::expect_contains(out, R"("type":"planet")");
  test::expect_contains(out, R"("name":"Earth")");
  test::expect_false(out.contains(R"("name":"Vega-Prime")"));

  // 6. Explored vs Unexplored Sectors
  GB::commands::CommandDescriptor sector_cmd{
      .name = "sector_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        // Sector on explored star/planet (1, 1)
        game.entity_manager.mutate_sectormap(
            1, 1, [](SectorMap& sm) { sm.get({0, 0}).set_fert(80); });
        // Sector on unexplored star/planet (2, 1)
        game.entity_manager.mutate_sectormap(
            2, 1, [](SectorMap& sm) { sm.get({0, 0}).set_fert(70); });
        return true;
      },
  };
  g.out.clear();
  test::expect_true(
      GB::commands::dispatch_command(g, sector_cmd, "sector_cmd"));
  out = g.out.str();
  test::expect_contains(out, R"("type":"sectors")");
  test::expect_contains(out, R"("snum":1)");
  test::expect_false(out.contains(R"("snum":2)"));

  // 7. Ships: visible, invisible, and deleted
  g_vis_sid = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                  .owned_by(races.empire)
                  .in_planet_orbit(1, 1)
                  .build();

  g_invis_sid = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                    .owned_by(races.nomad)
                    .in_deep_space()
                    .build();

  g_del_sid = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                  .owned_by(races.empire)
                  .in_planet_orbit(1, 1)
                  .build();

  g_del_invis_sid = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                        .owned_by(races.nomad)
                        .in_deep_space()
                        .build();

  GB::commands::CommandDescriptor ship_cmd{
      .name = "ship_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        // Mutate visible ship
        game.entity_manager.mutate_ship(g_vis_sid,
                                        [](Ship& s) { s.add_fuel(10.0); });
        // Mutate invisible ship
        game.entity_manager.mutate_ship(g_invis_sid,
                                        [](Ship& s) { s.add_fuel(5.0); });
        // Delete third ship
        {
          auto barrier = game.entity_manager.create_deletion_barrier();
          game.entity_manager.delete_ship(g_del_sid);
          game.entity_manager.delete_ship(g_del_invis_sid);
        }
        return true;
      },
  };
  g.out.clear();
  test::expect_true(GB::commands::dispatch_command(g, ship_cmd, "ship_cmd"));
  out = g.out.str();
  test::expect_contains(out, std::format(R"("id":{})", g_vis_sid.value));
  test::expect_false(
      out.contains(std::format(R"("id":{})", g_invis_sid.value)));
  test::expect_contains(
      out, std::format(R"("id":{},"alive":false)", g_del_sid.value));
  test::expect_false(
      out.contains(std::format(R"("id":{})", g_del_invis_sid.value)));

  // 8. Races: self vs foreign
  GB::commands::CommandDescriptor race_cmd{
      .name = "race_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.entity_manager.mutate_race(4, [](Race& r) { r.set_morale(50); });
        game.entity_manager.mutate_race(3, [](Race& r) { r.set_morale(60); });
        return true;
      },
  };
  g.set_god(false);
  g.out.clear();
  test::expect_true(GB::commands::dispatch_command(g, race_cmd, "race_cmd"));
  out = g.out.str();
  test::expect_contains(out, R"("type":"race")");
  test::expect_contains(out, R"("player":4)");
  test::expect_false(out.contains(R"("player":3)"));

  // 10. Block mutation
  GB::commands::CommandDescriptor block_cmd{
      .name = "block_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.entity_manager.mutate_block(
            4, [](Block& b) { b.set_name("AlliedForces"); });
        return true;
      },
  };
  g.out.clear();
  test::expect_true(GB::commands::dispatch_command(g, block_cmd, "block_cmd"));
  out = g.out.str();
  test::expect_contains(out, R"("type":"block")");
  test::expect_contains(out, R"("name":"AlliedForces")");

  // 11. Commod mutation and deletion across ScopeLevels (LEVEL_STAR,
  // LEVEL_PLAN, LEVEL_UNIV) Setup Star 2 position far enough for shipping cost
  // calculation
  ctx.em.mutate_star(2, [](Star& s) { s.set_coordinates({20000.0, 0.0}); });

  {
    auto commod1 = ctx.em.create_commod(races.nomad, 1, CommodType::RESOURCE,
                                        100, PlanetTarget{1, 1});
    commod1->place_bid(MarketBid{races.empire, 1, 500, PlanetTarget{1, 1}});
    g_c1_id = commod1->id();
  }

  {
    auto commod2 = ctx.em.create_commod(races.empire, 1, CommodType::FUEL, 200,
                                        PlanetTarget{1, 1});
    g_c2_id = commod2->id();
  }

  // 11a. LEVEL_STAR scope with star 2 as viewer location (calculates shipping
  // cost)
  g.set_scope_star(2);
  GB::commands::CommandDescriptor commod_star_cmd{
      .name = "commod_star",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.entity_manager.mutate_commod(g_c1_id, [&](Commod& c) {
          c.place_bid(MarketBid{game.player(), 1, 550, PlanetTarget{1, 1}});
        });
        return true;
      },
  };
  g.out.clear();
  test::expect_true(
      GB::commands::dispatch_command(g, commod_star_cmd, "commod_star"));
  out = g.out.str();
  test::expect_contains(out, R"("type":"market_lot")");
  test::expect_contains(out, std::format(R"("id":{})", g_c1_id));
  test::expect_contains(out, R"("dest_star":1)");
  test::expect_contains(out, R"("dest_planet":1)");
  test::expect_false(out.contains(R"("shipping_cost":0)"));

  // 11b. LEVEL_PLAN scope
  g.set_scope_planet(PlanetId{2, 1});
  GB::commands::CommandDescriptor commod_plan_cmd{
      .name = "commod_plan",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.entity_manager.mutate_commod(g_c1_id, [&](Commod& c) {
          c.place_bid(MarketBid{game.player(), 1, 610, PlanetTarget{1, 1}});
        });
        return true;
      },
  };
  g.out.clear();
  test::expect_true(
      GB::commands::dispatch_command(g, commod_plan_cmd, "commod_plan"));
  out = g.out.str();
  test::expect_contains(out, R"("type":"market_lot")");
  test::expect_contains(out, R"("dest_star":1)");

  // 11b2. In-system LEVEL_SHIP scope calculates shipping cost via
  // enclosing_star()
  const shipnum_t ship_in_star2 = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                                      .owned_by(races.empire, 1)
                                      .in_star_orbit(2)
                                      .build();
  g.set_scope_ship(ship_in_star2);
  GB::commands::CommandDescriptor commod_ship_cmd{
      .name = "commod_ship",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.entity_manager.mutate_commod(g_c1_id, [&](Commod& c) {
          c.place_bid(MarketBid{game.player(), 1, 680, PlanetTarget{1, 1}});
        });
        return true;
      },
  };
  g.out.clear();
  test::expect_true(
      GB::commands::dispatch_command(g, commod_ship_cmd, "commod_ship"));
  out = g.out.str();
  test::expect_contains(out, R"("type":"market_lot")");
  test::expect_false(out.contains(R"("shipping_cost":0)"));

  // 11c. LEVEL_UNIV scope with active and deleted commod
  g.set_scope_univ();
  GB::commands::CommandDescriptor commod_univ_cmd{
      .name = "commod_univ",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.entity_manager.mutate_commod(g_c1_id, [&](Commod& c) {
          c.place_bid(MarketBid{game.player(), 1, 750, PlanetTarget{1, 1}});
        });
        {
          auto barrier = game.entity_manager.create_deletion_barrier();
          game.entity_manager.delete_commod(g_c2_id);
        }
        return true;
      },
  };
  g.out.clear();
  test::expect_true(
      GB::commands::dispatch_command(g, commod_univ_cmd, "commod_univ"));
  out = g.out.str();
  test::expect_contains(out, std::format(R"("id":{})", g_c1_id));
  test::expect_contains(out, R"("shipping_cost":0)");
  test::expect_contains(out, std::format(R"("id":{},"active":false)", g_c2_id));

  // 12. Fixed AP deduction mutates star and emits updated StarView
  g.set_scope_star(1);
  GB::commands::CommandDescriptor ap_cmd{
      .name = "ap_cmd",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(5),
      .handler = [](GB::commands::CommandArgs, GameObj&) -> bool {
        return true;
      },
  };
  g.out.clear();
  test::expect_true(GB::commands::dispatch_command(g, ap_cmd, "ap_cmd"));
  out = g.out.str();
  test::expect_contains(out, R"("type":"star")");
  test::expect_contains(out, R"("name":"Sol")");

  ctx.verify_universe_invariants();
}

void test_guest_read_only_scope_enforcement() {
  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("GuestFederation", 100.0, true, player_t{2});
  world.add_race("Klingons", 100.0, false, player_t{3});
  ctx.with_populated_planet(1, 1, 2, 1000);
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(2);
    s.mark_inhabited_by(2);
    s.set_AP(2, 10);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.mark_explored_by(2); });
  const auto sid = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                       .owned_by(2, 1)
                       .named("GuestProbe")
                       .in_planet_orbit(1, 1)
                       .with_crew(10, 0)
                       .build();

  RecordingSessionRegistry registry;
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Read-only modes (including examine and silenced Guest broadcasts)
  // succeed under Guest ReadOnlyScope with zero DB writes and zero live socket
  // leaks
  const std::string examine_cmd = std::format("examine #{}", sid);
  const auto before = ctx.db.total_changes();
  registry.clear_notifications();
  for (const std::string_view cmd : {
           std::string_view{"order"},
           std::string_view{"technology"},
           std::string_view{"mobilize"},
           std::string_view{"route"},
           std::string_view{"read"},
           std::string_view{"read news"},
           std::string_view{"toggle"},
           std::string_view{"build ?"},
           std::string_view{"stars"},
           std::string_view{"help"},
           std::string_view{"cs /Sol/Earth"},
           std::string_view{examine_cmd},
           std::string_view{"announce Silent Guest"},
           std::string_view{"broadcast Silent Guest"},
       }) {
    g.out.clear();
    test::expect_true(
        GB::commands::dispatch_command(g, cmd),
        std::format("Guest read-only '{}' failed: {}", cmd, g.out.str()));
  }
  test::expect_eq(ctx.db.total_changes(), before);
  test::expect_true(registry.notifications.empty());

  // 2. Mutating modes without .no_guests abort cleanly (ASCII & JSON),
  // truncating partial g.out headers and rolling back outbox & transactions
  const std::array<std::string, 7> mutating_cmds{{
      std::format("order #{} evade on", sid),
      "technology 500",
      "mobilize 50",
      "toxicity 50",
      "route 1 /Sol/Earth",
      "motto Hacked",
      "post Hacked",
  }};
  for (UiMode mode : {UiMode::ASCII, UiMode::JSON}) {
    g.set_ui_mode(mode);
    for (const auto& cmd : mutating_cmds) {
      g.out.clear();
      test::expect_false(GB::commands::dispatch_command(g, cmd));
      test::expect_contains(g.out.str(),
                            "Guest races cannot modify game state.");
      test::expect_false(g.out.str().contains("Ship Orders"));
    }
  }
  g.set_ui_mode(UiMode::ASCII);

  // Fixed-AP command + staged notification rolls back outbox and deducts 0 AP
  GB::commands::CommandDescriptor fixed_ap_cmd{
      .name = "guest_fixed_ap",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(2),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        game.session_registry.notify_race(3, "leaked");
        return true;
      },
  };
  g.out.clear();
  test::expect_false(
      GB::commands::dispatch_command(g, fixed_ap_cmd, "guest_fixed_ap"));
  test::expect_true(registry.notifications.empty());
  test::expect_eq(ctx.em.peek_star(1)->AP(2), 10U);
  test::expect_false(ctx.em.peek_ship(sid)->protect().evade);
  test::expect_eq(ctx.db.total_changes(), before);

  // 3. Deity override (!g.god()) bypasses Guest read-only enforcement AND
  // FixedStar/FixedUniv AP pre-checks and deductions (including at snum == 0)
  g.set_god(true);
  g.set_scope_univ();
  test::expect_true(
      GB::commands::dispatch_command(g, fixed_ap_cmd, "guest_fixed_ap"));
  test::expect_false(registry.notifications.empty());
  test::expect_eq(ctx.em.peek_star(1)->AP(2), 10U);
  g.set_scope_star(1);

  // 4. Non-Guest internal ReadOnlyError rethrows fail-fast instead of masking
  g.set_god(false);
  ctx.em.mutate_race(2, [](Race& r) { r.set_role(RaceRole::Mortal); });
  GB::commands::CommandDescriptor buggy_ro_cmd{
      .name = "buggy_ro",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        auto guard = game.entity_manager.create_read_only_scope();
        game.entity_manager.mutate_star(1, [](Star& s) { s.set_AP(2, 99); });
        return true;
      },
  };
  test::expect_throws<ReadOnlyError>(
      [&] { GB::commands::dispatch_command(g, buggy_ro_cmd, "buggy_ro"); });
  test::expect_eq(ctx.em.peek_star(1)->AP(2), 10U);
}

void test_access_denied_truncates_partial_output() {
  TestContext ctx;
  const auto races = ctx.with_races();

  const shipnum_t shuttle_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                   .owned_by(races.empire, 1)
                                   .landed_on(1, 1, {0, 0})
                                   .with_resource(0)
                                   .build();
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.ensure_colony(races.empire).deposit(CommodType::RESOURCE, 100);
    p.enslave_to(races.nomad);
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_planet(PlanetId{1, 1});

  for (UiMode mode : {UiMode::ASCII, UiMode::JSON}) {
    g.set_ui_mode(mode);
    g.out.clear();
    const auto changes_before = ctx.db.total_changes();
    test::expect_false(GB::commands::dispatch_command(
        g, std::format("load #{} r 10", shuttle_id)));
    test::expect_eq(ctx.db.total_changes(), changes_before);
    test::expect_contains(g.out.str(), "This planet is enslaved to player 3.");
    // Partial docking header output prior to AccessDeniedError must be
    // truncated
    test::expect_false(g.out.str().contains("(0,0)"));
  }

  ctx.verify_universe_invariants();

  // Interim: Deity bypasses both require_not_foreign_enslaved (load on
  // foreign-enslaved planet) and require_star_control (cross-star autoreport)
  // until Step 4.4/4.5 blocks Deity from gameplay commands and removes those
  // bypasses.
  g.set_ui_mode(UiMode::ASCII);
  ctx.setup_game_obj(g, races.deity, 1);
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.ensure_colony(races.deity).deposit(CommodType::RESOURCE, 50);
  });
  const shipnum_t deity_shuttle =
      TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
          .owned_by(races.deity, 1)
          .landed_on(1, 1, {0, 0})
          .build();
  g.set_scope_planet(PlanetId{1, 1});
  test::expect_true(GB::commands::dispatch_command(
      g, std::format("load #{} r 5", deity_shuttle)));
  g.set_scope_star(1);
  test::expect_true(
      GB::commands::dispatch_command(g, "autoreport /Vega/Vega-Prime"));
}

void test_usage_error_and_command_args() {
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_star(1, [&](Star& s) { s.set_AP(races.empire, 10); });

  RecordingSessionRegistry registry;
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_star(1);

  GB::commands::CommandDescriptor args_cmd{
      .name = "mock_args_reader",
      .scopes = GB::commands::AllowedScopes::any(),
      .min_args = 1,
      .syntax = "mock_args_reader <target> <delta> <count> <limit> <rate>",
      .handler = [](GB::commands::CommandArgs args, GameObj& game) -> bool {
        const auto target = args.word("target");
        const int delta = args.integer<int>("delta");
        const int count = args.positive<int>("count");
        const int limit = args.non_negative<int>("limit");
        const Percentage rate = args.percentage("rate");
        args.expect_end();
        game.out << std::format("{} {} {} {} {}\n", target, delta, count, limit,
                                rate.value());
        return true;
      },
  };

  // Happy path + every standardized UsageError failure mode
  g.out.str("");
  test::expect_true(GB::commands::dispatch_command(
      g, args_cmd, "mock_args_reader sol -3 2 0 75"));
  test::expect_eq(g.out.str(), "sol -3 2 0 75\n");

  const std::array<std::pair<std::string_view, std::string_view>, 6> bad_cases{{
      {"mock_args_reader", "Missing target."},
      {"mock_args_reader sol x 2 0 75", "Invalid delta: expected an integer."},
      {"mock_args_reader sol -3 0 0 75",
       "Invalid count: expected a positive integer."},
      {"mock_args_reader sol -3 2 -1 75",
       "Invalid limit: expected a non-negative integer."},
      {"mock_args_reader sol -3 2 0 101",
       "Invalid rate: expected a percentage from 0 to 100."},
      {"mock_args_reader sol -3 2 0 75 extra", "Too many arguments."},
  }};
  for (const auto& [cmd, expected] : bad_cases) {
    g.out.str("");
    test::expect_false(GB::commands::dispatch_command(g, args_cmd, cmd));
    test::expect_contains(g.out.str(), expected);
    test::expect_contains(
        g.out.str(),
        "Syntax: mock_args_reader <target> <delta> <count> <limit> <rate>");
  }

  // Empty syntax omits trailing "Syntax:" line
  GB::commands::CommandDescriptor no_syntax_cmd{
      .name = "mock_no_syntax",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs args, GameObj&) -> bool {
        std::ignore = args.word("item");
        return true;
      },
  };
  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_command(g, no_syntax_cmd, "mock_no_syntax"));
  test::expect_eq(g.out.str(), "Missing item.\n");

  // Full rollback, outbox discard, output truncation, and single-envelope JSON
  GB::commands::CommandDescriptor rollback_cmd{
      .name = "mock_rollback",
      .scopes = GB::commands::AllowedScopes::any(),
      .ap = GB::commands::APCost::fixed_star(2),
      .syntax = "mock_rollback <amount>",
      .handler = [](GB::commands::CommandArgs args, GameObj& game) -> bool {
        game.out << "partial header";
        game.entity_manager.mutate_star(1, [](Star& s) { s.set_gravity(9.5); });
        game.session_registry.notify_race(3, "leaked");
        std::ignore = args.positive<int>("amount");
        return true;
      },
  };
  const double orig_gravity = ctx.em.peek_star(1)->gravity();
  for (UiMode mode : {UiMode::ASCII, UiMode::JSON}) {
    g.set_ui_mode(mode);
    g.out.clear();
    registry.clear_notifications();
    test::expect_false(
        GB::commands::dispatch_command(g, rollback_cmd, "mock_rollback 0"));
    test::expect_false(g.out.str().contains("partial header"));
    test::expect_contains(g.out.str(),
                          "Invalid amount: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: mock_rollback <amount>");
    if (mode == UiMode::JSON) {
      test::expect_count(g.out.str(), R"("type":"message")", 1);
      test::expect_false(g.out.str().contains(R"("type":"star")"));
    }
    test::expect_true(registry.notifications.empty());
    test::expect_eq(ctx.em.peek_star(1)->AP(races.empire), 10U);
    test::expect_eq(ctx.em.peek_star(1)->gravity(), orig_gravity);
    test::expect_eq(&g.race(), ctx.em.peek_race(races.empire));
  }
  g.set_ui_mode(UiMode::ASCII);

  // Fail-fast EntityNotFoundError is NOT swallowed by CommandRejected catch
  GB::commands::CommandDescriptor corrupt_cmd{
      .name = "mock_corrupt",
      .scopes = GB::commands::AllowedScopes::any(),
      .handler = [](GB::commands::CommandArgs, GameObj& game) -> bool {
        std::ignore = game.entity_manager.peek_star(999);
        return true;
      },
  };
  test::expect_throws<EntityNotFoundError>([&]() {
    (void)GB::commands::dispatch_command(g, corrupt_cmd, "mock_corrupt");
  });
  ctx.setup_game_obj(g, races.empire, 1);

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_role_god_only();
  test_role_no_guests();
  test_role_leader_only();
  test_role_star_control();
  test_scope_validation();
  test_argument_validation();
  test_fixed_star_ap_transactions();
  test_fixed_univ_ap_transactions();
  test_dispatch_by_command_name();
  test_edge_cases_and_socket_outbox();
  test_json_dirty_entity_auto_emission();
  test_guest_read_only_scope_enforcement();
  test_access_denied_truncates_partial_output();
  test_usage_error_and_command_args();

  std::println(std::cout, "✓ dispatch_pipeline_test passed!");
  return 0;
}
