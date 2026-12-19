// SPDX-License-Identifier: Apache-2.0

/// \file disarm_test.cc
/// \brief Unit tests for the disarm command and sector militia demobilization.

import gb.entities;
import gb.services;
import gb.presentation;
import test;
import commands;
import std;

namespace {

constexpr player_t p1 = 2;

void test_disarm_command() {
  std::println(std::cout,
               "Test: disarm command dispatch, MC/DC, and JSON output");
  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder(ctx).add_race("Federation", 100.0, false, p1);

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(p1);
    s.mark_inhabited_by(p1);
    s.set_AP(p1, 50);
  });

  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& sect = smap.get(Coordinates{5, 5});
    sect.set_owner(p1);
    sect.set_popn_exact(900);
    sect.set_troops(100);
    sect.set_condition(SectorType::SEC_MOUNT);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.mark_explored_by(p1);
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);

  // 1. Scope rejection at STAR scope
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"disarm", "5,5", "50"});
  test::expect_contains(g.out.str(), "Invalid scope for this command.");

  // 2. Bad sector format, illegal coordinates, unowned sector
  g.set_scope_planet(1, 1);

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"disarm", "bad_coords", "10"});
  test::expect_contains(g.out.str(), "Bad format for sector.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"disarm", "99,99", "10"});
  test::expect_contains(g.out.str(), "Illegal coordinates.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"disarm", "1,1", "10"});
  test::expect_contains(g.out.str(), "You don't own that sector.");

  // 3. Invalid count argument (non-numeric and non-positive) and extra args
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"disarm", "5,5", "abc"});
  test::expect_contains(g.out.str(),
                        "Invalid troops: expected a positive integer.");
  test::expect_contains(g.out.str(),
                        "Syntax: disarm <sector x,y> [<# of troops>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"disarm", "5,5", "-5"});
  test::expect_contains(g.out.str(),
                        "Invalid troops: expected a positive integer.");
  test::expect_contains(g.out.str(),
                        "Syntax: disarm <sector x,y> [<# of troops>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"disarm", "5,5", "40", "extra"});
  test::expect_contains(g.out.str(),
                        "Syntax: disarm <sector x,y> [<# of troops>]");

  // 4. Disarm partial troops in ASCII mode
  g.out.str("");
  ctx.assert_dispatch_success(g, {"disarm", "5,5", "40"});
  test::expect_contains(g.out.str(),
                        "40 troops disarmed (now 940 civilians, 60 military)");

  ctx.em.clear_cache();
  const auto* saved_smap = ctx.em.peek_sectormap(1, 1);
  test::expect_eq(saved_smap->get(Coordinates{5, 5}).get_troops(), 60);
  test::expect_eq(saved_smap->get(Coordinates{5, 5}).get_popn(), 940);

  // 5. Disarm remaining troops (2-arg default) in JSON mode
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"disarm", "5,5"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"(60 troops disarmed)");
  test::expect_contains(g.out.str(), R"("type":"sectors")");
  test::expect_contains(g.out.str(), R"("troops":0)");
  test::expect_contains(g.out.str(), R"("type":"planet")");

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_disarm_command();
  std::println(std::cout, "\n✅ All disarm tests passed!");
  return 0;
}
