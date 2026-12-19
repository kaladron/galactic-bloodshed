// SPDX-License-Identifier: Apache-2.0

/// \file walk_test.cc
/// \brief Unit tests for walk command.

import dallib;
import gb.entities;
import gb.services;
import test;
import commands;
import std;

namespace {

constexpr player_t p1 = 2;
constexpr player_t p2 = 3;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, p1);
  world.add_race("Klingons", 100.0, false, p2);

  // Set race likes
  {
    ctx.em.mutate_race(p1, [](Race& r) {
      r.set_like(SectorType::SEC_MOUNT, 1.0);
      r.set_like(SectorType::SEC_LAND, 1.0);
    });
  }

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(p1);
    s.mark_inhabited_by(p1);
    s.set_AP(p1, 100);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.mark_explored_by(p1); });

  // Setup sectormap
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{5, 5}).set_owner(p1);
    smap.get(Coordinates{5, 5}).set_condition(SectorType::SEC_MOUNT);
    smap.get(Coordinates{5, 6}).set_owner(p1);
    smap.get(Coordinates{5, 6}).set_condition(SectorType::SEC_MOUNT);
  });

  // Create AFV ship landed at (5, 5)
  TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
      .owned_by(p1, 1)
      .named("AFV")
      .landed_on(1, 1, Coordinates(5, 5))
      .with_crew(10, 0)
      .with_fuel(100.0)
      .build();
}

void test_walk_role_and_domain_errors() {
  test::expect_eq(GB::commands::walk_cmd.ap.model,
                  GB::commands::APModel::Dynamic);
  test::expect_eq(GB::commands::walk_cmd.ap.amount, 0);

  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);

  // 1. Guest rejection
  ctx.em.mutate_race(p1, [](Race& r) { r.set_role(RaceRole::Guest); });
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_univ();
  ctx.assert_dispatch_rejected(g, {"walk", "1", "k"});
  test::expect_contains(g.out.str(), "Guest races cannot use this command.");

  // Restore non-guest race
  ctx.em.mutate_race(p1, [](Race& r) { r.set_role(RaceRole::Mortal); });
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_univ();

  // 2. Invalid ship number, extra args, & non-existent ship rejection
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"walk", "#1", "e", "extra"});
  test::expect_contains(g.out.str(), "Syntax: walk <ship> <direction>");
  ctx.assert_dispatch_rejected(g, {"walk", "0", "k"});
  test::expect_contains(g.out.str(), "Bad ship number.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"walk", "999", "k"});
  test::expect_contains(g.out.str(), "No such ship.");

  // 3. Unowned ship rejection
  shipnum_t enemy_afv = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                            .owned_by(p2, 1)
                            .landed_on(1, 1, Coordinates(4, 4))
                            .with_crew(10, 0)
                            .with_fuel(100.0)
                            .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"walk", std::format("{}", enemy_afv.value), "k"});
  test::expect_contains(g.out.str(), "You do not control this ship.");

  // 4. Non-AFV ship rejection
  shipnum_t pod_ship = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                           .owned_by(p1, 1)
                           .landed_on(1, 1, Coordinates(4, 5))
                           .with_crew(5, 0)
                           .with_fuel(100.0)
                           .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"walk", std::format("{}", pod_ship.value), "k"});
  test::expect_contains(g.out.str(), "This ship doesn't walk!");

  // 5. Unlanded AFV rejection
  shipnum_t orbiting_afv = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                               .owned_by(p1, 1)
                               .in_planet_orbit(1, 1)
                               .with_crew(10, 0)
                               .with_fuel(100.0)
                               .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"walk", std::format("{}", orbiting_afv.value), "k"});
  test::expect_contains(g.out.str(), "This ship is not landed on a planet.");

  // 6. Crewless AFV rejection
  shipnum_t crewless_afv = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                               .owned_by(p1, 1)
                               .landed_on(1, 1, Coordinates(3, 3))
                               .with_crew(0, 0)
                               .with_fuel(100.0)
                               .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"walk", std::format("{}", crewless_afv.value), "k"});
  test::expect_contains(g.out.str(), "No crew.");

  // 7. Insufficient fuel rejection
  shipnum_t empty_fuel_afv = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                                 .owned_by(p1, 1)
                                 .landed_on(1, 1, Coordinates(3, 4))
                                 .with_crew(10, 0)
                                 .with_fuel(0.0)
                                 .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"walk", std::format("{}", empty_fuel_afv.value), "k"});
  test::expect_contains(g.out.str(), "You don't have 1.0 fuel to move it.");

  // 8. Illegal move direction & disliked sector condition
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"walk", "1", "5"});
  test::expect_contains(g.out.str(), "Illegal move.");

  ctx.em.mutate_race(p1,
                     [](Race& r) { r.set_like(SectorType::SEC_MOUNT, 0.0); });
  ctx.setup_game_obj(g, p1, 1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"walk", "1", "k"});
  test::expect_contains(g.out.str(),
                        "Your ships cannot walk into that sector type!");

  // 9. Insufficient Star AP rejection
  ctx.em.mutate_race(p1,
                     [](Race& r) { r.set_like(SectorType::SEC_MOUNT, 1.0); });
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(p1, 0); });
  ctx.setup_game_obj(g, p1, 1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"walk", "1", "k"});
  test::expect_contains(g.out.str(), "You don't have 1 action points there.");

  // 10. Deity bypasses Star AP check and walks into unowned sector while
  // another player owns sectors on the planet (notifying observers)
  ctx.em.mutate_planet_and_sectors(1, 1, [](Planet& p, SectorMap& smap) {
    smap.get(Coordinates{5, 6}).clear_owner();
    smap.get(Coordinates{0, 0}).set_owner(p2);
    smap.get(Coordinates{0, 0}).set_popn_exact(10);
    p.sync_demographics(smap);
  });
  g.set_god(true);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"walk", "1", "k"});
  test::expect_eq(ctx.em.peek_ship(1)->land_coords(), Coordinates(5, 6));

  ctx.verify_universe_invariants();
}

void test_walk_happy_path() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_univ();

  // 3. Test walk command success - move south (k or '2')
  ctx.assert_dispatch_success(g, {"walk", "1", "k"});

  // Verify AFV moved and AP deducted
  ctx.em.clear_cache();
  const auto* saved_ship = ctx.em.peek_ship(1);
  test::expect_true(saved_ship != nullptr);
  test::expect_true(saved_ship->land_coords() == Coordinates(5, 6));
  test::expect_lt(saved_ship->fuel(), 100.0);

  const auto* saved_star = ctx.em.peek_star(1);
  test::expect_true(saved_star != nullptr);
  test::expect_eq(saved_star->AP(p1), 99);  // 1 Star AP deducted

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"walk", "1", "8"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("type":"ship")");
  test::expect_contains(g.out.str(), R"("type":"star")");

  ctx.verify_universe_invariants();
}

void test_walk_afv_and_sector_combat() {
  TestContext ctx;
  setup_test_world(ctx);

  // Create an armed p1 AFV at (5, 5)
  shipnum_t armed_afv = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                            .owned_by(p1, 1)
                            .named("HeavyAFV")
                            .landed_on(1, 1, Coordinates(5, 5))
                            .with_guns(guntype_t::LIGHT, 2)
                            .with_destruct(50)
                            .with_armor(10)
                            .with_crew(10, 0)
                            .with_fuel(100.0)
                            .build();

  // Place a hostile p2 AFV with 1 destruct and hostile civilians/troops
  // at (5, 6)
  shipnum_t enemy_afv = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                            .owned_by(p2, 1)
                            .named("EnemyTank")
                            .landed_on(1, 1, Coordinates(5, 6))
                            .with_guns(guntype_t::LIGHT, 1)
                            .with_crew(5, 0)
                            .with_fuel(50.0)
                            .with_destruct(1)
                            .with_armor(0)
                            .build();

  ctx.em.mutate_planet_and_sectors(1, 1, [](Planet& p, SectorMap& smap) {
    auto& sect = smap.get(Coordinates{5, 6});
    sect.set_owner(p2);
    sect.set_popn_exact(1);
    sect.set_troops(0);
    p.sync_demographics(smap);
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  // Execute walk into hostile sector (5, 6)
  ctx.assert_dispatch_success(
      g, {"walk", std::format("{}", armed_afv.value), "k"});
  test::expect_lt(ctx.em.peek_ship(enemy_afv)->destruct(), 1);
  test::expect_lt(ctx.em.peek_ship(armed_afv)->destruct(), 50);

  // Also test unarmed AFV walking onto a hostile populated sector (even if
  // p1 unilaterally declared alliance with p2, p2 has not reciprocated, so
  // the unarmed AFV cannot occupy the sector)
  ctx.em.mutate_race(p1, [](Race& r) { r.declare_alliance_with(p2); });
  shipnum_t unarmed_afv = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                              .owned_by(p1, 1)
                              .landed_on(1, 1, Coordinates(2, 0))
                              .with_crew(10, 0)
                              .with_fuel(50.0)
                              .with_destruct(0)
                              .build();
  ctx.em.mutate_planet_and_sectors(1, 1, [](Planet& p, SectorMap& smap) {
    auto& sect = smap.get(Coordinates{2, 1});
    sect.set_owner(p2);
    sect.set_condition(SectorType::SEC_MOUNT);
    sect.set_popn_exact(50);
    p.sync_demographics(smap);
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"walk", std::format("{}", unarmed_afv.value), "8"});
  test::expect_contains(g.out.str(), "Illegal coordinates");

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"walk", std::format("{}", unarmed_afv.value), "k"});
  test::expect_contains(g.out.str(), "You have nothing to attack with!");
  test::expect_eq(ctx.em.peek_ship(unarmed_afv)->land_coords(),
                  Coordinates(2, 0));

  // Attacking AFV destroyed in duel against superior defending AFV
  TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
      .owned_by(p2, 1)
      .landed_on(1, 1, Coordinates(3, 1))
      .with_guns(guntype_t::HEAVY, 10)
      .with_retaliate(10)
      .with_destruct(100)
      .with_tech(500.0)
      .with_armor(50)
      .with_crew(5, 0)
      .with_fuel(50.0)
      .build();
  shipnum_t doomed_afv = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                             .owned_by(p1, 1)
                             .landed_on(1, 1, Coordinates(3, 0))
                             .with_guns(guntype_t::LIGHT, 1)
                             .with_retaliate(1)
                             .with_destruct(1)
                             .with_tech(1.0)
                             .with_armor(0)
                             .with_damage(99)
                             .with_crew(1, 0)
                             .with_fuel(50.0)
                             .build();
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{3, 1}).set_condition(SectorType::SEC_MOUNT);
  });
  ctx.assert_dispatch_success(
      g, {"walk", std::format("{}", doomed_afv.value), "k"});
  test::expect_throws<EntityNotFoundError>(
      [&] { (void)ctx.em.peek_ship(doomed_afv); });

  // Attacking AFV fights strong garrison: hull survives (damage_ceiling < 100)
  // while ammo or crew is exhausted
  ctx.em.mutate_race(p1, [](Race& r) {
    r.set_morale(100);
    r.set_like(SectorType::SEC_MOUNT, 1.0);
  });
  ctx.em.mutate_race(p2, [](Race& r) {
    r.set_tech(25.0);
    r.set_fighters(1);
    r.set_morale(100);
    r.set_like(SectorType::SEC_MOUNT, 1.0);
  });
  const shipnum_t garrison_afv = TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
                                     .owned_by(p1, 1)
                                     .landed_on(1, 1, Coordinates(4, 0))
                                     .with_guns(guntype_t::LIGHT, 1)
                                     .with_retaliate(1)
                                     .with_destruct(2)
                                     .with_tech(130.0)
                                     .with_armor(99)
                                     .with_crew(1, 0)
                                     .with_fuel(100.0)
                                     .build();
  bool saw_crew_killed = false;
  bool saw_crew_survived = false;
  for (int attempt = 0;
       attempt < 40 && (!saw_crew_killed || !saw_crew_survived); ++attempt) {
    ctx.em.mutate_ship(garrison_afv, [](Ship& s) {
      s.admin_override_alive(true);
      s.repair_damage(100);
      s.admin_override_popn(1);
      s.admin_override_destruct(2);
      s.set_primary_battery(1, guntype_t::LIGHT);
      s.set_land_coords(Coordinates{4, 0});
    });
    ctx.em.mutate_planet_and_sectors(1, 1, [](Planet& p, SectorMap& smap) {
      auto& sect = smap.get(Coordinates{4, 1});
      sect.set_condition(SectorType::SEC_MOUNT);
      sect.set_owner(p2);
      sect.set_popn_exact(10000);
      sect.set_troops(1000);
      p.sync_demographics(smap);
    });
    ctx.em.mutate_star(1, [](Star& s) { s.set_AP(p1, 50); });
    ctx.assert_dispatch_success(
        g, {"walk", std::format("{}", garrison_afv.value), "k"});
    const auto* s = ctx.em.peek_ship(garrison_afv);
    test::expect_true(s->alive());
    if (s->popn() == 0) {
      saw_crew_killed = true;
    } else {
      saw_crew_survived = true;
    }
  }
  test::expect_true(saw_crew_killed);
  test::expect_true(saw_crew_survived);

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_walk_role_and_domain_errors();
  test_walk_happy_path();
  test_walk_afv_and_sector_combat();

  std::println(std::cout, "✓ walk_test passed!");
  return 0;
}
