// SPDX-License-Identifier: Apache-2.0

/// \file entity_manager_kill_ship_test.cc
/// \brief Unit tests for gb.mechanics kill_ship() helpers, EntityManager
/// ship retirement, recursive destruction, and VN telemetry.

import dallib;
import gb.entities;
import gb.mechanics;
import gb.repositories;
import gb.services;
import test;
import std;

int main() {
  // Create in-memory database BEFORE initialize_schema
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  // Create test races
  Race attacker_race =
      make_test_race({.player = 1, .name = "Attacker", .morale = 100});
  attacker_race.clear_gov_ship();

  Race victim_race =
      make_test_race({.player = 2, .name = "Victim", .morale = 100});
  victim_race.clear_gov_ship();

  JsonStore store(db);
  RaceRepository races(store);
  races.save(attacker_race);
  races.save(victim_race);

  // Create universe data for VN testing
  UniverseRepository universe_repo(store);
  Universe u{};
  universe_repo.save(u);

  // Now EntityManager can access it
  const auto* universe = em.peek_universe();
  test::expect_ne(universe, nullptr);

  // Create a test star and planet
  TestStarBuilder(em, db, "Sol", 1).with_position(100.0, 100.0).build();
  TestPlanetBuilder(em, db, 1, PlanetType::EARTH, Coordinates{5, 5}, 1)
      .with_position({10.0, 10.0})
      .with_toxicity(10)
      .build();

  // Basic ship kill
  {
    auto ship_handle = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                           .owned_by(2)
                           .with_alive(true)
                           .build_handle();
    auto& ship = *ship_handle;
    ship.set_notified(true);
    ship.set_build_cost(100);

    kill_ship(em, 1, ship);

    test::expect_eq(ship.alive(), 0);
    test::expect_eq(ship.notified(), 0);
    std::println(std::cout, "✓ Basic ship kill works");
  }

  // AutonomousShip who_killed tracking (deep-space VN kill does not record star
  // 0)
  {
    auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_VN)
                           .owned_by(2)
                           .with_alive(true)
                           .build_handle();
    auto& ship = *ship_handle;

    kill_ship(em, 1, ship);

    auto* vn = ship.as<VonNeumannShip>();
    test::expect_ne(vn, nullptr);
    test::expect_eq(vn->who_killed(), player_t{1});
    const auto* universe_after = em.peek_universe();
    test::expect_ne(universe_after, nullptr);
    test::expect_eq(universe_after->vn_hits(1), 1U);
    test::expect_eq(universe_after->vn_primary_star(1), std::nullopt);
    test::expect_eq(universe_after->vn_secondary_star(1), std::nullopt);
    std::println(std::cout, "✓ AutonomousShip who_killed tracking works");
  }

  // Gov_ship gets cleared when government ship is killed
  {
    auto ship_handle = TestShipBuilder(em, ShipType::STYPE_BATTLE)
                           .owned_by(2)
                           .with_alive(true)
                           .build_handle();
    auto& ship = *ship_handle;
    ship.set_build_cost(500);
    shipnum_t ship_num = ship.number();

    // Set this ship as victim's government ship
    victim_race.set_gov_ship(ship_num);
    races.save(victim_race);
    em.clear_cache();  // Force reload

    kill_ship(em, 1, ship);

    // Clear cache and reload to see the persisted changes
    em.clear_cache();
    const auto* victim = em.peek_race(2);
    test::expect_ne(victim, nullptr);
    test::expect_eq(victim->gov_ship(), std::nullopt);
    std::println(std::cout, "✓ Gov_ship cleared when government ship killed");
  }

  // Morale adjustment for combat kills, scuttle penalties, and exemptions
  {
    em.mutate_race(1, [](Race& r) { r.set_morale(1000); });
    em.mutate_race(2, [](Race& r) { r.set_morale(1000); });

    auto ship_handle = TestShipBuilder(em, ShipType::STYPE_DREADNT)
                           .owned_by(2)
                           .with_alive(true)
                           .build_handle();
    auto& ship = *ship_handle;
    ship.set_build_cost(1000);

    kill_ship(em, 1, ship);

    test::expect_gt(em.peek_race(1)->morale(), 1000);
    test::expect_lt(em.peek_race(2)->morale(), 1000);

    // Pod death, docked scuttle, and unowned/natural kills do not alter morale
    const auto m2_before = em.peek_race(2)->morale();
    auto pod_handle =
        TestShipBuilder(em, ShipType::STYPE_POD).owned_by(2).build_handle();
    kill_ship(em, 1, *pod_handle);
    test::expect_eq(em.peek_race(2)->morale(), m2_before);

    auto unowned = TestShipBuilder(ShipType::OTYPE_VN)
                       .unowned()
                       .with_build_cost(50)
                       .build_in_memory();
    apply_ship_kill_morale(em, std::nullopt, *unowned);
    test::expect_throws<std::invalid_argument>(
        [&] { apply_ship_kill_morale(em, player_t{0}, *unowned); });

    // Destroying an owned Berserker or VN does not alter either race's morale
    const auto m1_before = em.peek_race(1)->morale();
    auto owned_bers = TestShipBuilder(ShipType::OTYPE_BERS)
                          .owned_by(2)
                          .with_build_cost(1000)
                          .build_in_memory();
    apply_ship_kill_morale(em, player_t{1}, *owned_bers);
    test::expect_eq(em.peek_race(1)->morale(), m1_before);
    test::expect_eq(em.peek_race(2)->morale(), m2_before);

    // Non-autonomous ship owned by RaceRole::God is no longer exempt from
    // morale transfer (autonomous hulls are guarded by type/null owner)
    em.mutate_race(2, [](Race& r) { r.set_role(RaceRole::God); });
    auto god_cruiser = TestShipBuilder(ShipType::STYPE_CRUISER)
                           .owned_by(2)
                           .with_build_cost(100)
                           .build_in_memory();
    apply_ship_kill_morale(em, player_t{1}, *god_cruiser);
    test::expect_eq(em.peek_race(1)->morale(), m1_before + 100);
    test::expect_eq(em.peek_race(2)->morale(), m2_before - 100);
    em.mutate_race(2, [](Race& r) { r.set_role(RaceRole::Mortal); });
    const auto m2_before_scuttle = em.peek_race(2)->morale();

    auto scuttle_handle = TestShipBuilder(em, ShipType::STYPE_SHUTTLE)
                              .owned_by(2)
                              .with_max_crew(10)
                              .build_handle();
    scuttle_handle->set_build_cost(25);
    apply_ship_kill_morale(em, 2, *scuttle_handle);
    test::expect_eq(em.peek_race(2)->morale(), m2_before_scuttle - 50);
    em.destroy_ship(*scuttle_handle);
    std::println(std::cout, "✓ Morale adjustment occurs on kill");
  }

  // VN hitlist tracking
  {
    auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_VN)
                           .owned_by(2)
                           .with_alive(true)
                           .in_star_orbit(1)
                           .with_special(MindData{.who_killed = 1})
                           .build_handle();
    auto& ship = *ship_handle;

    kill_ship(em, 1, ship);

    // Check VN hitlist was updated
    const auto* universe_after = em.peek_universe();
    test::expect_ne(universe_after, nullptr);
    test::expect_eq(universe_after->vn_hits(1), 2U);
    test::expect_eq(universe_after->vn_primary_star(1), starnum_t{1});
    std::println(std::cout, "✓ VN hitlist tracking works");
  }

  // TOXWC increases planet toxicity
  {
    auto ship_handle = TestShipBuilder(em, ShipType::OTYPE_TOXWC)
                           .owned_by(2)
                           .with_alive(true)
                           .in_planet_orbit(1, 1)
                           .with_special(WasteData{.toxic = 20})
                           .build_handle();
    auto& ship = *ship_handle;

    kill_ship(em, 1, ship);

    // Check planet toxicity increased
    const auto* planet_after = em.peek_planet(1, 1);
    test::expect_ne(planet_after, nullptr);
    test::expect_ge(planet_after->toxic(), 30);  // Was 10, added 20
    std::println(std::cout, "✓ TOXWC increases planet toxicity on death");
  }

  // Docked ships get undocked (when one of two docked ships dies)
  {
    shipnum_t ship1_num;
    shipnum_t ship2_num;

    // Phase 1: Create and set up docked ships, then release handles
    {
      auto ship1_handle = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                              .owned_by(1)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .build_handle();
      ship1_num = ship1_handle->number();

      auto ship2_handle = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                              .owned_by(1)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .build_handle();
      ship2_num = ship2_handle->number();

      // Dock them together (both point to each other)
      ship1_handle->moor_together(*ship2_handle);

      // Handles auto-save when they go out of scope
    }

    // Phase 2: Clear cache and reload fresh data
    em.clear_cache();

    // Phase 3: Kill ship2 - should undock ship1
    em.mutate_ship(ship2_num, [&](Ship& ship2) { kill_ship(em, 1, ship2); });

    // Phase 4: Verify ship1 was undocked
    em.clear_cache();
    const auto* ship1_after = em.peek_ship(ship1_num);
    test::expect_ne(ship1_after, nullptr);
    test::expect_true(
        std::holds_alternative<Spaceborne>(ship1_after->location()));
    test::expect_false(ship1_after->docked_host_id().has_value());
    test::expect_true(ship1_after->destination() ==
                      ShipDestination{NoDestination{}});
    std::println(std::cout, "✓ Docked ships get undocked when one dies");
  }

  // Recursive killing of landed ships
  {
    shipnum_t carrier_num;
    shipnum_t fighter1_num;
    shipnum_t fighter2_num;

    // Phase 1: Create carrier and fighters, set up landing relationship
    {
      auto carrier_handle = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                                .owned_by(1)
                                .with_alive(true)
                                .in_star_orbit(1)
                                .build_handle();
      carrier_num = carrier_handle->number();

      // Create fighter1 landed on carrier
      auto fighter1_handle = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                                 .owned_by(1)
                                 .with_alive(true)
                                 .docked_to(carrier_num)
                                 .build_handle();
      fighter1_num = fighter1_handle->number();

      // Create fighter2 landed on carrier
      auto fighter2_handle = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                                 .owned_by(1)
                                 .with_alive(true)
                                 .docked_to(carrier_num)
                                 .build_handle();
      fighter2_num = fighter2_handle->number();

      // Handles auto-save when they go out of scope
    }

    // Phase 2: Clear cache and reload fresh data
    em.clear_cache();

    // Phase 3: Kill the carrier - should recursively kill fighters
    em.mutate_ship(carrier_num,
                   [&](Ship& carrier) { kill_ship(em, 1, carrier); });

    // Phase 4: Verify all ships are hard-deleted from database
    em.clear_cache();
    test::expect_throws<EntityNotFoundError>(
        [&]() { em.peek_ship(carrier_num); });
    test::expect_throws<EntityNotFoundError>(
        [&]() { em.peek_ship(fighter1_num); });
    test::expect_throws<EntityNotFoundError>(
        [&]() { em.peek_ship(fighter2_num); });
    std::println(std::cout, "✓ Recursive killing of landed ships works");
  }

  // Deterministic testing of VnTargetRecord::record_destruction_star
  {
    VnTargetRecord record{};

    // Slot 1 empty -> recorded in primary_star
    record.record_destruction_star(10, true);
    test::expect_eq(record.primary_star(), starnum_t{10});
    test::expect_eq(record.secondary_star(), std::nullopt);

    // Slot 2 empty -> recorded in secondary_star
    record.record_destruction_star(20, false);
    test::expect_eq(record.primary_star(), starnum_t{10});
    test::expect_eq(record.secondary_star(), starnum_t{20});

    // Both slots filled -> replace primary_star when replace_primary is true
    record.record_destruction_star(30, true);
    test::expect_eq(record.primary_star(), starnum_t{30});
    test::expect_eq(record.secondary_star(), starnum_t{20});

    // Both slots filled -> replace secondary_star when replace_primary is false
    record.record_destruction_star(40, false);
    test::expect_eq(record.primary_star(), starnum_t{30});
    test::expect_eq(record.secondary_star(), starnum_t{40});

    std::println(
        std::cout,
        "✓ VnTargetRecord::record_destruction_star deterministic test works");
  }

  // Foreign key referential integrity cleanup on kill_ship (SpaceMirrorShip,
  // TransporterShip, ProtectData, ShipTarget)
  {
    shipnum_t target_id{};
    shipnum_t mirror_id{};
    shipnum_t trans_id{};
    shipnum_t escort_id{};
    shipnum_t chaser_id{};

    {
      auto target_handle = TestShipBuilder(em, ShipType::STYPE_DESTROYER)
                               .owned_by(2)
                               .with_alive(true)
                               .in_star_orbit(1)
                               .build_handle();
      target_id = target_handle->number();

      auto mirror_handle = TestShipBuilder(em, ShipType::STYPE_MIRROR)
                               .owned_by(1)
                               .with_alive(true)
                               .in_star_orbit(1)
                               .with_aim(AimedAtData::at_ship(target_id, 75))
                               .build_handle();
      mirror_id = mirror_handle->number();

      auto trans_handle =
          TestShipBuilder(em, ShipType::OTYPE_TRANSDEV)
              .owned_by(1)
              .with_alive(true)
              .landed_on(1, 1, {1, 1})
              .with_special(TransportData{.target_ship = target_id})
              .build_handle();
      trans_id = trans_handle->number();

      auto escort_handle = TestShipBuilder(em, ShipType::STYPE_CRUISER)
                               .owned_by(1)
                               .with_alive(true)
                               .in_star_orbit(1)
                               .build_handle();
      test::expect_true(escort_handle->set_protect_ship(target_id));
      escort_id = escort_handle->number();

      auto chaser_handle = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                               .owned_by(1)
                               .with_alive(true)
                               .in_star_orbit(1)
                               .build_handle();
      chaser_handle->set_ship_destination(target_id);
      chaser_id = chaser_handle->number();
    }

    em.clear_cache();
    em.mutate_ship(target_id, [&](Ship& target) { kill_ship(em, 1, target); });

    em.clear_cache();
    const auto* mirror_after = em.peek_ship(mirror_id)->as<SpaceMirrorShip>();
    test::expect_ne(mirror_after, nullptr);
    test::expect_eq(mirror_after->aimed_level(), ScopeLevel::LEVEL_UNIV);
    test::expect_eq(mirror_after->aimed_ship(), std::nullopt);

    const auto* trans_after = em.peek_ship(trans_id)->as<TransporterShip>();
    test::expect_ne(trans_after, nullptr);
    test::expect_eq(trans_after->target_ship(), std::nullopt);

    const auto* escort_after = em.peek_ship(escort_id);
    test::expect_ne(escort_after, nullptr);
    test::expect_eq(escort_after->protect().ship, std::nullopt);

    const auto* chaser_after = em.peek_ship(chaser_id);
    test::expect_ne(chaser_after, nullptr);
    test::expect_true(chaser_after->destination() ==
                      ShipDestination{NoDestination{}});
    std::println(std::cout,
                 "✓ kill_ship clears SpaceMirrorShip, TransporterShip, "
                 "ProtectData, and ShipTarget references");
  }

  // kill_ship inside DeferredWriteScope records pending deletion for commit()
  {
    shipnum_t deferred_ship_id{};
    {
      auto ship_handle = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                             .owned_by(2)
                             .in_star_orbit(1)
                             .build_handle();
      deferred_ship_id = ship_handle->number();
    }

    {
      auto scope = em.create_deferred_write_scope();
      em.mutate_ship(deferred_ship_id,
                     [&](Ship& target) { kill_ship(em, 1, target); });
      scope.commit();
    }

    em.clear_cache();
    test::expect_throws<EntityNotFoundError>(
        [&]() { em.peek_ship(deferred_ship_id); });
    std::println(std::cout,
                 "✓ kill_ship inside DeferredWriteScope deletes ship on "
                 "commit()");
  }

  // ReadOnlyScope blocks kill_ship before mutating AutonomousShip in memory
  {
    auto vn_copy =
        TestShipBuilder(ShipType::OTYPE_VN).owned_by(2).build_in_memory();
    auto ro = em.create_read_only_scope();
    test::expect_throws<ReadOnlyError>([&] { kill_ship(em, 1, *vn_copy); });
    test::expect_eq(vn_copy->as<VonNeumannShip>()->who_killed(), std::nullopt);
  }

  std::println(std::cout, "\n✅ All kill_ship() tests passed!");
  return 0;
}
