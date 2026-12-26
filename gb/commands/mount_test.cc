// SPDX-License-Identifier: Apache-2.0

/// \file mount_test.cc
/// \brief Unit tests for mount command and mount_ship_crystal mechanic.

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_mount_persistence() {
  TestContext ctx;
  const auto races = ctx.with_races();

  const auto ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                           .owned_by(races.empire, 1)
                           .in_star_orbit(1)
                           .with_mount(1)
                           .with_crystals(2)
                           .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);

  ctx.assert_dispatch_success(g, std::format("mount #{}", ship_id));

  const auto* final_ship = ctx.em.peek_ship(ship_id);
  test::expect_ne(final_ship, nullptr);
  test::expect_eq(final_ship->mounted(), 1);
  test::expect_eq(final_ship->crystals(), 1);
  test::expect_contains(g.out.str(), "Mounted.");

  std::println(std::cout, "✓ mount persistence test passed");
}

void test_mount_errors() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Ship 1: has mount, 0 crystals
  const auto ship1_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                            .owned_by(races.empire, 1)
                            .in_star_orbit(1)
                            .with_mount(1)
                            .with_crystals(0)
                            .build();

  // Ship 2: no crystal mount
  const auto ship2_id = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                            .owned_by(races.empire, 1)
                            .in_star_orbit(1)
                            .with_mount(0)
                            .with_crystals(2)
                            .build();

  // Ship 3: owned by Nomads
  const auto ship3_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                            .owned_by(races.nomad, 1)
                            .in_star_orbit(1)
                            .with_mount(1)
                            .with_crystals(2)
                            .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_star(1);

  // 1. Min/max args check (< 2 or > 2 args)
  ctx.assert_dispatch_rejected(g, "mount");
  test::expect_contains(g.out.str(), "Syntax: mount <ship>");
  ctx.assert_dispatch_rejected(g, "mount #1 extra");
  test::expect_contains(g.out.str(), "Syntax: mount <ship>");

  // 2. No crystals on board
  ctx.assert_dispatch_rejected(g, std::format("mount #{}", ship1_id));
  test::expect_contains(g.out.str(), "You have no crystals on board.");

  // 3. Ship not equipped with crystal mount
  ctx.assert_dispatch_rejected(g, std::format("mount #{}", ship2_id));
  test::expect_contains(g.out.str(),
                        "This ship is not equipped with a crystal mount.");

  // 4. Already mounted
  ctx.em.mutate_ship(ship1_id, [](Ship& s) {
    s.mount_crystal();
    s.add_crystals(1);
  });
  ctx.assert_dispatch_rejected(g, std::format("mount #{}", ship1_id));
  test::expect_contains(g.out.str(), "You already have a crystal mounted.");

  // 5. Explicit foreign ship and Factory with blueprint mount rejected
  ctx.assert_dispatch_rejected(g, std::format("mount #{}", ship3_id));
  test::expect_contains(g.out.str(),
                        std::format("You don't own ship #{}.", ship3_id));

  const auto fac_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                          .owned_by(races.empire, 1)
                          .in_star_orbit(1)
                          .with_build_type(ShipType::STYPE_BATTLE)
                          .with_crystals(2)
                          .build();
  ctx.assert_dispatch_rejected(g, std::format("mount #{}", fac_id));
  test::expect_contains(g.out.str(),
                        "This ship is not equipped with a crystal mount.");

  std::println(std::cout, "✓ mount error cases passed");
}

void test_mount_json_mode() {
  TestContext ctx;
  const auto races = ctx.with_races();

  const auto ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                           .owned_by(races.empire, 1)
                           .in_star_orbit(1)
                           .with_mount(1)
                           .with_crystals(2)
                           .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);
  g.set_ui_mode(GB::presentation::UiMode::JSON);

  ctx.assert_dispatch_success(g, std::format("mount #{}", ship_id));

  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Mounted.");
  test::expect_contains(g.out.str(), R"("type":"ship")");

  std::println(std::cout, "✓ mount JSON mode test passed");
}

}  // namespace

int main() {
  test_mount_persistence();
  test_mount_errors();
  test_mount_json_mode();

  std::println(std::cout, "\n✅ All mount tests passed!");
  return 0;
}
