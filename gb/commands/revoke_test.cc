// SPDX-License-Identifier: Apache-2.0

/// \file revoke_test.cc
/// \brief Unit tests for revoke command.

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_revoke_validation_and_transfers() {
  TestContext ctx;
  Race race = make_test_race(
      {.player = 2, .name = "TestRace", .gov_password = "leadpass"});
  race.appoint_governor(2, {.password = "secret123", .money = 450});
  race.appoint_governor(3, {.password = "secret789", .money = 100});
  ctx.em.create_race(race);

  RecordingSessionRegistry registry;
  registry.sessions = {
      SessionInfo{.player = 2, .governor = 1, .connected = true},
      SessionInfo{.player = 2, .governor = 2, .connected = true},
  };
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);

  ctx.assert_dispatch_rejected(g, "revoke 2");
  test::expect_contains(g.out.str(),
                        "Syntax: revoke <gov> <password> [<target>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "revoke 2 secret123 3 extra");
  test::expect_contains(g.out.str(),
                        "Syntax: revoke <gov> <password> [<target>]");

  for (const std::string_view bad_gov : {"abc", "0"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g,
                                 std::format("revoke {} secret123", bad_gov));
    test::expect_contains(g.out.str(),
                          "Invalid governor: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: revoke ");
  }

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "revoke 1 leadpass");
  test::expect_contains(g.out.str(), "You can't revoke your leadership!");

  for (const std::string_view bad_target : {"abc", "0"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(
        g, std::format("revoke 2 secret123 {}", bad_target));
    test::expect_contains(
        g.out.str(), "Invalid target governor: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: revoke ");
  }

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "revoke 9 secret123");
  test::expect_contains(g.out.str(), "That governor is not active");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "revoke 2 wrongpass");
  test::expect_contains(g.out.str(), "Incorrect password");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "revoke 2 secret123 9");
  test::expect_contains(g.out.str(), "Bad target governor");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "revoke 2 secret123 2");
  test::expect_contains(g.out.str(), "Bad target governor");
  test::expect_true(registry.is_connected(2, 2));

  g.out.str("");
  ctx.setup_game_obj(g, 2, 2);
  ctx.assert_dispatch_rejected(g, "revoke 3 secret789");
  test::expect_contains(g.out.str(),
                        "Only the leader (Governor 1) may use this command");

  ctx.setup_game_obj(g, 2, 1);
  Star s{1, "Sol"};
  s.set_planet_name(1, "Earth");
  s.set_governor(player_t{2}, governor_t{2});
  Planet p(PlanetId{1, 1}, PlanetType::EARTH);
  SectorMap smap(p);
  ctx.em.create_star(s);
  ctx.em.create_planet(std::move(p), std::move(smap));
  {
    auto ship1 = ctx.em.create_ship(ShipType::OTYPE_FACTORY,
                                    Recipient{player_t{2}, Race::leader_id});
    ship1->admin_override_alive(true);
    ship1.save();
    auto ship2 = ctx.em.create_ship(ShipType::OTYPE_FACTORY,
                                    Recipient{player_t{2}, governor_t{2}});
    ship2->admin_override_alive(true);
    ship2.save();
  }
  {
    auto barrier = ctx.em.create_deletion_barrier();
    ctx.em.delete_ship(1);
  }
  {
    auto commod = ctx.em.create_commod(2, 2, CommodType::RESOURCE, 20,
                                       PlanetTarget{1, 1});
    commod.save();
    auto untouched =
        ctx.em.create_commod(2, 1, CommodType::FUEL, 30, PlanetTarget{1, 1});
    untouched.save();
  }

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "revoke 2 secret123 3");
  test::expect_false(ctx.em.peek_race(2)->has_governor(2));
  test::expect_eq(ctx.em.peek_race(2)->governor(3).money(), money_t{550});
  test::expect_eq(ctx.em.peek_star(1)->governor(2), governor_t{3});
  test::expect_eq(ctx.em.peek_ship(2)->governor(), governor_t{3});
  test::expect_eq(ctx.em.peek_commod(1)->governor(), governor_t{3});
  test::expect_eq(ctx.em.peek_commod(2)->governor(), governor_t{1});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Done.");
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("id":1,"active":true)");
  test::expect_false(g.out.str().contains(R"("id":2,"active":true)"));
  test::expect_false(registry.is_connected(2, 2));
  test::expect_true(registry.is_connected(2, 1));
  test::expect_true(
      registry.has_received(2, "Your governorship has been revoked."));

  g.set_ui_mode(UiMode::ASCII);
  g.out.str("");
  ctx.assert_dispatch_success(g, "revoke 3 secret789");
  test::expect_contains(g.out.str(), "Done.");
  test::expect_false(ctx.em.peek_race(2)->has_governor(3));
  test::expect_eq(ctx.em.peek_race(2)->leader().money(), money_t{550});

  ctx.em.mutate_race(2, [](Race& r) { r.set_role(RaceRole::Guest); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "revoke 2 secret123");
  test::expect_contains(g.out.str(), "Guest races cannot use this command");
}

}  // namespace

int main() {
  test_revoke_validation_and_transfers();

  std::println(std::cout, "✓ revoke_test passed!");
  return 0;
}
