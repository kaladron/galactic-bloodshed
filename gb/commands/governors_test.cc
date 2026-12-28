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
  GameObj g(ctx.em, registry, player_t{1}, governor_t{1});

  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_success(g, "governors");
  test::expect_contains(g.out.str(), "Password");
  test::expect_contains(g.out.str(), "leadpass");
  test::expect_contains(g.out.str(), format_timestamp(1'000'000));

  g.out.str("");
  ctx.setup_game_obj(g, 1, 2);
  ctx.assert_dispatch_success(g, "governors");
  test::expect_false(g.out.str().contains("Password"));
  test::expect_false(g.out.str().contains("leadpass"));
  test::expect_false(g.out.str().contains(format_timestamp(1'000'000)));

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_success(g, "governors");
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("name":"GovOne")");

  g.out.str("");
  ctx.setup_game_obj(g, 1, 2);
  ctx.assert_dispatch_success(g, "governors");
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
  GameObj g(ctx.em, registry, player_t{1}, governor_t{1});
  ctx.setup_game_obj(g, 1, 1);

  for (const std::string_view bad_gov : {"abc", "0"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(
        g, std::format("governors {} password newpass", bad_gov));
    test::expect_contains(g.out.str(),
                          "Invalid governor: expected a positive integer.");
    test::expect_contains(g.out.str(),
                          "Syntax: governors [<gov> password <password>]");
  }

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "governors 2");
  test::expect_contains(g.out.str(), "Expected 'password'.");
  test::expect_contains(g.out.str(),
                        "Syntax: governors [<gov> password <password>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "governors 2 bogus newpass");
  test::expect_contains(g.out.str(), "Expected 'password'.");
  test::expect_contains(g.out.str(),
                        "Syntax: governors [<gov> password <password>]");

  g.out.str("");
  const auto before_inactive = ctx.db.total_changes();
  ctx.assert_dispatch_rejected(g, "governors 9 password newpass");
  test::expect_contains(g.out.str(), "That governor is inactive");
  test::expect_eq(ctx.db.total_changes(), before_inactive);

  g.out.str("");
  ctx.setup_game_obj(g, 1, 2);
  ctx.assert_dispatch_rejected(g, "governors 1 password hacked");
  test::expect_contains(g.out.str(), "You can only change your own password");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "governors 2 password");
  test::expect_contains(g.out.str(), "Missing password.");
  test::expect_contains(g.out.str(),
                        "Syntax: governors [<gov> password <password>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "governors 2 password foo bar");
  test::expect_contains(g.out.str(),
                        "Syntax: governors [<gov> password <password>]");

  g.out.str("");
  ctx.assert_dispatch_success(g, "governors 2 password selfpass");
  test::expect_contains(g.out.str(), "Password changed.");
  test::expect_eq(ctx.em.peek_race(1)->governor(2).password, "selfpass");

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_success(g, "governors 2 password newpass");
  test::expect_eq(ctx.em.peek_race(1)->governor(2).password, "newpass");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Password changed.");
  test::expect_contains(g.out.str(), R"("type":"race")");
  g.set_ui_mode(UiMode::ASCII);

  ctx.em.mutate_race(1, [](Race& r) { r.set_role(RaceRole::Guest); });
  g.out.str("");
  const auto before_guest = ctx.db.total_changes();
  ctx.assert_dispatch_rejected(g, "governors 2 password evennewer");
  test::expect_contains(g.out.str(), "Guest races cannot change passwords");
  test::expect_eq(ctx.db.total_changes(), before_guest);
}

void test_governors_visibility_and_finances() {
  TestContext ctx;
  const auto races = ctx.with_races();
  constexpr std::time_t leader_login = 1'100'000;
  constexpr std::time_t gov2_login = 1'200'000;
  constexpr std::time_t gov3_login = 1'300'000;

  ctx.em.mutate_race(races.empire, [&](Race& r) {
    r.leader().name = "Prime";
    r.leader().password = "primepw";
    r.leader().login = leader_login;
    r.leader().set_money(11111);
    r.leader().record_tax_income(101);
    r.leader().set_default_scope_planet(PlanetId{1, 1});

    r.appoint_governor(2, {.name = "GovTwo", .password = "twopw"});
    auto& g2 = r.governor(2);
    g2.login = gov2_login;
    g2.set_money(22222);
    g2.record_tax_income(202);
    g2.set_default_scope_star(2);

    r.appoint_governor(3, {.name = "GovThree", .password = "threepw"});
    auto& g3 = r.governor(3);
    g3.login = gov3_login;
    g3.set_money(33333);
    g3.record_tax_income(303);
    g3.set_default_scope_planet(PlanetId{2, 1});
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});

  // Leader sees all governors' balances, logins, and passwords (ASCII & JSON)
  ctx.setup_game_obj(g, races.empire, 1);
  g.out.str("");
  ctx.assert_dispatch_success(g, "governors");
  for (const std::string_view expected :
       {"Prime", "GovTwo", "GovThree", "11111", "22222", "33333", "primepw",
        "twopw", "threepw"}) {
    test::expect_contains(g.out.str(), expected);
  }
  test::expect_contains(g.out.str(), format_timestamp(leader_login));
  test::expect_contains(g.out.str(), format_timestamp(gov2_login));
  test::expect_contains(g.out.str(), format_timestamp(gov3_login));

  // Subordinate governor 2 sees all names, only its own money/login in ASCII
  ctx.setup_game_obj(g, races.empire, 2);
  g.out.str("");
  ctx.assert_dispatch_success(g, "governors");
  const std::string sub_ascii = g.out.str();
  for (const std::string_view expected :
       {"Prime", "GovTwo", "GovThree", "22222"}) {
    test::expect_contains(sub_ascii, expected);
  }
  test::expect_contains(sub_ascii, format_timestamp(gov2_login));
  for (const std::string_view hidden :
       {"11111", "33333", "primepw", "twopw", "threepw"}) {
    test::expect_not_contains(sub_ascii, hidden);
  }
  test::expect_not_contains(sub_ascii, format_timestamp(leader_login));
  test::expect_not_contains(sub_ascii, format_timestamp(gov3_login));

  // JSON governors and JSON treasury also omit other governors' private fields
  g.set_ui_mode(UiMode::JSON);
  for (const std::string_view cmd : {"governors", "treasury"}) {
    g.out.str("");
    ctx.assert_dispatch_success(g, cmd);
    const std::string json = g.out.str();
    test::expect_contains(json, R"("name":"Prime")");
    test::expect_contains(json, R"("name":"GovThree")");
    test::expect_contains(json, R"("money":22222)");
    test::expect_contains(json, R"("income":202)");
    test::expect_contains(json, R"("last_login":1200000)");
    test::expect_contains(json, R"("default_star":2)");
    for (const std::string_view hidden :
         {R"("money":11111)", R"("money":33333)", R"("income":101)",
          R"("income":303)", R"("last_login":1100000)",
          R"("last_login":1300000)", R"("default_star":1)"}) {
      test::expect_not_contains(json, hidden);
    }
  }

  // Foreign race running whois / governors never receives empire's roster
  ctx.setup_game_obj(g, races.nomad, 1);
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "governors");
  test::expect_not_contains(g.out.str(), "GovTwo");
  test::expect_not_contains(g.out.str(), "22222");

  // Deity (even with governor != 1 in ASCII) sees all rows' private fields
  ctx.em.mutate_race(races.deity, [&](Race& r) {
    r.leader().set_money(44444);
    r.leader().login = leader_login;
    r.appoint_governor(2, {.name = "DeitySub", .password = "subpw"});
  });
  ctx.setup_game_obj(g, races.deity, 2);
  g.set_ui_mode(UiMode::ASCII);
  g.out.str("");
  ctx.assert_dispatch_success(g, "governors");
  test::expect_contains(g.out.str(), "44444");
  test::expect_contains(g.out.str(), format_timestamp(leader_login));

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_governors_list();
  test_password_change_validation_and_modes();
  test_governors_visibility_and_finances();

  std::println(std::cout, "✓ governors_test passed!");
  return 0;
}
