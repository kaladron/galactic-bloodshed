// SPDX-License-Identifier: Apache-2.0

/// \file dock_test.cc
/// \brief Unit tests for peaceful dock command and dock_single_ship mechanics.

import commands;
import dallib;
import gb.entities;
import gb.mechanics;
import gb.presentation.ship_ops;
import gb.services;
import test;
import std;

namespace {

constexpr player_t fleet_owner = 2;
constexpr player_t enemy_owner = 3;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Pilots", 100.0, false, fleet_owner);
  world.add_race("Enemies", 100.0, false, enemy_owner);
  ctx.em.mutate_race(fleet_owner, [](Race& r) { r.appoint_governor(2); });
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(fleet_owner);
    s.set_AP(fleet_owner, 50);
  });

  // Ship 1: Fleet owner Fighter
  TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
      .owned_by(fleet_owner, 1)
      .named("Docker")
      .in_star_orbit(1, 100.0, 200.0)
      .with_crew(0, 10)
      .with_fuel(100.0)
      .build();

  // Ship 2: Fleet owner Carrier (close to ship 1)
  TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
      .owned_by(fleet_owner, 1)
      .named("Carrier")
      .in_star_orbit(1, 100.0, 200.0)
      .with_fuel(100.0)
      .build();

  // Ship 3: Enemy Cargo Ship
  TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
      .owned_by(enemy_owner, 1)
      .named("Target")
      .in_star_orbit(1, 100.0, 200.0)
      .with_destruct(0)
      .with_fuel(100.0)
      .build();

  // Ship 4: Far away ship
  TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
      .owned_by(fleet_owner, 1)
      .named("FarTarget")
      .in_star_orbit(1, 500.0, 500.0)
      .with_fuel(100.0)
      .build();
}

void test_dock_happy_paths_and_json_presentation() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, fleet_owner, governor_t{1});
  ctx.setup_game_obj(g, fleet_owner, 1);
  g.set_scope_star(1);

  // 1. Successful dock (0 AP)
  ctx.assert_dispatch_success(g, "dock #1 #2", 0);
  test::expect_contains(g.out.str(), "docked with");

  const auto* s1 = ctx.em.peek_ship(1);
  const auto* s2 = ctx.em.peek_ship(2);
  test::expect_true(s1 != nullptr);
  test::expect_true(s2 != nullptr);
  test::expect_false(std::holds_alternative<Spaceborne>(s1->location()));
  test::expect_true(std::holds_alternative<Moored>(s1->location()));
  test::expect_false(std::holds_alternative<Landed>(s1->location()));
  test::expect_eq(s1->moored_ship_id(), shipnum_t{2});
  test::expect_true(s1->destination() == ShipDestination{NoDestination{}});
  test::expect_false(std::holds_alternative<Spaceborne>(s2->location()));
  test::expect_true(std::holds_alternative<Moored>(s2->location()));
  test::expect_false(std::holds_alternative<Landed>(s2->location()));
  test::expect_eq(s2->moored_ship_id(), shipnum_t{1});
  test::expect_true(s2->destination() == ShipDestination{NoDestination{}});

  // 2. JSON presentation mode for dock
  ctx.em.mutate_ship(1, [](Ship& s) { s.undock_from_ship(); });
  ctx.em.mutate_ship(2, [](Ship& s) { s.undock_from_ship(); });
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "dock #1 #2", 0);
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("type":"ship")");
  test::expect_contains(g.out.str(), "docked with");

  ctx.verify_universe_invariants();
}

void test_dock_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, fleet_owner, governor_t{1});
  ctx.setup_game_obj(g, fleet_owner, 1);
  g.set_scope_star(1);

  // 1. Min/max args violation (< 3 or > 3 args)
  ctx.assert_dispatch_rejected(g, "dock #1");
  test::expect_contains(g.out.str(), "Syntax: dock <ship> <target_ship>");
  ctx.assert_dispatch_rejected(g, "dock #1 #2 extra");
  test::expect_contains(g.out.str(), "Syntax: dock <ship> <target_ship>");

  // 2. Docking with self
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 #1");
  test::expect_contains(g.out.str(), "You can't dock with yourself!");

  // 3. Out of range docking
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 #4");
  test::expect_contains(g.out.str(), "10.00 or closer");

  // 4. Docking with enemy-owned ship (unauthorized)
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 #3");
  test::expect_contains(g.out.str(), "You are not authorized to do this.");

  // 5. Non-existent target ship
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 #9999");
  test::expect_contains(g.out.str(), "The ship wasn't found.");

  // 6. Invalid target ship number string (rejected even when source ship
  // pattern matches zero ships)
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 invalid");
  test::expect_contains(g.out.str(), "Invalid ship number.");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #9999 invalid");
  test::expect_contains(g.out.str(), "Invalid ship number.");

  // 7. Ships in different scopes
  ctx.em.mutate_ship(2, [](Ship& s) { s.enter_deep_space(); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 #2");
  test::expect_contains(g.out.str(), "Those ships are not in the same scope.");
  ctx.em.mutate_ship(2, [](Ship& s) { s.enter_star_orbit(1); });

  // 8. Insufficient fuel
  ctx.em.mutate_ship(1, [](Ship& s) { s.admin_override_fuel(0.0); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 #2");
  test::expect_contains(g.out.str(), "Not enough fuel.");
  ctx.em.mutate_ship(1, [](Ship& s) { s.admin_override_fuel(100.0); });

  // 9. Irradiated/inactive ship cannot dock
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.set_active(false);
    s.admin_override_radiation(100);
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 #2");
  test::expect_contains(g.out.str(), "is irradiated 100% and inactive.");
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.set_active(true);
    s.admin_override_radiation(0);
  });

  // 10. Subordinate governor (gov 2) cannot dock a ship assigned to governor 1
  g.set_governor(2);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 #2");
  g.set_governor(1);

  // 11. Hyper-drive deactivation on dock
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.install_hyperdrive();
    test::expect_true(s.engage_hyperdrive());
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, "dock #1 #2", 0);
  test::expect_contains(g.out.str(), "Hyper-drive deactivated.");
  test::expect_eq(ctx.em.peek_ship(1)->hyper_drive().on, 0);

  // 12. Already docked ship cannot dock again
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "dock #1 #2");
  test::expect_contains(g.out.str(), "is already docked.");

  // 13. Another undocked ship attempting to dock with already-docked target #2
  shipnum_t pod_docker = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                             .owned_by(fleet_owner, 1)
                             .named("PodDocker")
                             .in_star_orbit(1, 100.0, 200.0)
                             .with_fuel(100.0)
                             .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, std::format("dock #{} #2", pod_docker.value));
  test::expect_contains(g.out.str(), "is already docked.");

  // 14. God mode (Deity player 1) allows docking foreign ships together
  ctx.em.mutate_ship(1, [](Ship& s) { s.undock_from_ship(); });
  ctx.em.mutate_ship(2, [](Ship& s) { s.undock_from_ship(); });
  GameObj god_g(ctx.em, registry, player_t{1}, governor_t{1});
  ctx.setup_game_obj(god_g, 1, 1);
  god_g.set_scope_star(1);
  ctx.assert_dispatch_success(god_g, "dock #3 #2", 0);
  test::expect_contains(god_g.out.str(), "docked with");

  // 15. Multi-ship filter ('f'): first fighter (#1) is too far away (continues
  // loop), second fighter docks with #2, and third fighter aborts on
  // TargetAlreadyDocked.
  ctx.em.mutate_ship(3, [](Ship& s) { s.undock_from_ship(); });
  ctx.em.mutate_ship(2, [](Ship& s) { s.undock_from_ship(); });
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.undock_from_ship();
    s.set_coordinates({500.0, 500.0});
  });
  TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
      .owned_by(fleet_owner, 1)
      .named("NearFighter")
      .in_star_orbit(1, 100.0, 200.0)
      .with_fuel(100.0)
      .build();
  TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
      .owned_by(fleet_owner, 1)
      .named("ThirdFighter")
      .in_star_orbit(1, 100.0, 200.0)
      .with_fuel(100.0)
      .build();
  g.out.str("");
  ctx.assert_dispatch_success(g, "dock f #2", 0);
  test::expect_contains(g.out.str(), "10.00 or closer");
  test::expect_contains(g.out.str(), "docked with");
  test::expect_contains(g.out.str(), "is already docked.");

  // 16. Cross-star and cross-planet docking rejected by
  // ships_co_located_in_space
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.enter_star_orbit(1);
    s.set_coordinates({100.0, 200.0});
  });
  ctx.em.mutate_ship(2, [](Ship& s) {
    s.undock_from_ship();
    s.enter_star_orbit(2);
    s.set_coordinates({100.0, 200.0});
  });
  ctx.assert_dispatch_rejected(g, "dock #1 #2");
  test::expect_contains(g.out.str(), "not in the same scope");
  ctx.em.mutate_ship(2, [](Ship& s) { s.enter_star_orbit(1); });

  ctx.verify_universe_invariants();
}

void test_dock_syncs_berthed_descendants() {
  TestContext ctx;
  setup_test_world(ctx);

  const UniverseCoordinates start_coords{100.0, 200.0};
  const shipnum_t carrier_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
          .owned_by(fleet_owner, 1)
          .named("SyncCarrier")
          .in_star_orbit(1, start_coords.x, start_coords.y)
          .with_fuel(100.0)
          .build();
  const shipnum_t child_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
          .owned_by(fleet_owner, 1)
          .named("SyncFighter")
          .in_star_orbit(1, start_coords.x, start_coords.y)
          .with_fuel(100.0)
          .build();
  const shipnum_t target_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                  .owned_by(fleet_owner, 1)
                                  .named("SyncTarget")
                                  .in_star_orbit(1, 108.0, 200.0)
                                  .with_fuel(100.0)
                                  .build();
  test::expect_true(ctx.em.dock_carrier(child_id, carrier_id).has_value());

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, fleet_owner, governor_t{1});
  ctx.setup_game_obj(g, fleet_owner, 1);
  g.set_scope_star(1);

  ctx.assert_dispatch_success(
      g, std::format("dock #{} #{}", carrier_id.value, target_id.value), 0);

  ctx.em.clear_cache();
  const auto* carrier = ctx.em.peek_ship(carrier_id);
  const auto* child = ctx.em.peek_ship(child_id);
  test::expect_ne(carrier->coordinates(), start_coords);
  test::expect_eq(child->coordinates(), carrier->coordinates());
  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_dock_happy_paths_and_json_presentation();
  test_dock_domain_errors();
  test_dock_syncs_berthed_descendants();

  std::println(std::cout, "✓ dock_test passed!");
  return 0;
}
