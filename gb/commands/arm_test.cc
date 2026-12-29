// SPDX-License-Identifier: Apache-2.0

/// \file arm_test.cc
/// \brief Unit tests for the arm command and sector militia mobilization.

import gb.entities;
import gb.services;
import gb.presentation;
import test;
import commands;
import std;

namespace {

constexpr player_t p1 = 2;
constexpr player_t p2 = 3;

void test_arm_command() {
  std::println(std::cout, "Test: arm command dispatch, MC/DC, and JSON output");
  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, p1);
  world.add_race("Klingons", 100.0, false, p2);

  ctx.em.mutate_race(p1, [](Race& r) {
    r.set_fighters(100);
    r.leader().set_money(20000);
  });

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(p1);
    s.mark_inhabited_by(p1);
    s.set_AP(p1, 50);
  });

  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& sect = smap.get(Coordinates{5, 5});
    sect.set_owner(p1);
    sect.set_popn_exact(1000);
    sect.set_troops(0);
    sect.set_mobilization(1);
    sect.set_condition(SectorType::SEC_MOUNT);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.mark_explored_by(p1);
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
    auto& col = planet.ensure_colony(p1);
    col.drain_stockpile();
    col.deposit(CommodType::DESTRUCT, 1000);
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, p1, governor_t{1});
  ctx.setup_game_obj(g, p1, 1);

  // 1. Scope rejection at UNIV scope
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 5,5 100");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");

  // 2. Guest rejection
  ctx.em.mutate_race(p1, [](Race& r) { r.set_role(RaceRole::Guest); });
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(PlanetId{1, 1});
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 5,5 100");
  test::expect_contains(g.out.str(), "Guest races cannot use this command.");

  ctx.em.mutate_race(p1, [](Race& r) { r.set_role(RaceRole::Mortal); });
  ctx.setup_game_obj(g, p1, 1);

  // 3. Bad sector format, out-of-bounds coordinates, unowned sector
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm bad_coords 10");
  test::expect_contains(g.out.str(), "Bad format for sector.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 99,99 10");
  test::expect_contains(g.out.str(), "Illegal coordinates.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 1,1 10");
  test::expect_contains(g.out.str(), "You don't own that sector.");

  // 4. Enslaved planet rejection
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(p2); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 5,5 10");
  test::expect_contains(g.out.str(), "That planet has been enslaved!");
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.free_slaves(); });

  // 5. Invalid count argument (non-numeric and non-positive) and extra args
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 5,5 abc");
  test::expect_contains(g.out.str(),
                        "Invalid civilians: expected a positive integer.");
  test::expect_contains(g.out.str(), "Syntax: arm <sector x,y> [<# of civs>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 5,5 0");
  test::expect_contains(g.out.str(),
                        "Invalid civilians: expected a positive integer.");
  test::expect_contains(g.out.str(), "Syntax: arm <sector x,y> [<# of civs>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 5,5 100 extra");
  test::expect_contains(g.out.str(), "Syntax: arm <sector x,y> [<# of civs>]");

  // 6. Zero destruct / zero civs -> cannot arm
  ctx.em.mutate_planet(
      1, 1, [](Planet& p) { p.ensure_colony(p1).drain_stockpile(); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 5,5 10");
  test::expect_contains(g.out.str(), "You can't arm any civilians now.");
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.ensure_colony(p1).deposit(CommodType::DESTRUCT, 1000);
  });

  // 7. Insufficient money
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 5,5 500");
  test::expect_contains(g.out.str(),
                        "You need 50000 money to enlist 500 troops.");

  // 8. Arm command success in ASCII mode
  g.out.str("");
  ctx.assert_dispatch_success(g, "arm 5,5 100");
  test::expect_contains(g.out.str(), "100 population armed at a cost of 50");
  test::expect_contains(g.out.str(), "This mobilization cost 10000 money.");

  ctx.em.clear_cache();
  const auto* saved_smap = ctx.em.peek_sectormap(1, 1);
  const auto& saved_sect = saved_smap->get(Coordinates{5, 5});
  test::expect_eq(saved_sect.get_troops(), 100);
  test::expect_eq(saved_sect.get_popn(), 900);

  // 9. Default max amount (2-arg invocation) in JSON mode
  ctx.em.mutate_race(p1, [](Race& r) { r.leader().set_money(500000); });
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(PlanetId{1, 1});
  g.set_ui_mode(GB::presentation::UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "arm 5,5");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"(900 population armed)");
  test::expect_contains(g.out.str(), R"("type":"sectors")");
  test::expect_contains(g.out.str(), R"("troops":1000)");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("type":"race")");

  // 10. INT64_MAX destruct * (mob + 1) saturates and overflowing enlist cost
  // is rejected even with INT64_MAX treasury
  g.set_ui_mode(GB::presentation::UiMode::ASCII);
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& sect = smap.get(Coordinates{5, 5});
    sect.set_popn_exact(10);
    sect.set_troops(0);
    sect.set_mobilization(100);
  });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
    auto& col = p.ensure_colony(p1);
    col.drain_stockpile();
    col.deposit(CommodType::DESTRUCT, std::numeric_limits<resource_t>::max());
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, "arm 5,5 1");

  const population_t huge_pop = std::numeric_limits<population_t>::max() / 2;
  ctx.em.mutate_race(p1, [](Race& r) {
    r.leader().set_money(std::numeric_limits<money_t>::max());
  });
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    smap.get(Coordinates{5, 5}).set_popn_exact(huge_pop);
  });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(PlanetId{1, 1});
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "arm 5,5");
  test::expect_contains(g.out.str(), "9223372036854775807 money");

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_arm_command();
  std::println(std::cout, "\n✅ All arm tests passed!");
  return 0;
}
