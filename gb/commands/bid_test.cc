// SPDX-License-Identifier: Apache-2.0

/// \file bid_test.cc
/// \brief Unit tests for the commodities market bidding system.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import commands;
import std;

namespace {
constexpr player_t buyer = 2;
constexpr player_t seller = 3;
}  // namespace

int main() {
  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Buyers", 100.0, false, buyer);
  world.add_race("Sellers", 100.0, false, seller);

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(buyer);
    s.mark_inhabited_by(buyer);
    s.set_AP(buyer, 50);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.mark_explored_by(buyer); });

  ctx.em.mutate_race(buyer, [](Race& r) { r.leader().set_money(10000); });
  ctx.em.mutate_race(seller, [](Race& r) { r.leader().set_money(5000); });

  // Create a landed government center for bidding on Sol / Earth (Star 1,
  // Planet 1)
  const shipnum_t port_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_GOV)
                                  .owned_by(buyer, 1)
                                  .landed_on(1, 1, {0, 0})
                                  .build();

  (void)ctx.em.create_commod(seller, 1, CommodType::RESOURCE, 100,
                             PlanetTarget{1, 1});
  {
    auto lot2 = ctx.em.create_commod(buyer, 1, CommodType::DESTRUCT, 50,
                                     PlanetTarget{1, 1});
    lot2->mark_ready_for_delivery();
  }
  {
    auto lot3 = ctx.em.create_commod(seller, 1, CommodType::FUEL, 200,
                                     PlanetTarget{1, 1});
    lot3->place_bid(MarketBid{seller, 1, 100, PlanetTarget{1, 1}});
  }
  (void)ctx.em.create_commod(seller, 1, CommodType::CRYSTAL, 10,
                             PlanetTarget{1, 1});
  // Create and delete lot 5 to test missing lot lookup within 1..max_commod_id
  (void)ctx.em.create_commod(seller, 1, CommodType::RESOURCE, 25,
                             PlanetTarget{1, 1});
  {
    auto barrier = ctx.em.create_deletion_barrier();
    ctx.em.delete_commod(5);
  }
  (void)ctx.em.create_commod(seller, 1, CommodType::RESOURCE, 25,
                             PlanetTarget{1, 1});

  // Create GameObj for mortal buyer
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, buyer, 1);
  g.set_scope_univ();

  std::println(std::cout,
               "List all commodities at UNIV, STAR, and orbiting SHIP scopes");
  {
    ctx.assert_dispatch_success(g, {"bid"});
    test::expect_contains(g.out.str(), "Galactic Bloodshed Commodities Market");
    test::expect_contains(g.out.str(), "*");

    g.set_scope_star(1);
    ctx.assert_dispatch_success(g, {"bid"});
    test::expect_contains(g.out.str(), "Galactic Bloodshed Commodities Market");

    const shipnum_t orbiter = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                                  .owned_by(buyer, 1)
                                  .in_star_orbit(1)
                                  .build();
    g.set_scope_ship(orbiter);
    ctx.assert_dispatch_success(g, {"bid"});
    test::expect_contains(g.out.str(), "Galactic Bloodshed Commodities Market");
    g.set_scope_star(1);

    ctx.assert_dispatch_rejected(g, {"bid", "1", "1000"});
    test::expect_contains(g.out.str(),
                          "You have to be in a planet scope to buy.");

    for (const char* t : {"r", "d", "f", "x"}) {
      ctx.assert_dispatch_success(g, {"bid", t});
      test::expect_contains(g.out.str(),
                            "Galactic Bloodshed Commodities Market");
    }
    ctx.assert_dispatch_rejected(g, {"bid", "z"});
    test::expect_contains(g.out.str(), "No such type of commodity.");
    ctx.assert_dispatch_rejected(g, {"bid", ""});
    test::expect_contains(g.out.str(), "No such type of commodity.");
  }

  g.set_scope_planet(1, 1);

  std::println(std::cout, "Place initial bid on commodity and list in JSON");
  {
    ctx.assert_dispatch_success(g, {"bid", "1", "1000"});
    test::expect_contains(g.out.str(), "Bid accepted.");

    ctx.em.clear_cache();
    const auto* c_after = ctx.em.peek_commod(1);
    test::expect_eq(c_after->active_bid(),
                    std::optional<MarketBid>{
                        MarketBid{buyer, 1, 1000, PlanetTarget{1, 1}}});

    // Listing at PLAN scope hides seller's destination on lot 3 from mortals,
    // reveals buyer's destination on lot 1, and reveals all to Deity
    ctx.em.mutate_commod(3, [](Commod& c) {
      c.place_bid(MarketBid{seller, 1, 200, PlanetTarget{1, 2}});
    });
    ctx.assert_dispatch_success(g, {"bid"});
    test::expect_contains(g.out.str(), "Sol /Eart");
    test::expect_false(g.out.str().contains("Sol /Mars"));
    GameObj god_g(ctx.em, registry);
    ctx.setup_game_obj(god_g, 1, 1);
    god_g.set_scope_planet(1, 1);
    ctx.assert_dispatch_success(god_g, {"bid"});
    test::expect_contains(god_g.out.str(), "Sol /Mars");

    g.set_ui_mode(UiMode::JSON);
    ctx.assert_dispatch_success(g, {"bid", "r"});
    test::expect_contains(g.out.str(), R"("type":"market_lot")");
    g.set_ui_mode(UiMode::ASCII);
  }

  std::println(std::cout, "Raise existing bid in JSON mode");
  {
    const auto* c_before = ctx.em.peek_commod(1);
    const auto min_next = c_before->min_next_bid();
    test::expect_true(min_next.has_value());
    const money_t new_bid = min_next.value_or(0) + 10;

    g.set_ui_mode(UiMode::JSON);
    ctx.assert_dispatch_success(g, {"bid", "1", std::to_string(new_bid)});
    test::expect_contains(g.out.str(), R"("type":"message")");
    test::expect_contains(g.out.str(), "Bid accepted.");
    test::expect_contains(g.out.str(), R"("type":"market_lot")");
    g.set_ui_mode(UiMode::ASCII);

    ctx.em.clear_cache();
    const auto* c_after = ctx.em.peek_commod(1);
    test::expect_eq(c_after->bid(), new_bid);
    const auto outbid_teles = ctx.em.get_telegrams(buyer, 1);
    test::expect_false(outbid_teles.empty());
    test::expect_contains(outbid_teles.back().message,
                          "The bid on lot #1 (100 resources) has been upped");
  }

  std::println(std::cout, "Validation and error branches");
  {
    // Invalid lot / bid parsing and bounds
    ctx.assert_dispatch_rejected(g, {"bid", "abc", "1000"});
    test::expect_contains(g.out.str(),
                          "Invalid lot: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: bid ");
    ctx.assert_dispatch_rejected(g, {"bid", "1", "abc"});
    test::expect_contains(g.out.str(),
                          "Invalid bid: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: bid ");
    ctx.assert_dispatch_rejected(g, {"bid", "0", "1000"});
    test::expect_contains(g.out.str(),
                          "Invalid lot: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: bid ");
    ctx.assert_dispatch_rejected(g, {"bid", "999", "1000"});
    test::expect_contains(g.out.str(), "Illegal lot number.");
    ctx.assert_dispatch_rejected(g, {"bid", "5000000000", "1000"});
    test::expect_contains(g.out.str(), "Illegal lot number.");
    ctx.assert_dispatch_rejected(g, {"bid", "1", "1000", "extra"});
    test::expect_contains(g.out.str(), "Syntax: bid ");

    // Non-existent lot (id 5 within 1..max_commod_id)
    ctx.assert_dispatch_rejected(g, {"bid", "5", "1000"});
    test::expect_contains(g.out.str(), "No such lot for sale.");

    // Non-positive bids rejected at parse time, low bid on an existing bid,
    // low-price (1..9) same-bid rejection, and INT64_MAX unoutbiddable lot
    // rejection
    ctx.assert_dispatch_rejected(g, {"bid", "2", "0"});
    test::expect_contains(g.out.str(),
                          "Invalid bid: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: bid ");
    ctx.assert_dispatch_rejected(g, {"bid", "2", "-5"});
    test::expect_contains(g.out.str(),
                          "Invalid bid: expected a positive integer.");
    test::expect_contains(g.out.str(), "Syntax: bid ");
    ctx.assert_dispatch_rejected(g, {"bid", "1", "100"});
    test::expect_contains(g.out.str(), "You must bid at least");
    ctx.assert_dispatch_success(g, {"bid", "4", "5"});
    ctx.assert_dispatch_rejected(g, {"bid", "4", "5"});
    test::expect_contains(g.out.str(), "You must bid at least 6.");
    ctx.assert_dispatch_success(g, {"bid", "4", "6"});
    const commodnum_t max_lot =
        ctx.em
            .create_commod(seller, 1, CommodType::CRYSTAL, 1,
                           PlanetTarget{1, 1})
            ->id();
    ctx.em.mutate_commod(max_lot, [](Commod& c) {
      c.place_bid(MarketBid{seller, 1, std::numeric_limits<money_t>::max(),
                            PlanetTarget{1, 1}});
    });
    ctx.assert_dispatch_rejected(
        g, {"bid", std::format("{}", max_lot),
            std::format("{}", std::numeric_limits<money_t>::max())});
    test::expect_contains(g.out.str(),
                          "This lot is already at the maximum bid.");

    // Seller setting minimum price from same vs different planet/star
    ctx.assert_dispatch_success(g, {"bid", "2", "200"});
    const commodnum_t other_planet_lot =
        ctx.em
            .create_commod(buyer, 1, CommodType::DESTRUCT, 50,
                           PlanetTarget{1, 2})
            ->id();
    ctx.assert_dispatch_rejected(
        g, {"bid", std::format("{}", other_planet_lot), "300"});
    test::expect_contains(
        g.out.str(),
        "You can only set a minimum price for your lot from the location");
    const commodnum_t other_star_lot =
        ctx.em
            .create_commod(buyer, 1, CommodType::DESTRUCT, 50,
                           PlanetTarget{2, 1})
            ->id();
    ctx.assert_dispatch_rejected(
        g, {"bid", std::format("{}", other_star_lot), "300"});
    test::expect_contains(
        g.out.str(),
        "You can only set a minimum price for your lot from the location");

    // Insufficient funds (buying on credit)
    ctx.assert_dispatch_rejected(g, {"bid", "4", "999999"});
    test::expect_contains(g.out.str(), "Sorry, no buying on credit allowed.");

    // Damaged starport, rival starport, unlanded ground-only starport, and
    // orbital Habitat
    const shipnum_t rival_port = TestShipBuilder(ctx.em, ShipType::OTYPE_GOV)
                                     .owned_by(seller, 1)
                                     .landed_on(1, 1, {1, 0})
                                     .build();
    ctx.em.mutate_ship(port_ship, [](Ship& s) { s.admin_override_damage(50); });
    ctx.assert_dispatch_rejected(g, {"bid", "4", "500"});
    test::expect_contains(
        g.out.str(),
        "You don't have an undamaged space port or government center here.");
    ctx.em.mutate_ship(rival_port, [&](Ship& s) { ctx.em.destroy_ship(s); });
    ctx.em.mutate_ship(port_ship, [](Ship& s) {
      s.admin_override_damage(0);
      s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
    });
    ctx.assert_dispatch_rejected(g, {"bid", "4", "500"});
    test::expect_contains(
        g.out.str(),
        "You don't have an undamaged space port or government center here.");
    const shipnum_t orb_hab = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                  .owned_by(buyer, 1)
                                  .in_planet_orbit(1, 1)
                                  .build();
    ctx.assert_dispatch_success(g, {"bid", "4", "150"});
    ctx.em.mutate_ship(orb_hab, [&](Ship& s) { ctx.em.destroy_ship(s); });
    ctx.em.mutate_ship(port_ship,
                       [](Ship& s) { s.land_on_planet(1, 1, {0, 0}); });

    // Enslaved planet
    ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(seller); });
    ctx.assert_dispatch_rejected(g, {"bid", "4", "500"});
    test::expect_contains(g.out.str(), "This planet is enslaved to player 3.");
    ctx.em.mutate_planet(1, 1, [](Planet& p) { p.free_slaves(); });

    // Unauthorized governor in star system
    ctx.em.mutate_race(buyer, [](Race& r) { r.appoint_governor(2); });
    g.set_governor(2);
    ctx.assert_dispatch_rejected(g, {"bid", "4", "500"});
    test::expect_contains(g.out.str(),
                          "You are not authorized to do that in this system.");
    g.set_governor(1);

    // 64-bit lot ID accepted by bid and listed by live-ID CommodList
    constexpr commodnum_t wide_lot{5'000'000'000LL};
    {
      JsonStore store(ctx.db);
      CommodRepository(store).save(Commod{wide_lot, seller, 1, CommodType::FUEL,
                                          25, PlanetTarget{1, 1}});
    }
    ctx.assert_dispatch_success(g, {"bid", "5000000000", "250"});
    test::expect_contains(g.out.str(), "Bid accepted.");
    test::expect_eq(ctx.em.peek_commod(wide_lot)->bid(), 250);
    ctx.assert_dispatch_success(g, {"bid"});
    test::expect_contains(g.out.str(), "5000000000");

    // Guest race cannot bid
    ctx.em.mutate_race(buyer, [](Race& r) { r.set_role(RaceRole::Guest); });
    GameObj g2(ctx.em, registry);
    ctx.setup_game_obj(g2, buyer, 1);
    g2.set_scope_planet(1, 1);
    ctx.assert_dispatch_rejected(g2, {"bid", "4", "500"});
    test::expect_contains(g2.out.str(), "Guest races cannot use this command.");
  }

  std::println(std::cout, "All bid tests passed!");
  return 0;
}
