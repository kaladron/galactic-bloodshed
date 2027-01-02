// SPDX-License-Identifier: Apache-2.0

/// \file appoint_test.cc
/// \brief Unit tests for appoint command.

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_appoint_validation_and_modes() {
  TestContext ctx;
  Race race = make_test_race(
      {.player = 2, .name = "TestRace", .gov_password = "leadpass"});
  ctx.em.create_race(race);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);

  ctx.assert_dispatch_rejected(g, "appoint");
  test::expect_contains(g.out.str(), "Syntax: appoint [<gov>] <password>");

  for (const std::string_view bad_gov : {"abc", "0"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g,
                                 std::format("appoint {} secret123", bad_gov));
    test::expect_contains(g.out.str(),
                          "Invalid governor: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: appoint [<gov>] <password>");
  }

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "appoint 1 secret123");
  test::expect_contains(g.out.str(), "already appointed");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "appoint 2 foo bar");
  test::expect_contains(g.out.str(), "Syntax: appoint [<gov>] <password>");

  g.out.str("");
  ctx.assert_dispatch_success(g, "appoint 2 secret123");
  test::expect_contains(g.out.str(), "Governor activated.");
  test::expect_true(ctx.em.peek_race(2)->has_governor(2));
  test::expect_eq(ctx.em.peek_race(2)->governor(2).password, "secret123");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "appoint 2 secret123");
  test::expect_contains(g.out.str(), "already appointed");

  g.out.str("");
  ctx.setup_game_obj(g, 2, 2);
  ctx.assert_dispatch_rejected(g, "appoint 3 secret456");
  test::expect_contains(g.out.str(),
                        "Only the leader (Governor 1) may use this command");

  ctx.setup_game_obj(g, 2, 1);
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "appoint autopass");
  test::expect_true(ctx.em.peek_race(2)->has_governor(3));
  test::expect_eq(ctx.em.peek_race(2)->governor(3).password, "autopass");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Governor 3 activated.");
  test::expect_contains(g.out.str(), R"("type":"race")");

  g.out.str("");
  ctx.assert_dispatch_success(g, "appoint 4 explicitpass");
  test::expect_true(ctx.em.peek_race(2)->has_governor(4));
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Governor activated.");
  test::expect_contains(g.out.str(), R"("type":"race")");
  g.set_ui_mode(UiMode::ASCII);

  ctx.em.mutate_race(2, [](Race& r) { r.set_role(RaceRole::Guest); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "appoint 5 guestpass");
  test::expect_contains(g.out.str(), "Guest races cannot use this command");
}

void test_appoint_limits_and_persistence() {
  TestContext ctx;
  const TestRaces races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, governor_t{1});

  const std::string expected_range =
      std::format("Governor ID must be between 2 and {}.", MAX_GOVERNOR_ID);
  for (const std::string_view bad_id : {"2147483647", "100"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, std::format("appoint {} pw", bad_id));
    test::expect_contains(g.out.str(), expected_range);
    test::expect_contains(g.out.str(), "Syntax: appoint [<gov>] <password>");
  }

  // Appointing MAX_GOVERNOR_ID then auto-assigning picks lowest unused >= 2
  // instead of overflowing or overwriting Governor 2
  g.out.str("");
  ctx.assert_dispatch_success(g, "appoint 2 keepme");
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("appoint {} maxpass", MAX_GOVERNOR_ID));
  g.out.str("");
  ctx.assert_dispatch_success(g, "appoint autopass");
  test::expect_contains(g.out.str(), "Governor 3 activated.");
  test::expect_eq(ctx.em.peek_race(races.empire)->governor(2).password,
                  "keepme");

  // Revoking Governor 2 lets the next auto-assign reuse slot 2
  ctx.em.mutate_race(races.empire, [](Race& r) { r.revoke_governor(2); });
  g.out.str("");
  ctx.assert_dispatch_success(g, "appoint reusepass");
  test::expect_contains(g.out.str(), "Governor 2 activated.");

  // Fill up to MAX_GOVERNORS and confirm both auto and explicit appoints fail
  ctx.em.mutate_race(races.empire, [](Race& r) {
    while (r.active_governors().size() < MAX_GOVERNORS) {
      r.appoint_governor({.password = "fillpass"});
    }
  });
  const std::string expected_cap =
      std::format("Maximum number of governors ({}) reached.", MAX_GOVERNORS);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "appoint overauto");
  test::expect_contains(g.out.str(), expected_cap);

  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("appoint {} overexplicit", MAX_GOVERNOR_ID - 1));
  test::expect_contains(g.out.str(), expected_cap);

  // Verify persistence across cache clear and global invariants
  ctx.em.clear_cache();
  const Race& reloaded = *ctx.em.peek_race(races.empire);
  test::expect_eq(reloaded.active_governors().size(), MAX_GOVERNORS);
  test::expect_true(reloaded.has_governor(governor_t{MAX_GOVERNOR_ID}));
  test::expect_false(reloaded.has_governor(governor_t{MAX_GOVERNOR_ID - 1}));
  test::expect_eq(reloaded.governor(2).password, "reusepass");
  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_appoint_validation_and_modes();
  test_appoint_limits_and_persistence();

  std::println(std::cout, "✓ appoint_test passed!");
  return 0;
}
