// SPDX-License-Identifier: Apache-2.0

/// \file entity_manager_dock_test.cc
/// \brief Unit tests for EntityManager docking, unmooring, and 1-level carrier
/// hierarchy invariant enforcement.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

namespace {

void expect_near(double actual, double expected, double eps = 1e-5) {
  test::expect_true(std::abs(actual - expected) <= eps,
                    std::format("Expected {} to be near {}, difference is {}",
                                actual, expected, std::abs(actual - expected)));
}

void test_dock_carrier_happy_path() {
  TestContext ctx;
  ctx.with_galaxy();
  auto& em = ctx.em;
  em.create_race(make_test_race({.player = 2}));

  const auto carrier_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                              .owned_by(2)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .with_hangar(0)
                              .with_max_hangar(50)
                              .build();
  const double carrier_initial_mass = em.peek_ship(carrier_id)->mass();

  const auto fighter_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                              .owned_by(2)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .with_size(10)
                              .with_hangar(0)
                              .with_max_hangar(0)
                              .build();
  const double fighter_mass = em.peek_ship(fighter_id)->mass();

  em.clear_cache();

  auto result = em.dock_carrier(fighter_id, carrier_id);
  test::expect_true(result.has_value());

  em.clear_cache();
  const auto* carrier_after = em.peek_ship(carrier_id);
  const auto* fighter_after = em.peek_ship(fighter_id);
  test::expect_ne(carrier_after, nullptr);
  test::expect_ne(fighter_after, nullptr);

  test::expect_eq(carrier_after->hangar(), 10);
  test::expect_eq(carrier_after->mass(), carrier_initial_mass + fighter_mass);
  test::expect_true(std::holds_alternative<Berthed>(fighter_after->location()));
  test::expect_true(fighter_after->location() ==
                    ShipLocation{Berthed{carrier_id}});
  test::expect_eq(test::require_value(fighter_after->carrier_id()), carrier_id);
  test::expect_eq(test::require_value(fighter_after->docked_host_id()),
                  carrier_id);
  test::expect_true(fighter_after->destination() ==
                    ShipDestination{NoDestination{}});
}

void test_dock_carrier_errors_and_nested_hierarchy() {
  TestContext ctx;
  ctx.with_galaxy();
  auto& em = ctx.em;
  em.create_race(make_test_race({.player = 2}));

  const auto supercarrier_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                                   .owned_by(2)
                                   .with_alive(true)
                                   .in_star_orbit(1)
                                   .with_hangar(0)
                                   .with_max_hangar(100)
                                   .build();
  const double supercarrier_base_mass = em.peek_ship(supercarrier_id)->mass();

  const auto subcarrier_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                                 .owned_by(2)
                                 .with_alive(true)
                                 .in_star_orbit(1)
                                 .with_size(15)
                                 .with_hangar(0)
                                 .with_max_hangar(10)
                                 .build();
  const double subcarrier_base_mass = em.peek_ship(subcarrier_id)->mass();

  const auto fighter1_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                               .owned_by(2)
                               .with_alive(true)
                               .in_star_orbit(1)
                               .with_size(5)
                               .with_hangar(0)
                               .with_max_hangar(0)
                               .build();
  const double fighter1_mass = em.peek_ship(fighter1_id)->mass();

  const auto fighter2_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                               .owned_by(2)
                               .with_alive(true)
                               .in_star_orbit(1)
                               .with_size(4)
                               .with_hangar(0)
                               .with_max_hangar(0)
                               .build();
  const double fighter2_mass = em.peek_ship(fighter2_id)->mass();

  // 1. Self docking rejected
  auto self_res = em.dock_carrier(supercarrier_id, supercarrier_id);
  test::expect_false(self_res.has_value());
  test::expect_eq(self_res.error(), DockError::SelfDocking);

  // 2. Carrier full rejected
  em.mutate_ship(subcarrier_id, [](Ship& c) { c.admin_override_hangar(8); });
  auto full_res = em.dock_carrier(fighter1_id, subcarrier_id);
  test::expect_false(full_res.has_value());
  test::expect_eq(full_res.error(), DockError::CarrierFull);
  em.mutate_ship(subcarrier_id, [](Ship& c) { c.admin_override_hangar(0); });

  // 3. Multi-tier carrier nesting:
  // Dock Fighter 1 into Subcarrier (hangar: 0 -> 5)
  auto f1_dock = em.dock_carrier(fighter1_id, subcarrier_id);
  test::expect_true(f1_dock.has_value());
  test::expect_eq(em.peek_ship(subcarrier_id)->hangar(), 5);
  expect_near(em.peek_ship(subcarrier_id)->mass(),
              subcarrier_base_mass + fighter1_mass);

  // Dock Subcarrier (containing Fighter 1) into Supercarrier
  auto sub_dock = em.dock_carrier(subcarrier_id, supercarrier_id);
  test::expect_true(sub_dock.has_value());
  test::expect_eq(em.peek_ship(supercarrier_id)->hangar(), 15);
  expect_near(em.peek_ship(supercarrier_id)->mass(),
              supercarrier_base_mass + subcarrier_base_mass + fighter1_mass);

  // 4. Cycle detection: Supercarrier cannot dock into Subcarrier or Fighter 1
  auto cycle_sub = em.dock_carrier(supercarrier_id, subcarrier_id);
  test::expect_false(cycle_sub.has_value());
  test::expect_eq(cycle_sub.error(), DockError::CycleDetected);

  auto cycle_f1 = em.dock_carrier(supercarrier_id, fighter1_id);
  test::expect_false(cycle_f1.has_value());
  test::expect_eq(cycle_f1.error(), DockError::CycleDetected);

  // 5. Dock Fighter 2 into Subcarrier while Subcarrier is inside Supercarrier!
  // Mass delta must propagate up to Supercarrier.
  auto f2_dock = em.dock_carrier(fighter2_id, subcarrier_id);
  test::expect_true(f2_dock.has_value());
  test::expect_eq(em.peek_ship(subcarrier_id)->hangar(), 9);
  expect_near(em.peek_ship(subcarrier_id)->mass(),
              subcarrier_base_mass + fighter1_mass + fighter2_mass);
  expect_near(em.peek_ship(supercarrier_id)->mass(),
              supercarrier_base_mass + subcarrier_base_mass + fighter1_mass +
                  fighter2_mass);

  // 6. Undock Fighter 2 from Subcarrier: mass reduction propagates up to
  // Supercarrier
  auto f2_undock = em.undock_carrier(fighter2_id, ScopeLevel::LEVEL_STAR);
  test::expect_true(f2_undock.has_value());
  test::expect_eq(em.peek_ship(subcarrier_id)->hangar(), 5);
  expect_near(em.peek_ship(subcarrier_id)->mass(),
              subcarrier_base_mass + fighter1_mass);
  expect_near(em.peek_ship(supercarrier_id)->mass(),
              supercarrier_base_mass + subcarrier_base_mass + fighter1_mass);

  // 7. Undock Subcarrier from Supercarrier: restores Supercarrier mass &
  // hangar, while Subcarrier still contains Fighter 1.
  auto sub_undock = em.undock_carrier(subcarrier_id, ScopeLevel::LEVEL_STAR);
  test::expect_true(sub_undock.has_value());
  test::expect_eq(em.peek_ship(supercarrier_id)->hangar(), 0);
  expect_near(em.peek_ship(supercarrier_id)->mass(), supercarrier_base_mass);
  test::expect_eq(em.peek_ship(subcarrier_id)->hangar(), 5);
  expect_near(em.peek_ship(subcarrier_id)->mass(),
              subcarrier_base_mass + fighter1_mass);
}

void test_undock_carrier() {
  TestContext ctx;
  ctx.with_galaxy();
  auto& em = ctx.em;
  em.create_race(make_test_race({.player = 2}));

  const auto carrier_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                              .owned_by(2)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .with_hangar(0)
                              .with_max_hangar(50)
                              .build();
  const double carrier_initial_mass = em.peek_ship(carrier_id)->mass();

  const auto fighter_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                              .owned_by(2)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .with_size(10)
                              .with_hangar(0)
                              .with_max_hangar(0)
                              .build();

  // Dock first
  auto dock_res = em.dock_carrier(fighter_id, carrier_id);
  test::expect_true(dock_res.has_value());

  // Invalid undock scope fails before mutating carrier hangar or child state
  test::expect_throws<std::invalid_argument>(
      [&] { (void)em.undock_carrier(fighter_id, ScopeLevel::LEVEL_SHIP); });
  test::expect_throws<std::logic_error>(
      [&] { (void)em.undock_carrier(fighter_id, ScopeLevel::LEVEL_PLAN); });
  test::expect_eq(em.peek_ship(carrier_id)->hangar(), 10);
  test::expect_true(em.peek_ship(fighter_id)->location() ==
                    ShipLocation{Berthed{carrier_id}});

  // Undock
  auto undock_res = em.undock_carrier(fighter_id, ScopeLevel::LEVEL_STAR);
  test::expect_true(undock_res.has_value());

  em.clear_cache();
  const auto* carrier_after = em.peek_ship(carrier_id);
  const auto* fighter_after = em.peek_ship(fighter_id);

  test::expect_eq(carrier_after->hangar(), 0);
  test::expect_eq(carrier_after->mass(), carrier_initial_mass);
  test::expect_true(
      std::holds_alternative<Spaceborne>(fighter_after->location()));
  test::expect_false(fighter_after->docked_host_id().has_value());
  test::expect_true(fighter_after->destination() ==
                    ShipDestination{NoDestination{}});
  test::expect_true(fighter_after->location() ==
                    ShipLocation{Spaceborne{InStar{starnum_t{1}}}});

  // Undocking an already undocked ship fails
  auto fail_res = em.undock_carrier(fighter_id);
  test::expect_false(fail_res.has_value());
  test::expect_eq(fail_res.error(), UndockError::NotDocked);
}

void test_moor_and_unmoor_ships() {
  TestContext ctx;
  ctx.with_galaxy();
  auto& em = ctx.em;
  em.create_race(make_test_race({.player = 2}));

  const auto s1_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                         .owned_by(2)
                         .with_alive(true)
                         .in_star_orbit(1)
                         .build();
  const auto s2_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                         .owned_by(2)
                         .with_alive(true)
                         .in_star_orbit(1)
                         .build();

  // Self mooring rejected
  auto self_res = em.moor_ships(s1_id, s1_id);
  test::expect_false(self_res.has_value());
  test::expect_eq(self_res.error(), DockError::SelfDocking);

  // Scope mismatch rejected
  em.mutate_ship(s2_id, [](Ship& s) { s.enter_deep_space(); });
  auto scope_res = em.moor_ships(s1_id, s2_id);
  test::expect_false(scope_res.has_value());
  test::expect_eq(scope_res.error(), DockError::ScopeMismatch);
  em.mutate_ship(s2_id, [](Ship& s) { s.enter_star_orbit(1); });

  // Successful mooring
  auto moor_res = em.moor_ships(s1_id, s2_id);
  test::expect_true(moor_res.has_value());

  em.clear_cache();
  const auto* s1_peek = em.peek_ship(s1_id);
  const auto* s2_peek = em.peek_ship(s2_id);

  test::expect_true(std::holds_alternative<Moored>(s1_peek->location()));
  test::expect_true(std::holds_alternative<Moored>(s2_peek->location()));
  test::expect_true(s1_peek->location() ==
                    ShipLocation{Moored{InStar{starnum_t{1}}, s2_id}});
  test::expect_true(s2_peek->location() ==
                    ShipLocation{Moored{InStar{starnum_t{1}}, s1_id}});
  test::expect_eq(test::require_value(s1_peek->moored_ship_id()), s2_id);
  test::expect_eq(test::require_value(s2_peek->moored_ship_id()), s1_id);
  test::expect_false(s1_peek->carrier_id().has_value());
  test::expect_true(s1_peek->destination() == ShipDestination{NoDestination{}});
  test::expect_true(s2_peek->destination() == ShipDestination{NoDestination{}});

  // Unmoor from s1 clears both
  auto unmoor_res = em.unmoor_ships(s1_id);
  test::expect_true(unmoor_res.has_value());

  em.clear_cache();
  const auto* s1_after = em.peek_ship(s1_id);
  const auto* s2_after = em.peek_ship(s2_id);

  test::expect_true(std::holds_alternative<Spaceborne>(s1_after->location()));
  test::expect_true(std::holds_alternative<Spaceborne>(s2_after->location()));
  test::expect_false(s1_after->docked_host_id().has_value());
  test::expect_false(s2_after->docked_host_id().has_value());
  test::expect_true(s1_after->destination() ==
                    ShipDestination{NoDestination{}});
  test::expect_true(s2_after->destination() ==
                    ShipDestination{NoDestination{}});

  // Unmooring an already-spaceborne ship returns UndockError::NotDocked.
  const auto already_free = em.unmoor_ships(s1_id);
  test::expect_false(already_free.has_value());
  test::expect_eq(already_free.error(), UndockError::NotDocked);

  // Unilateral exits from Moored throw without breaking the mooring.
  test::expect_true(em.moor_ships(s1_id, s2_id).has_value());
  em.mutate_ship(s2_id, [&](Ship& s) {
    test::expect_throws<std::logic_error>(
        [&] { s.set_ship_destination(s1_id); });
    test::expect_throws<std::logic_error>([&] { s.dock_into_carrier(s1_id); });
  });
  em.clear_cache();
  test::expect_eq(em.peek_ship(s1_id)->moored_ship_id(), s2_id);
  test::expect_eq(em.peek_ship(s2_id)->moored_ship_id(), s1_id);
  test::expect_true(em.unmoor_ships(s1_id).has_value());

  // Unmooring a synthetic non-reciprocal Moored row fails fast without
  // mutating a Spaceborne (ShipTarget) or Berthed partner.
  ship_struct stray_raw =
      ShipPersistence::to_struct(*ShipFactory::create_from_template(
          ShipType::STYPE_CARRIER, Recipient{player_t{2}, Race::leader_id}));
  stray_raw.location = Moored{InStar{starnum_t{1}}, s2_id};
  const shipnum_t stray_id =
      em.create_ship(ShipPersistence::from_struct(std::move(stray_raw)))
          ->number();
  em.mutate_ship(s2_id, [&](Ship& s) { s.set_ship_destination(stray_id); });
  test::expect_throws<std::logic_error>(
      [&] { (void)em.unmoor_ships(stray_id); });
  em.clear_cache();
  test::expect_eq(em.peek_ship(stray_id)->moored_ship_id(), s2_id);
  test::expect_true(em.peek_ship(s2_id)->location() ==
                    ShipLocation{Spaceborne{.frame = InStar{starnum_t{1}},
                                            .order = ShipTarget{stray_id}}});

  em.mutate_ship(s2_id, [&](Ship& s) { s.dock_into_carrier(stray_id); });
  test::expect_throws<std::logic_error>(
      [&] { (void)em.unmoor_ships(stray_id); });
  em.clear_cache();
  test::expect_eq(em.peek_ship(stray_id)->moored_ship_id(), s2_id);
  test::expect_true(em.peek_ship(s2_id)->location() ==
                    ShipLocation{Berthed{stray_id}});
}

void test_kill_ship_carrier_and_child_accounting() {
  TestContext ctx;
  ctx.with_galaxy();
  auto& em = ctx.em;
  em.create_race(make_test_race({.player = 2}));

  const auto carrier_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                              .owned_by(2)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .with_hangar(0)
                              .with_max_hangar(50)
                              .build();
  const double carrier_initial_mass = em.peek_ship(carrier_id)->mass();

  const auto fighter_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                              .owned_by(2)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .with_size(10)
                              .with_hangar(0)
                              .with_max_hangar(0)
                              .build();

  // Dock fighter into carrier
  auto dock_res = em.dock_carrier(fighter_id, carrier_id);
  test::expect_true(dock_res.has_value());

  // Retiring the child ship directly should update the living carrier's hangar
  // and mass
  em.mutate_ship(fighter_id, [&](Ship& f) { em.destroy_ship(f); });

  em.clear_cache();
  const auto* carrier_after = em.peek_ship(carrier_id);
  test::expect_ne(carrier_after, nullptr);
  test::expect_eq(carrier_after->hangar(), 0);
  test::expect_eq(carrier_after->mass(), carrier_initial_mass);

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_ship(fighter_id); });

  // 3-tier intermediate carrier retirement: destroying Subcarrier while
  // Supercarrier (+ sibling escort) survives must not double-subtract nested
  // craft mass from Supercarrier
  const auto super_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                            .owned_by(2)
                            .with_alive(true)
                            .in_star_orbit(1)
                            .with_max_hangar(50)
                            .build();
  const double super_base_mass = em.peek_ship(super_id)->mass();
  const auto sibling_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                              .owned_by(2)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .with_size(10)
                              .build();
  const double sibling_mass = em.peek_ship(sibling_id)->mass();
  const auto sub_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                          .owned_by(2)
                          .with_alive(true)
                          .in_star_orbit(1)
                          .with_size(15)
                          .with_max_hangar(10)
                          .build();
  const auto craft_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                            .owned_by(2)
                            .with_alive(true)
                            .in_star_orbit(1)
                            .with_size(5)
                            .build();

  test::expect_true(em.dock_carrier(sibling_id, super_id).has_value());
  test::expect_true(em.dock_carrier(craft_id, sub_id).has_value());
  test::expect_true(em.dock_carrier(sub_id, super_id).has_value());

  em.mutate_ship(sub_id, [&](Ship& sub) { em.destroy_ship(sub); });

  em.clear_cache();
  const auto* super_after_sub = em.peek_ship(super_id);
  test::expect_eq(super_after_sub->hangar(), 10);
  test::expect_lt(
      std::abs(super_after_sub->mass() - (super_base_mass + sibling_mass)),
      1e-6);
  test::expect_throws<EntityNotFoundError>([&]() { em.peek_ship(sub_id); });
  test::expect_throws<EntityNotFoundError>([&]() { em.peek_ship(craft_id); });

  // Retiring Supercarrier destroys remaining docked craft recursively
  em.mutate_ship(super_id, [&](Ship& s) { em.destroy_ship(s); });

  em.clear_cache();
  test::expect_throws<EntityNotFoundError>([&]() { em.peek_ship(super_id); });
  test::expect_throws<EntityNotFoundError>([&]() { em.peek_ship(sibling_id); });
}

void test_ancestor_carriers_and_corrupt_db_cycles() {
  TestContext ctx;
  ctx.with_galaxy();
  auto& em = ctx.em;
  em.create_race(make_test_race({.player = 2}));

  const auto carrier1_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                               .owned_by(2)
                               .with_alive(true)
                               .in_star_orbit(1)
                               .with_max_hangar(100)
                               .build();
  const auto carrier2_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                               .owned_by(2)
                               .with_alive(true)
                               .in_star_orbit(1)
                               .with_size(20)
                               .with_max_hangar(50)
                               .build();
  const auto fighter_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                              .owned_by(2)
                              .with_alive(true)
                              .in_star_orbit(1)
                              .with_size(10)
                              .build();

  // Multi-tier docking: fighter inside carrier2 inside carrier1
  test::expect_true(em.dock_carrier(fighter_id, carrier2_id).has_value());
  test::expect_true(em.dock_carrier(carrier2_id, carrier1_id).has_value());

  // Chain order verification
  const auto fighter_ancestors = em.ancestor_carriers(fighter_id);
  test::expect_eq(fighter_ancestors.size(), 2zu);
  test::expect_eq(fighter_ancestors[0], carrier2_id);
  test::expect_eq(fighter_ancestors[1], carrier1_id);

  const auto carrier2_ancestors = em.ancestor_carriers(carrier2_id);
  test::expect_eq(carrier2_ancestors.size(), 1zu);
  test::expect_eq(carrier2_ancestors[0], carrier1_id);

  const auto carrier1_ancestors = em.ancestor_carriers(carrier1_id);
  test::expect_true(carrier1_ancestors.empty());

  // Non-existent ship throws EntityNotFoundError
  test::expect_throws<EntityNotFoundError>(
      [&]() { static_cast<void>(em.ancestor_carriers(9999)); });

  // Corrupt-DB cycle detection throws std::runtime_error
  // Force carrier1 to orbit fighter
  em.mutate_ship(carrier1_id,
                 [&](Ship& s) { s.dock_into_carrier(fighter_id); });
  test::expect_throws<std::runtime_error>(
      [&]() { static_cast<void>(em.ancestor_carriers(fighter_id)); });
}

void test_carrier_colocation_orbit_sync_and_mass_propagation() {
  TestContext ctx;
  const auto races = ctx.with_races();
  auto& em = ctx.em;

  const auto super_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                            .owned_by(races.empire)
                            .in_star_orbit(1)
                            .with_max_hangar(200)
                            .build();
  const auto sub_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                          .owned_by(races.empire)
                          .in_star_orbit(2)
                          .with_size(20)
                          .with_max_hangar(50)
                          .build();
  const auto landed_id = TestShipBuilder(em, ShipType::STYPE_SHUTTLE)
                             .owned_by(races.empire)
                             .landed_on(1, 1, Coordinates{0, 0})
                             .build();

  // Cross-star docking & mooring rejected; orbit-to-surface rejected
  test::expect_eq(em.dock_carrier(sub_id, super_id).error(),
                  DockError::ScopeMismatch);
  test::expect_eq(em.moor_ships(sub_id, super_id).error(),
                  DockError::ScopeMismatch);
  test::expect_eq(em.dock_carrier(landed_id, super_id).error(),
                  DockError::NotSpaceborne);

  // Co-locate sub_id & craft_id at Star 1, dock craft -> sub -> super
  em.mutate_ship(sub_id, [](Ship& s) { s.enter_star_orbit(1); });
  const auto craft_id = TestShipBuilder(em, ShipType::STYPE_SHUTTLE)
                            .owned_by(races.empire)
                            .in_star_orbit(1)
                            .with_size(5)
                            .build();
  test::expect_true(em.dock_carrier(craft_id, sub_id).has_value());
  test::expect_true(em.dock_carrier(sub_id, super_id).has_value());
  test::expect_true(em.effective_ship_orbit(*em.peek_ship(craft_id)) ==
                    OrbitalFrame{InStar{starnum_t{1}}});
  test::expect_true(
      em.effective_ship_orbit(*em.peek_ship(landed_id)) ==
      OrbitalFrame{OrbitingPlanet{PlanetId{starnum_t{1}, planetnum_t{1}}}});

  // Move super_id to deep space and sync descendants: effective_ship_orbit
  // tracks the root carrier and descendant coordinates update recursively
  em.mutate_ship(super_id, [](Ship& s) {
    s.enter_deep_space();
    s.set_coordinates({4200.0, -1800.0});
  });
  em.sync_carrier_descendants(*em.peek_ship(super_id));
  test::expect_true(em.effective_ship_orbit(*em.peek_ship(craft_id)) ==
                    OrbitalFrame{DeepSpace{}});
  test::expect_eq(em.peek_ship(craft_id)->orbited_star(), std::nullopt);
  test::expect_eq(em.peek_ship(craft_id)->coordinates(),
                  (UniverseCoordinates{4200.0, -1800.0}));

  // Adding cargo to craft_id propagates exact mass delta up sub_id and super_id
  const double super_before = em.peek_ship(super_id)->mass();
  const double sub_before = em.peek_ship(sub_id)->mass();
  double delta = 0.0;
  em.mutate_ship(craft_id, [&](Ship& c) {
    const double m0 = c.mass();
    c.add_resource(10);
    delta = c.mass() - m0;
  });
  em.propagate_carried_mass_delta(*em.peek_ship(craft_id), delta);
  expect_near(em.peek_ship(sub_id)->mass(), sub_before + delta);
  expect_near(em.peek_ship(super_id)->mass(), super_before + delta);
}

}  // namespace

int main() {
  test_dock_carrier_happy_path();
  test_dock_carrier_errors_and_nested_hierarchy();
  test_undock_carrier();
  test_moor_and_unmoor_ships();
  test_kill_ship_carrier_and_child_accounting();
  test_ancestor_carriers_and_corrupt_db_cycles();
  test_carrier_colocation_orbit_sync_and_mass_propagation();
  std::println(std::cout, "All EntityManager dock tests passed!");
  return 0;
}
