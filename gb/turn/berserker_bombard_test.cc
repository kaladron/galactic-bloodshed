// SPDX-License-Identifier: Apache-2.0

/// \file berserker_bombard_test.cc
/// \brief Unit tests for Berserker ship planetary bombardment targeting and PDN
/// interception defenses.

import gb.entities;
import gb.services;
import gb.turn;
import test;
import std;

int main() {
  TestContext ctx;

  // Create Race 2 (Attacker)
  Race race2 = make_test_race({.player = 2});
  race2.declare_war_on(player_t{3});  // At war with Race 3

  // Create Race 3 (Target 1 - At War)
  Race race3 = make_test_race({.player = 3});

  // Create Race 4 (Target 2 - Not At War)
  Race race4 = make_test_race({.player = 4});

  ctx.em.create_race(race2);
  ctx.em.create_race(race3);
  ctx.em.create_race(race4);

  // Create Star system and Planet with sectors for Race 3 and Race 4
  ctx.create_star("Sol", 1).build();
  ctx.create_planet(1, PlanetType::EARTH, Coordinates{10, 10}, 1)
      .named("TestPlanet")
      .with_colony(4, 100, Coordinates{3, 3})
      .with_colony(3, 100, Coordinates{5, 5})
      .build();

  // Create Berserker Ship
  auto ship_handle =
      TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
          .owned_by(2)
          .with_alive(true)
          .with_on(true)
          .with_guns(guntype_t::HEAVY, 10, ActiveBattery::PRIMARY)
          .with_destruct(100)
          .in_planet_orbit(1, 1)
          .build_handle();
  Ship& ship = *ship_handle;

  // Test 1: Bombardment prioritizes war target (Race 3 at 5,5)
  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    int destroyed = berserker_bombard(ctx.em, ship, planet, &race2);
    test::expect_gt(destroyed, 0);
  });

  // Test 2: Landed PDN presence prevents bombardment
  TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
      .owned_by(3)
      .with_alive(true)
      .with_on(true)
      .landed_on(1, 1, {0, 0})
      .build();

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    int pdn_destroyed = berserker_bombard(ctx.em, ship, planet, &race2);
    test::expect_eq(pdn_destroyed, 0);
  });

  // Test 3: Planet with only wasted sectors has no valid targets
  {
    ctx.create_planet(1, PlanetType::EARTH, Coordinates{5, 5}, 2)
        .named("WastedPlanet")
        .with_all_sectors(SectorType::SEC_WASTED, 100, 100, 100, 3)
        .build();

    ship.enter_planet_orbit(PlanetId{1, 2});
    ship.set_planet_destination(PlanetId{1, 2});
    ship.set_notified(false);
    ctx.em.mutate_planet(1, 2, [&](Planet& peaceful_planet) {
      int wasted_destroyed =
          berserker_bombard(ctx.em, ship, peaceful_planet, &race2);
      test::expect_eq(wasted_destroyed, 0);
    });
    test::expect_eq(ship.notified(), 1);
  }

  // Test 4: Ship with no weapons (destruct == 0) notifies player of lack of
  // weapons
  {
    ship.enter_planet_orbit(PlanetId{1, 1});
    ship.set_planet_destination(PlanetId{1, 1});
    ship.set_notified(false);
    ship.admin_override_destruct(0);
    // Disable PDN defense
    ctx.em.mutate_ship(2, [&](Ship& s) { ctx.em.destroy_ship(s); });

    ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
      int no_weapon_destroyed = berserker_bombard(ctx.em, ship, planet, &race2);
      test::expect_eq(no_weapon_destroyed, 0);
    });
    test::expect_eq(ship.notified(), 1);
  }

  // =========================================================================
  // Test 5: check_orbital_pdn_defense unit tests
  // =========================================================================
  {
    const auto& orbit_planet =
        *ctx.create_planet(1, PlanetType::EARTH, Coordinates{5, 5}, 3)
             .named("OrbitPlanet")
             .build_and_peek();

    // 1. Empty orbit has no PDN defense
    test::expect_false(
        check_orbital_pdn_defense(ctx.em, orbit_planet, player_t{2}));

    // 2. Friendly PDN does not block friendly bombardment
    auto f_handle = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                        .owned_by(2)
                        .with_alive(true)
                        .landed_on(1, 3, {0, 0})
                        .build_handle();

    test::expect_false(
        check_orbital_pdn_defense(ctx.em, orbit_planet, player_t{2}));

    // 3. Enemy non-PDN does not block bombardment
    auto c_handle = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                        .owned_by(3)
                        .with_alive(true)
                        .in_planet_orbit(1, 3)
                        .build_handle();

    test::expect_false(
        check_orbital_pdn_defense(ctx.em, orbit_planet, player_t{2}));

    // 4. Dead enemy PDN does not block bombardment
    const auto dead_pdn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                                 .owned_by(3)
                                 .with_alive(true)
                                 .landed_on(1, 3, {0, 0})
                                 .build();
    ctx.em.mutate_ship(dead_pdn_id, [&](Ship& s) { ctx.em.destroy_ship(s); });

    test::expect_false(
        check_orbital_pdn_defense(ctx.em, orbit_planet, player_t{2}));

    // 5. Destroyed, irradiated, unlanded, or one-sided-allied PDNs: only live,
    // active, online, landed, non-mutually-allied hostile PDNs block
    // bombardment
    auto rad_pdn = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                       .owned_by(3)
                       .with_alive(true)
                       .landed_on(1, 3, {0, 0})
                       .build_handle();
    rad_pdn->mark_destroyed();
    test::expect_false(
        is_hostile_planet_defense(ctx.em, *rad_pdn, player_t{2}));
    test::expect_false(
        check_orbital_pdn_defense(ctx.em, orbit_planet, player_t{2}));
    rad_pdn->admin_override_alive(true);
    rad_pdn->set_active(false);
    test::expect_false(
        check_orbital_pdn_defense(ctx.em, orbit_planet, player_t{2}));

    // Unlanded orbital PDN does not block bombardment
    auto orbital_pdn = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                           .owned_by(3)
                           .with_alive(true)
                           .with_on(true)
                           .in_planet_orbit(1, 3)
                           .build_handle();
    test::expect_false(
        check_orbital_pdn_defense(ctx.em, orbit_planet, player_t{2}));

    // One-sided alliance (Race 2 allies with Race 3, Race 3 does not ally back)
    // still treats Race 3's online landed PDN as hostile
    ctx.em.mutate_race(2,
                       [](Race& r) { r.declare_alliance_with(player_t{3}); });
    auto h_handle = TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
                        .owned_by(3)
                        .with_alive(true)
                        .landed_on(1, 3, {0, 0})
                        .build_handle();

    test::expect_true(
        check_orbital_pdn_defense(ctx.em, orbit_planet, player_t{2}));
    ctx.em.mutate_race(2,
                       [](Race& r) { r.rescind_alliance_with(player_t{3}); });
  }

  // =========================================================================
  // Test 6: Ship::bombardment_strength unit tests
  // =========================================================================
  {
    auto test_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                         .owned_by(2)
                         .with_guns(guntype_t::HEAVY, 40)
                         .with_destruct(500)
                         .with_damage(0)
                         .build_handle();

    // Full guns (40), 0 damage, 500 destruct -> 40
    test::expect_eq(test_ship->bombardment_strength(), 40U);

    // Bounded by available destruct crystals: 40 guns, 15 destruct -> 15
    test_ship->admin_override_destruct(15);
    test::expect_eq(test_ship->bombardment_strength(), 15U);

    // Hull efficiency degradation: 50% damage -> 20 effective guns, 100
    // destruct
    // -> 20
    test_ship->admin_override_destruct(100);
    test_ship->admin_override_damage(50);
    test::expect_eq(test_ship->bombardment_strength(), 20U);

    // Zero destruct crystals -> 0
    test_ship->admin_override_destruct(0);
    test::expect_eq(test_ship->bombardment_strength(), 0U);

    // 100% hull damage -> 0
    test_ship->admin_override_destruct(100);
    test_ship->admin_override_damage(100);
    test::expect_eq(test_ship->bombardment_strength(), 0U);

    // Non-combat ship with 0 guns (e.g. Spore Pod) -> 0
    auto pod_test_ship = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                             .owned_by(2)
                             .with_destruct(100)
                             .build_handle();
    test::expect_eq(pod_test_ship->bombardment_strength(), 0U);
  }

  // =========================================================================
  // Test 7: find_bombardment_target unit tests
  // =========================================================================
  {
    // Setup sectors on planet 4:
    // (1, 1) = owned by Race 4 (foreign, peaceful)
    // (2, 2) = owned by Race 3 (at war)
    // (3, 3) = owned by Race 2 (friendly)
    ctx.create_planet(1, PlanetType::EARTH, Coordinates{5, 5}, 4)
        .named("TargetPlanet")
        .with_colony(4, 100, Coordinates{1, 1})
        .with_colony(3, 100, Coordinates{2, 2})
        .with_colony(2, 100, Coordinates{3, 3})
        .build();

    // 1. General berserker prioritizes war target (Race 3 at (2, 2)) over Race
    // 4
    auto gen_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                        .owned_by(2)
                        .in_planet_orbit(1, 4)
                        .build_handle();

    auto target = test::require_value(
        find_bombardment_target(ctx.em, *gen_ship, PlanetId{1, 4}, &race2));
    test::expect_eq(target, (Coordinates{2, 2}));

    // 2. Programmed berserker specifically targeting Race 4 prioritizes Race 4
    // at (1, 1)
    auto prog_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                         .owned_by(2)
                         .in_planet_orbit(1, 4)
                         .with_special(MindData{.target_player = player_t{4}})
                         .build_handle();

    auto prog_target = test::require_value(
        find_bombardment_target(ctx.em, *prog_ship, PlanetId{1, 4}, &race2));
    test::expect_eq(prog_target, (Coordinates{1, 1}));

    // 3. If no war target exists, falls back to foreign colony
    Race race5 = make_test_race({.player = 5});
    ctx.em.create_race(race5);

    auto neutral_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                            .owned_by(5)
                            .in_planet_orbit(1, 4)
                            .build_handle();

    auto neutral_target = test::require_value(
        find_bombardment_target(ctx.em, *neutral_ship, PlanetId{1, 4}, &race5));
    test::expect_true(neutral_target == (Coordinates{1, 1}) ||
                      neutral_target == (Coordinates{2, 2}) ||
                      neutral_target == (Coordinates{3, 3}));
  }

  // =========================================================================
  // Test 8: dispatch_bombardment_alerts unit tests
  // =========================================================================
  {
    ctx.em.purge_all_telegrams();
    const auto& star = *ctx.em.peek_star(starnum_t{1});
    auto alert_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                          .owned_by(2)
                          .named("Nemesis")
                          .in_planet_orbit(1, 1)
                          .build_handle();

    BombardResult result{
        .ship_display = std::format("{}", *alert_ship),
        .location_display = "/Sol/Prime",
        .previous_sector_owner = player_t{3},
        .sectors_destroyed = 3,
        .nuked_players = {player_t{3}},
    };

    dispatch_bombardment_alerts(ctx.em, *alert_ship, star, PlanetId{1, 1},
                                Coordinates{5, 5}, player_t{3}, 3, result);

    // Attacker (Player 2) received bombardment report
    test::expect_true(ctx.em.has_telegrams(player_t{2}, governor_t{1}));
    const auto attacker_telegrams =
        ctx.em.get_telegrams(player_t{2}, governor_t{1});
    test::expect_false(attacker_telegrams.empty());
    test::expect_true(attacker_telegrams[0].message.contains(
        std::format("REPORT from ship #{}", alert_ship->number())));
    test::expect_true(
        attacker_telegrams[0].message.contains("3 sectors destroyed"));

    // Victim (Player 3) received alert
    test::expect_true(ctx.em.has_telegrams(player_t{3}, governor_t{1}));
    const auto victim_telegrams =
        ctx.em.get_telegrams(player_t{3}, governor_t{1});
    test::expect_false(victim_telegrams.empty());
    test::expect_true(
        victim_telegrams[0].message.contains("ALERT from planet"));
    test::expect_true(
        victim_telegrams[0].message.contains("bombarded sector 5,5"));
  }

  // =========================================================================
  // Test 9: Switched-off or non-orbiting Berserker conserves destruct ammo
  // =========================================================================
  {
    auto off_bers = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                        .owned_by(2)
                        .with_alive(true)
                        .with_on(false)
                        .with_guns(guntype_t::HEAVY, 40, ActiveBattery::PRIMARY)
                        .with_destruct(500)
                        .in_planet_orbit(1, 4)
                        .build_handle();
    ctx.em.mutate_planet(1, 4, [&](Planet& target_planet) {
      test::expect_eq(
          berserker_bombard(ctx.em, *off_bers, target_planet, &race2), 0);
      test::expect_eq(off_bers->destruct(), 500);

      off_bers->power_on();
      off_bers->mark_destroyed();
      test::expect_eq(
          berserker_bombard(ctx.em, *off_bers, target_planet, &race2), 0);
      off_bers->admin_override_alive(true);
      off_bers->enter_star_orbit(1);
      test::expect_eq(
          berserker_bombard(ctx.em, *off_bers, target_planet, &race2), 0);
      test::expect_eq(off_bers->destruct(), 500);
    });
  }

  // =========================================================================
  // Test 10: Unowned autonomous Berserker (attacker_race == nullptr)
  // =========================================================================
  {
    ctx.create_planet(1, PlanetType::EARTH, Coordinates{10, 10}, 5)
        .named("WildPlanet")
        .with_colony(3, 100, Coordinates{1, 1})
        .with_colony(4, 100, Coordinates{6, 8})
        .build();

    auto prog_wild = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                         .unowned()
                         .with_special(MindData{.target_player = player_t{4}})
                         .in_planet_orbit(1, 5)
                         .build_handle();
    test::expect_eq(test::require_value(find_bombardment_target(
                        ctx.em, *prog_wild, PlanetId{1, 5}, nullptr)),
                    (Coordinates{6, 8}));

    auto untargeted_wild = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                               .unowned()
                               .in_planet_orbit(1, 5)
                               .build_handle();
    const auto fallback = test::require_value(find_bombardment_target(
        ctx.em, *untargeted_wild, PlanetId{1, 5}, nullptr));
    test::expect_true(fallback == (Coordinates{1, 1}) ||
                      fallback == (Coordinates{6, 8}));

    auto wild_bers = TestShipBuilder(ctx.em, ShipType::OTYPE_BERS)
                         .unowned()
                         .named("4")
                         .with_alive(true)
                         .with_on(true)
                         .with_guns(guntype_t::HEAVY, 5, ActiveBattery::PRIMARY)
                         .with_destruct(100)
                         .with_special(MindData{.target_player = player_t{4}})
                         .in_planet_orbit(1, 5)
                         .build_handle();
    ctx.em.purge_all_telegrams();
    const auto news_before = ctx.em.get_news_since(NewsType::COMBAT, 0);
    const news_id_t last_news_id =
        news_before.empty() ? news_id_t{0} : news_before.back().id;
    ctx.em.mutate_planet(1, 5, [&](Planet& wild_planet) {
      const int destroyed =
          berserker_bombard(ctx.em, *wild_bers, wild_planet, nullptr);
      test::expect_gt(destroyed, 0);
    });
    test::expect_false(ctx.em.has_telegrams(player_t{1}, governor_t{1}));
    test::expect_false(ctx.em.has_telegrams(player_t{2}, governor_t{1}));
    test::expect_true(ctx.em.has_telegrams(player_t{4}, governor_t{1}));
    const auto new_combat_news =
        ctx.em.get_news_since(NewsType::COMBAT, last_news_id);
    test::expect_false(new_combat_news.empty());
    test::expect_contains(new_combat_news.back().message, "[auto]");

    // Any active landed PDN (even belonging to a peaceful race) cancels an
    // unowned Berserker's bombardment even when a valid target remains, without
    // sending an owner telegram (re-seed after the prior full-radius strike).
    ctx.em.mutate_sectormap(PlanetId{1, 5}, [](SectorMap& smap) {
      auto& sect = smap.get(Coordinates{1, 1});
      sect.set_condition(SectorType::SEC_LAND);
      sect.colonize(player_t{3}, 100);
    });
    test::expect_true(
        find_bombardment_target(ctx.em, *wild_bers, PlanetId{1, 5}, nullptr)
            .has_value());
    ctx.em.purge_all_telegrams();
    TestShipBuilder(ctx.em, ShipType::OTYPE_PLANDEF)
        .owned_by(4)
        .with_alive(true)
        .with_on(true)
        .landed_on(1, 5, Coordinates{0, 0})
        .build();
    ctx.em.mutate_planet(1, 5, [&](Planet& wild_planet) {
      test::expect_eq(
          berserker_bombard(ctx.em, *wild_bers, wild_planet, nullptr), 0);
    });
    test::expect_false(ctx.em.has_telegrams(player_t{1}, governor_t{1}));
    test::expect_false(ctx.em.has_telegrams(player_t{2}, governor_t{1}));
  }

  std::println(std::cout, "berserker_bombard_test: All tests passed!");
  return 0;
}
