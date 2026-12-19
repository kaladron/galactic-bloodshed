// SPDX-License-Identifier: Apache-2.0

/// \file governors_test.cc
/// \brief Unit tests for governors command.

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_governors_list() {
  TestContext ctx;
  Race race = make_test_race(
      {.player = 1, .name = "TestRace", .gov_password = "leadpass"});
  race.leader().login = 1'000'000;
  race.appoint_governor(2, {.name = "GovOne", .password = "gov1pass"});
  ctx.em.create_race(race);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);

  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_success(g, {"governors"});
  test::expect_contains(g.out.str(), "Password");
  test::expect_contains(g.out.str(), "leadpass");
  test::expect_contains(g.out.str(), format_timestamp(1'000'000));

  g.out.str("");
  ctx.setup_game_obj(g, 1, 2);
  ctx.assert_dispatch_success(g, {"governors"});
  test::expect_false(g.out.str().contains("Password"));
  test::expect_false(g.out.str().contains("leadpass"));

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_success(g, {"governors"});
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("name":"GovOne")");

  g.out.str("");
  ctx.setup_game_obj(g, 1, 2);
  ctx.assert_dispatch_success(g, {"governors"});
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("name":"GovOne")");
}

void test_password_change_validation_and_modes() {
  TestContext ctx;
  Race race = make_test_race(
      {.player = 1, .name = "TestRace", .gov_password = "leadpass"});
  race.appoint_governor(2, {.password = "oldpass"});
  ctx.em.create_race(race);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);

  for (const std::string_view bad_gov : {"abc", "0"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(
        g, {"governors", std::string{bad_gov}, "password", "newpass"});
    test::expect_contains(g.out.str(),
                          "Invalid governor: expected a positive integer.");
    test::expect_contains(g.out.str(),
                          "Syntax: governors [<gov> password <password>]");
  }

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"governors", "2"});
  test::expect_contains(g.out.str(), "Expected 'password'.");
  test::expect_contains(g.out.str(),
                        "Syntax: governors [<gov> password <password>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"governors", "2", "bogus", "newpass"});
  test::expect_contains(g.out.str(), "Expected 'password'.");
  test::expect_contains(g.out.str(),
                        "Syntax: governors [<gov> password <password>]");

  g.out.str("");
  const auto before_inactive = ctx.db.total_changes();
  ctx.assert_dispatch_rejected(g, {"governors", "9", "password", "newpass"});
  test::expect_contains(g.out.str(), "That governor is inactive");
  test::expect_eq(ctx.db.total_changes(), before_inactive);

  g.out.str("");
  ctx.setup_game_obj(g, 1, 2);
  ctx.assert_dispatch_rejected(g, {"governors", "1", "password", "hacked"});
  test::expect_contains(g.out.str(), "You can only change your own password");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"governors", "2", "password"});
  test::expect_contains(g.out.str(), "Missing password.");
  test::expect_contains(g.out.str(),
                        "Syntax: governors [<gov> password <password>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"governors", "2", "password", ""});
  test::expect_contains(g.out.str(), "non-empty and contain no whitespace");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"governors", "2", "password", "bad pass"});
  test::expect_contains(g.out.str(), "non-empty and contain no whitespace");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"governors", "2", "password", "foo", "bar"});
  test::expect_contains(g.out.str(),
                        "Syntax: governors [<gov> password <password>]");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"governors", "2", "password", "selfpass"});
  test::expect_contains(g.out.str(), "Password changed.");
  test::expect_eq(ctx.em.peek_race(1)->governor(2).password, "selfpass");

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_success(g, {"governors", "2", "password", "newpass"});
  test::expect_eq(ctx.em.peek_race(1)->governor(2).password, "newpass");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Password changed.");
  test::expect_contains(g.out.str(), R"("type":"race")");
  g.set_ui_mode(UiMode::ASCII);

  ctx.em.mutate_race(1, [](Race& r) { r.set_role(RaceRole::Guest); });
  g.out.str("");
  const auto before_guest = ctx.db.total_changes();
  ctx.assert_dispatch_rejected(g, {"governors", "2", "password", "evennewer"});
  test::expect_contains(g.out.str(), "Guest races cannot change passwords");
  test::expect_eq(ctx.db.total_changes(), before_guest);
}

}  // namespace

int main() {
  test_governors_list();
  test_password_change_validation_and_modes();

  std::println(std::cout, "✓ governors_test passed!");
  return 0;
}
