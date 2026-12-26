// SPDX-License-Identifier: Apache-2.0

/// \file dismount_test.cc
/// \brief Unit tests for dismount command and dismount_ship_crystal mechanic.

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_dismount_with_hyperdrive_and_laser() {
  TestContext ctx;
  const auto races = ctx.with_races();

  const shipnum_t ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                .owned_by(races.empire, 1)
                                .in_star_orbit(1)
                                .with_mount(1)
                                .with_crystals(1)
                                .build();
  ctx.em.mutate_ship(ship_id, [](Ship& s) {
    s.mount_crystal();
    s.install_hyperdrive();
    s.charge_hyperdrive();
    s.install_laser();
    s.set_fire_laser(5);
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);

  ctx.assert_dispatch_success(g, std::format("dismount #{}", ship_id));

  const auto* final_ship = ctx.em.peek_ship(ship_id);
  test::expect_ne(final_ship, nullptr);
  test::expect_eq(final_ship->mounted(), 0);
  test::expect_eq(final_ship->crystals(), 2);
  test::expect_eq(final_ship->hyper_drive().charge, 0U);
  test::expect_eq(final_ship->fire_laser(), 0);
  test::expect_contains(g.out.str(), "Dismounted.");
  test::expect_contains(g.out.str(), "Discharged.");
  test::expect_contains(g.out.str(), "Laser deactivated.");

  std::println(std::cout, "✓ dismount with hyperdrive and laser passed");
}

void test_dismount_without_charge_or_active_laser() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Case A: laser == 1, fire_laser == 0, charge == 0
  const shipnum_t ship1_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .with_mount(1)
                                 .with_crystals(0)
                                 .build();
  ctx.em.mutate_ship(ship1_id, [](Ship& s) {
    s.mount_crystal();
    s.discharge_hyperdrive();
    s.install_laser();
    s.set_fire_laser(0);
  });

  // Case B: laser == 0, charge == 0
  const shipnum_t ship2_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .with_mount(1)
                                 .with_crystals(0)
                                 .build();
  ctx.em.mutate_ship(ship2_id, [](Ship& s) {
    s.mount_crystal();
    s.discharge_hyperdrive();
    s.destroy_laser();
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_star(1);

  ctx.assert_dispatch_success(g, std::format("dismount #{}", ship1_id));
  test::expect_eq(g.out.str(), std::string("Dismounted.\n"));

  ctx.assert_dispatch_success(g, std::format("dismount #{}", ship2_id));
  test::expect_eq(g.out.str(), std::string("Dismounted.\n"));

  std::println(std::cout, "✓ dismount without charge or active laser passed");
}

void test_dismount_errors() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Ship 1: max crystals on board (127) and mounted
  const shipnum_t ship1_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .with_mount(1)
                                 .with_crystals(127)
                                 .build();
  ctx.em.mutate_ship(ship1_id, [](Ship& s) { s.mount_crystal(); });

  // Ship 2: has mount, not mounted
  const shipnum_t ship2_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .with_mount(1)
                                 .with_crystals(1)
                                 .build();

  // Ship 3: no crystal mount
  const shipnum_t ship3_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .with_mount(0)
                                 .build();

  // Ship 4: owned byNomads
  const shipnum_t ship4_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                 .owned_by(races.nomad, 1)
                                 .in_star_orbit(1)
                                 .with_mount(1)
                                 .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_star(1);

  // 1. Min/max args check (< 2 or > 2 args)
  ctx.assert_dispatch_rejected(g, "dismount");
  test::expect_contains(g.out.str(), "Syntax: dismount <ship>");
  ctx.assert_dispatch_rejected(g, "dismount #1 extra");
  test::expect_contains(g.out.str(), "Syntax: dismount <ship>");

  // 2. Max crystals already on board
  ctx.assert_dispatch_rejected(g, std::format("dismount #{}", ship1_id));
  test::expect_contains(
      g.out.str(),
      "You can't dismount the crystal. Max allowed already on board.");

  // 3. Not mounted
  ctx.assert_dispatch_rejected(g, std::format("dismount #{}", ship2_id));
  test::expect_contains(g.out.str(), "You don't have a crystal mounted.");

  // 4. Ship not equipped with crystal mount
  ctx.assert_dispatch_rejected(g, std::format("dismount #{}", ship3_id));
  test::expect_contains(g.out.str(),
                        "This ship is not equipped with a crystal mount.");

  // 5. Explicit foreign ship rejected
  ctx.assert_dispatch_rejected(g, std::format("dismount #{}", ship4_id));
  test::expect_contains(g.out.str(),
                        std::format("You don't own ship #{}.", ship4_id));

  std::println(std::cout, "✓ dismount error cases passed");
}

void test_dismount_json_mode() {
  TestContext ctx;
  const auto races = ctx.with_races();

  const shipnum_t ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                .owned_by(races.empire, 1)
                                .in_star_orbit(1)
                                .with_mount(1)
                                .with_crystals(1)
                                .build();
  ctx.em.mutate_ship(ship_id, [](Ship& s) {
    s.mount_crystal();
    s.install_hyperdrive();
    s.charge_hyperdrive();
    s.install_laser();
    s.set_fire_laser(5);
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);
  g.set_ui_mode(GB::presentation::UiMode::JSON);

  ctx.assert_dispatch_success(g, std::format("dismount #{}", ship_id));

  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Dismounted.");
  test::expect_contains(g.out.str(), "Discharged.");
  test::expect_contains(g.out.str(), "Laser deactivated.");
  test::expect_contains(g.out.str(), R"("type":"ship")");

  std::println(std::cout, "✓ dismount JSON mode test passed");
}

}  // namespace

int main() {
  test_dismount_with_hyperdrive_and_laser();
  test_dismount_without_charge_or_active_laser();
  test_dismount_errors();
  test_dismount_json_mode();

  std::println(std::cout, "\n✅ All dismount tests passed!");
  return 0;
}
