// SPDX-License-Identifier: Apache-2.0

/// \file sell_test.cc
/// \brief Unit tests for sell command

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

constexpr player_t seller = 2;
constexpr player_t guest_rival = 3;

shipnum_t setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, seller);
  world.add_race("Guests", 100.0, true, guest_rival);
  ctx.em.mutate_race(seller, [](Race& r) { r.appoint_governor(2); });
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(seller);
    s.mark_inhabited_by(seller);
    s.set_governor(seller, 1);
    s.set_AP(seller, 100);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.mark_explored_by(seller);
    p.admin_override_colony_demographics(seller, {.numsectsowned = 5});
    auto& col = p.ensure_colony(seller);
    col.drain_stockpile();
    col.deposit_stockpile(
        {.resources = 1000, .destruct = 200, .fuel = 500, .crystals = 50});
  });

  return TestShipBuilder(ctx.em, ShipType::OTYPE_GOV)
      .owned_by(seller, 1)
      .landed_on(1, 1, {0, 0})
      .build();
}

void test_sell_happy_paths() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, seller, 1);
  g.set_scope_planet(1, 1);

  // 1. Sell resources (min(20, 100) = 20 AP deducted)
  ctx.assert_dispatch_success(g, {"sell", "r", "100"}, 20);
  test::expect_contains(g.out.str(), "Lot #1 - 100 units of resources.");
  const auto* p1 = ctx.em.peek_planet(1, 1);
  test::expect_eq(p1->colony(seller).commodity(CommodType::RESOURCE), 900);
  const auto* lot1 = ctx.em.peek_commod(1);
  test::expect_ne(lot1, nullptr);
  test::expect_eq(lot1->origin(), PlanetTarget{1, 1});
  test::expect_false(lot1->active_bid().has_value());

  // 2. Sell fuel (min(20, 50) = 20 AP)
  ctx.assert_dispatch_success(g, {"sell", "f", "50"}, 20);
  const auto* p2 = ctx.em.peek_planet(1, 1);
  test::expect_eq(p2->colony(seller).commodity(CommodType::FUEL), 450);

  // 3. Sell destruct (min(20, 25) = 20 AP)
  ctx.assert_dispatch_success(g, {"sell", "d", "25"}, 20);
  const auto* p3 = ctx.em.peek_planet(1, 1);
  test::expect_eq(p3->colony(seller).commodity(CommodType::DESTRUCT), 175);

  // 4. Sell crystals in JSON mode (min(20, 10) = 10 AP)
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"sell", "x", "10"}, 10);
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Lot #4 - 10 units of crystals.");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  g.set_ui_mode(UiMode::ASCII);
  const auto* p4 = ctx.em.peek_planet(1, 1);
  test::expect_eq(p4->colony(seller).commodity(CommodType::CRYSTAL), 40);

  // 5. Sell 64-bit resource lot (4'294'967'296 == 2^32) saturates AP to 20
  // instead of narrowing to 0 AP
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(seller, 50); });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    auto& col = p.ensure_colony(seller);
    col.drain_stockpile();
    col.deposit(CommodType::RESOURCE, 5'000'000'000LL);
  });
  ctx.assert_dispatch_success(g, {"sell", "r", "4294967296"}, 20);
  test::expect_eq(ctx.em.peek_commod(5)->amount(), 4'294'967'296LL);
}

void test_sell_insufficient_ap() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set Star AP to 5 (< 20 required for 100 units)
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(seller, 5); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, seller, 1);
  g.set_scope_planet(1, 1);

  ctx.assert_dispatch_rejected(g, {"sell", "r", "100"});
  test::expect_contains(g.out.str(), "action points");
}

void test_sell_role_rejections() {
  TestContext ctx;
  setup_test_world(ctx);

  // 1. Guest race rejection
  {
    auto& registry = get_test_session_registry();
    GameObj g(ctx.em, registry);
    ctx.setup_game_obj(g, guest_rival, 1);
    g.set_scope_planet(1, 1);

    ctx.assert_dispatch_rejected(g, {"sell", "r", "100"});
    test::expect_contains(g.out.str(), "Guest races cannot use this command.");
  }

  // 2. Star control rejection (Governor 2 when star is assigned to Governor 1)
  {
    auto& registry = get_test_session_registry();
    GameObj g(ctx.em, registry);
    ctx.setup_game_obj(g, seller, 2);  // Governor 2
    g.set_scope_planet(1, 1);

    ctx.assert_dispatch_rejected(g, {"sell", "r", "100"});
    test::expect_contains(g.out.str(),
                          "You are not authorized to do that in this system.");
  }
}

void test_sell_domain_errors() {
  TestContext ctx;
  const shipnum_t port_ship = setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, seller, 1);
  g.set_scope_planet(1, 1);

  // 1. Arity checks (< 3 args and > 3 args)
  ctx.assert_dispatch_rejected(g, {"sell", "r"});
  test::expect_contains(g.out.str(), "Syntax: sell <r|d|f|x> <amount>");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"sell", "r", "10", "extra"});
  test::expect_contains(g.out.str(), "Syntax: sell <r|d|f|x> <amount>");

  // 2. Non-positive or non-numeric amount
  for (const std::string_view bad : {"0", "-10", "abc"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"sell", "r", std::string{bad}});
    test::expect_contains(g.out.str(),
                          "Invalid amount: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: sell <r|d|f|x> <amount>");
  }

  // 3. Invalid or empty commodity
  ctx.assert_dispatch_rejected(g, {"sell", "z", "100"});
  test::expect_contains(g.out.str(),
                        "Permitted commodities are r, d, f, and x");
  ctx.assert_dispatch_rejected(g, {"sell", "", "100"});
  test::expect_contains(g.out.str(),
                        "Permitted commodities are r, d, f, and x");

  // 4. Enslaved planet
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(guest_rival); });
  ctx.assert_dispatch_rejected(g, {"sell", "r", "100"});
  test::expect_contains(g.out.str(), "This planet is enslaved to player 3.");
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.free_slaves(); });

  // 5. Starport conditions (damaged, non-starport, alien-owned, dead)
  TestShipBuilder(ctx.em, ShipType::STYPE_POD)
      .owned_by(seller, 1)
      .in_planet_orbit(1, 1)
      .build();
  TestShipBuilder(ctx.em, ShipType::OTYPE_GOV)
      .owned_by(guest_rival, 1)
      .in_planet_orbit(1, 1)
      .build();
  ctx.em.mutate_ship(port_ship, [](Ship& s) { s.admin_override_damage(50); });
  ctx.assert_dispatch_rejected(g, {"sell", "r", "100"});
  test::expect_contains(
      g.out.str(),
      "You don't have an undamaged space port or government center here.");
  ctx.em.mutate_ship(port_ship, [](Ship& s) {
    s.admin_override_damage(0);
    s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
  });
  ctx.assert_dispatch_rejected(g, {"sell", "r", "100"});
  test::expect_contains(
      g.out.str(),
      "You don't have an undamaged space port or government center here.");
  const shipnum_t orb_station = TestShipBuilder(ctx.em, ShipType::STYPE_STATION)
                                    .owned_by(seller, 1)
                                    .in_planet_orbit(1, 1)
                                    .build();
  ctx.assert_dispatch_success(g, {"sell", "r", "1"}, 1);
  ctx.em.mutate_ship(orb_station, [&](Ship& s) { ctx.em.destroy_ship(s); });
  ctx.em.mutate_ship(port_ship,
                     [](Ship& s) { s.land_on_planet(1, 1, {0, 0}); });

  // 6. Zero stockpile for r, d, f, x
  ctx.em.mutate_planet(
      1, 1, [](Planet& p) { p.ensure_colony(seller).drain_stockpile(); });
  ctx.assert_dispatch_rejected(g, {"sell", "r", "10"});
  test::expect_contains(g.out.str(),
                        "You don't have any resources here to sell!");
  ctx.assert_dispatch_rejected(g, {"sell", "d", "10"});
  test::expect_contains(g.out.str(),
                        "You don't have any destruct here to sell!");
  ctx.assert_dispatch_rejected(g, {"sell", "f", "10"});
  test::expect_contains(g.out.str(), "You don't have any fuel here to sell!");
  ctx.assert_dispatch_rejected(g, {"sell", "x", "10"});
  test::expect_contains(g.out.str(),
                        "You don't have any crystals here to sell!");

  // 7. Invalid scope (universe level)
  g.set_scope_univ();
  ctx.assert_dispatch_rejected(g, {"sell", "r", "100"});
  test::expect_contains(g.out.str(), "Invalid scope");
}

}  // namespace

int main() {
  test_sell_happy_paths();
  test_sell_insufficient_ap();
  test_sell_role_rejections();
  test_sell_domain_errors();

  std::println(std::cout, "✓ sell_test passed!");
  return 0;
}
