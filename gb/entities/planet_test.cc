// SPDX-License-Identifier: Apache-2.0

/// \file planet_test.cc
/// \brief Unit tests for Planet domain methods, dimensions, and toroidal
/// geometry.

import gb.entities;
import gb.log;
import gb.services;
import gb.turn;
import test;
import std;

int main() {
  // Test 1: Planet primary-key constructor, validation, and dimensions
  {
    Planet pk_planet{PlanetId{3, 2}, PlanetType::MARS, Coordinates{16, 8}};
    test::expect_eq(pk_planet.star_id(), starnum_t{3});
    test::expect_eq(pk_planet.planet_order(), planetnum_t{2});
    test::expect_eq(pk_planet.type(), PlanetType::MARS);
    test::expect_eq(pk_planet.dimensions(), Coordinates{16, 8});

    test::expect_throws<std::invalid_argument>(
        []() { (void)Planet{PlanetId{starnum_t{0}, planetnum_t{1}}}; });
    test::expect_throws<std::invalid_argument>(
        []() { (void)Planet{PlanetId{starnum_t{1}, planetnum_t{0}}}; });
    test::expect_throws<std::invalid_argument>(
        []() { (void)PlanetPersistence::from_struct(planet_struct{}); });

    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    test::expect_eq(planet.star_id(), starnum_t{1});
    test::expect_eq(planet.planet_order(), planetnum_t{1});
    test::expect_eq(planet.dimensions(), Coordinates(0, 0));

    planet.set_dimensions(Coordinates(20, 10));
    test::expect_eq(planet.dimensions().x, 20);
    test::expect_eq(planet.dimensions().y, 10);
    test::expect_eq(planet.dimensions(), Coordinates(20, 10));

    planet.set_dimensions(Coordinates(12, 6));
    test::expect_eq(planet.dimensions(), Coordinates(12, 6));
  }

  // Test 2: Bounds checking with is_valid
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    planet.set_dimensions(Coordinates(10, 8));

    test::expect_true(planet.is_valid({0, 0}));
    test::expect_true(planet.is_valid({9, 7}));
    test::expect_true(planet.is_valid({5, 4}));

    test::expect_false(planet.is_valid({-1, 0}));
    test::expect_false(planet.is_valid({0, -1}));
    test::expect_false(planet.is_valid({10, 0}));
    test::expect_false(planet.is_valid({0, 8}));
    test::expect_false(planet.is_valid({10, 8}));
  }

  // Test 3: Toroidal coordinate wrapping
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    planet.set_dimensions(Coordinates(10, 8));

    // Within bounds: unchanged
    test::expect_eq(planet.wrap({0, 3}), Coordinates(0, 3));
    test::expect_eq(planet.wrap({9, 3}), Coordinates(9, 3));

    // Horizontal wrap across right boundary
    test::expect_eq(planet.wrap({10, 3}), Coordinates(0, 3));
    test::expect_eq(planet.wrap({15, 3}), Coordinates(5, 3));

    // Horizontal wrap across left boundary
    test::expect_eq(planet.wrap({-1, 3}), Coordinates(9, 3));
    test::expect_eq(planet.wrap({-10, 3}), Coordinates(0, 3));
    test::expect_eq(planet.wrap({-11, 3}), Coordinates(9, 3));

    // Zero width safety check
    Planet uninit_planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    test::expect_eq(uninit_planet.wrap({5, 3}), Coordinates(5, 3));
  }

  // Test 4: Planet gravity calculation
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    planet.set_dimensions(Coordinates(20, 10));
    const double expected_gravity = 20.0 * 10.0 * GRAV_FACTOR;
    test::expect_true(std::abs(planet.gravity() - expected_gravity) < 1e-6);
  }

  // Test 5: Coordinate adjacency on planet surface
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    planet.set_dimensions(Coordinates(10, 8));

    // Direct and diagonal neighbors
    test::expect_true(planet.is_adjacent({5, 5}, {5, 5}));
    test::expect_true(planet.is_adjacent({5, 5}, {6, 5}));
    test::expect_true(planet.is_adjacent({5, 5}, {4, 5}));
    test::expect_true(planet.is_adjacent({5, 5}, {5, 6}));
    test::expect_true(planet.is_adjacent({5, 5}, {5, 4}));
    test::expect_true(planet.is_adjacent({5, 5}, {6, 6}));
    test::expect_true(planet.is_adjacent({5, 5}, {4, 4}));

    // Non-adjacent locations
    test::expect_false(planet.is_adjacent({5, 5}, {7, 5}));
    test::expect_false(planet.is_adjacent({5, 5}, {5, 7}));
    test::expect_false(planet.is_adjacent({5, 5}, {7, 7}));

    // Toroidal seam wrapping adjacency
    test::expect_true(planet.is_adjacent({0, 4}, {9, 4}));
    test::expect_true(planet.is_adjacent({0, 4}, {9, 5}));
    test::expect_true(planet.is_adjacent({0, 4}, {9, 3}));
    test::expect_true(planet.is_adjacent({9, 4}, {0, 4}));

    // Non-wrapping vertical separation across polar caps
    test::expect_false(planet.is_adjacent({5, 0}, {5, 7}));

    // adjacent_coordinates: interior point has 8 neighbors
    auto interior_neighbors = planet.adjacent_coordinates({5, 5});
    test::expect_eq(interior_neighbors.size(), 8);
    for (const auto& neighbor : interior_neighbors) {
      test::expect_true(planet.is_adjacent({5, 5}, neighbor));
    }

    // adjacent_coordinates: north pole (y == 0) has 5 neighbors
    auto north_pole_neighbors = planet.adjacent_coordinates({0, 0});
    test::expect_eq(north_pole_neighbors.size(), 5);
    for (const auto& neighbor : north_pole_neighbors) {
      test::expect_true(planet.is_adjacent({0, 0}, neighbor));
      test::expect_true(neighbor.y >= 0 && neighbor.y <= 1);
    }

    // adjacent_coordinates: south pole (y == 7) has 5 neighbors
    auto south_pole_neighbors = planet.adjacent_coordinates({5, 7});
    test::expect_eq(south_pole_neighbors.size(), 5);
    for (const auto& neighbor : south_pole_neighbors) {
      test::expect_true(planet.is_adjacent({5, 7}, neighbor));
      test::expect_true(neighbor.y >= 6 && neighbor.y <= 7);
    }

    // random_adjacent_coordinates returns a valid adjacent neighbor
    auto random_neighbor = planet.random_adjacent_coordinates({5, 5});
    test::expect_true(planet.is_adjacent({5, 5}, random_neighbor));

    // Cylindrical distance tests:
    // Standard Euclidean distance without wrapping
    test::expect_true(
        std::abs(planet.cylindrical_distance({2, 3}, {5, 7}) - 5.0) < 1e-6);
    // Symmetry across x = 0 and x = Maxx - 1 (width = 10)
    // Distance (0, 2) <-> (9, 2) must be 1.0 in BOTH directions (not 0.0
    // or 9.0)
    test::expect_true(
        std::abs(planet.cylindrical_distance({0, 2}, {9, 2}) - 1.0) < 1e-6);
    test::expect_true(
        std::abs(planet.cylindrical_distance({9, 2}, {0, 2}) - 1.0) < 1e-6);
    // Diagonal seam wrapping: (0, 1) to (9, 2) has dx = 1, dy = 1 -> sqrt(2)
    test::expect_true(std::abs(planet.cylindrical_distance({0, 1}, {9, 2}) -
                               std::sqrt(2.0)) < 1e-6);
    test::expect_true(std::abs(planet.cylindrical_distance({9, 2}, {0, 1}) -
                               std::sqrt(2.0)) < 1e-6);
    // Polar separation does NOT wrap vertically: (5, 0) to (5, 7) has dy = 7
    test::expect_true(
        std::abs(planet.cylindrical_distance({5, 0}, {5, 7}) - 7.0) < 1e-6);
  }

  // Test 5b: CommodityManifest, ShippingRoute, and Commod domain methods
  {
    CommodityManifest manifest{};
    test::expect_false(manifest.any());
    manifest.fuel = true;
    test::expect_true(manifest.any());
    manifest.fuel = false;
    manifest.destruct = true;
    test::expect_true(manifest.any());
    manifest.destruct = false;
    manifest.resources = true;
    test::expect_true(manifest.any());
    manifest.resources = false;
    manifest.crystals = true;
    test::expect_true(manifest.any());

    Stockpile sp{};
    test::expect_true(sp.empty());
    sp.destruct = 1;
    test::expect_false(sp.empty());
    sp.destruct = 0;
    sp.fuel = 1;
    test::expect_false(sp.empty());
    sp.fuel = 0;
    sp.crystals = 1;
    test::expect_false(sp.empty());

    // Stockpile::operator[](CommodType) (const & mutable) and try_withdraw,
    // plus Colony::commodity / deposit / try_withdraw / withdraw_up_to
    static_assert([]() consteval {
      Stockpile s{};
      s[CommodType::RESOURCE] = 100;
      s[CommodType::DESTRUCT] = 40;
      s[CommodType::FUEL] = 60;
      s[CommodType::CRYSTAL] = 10;
      const Stockpile& cs = s;
      if (cs[CommodType::RESOURCE] != 100 || cs[CommodType::DESTRUCT] != 40 ||
          cs[CommodType::FUEL] != 60 || cs[CommodType::CRYSTAL] != 10) {
        return false;
      }
      if (s.try_withdraw(CommodType::RESOURCE, -1) ||
          s.try_withdraw(CommodType::RESOURCE, 101) ||
          !s.try_withdraw(CommodType::RESOURCE, 0) ||
          !s.try_withdraw(CommodType::RESOURCE, 100) ||
          cs[CommodType::RESOURCE] != 0) {
        return false;
      }

      Colony col{};
      col.deposit(CommodType::RESOURCE, 50);
      col.deposit(CommodType::DESTRUCT, 20);
      col.deposit(CommodType::FUEL, 30);
      col.deposit(CommodType::CRYSTAL, 5);
      // Negative adjustments clamp at 0.
      col.deposit(CommodType::CRYSTAL, -99);
      if (col.commodity(CommodType::RESOURCE) != 50 ||
          col.commodity(CommodType::DESTRUCT) != 20 ||
          col.commodity(CommodType::FUEL) != 30 ||
          col.commodity(CommodType::CRYSTAL) != 0) {
        return false;
      }
      if (col.try_withdraw(CommodType::FUEL, -1) ||
          col.try_withdraw(CommodType::FUEL, 31) ||
          !col.try_withdraw(CommodType::FUEL, 0) ||
          !col.try_withdraw(CommodType::FUEL, 30) ||
          col.commodity(CommodType::FUEL) != 0) {
        return false;
      }
      return col.withdraw_up_to(CommodType::DESTRUCT, 0) == 0 &&
             col.withdraw_up_to(CommodType::DESTRUCT, -5) == 0 &&
             col.withdraw_up_to(CommodType::DESTRUCT, 12) == 12 &&
             col.withdraw_up_to(CommodType::DESTRUCT, 50) == 8 &&
             col.commodity(CommodType::DESTRUCT) == 0;
    }());
    {
      Stockpile rt_sp{
          .resources = 10, .destruct = 20, .fuel = 30, .crystals = 4};
      test::expect_eq(std::as_const(rt_sp)[CommodType::RESOURCE], 10);
      test::expect_eq(std::as_const(rt_sp)[CommodType::DESTRUCT], 20);
      test::expect_eq(std::as_const(rt_sp)[CommodType::FUEL], 30);
      test::expect_eq(std::as_const(rt_sp)[CommodType::CRYSTAL], 4);
      test::expect_false(rt_sp.try_withdraw(CommodType::FUEL, -1));
      test::expect_false(rt_sp.try_withdraw(CommodType::FUEL, 31));
      test::expect_true(rt_sp.try_withdraw(CommodType::FUEL, 0));
      test::expect_true(rt_sp.try_withdraw(CommodType::FUEL, 30));
      test::expect_eq(rt_sp[CommodType::FUEL], 0);

      Colony rt_col{};
      rt_col.deposit(CommodType::RESOURCE, 15);
      rt_col.deposit(CommodType::DESTRUCT, 25);
      rt_col.deposit(CommodType::FUEL, 35);
      rt_col.deposit(CommodType::CRYSTAL, 5);
      test::expect_eq(rt_col.commodity(CommodType::RESOURCE), 15);
      test::expect_eq(rt_col.commodity(CommodType::DESTRUCT), 25);
      test::expect_false(rt_col.try_withdraw(CommodType::RESOURCE, -1));
      test::expect_false(rt_col.try_withdraw(CommodType::RESOURCE, 16));
      test::expect_true(rt_col.try_withdraw(CommodType::RESOURCE, 15));
      test::expect_eq(rt_col.withdraw_up_to(CommodType::DESTRUCT, 0), 0);
      test::expect_eq(rt_col.withdraw_up_to(CommodType::DESTRUCT, 100), 25);
      test::expect_eq(rt_col.commodity(CommodType::FUEL), 35);
      test::expect_eq(rt_col.commodity(CommodType::CRYSTAL), 5);
    }

    static_assert([]() consteval {
      Planet pl{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{6, 6}};
      if (pl.colony(2).has_route(1) || !pl.colony(2).routes().empty()) {
        return false;
      }
      pl.configure_route(2, 1,
                         {
                             .active = true,
                             .destination = PlanetTarget{2, 3},
                             .load = CommodityManifest::parse("fr"),
                             .landing_coords = {4, 5},
                         });
      const auto found = std::as_const(pl).colony(2).find_route(1);
      if (!found || !found->active() || !found->has_destination() ||
          found->destination() != PlanetTarget{2, 3} ||
          found->landing_coords() != Coordinates{4, 5} || !found->load().fuel ||
          !found->load().resources) {
        return false;
      }
      return pl.remove_route(2, 1) && !pl.remove_route(2, 1) &&
             pl.colony(2).routes().empty();
    }());

    ShippingRoute default_route{};
    test::expect_true(default_route.is_empty());
    test::expect_false(default_route.active());
    test::expect_false(default_route.has_destination());
    test::expect_false(default_route.load().any());
    test::expect_false(default_route.unload().any());
    static_assert(!std::default_initializable<PlanetId>);
    test::expect_eq(PlanetId::try_from(starnum_t{0}, planetnum_t{1}),
                    std::nullopt);
    test::expect_eq(PlanetId::try_from(starnum_t{1}, planetnum_t{0}),
                    std::nullopt);
    test::expect_throws<std::invalid_argument>(
        [] { (void)PlanetTarget{0, 1}; });
    test::expect_throws<std::invalid_argument>(
        [] { (void)PlanetTarget{1, 0}; });
    const PlanetId target{2, 3};
    test::expect_eq(PlanetId::try_from(starnum_t{2}, planetnum_t{3}), target);
    test::expect_eq(target.star(), starnum_t{2});
    test::expect_eq(target.planet(), planetnum_t{3});
    test::expect_true(PlanetId{1, 9} < PlanetId{2, 1});
    test::expect_true(PlanetId{2, 2} < target);
    test::expect_true(std::hash<PlanetId>{}(PlanetId{1, 2}) !=
                      std::hash<PlanetId>{}(PlanetId{2, 1}));
    const std::unordered_set<PlanetId> hashed_ids{PlanetId{1, 2},
                                                  PlanetId{2, 1}, target};
    test::expect_eq(hashed_ids.size(), 3U);
    test::expect_true(hashed_ids.contains(PlanetId{2, 3}));

    Planet route_pl{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{6, 6}};
    test::expect_eq(route_pl.id(), PlanetId{1, 1});
    // Non-inserting no-op clears on uncolonized planet
    route_pl.deactivate_route(2, 1);
    route_pl.clear_route_destination(2, 1);
    route_pl.set_route_landing_coords(2, 1, {0, 0});
    route_pl.set_route_load(2, 1, {});
    route_pl.set_route_unload(2, 1, {});
    route_pl.configure_route(2, 1, {});
    test::expect_false(route_pl.remove_route(2, 1));
    test::expect_false(route_pl.has_colony(2));

    // Player, route channel, and grid bounds validation
    test::expect_throws<std::out_of_range>(
        [&] { route_pl.activate_route(0, 1); });
    test::expect_throws<std::out_of_range>(
        [&] { route_pl.activate_route(2, 0); });
    test::expect_throws<std::out_of_range>(
        [&] { route_pl.activate_route(2, MAX_ROUTES + 1); });
    test::expect_throws<std::out_of_range>(
        [&] { route_pl.set_route_landing_coords(2, 1, {6, 0}); });
    test::expect_throws<std::out_of_range>(
        [&] { route_pl.configure_route(2, 1, {.landing_coords = {-1, 0}}); });
    test::expect_false(route_pl.has_colony(2));

    // Hydration from planet_struct prunes default routes and rejects
    // out-of-bounds landing coordinates
    planet_struct hydrated_ps{
        .dimensions = {4, 4}, .star_id = 1, .planet_order = 1};
    hydrated_ps.colonies[2].routes.emplace(1, route_struct{});
    test::expect_true(
        PlanetPersistence::from_struct(hydrated_ps).colony(2).routes().empty());
    hydrated_ps.colonies[2].routes[1] =
        route_struct{.active = true, .landing_coords = {4, 0}};
    test::expect_throws<std::out_of_range>(
        [&] { (void)PlanetPersistence::from_struct(hydrated_ps); });

    // Incremental mutations and automatic pruning when all fields return to
    // default
    route_pl.activate_route(2, 2);
    // Absent slot on colonized planet is a non-inserting no-op
    route_pl.deactivate_route(2, 3);
    test::expect_false(route_pl.colony(2).has_route(3));
    route_pl.set_route_destination(2, 2, PlanetTarget{4, 1});
    route_pl.set_route_landing_coords(2, 2, {3, 4});
    route_pl.set_route_load(2, 2, CommodityManifest::parse("f"));
    route_pl.set_route_unload(2, 2, CommodityManifest::parse("d"));
    test::expect_true(route_pl.colony(2).has_route(2));
    route_pl.deactivate_route(2, 2);
    route_pl.clear_route_destination(2, 2);
    route_pl.set_route_landing_coords(2, 2, {0, 0});
    route_pl.set_route_load(2, 2, {});
    test::expect_true(route_pl.colony(2).has_route(2));
    route_pl.set_route_unload(2, 2, {});
    test::expect_false(route_pl.colony(2).has_route(2));
    test::expect_true(route_pl.colony(2).routes().empty());

    // MarketBid value-type invariants & round-trip
    static_assert(!std::is_default_constructible_v<MarketBid>);
    static_assert(!std::is_default_constructible_v<Commod>);
    []<typename MB = MarketBid, typename CM = Commod> {
      static_assert(!requires { MB{}; });
      static_assert(!requires { CM{}; });
    }();
    const MarketBid bid1{player_t{2}, governor_t{1}, 500, PlanetTarget{3, 2}};
    test::expect_eq(bid1.bidder(), player_t{2});
    test::expect_eq(bid1.governor(), governor_t{1});
    test::expect_eq(bid1.amount(), 500);
    test::expect_eq(bid1.destination(), PlanetTarget{3, 2});
    test::expect_eq(bid1.to_struct(), MarketBid{bid1.to_struct()}.to_struct());
    test::expect_eq(MarketBid{bid1.to_struct()}, bid1);
    test::expect_throws<std::invalid_argument>(
        [] { (void)MarketBid{player_t{0}, governor_t{1}, 10, {1, 1}}; });
    test::expect_throws<std::invalid_argument>(
        [] { (void)MarketBid{player_t{2}, governor_t{0}, 10, {1, 1}}; });
    test::expect_throws<std::invalid_argument>(
        [] { (void)MarketBid{player_t{2}, governor_t{1}, 0, {1, 1}}; });
    test::expect_throws<std::invalid_argument>([] {
      (void)MarketBid{
          market_bid_struct{.bidder = 2,
                            .governor = 1,
                            .amount = 10,
                            .destination = {.star = 0, .planet = 1}}};
    });

    static_assert(!std::is_constructible_v<Commod, const commod_struct&>,
                  "Commod hydration from commod_struct must go through "
                  "CommodPersistence");
    static_assert(![]<typename T>() {
      return requires { &T::validate_listing; } || requires { &T::validate; };
    }.template operator()<Commod>());
    Commod lot{commodnum_t{1},       player_t{4}, governor_t{1},
               CommodType::RESOURCE, 100,         PlanetTarget{1, 1}};
    test::expect_false(lot.has_bid());
    test::expect_false(lot.active_bid().has_value());
    test::expect_eq(lot.bidder(), std::nullopt);
    test::expect_eq(lot.origin(), PlanetTarget{1, 1});
    test::expect_true(lot.is_origin(PlanetTarget{1, 1}));
    test::expect_false(lot.is_origin(PlanetTarget{2, 1}));
    test::expect_false(lot.is_origin(PlanetTarget{1, 2}));
    test::expect_eq(lot.min_next_bid(), std::optional<money_t>{1});
    lot.place_bid(bid1);
    test::expect_true(lot.has_bid());
    test::expect_eq(lot.active_bid(), std::optional<MarketBid>{bid1});
    test::expect_eq(lot.bidder(), player_t{2});
    test::expect_eq(lot.bid(), 500);
    test::expect_eq(lot.cost_per_unit(), 5.0);
    test::expect_eq(lot.min_next_bid(), std::optional<money_t>{550});
    test::expect_throws<std::invalid_argument>([&] {
      lot.place_bid(MarketBid{player_t{3}, governor_t{1}, 500, {2, 1}});
    });
    test::expect_eq(lot.active_bid(), std::optional<MarketBid>{bid1});
    if (const auto next_bid = lot.min_next_bid()) {
      lot.place_bid(
          MarketBid{player_t{2}, governor_t{1}, *next_bid, PlanetTarget{3, 2}});
    }
    test::expect_true(lot.involves_governor(player_t{4}, governor_t{1}));
    test::expect_false(lot.involves_governor(player_t{4}, governor_t{2}));
    test::expect_true(lot.involves_governor(player_t{2}, governor_t{1}));
    test::expect_false(lot.involves_governor(player_t{2}, governor_t{2}));
    test::expect_false(lot.involves_governor(player_t{3}, governor_t{1}));
    lot.transfer_governor(player_t{4}, governor_t{2}, governor_t{3});
    lot.transfer_governor(player_t{2}, governor_t{2}, governor_t{3});
    lot.transfer_governor(player_t{4}, governor_t{1}, governor_t{2});
    lot.transfer_governor(player_t{2}, governor_t{1}, governor_t{2});
    test::expect_eq(lot.governor(), governor_t{2});
    test::expect_eq(lot.active_bid(), std::optional<MarketBid>{MarketBid{
                                          player_t{2}, governor_t{2}, lot.bid(),
                                          PlanetTarget{3, 2}}});
    test::expect_throws<std::invalid_argument>([&] {
      lot.transfer_governor(player_t{4}, governor_t{2}, governor_t{0});
    });
    lot.clear_bid();
    test::expect_false(lot.involves_governor(player_t{2}, governor_t{2}));
    test::expect_false(lot.has_bid());
    test::expect_false(lot.active_bid().has_value());
    test::expect_eq(lot.bidder(), std::nullopt);
    test::expect_eq(lot.bid(), 0);
    lot.transfer_governor(player_t{4}, governor_t{2}, governor_t{3});
    test::expect_eq(lot.governor(), governor_t{3});

    // Low-bid minimum increment (prevents stealing 1..9 bids at same price)
    // and exact 64-bit INT64_MAX outbid boundary
    lot.place_bid(MarketBid{player_t{2}, governor_t{1}, 5, PlanetTarget{2, 1}});
    test::expect_eq(lot.min_next_bid(), std::optional<money_t>{6});
    test::expect_throws<std::invalid_argument>([&] {
      lot.place_bid(MarketBid{player_t{3}, governor_t{1}, 5, {2, 1}});
    });
    lot.place_bid(MarketBid{player_t{3}, governor_t{1}, 15, {2, 1}});
    test::expect_eq(lot.min_next_bid(), std::optional<money_t>{16});
    lot.place_bid(MarketBid{player_t{2}, governor_t{1},
                            8'384'883'669'867'978'007LL, PlanetTarget{2, 1}});
    test::expect_eq(
        lot.min_next_bid(),
        std::optional<money_t>{std::numeric_limits<money_t>::max()});
    lot.place_bid(MarketBid{player_t{3}, governor_t{1},
                            std::numeric_limits<money_t>::max(),
                            PlanetTarget{2, 1}});
    test::expect_eq(lot.min_next_bid(), std::nullopt);
    test::expect_throws<std::invalid_argument>([&] {
      lot.place_bid(MarketBid{player_t{2},
                              governor_t{1},
                              std::numeric_limits<money_t>::max(),
                              {2, 1}});
    });

    // Commod domain constructor & CommodPersistence hydration enforcement
    for (CommodType ct : {CommodType::RESOURCE, CommodType::DESTRUCT,
                          CommodType::FUEL, CommodType::CRYSTAL}) {
      const Commod typed{1, 2, 1, ct, 1, PlanetTarget{1, 1}};
      test::expect_eq(typed.type(), ct);
    }
    test::expect_throws<std::invalid_argument>(
        [] { Commod{0, 2, 1, CommodType::RESOURCE, 10, PlanetTarget{1, 1}}; });
    test::expect_throws<std::invalid_argument>(
        [] { Commod{1, 0, 1, CommodType::RESOURCE, 10, PlanetTarget{1, 1}}; });
    test::expect_throws<std::invalid_argument>(
        [] { Commod{1, 2, 0, CommodType::RESOURCE, 10, PlanetTarget{1, 1}}; });
    test::expect_throws<std::invalid_argument>([] {
      Commod{1, 2, 1, static_cast<CommodType>(99), 10, PlanetTarget{1, 1}};
    });
    test::expect_throws<std::invalid_argument>(
        [] { Commod{1, 2, 1, CommodType::RESOURCE, 0, PlanetTarget{1, 1}}; });
    test::expect_throws<std::invalid_argument>([] {
      (void)CommodPersistence::from_struct(
          {.id = 0, .owner = 2, .amount = 100});
    });
    test::expect_throws<std::invalid_argument>([] {
      (void)CommodPersistence::from_struct(
          {.id = 1,
           .owner = 2,
           .amount = 100,
           .origin = {.star = 0, .planet = 1}});
    });
    test::expect_throws<std::invalid_argument>([] {
      (void)CommodPersistence::from_struct(
          {.id = 1,
           .owner = 2,
           .amount = 100,
           .origin = {.star = 1, .planet = 1},
           .active_bid = market_bid_struct{.bidder = 0, .amount = 10}});
    });
  }

  // Test 6: Planet compatibility with race conditions
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    for (AtmosphereConditions c : all_atmosphere_conditions) {
      planet.set_condition(c, 50);
    }
    planet.set_temp(100);
    planet.set_toxic(0);

    Race race{};
    for (AtmosphereConditions c : all_atmosphere_conditions) {
      race.set_condition(c, 50);
    }
    race.set_temp(100);

    const double compat = planet.compatibility(race);
    test::expect_gt(compat, 90.0);

    // Canonical 1989 Ergos survey example (help/survey.md): |dT| = 3 C,
    // identical gas ratios, toxicity 14% -> 86.0 * (1 - 0.003) = 85.742
    // (85.74%)
    const std::array ergos_gases = {72, 0, 1, 12, 2, 1, 1, 11};
    for (std::size_t idx = 0; idx < all_atmosphere_conditions.size(); ++idx) {
      const auto cond = all_atmosphere_conditions[idx];
      planet.set_condition(cond, ergos_gases[idx]);
      race.set_condition(cond, ergos_gases[idx]);
    }
    planet.set_temp(-28);
    race.set_temp(-25);
    planet.set_toxic(14);
    test::expect_eq(std::format("{:.2f}%", planet.compatibility(race)),
                    "85.74%");

    // Extreme thermal mismatch (|dT| >= 1000 C) floors compatibility at 0.0
    planet.set_temp(1200);
    test::expect_eq(planet.compatibility(race), 0.0);
  }

  // Test 7: Colony defaults and optional tox_thresh behavior
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    auto& info = planet.ensure_colony(player_t{2});

    // Verify initial default states
    test::expect_eq(info.tox_thresh(), std::nullopt);
    test::expect_false(info.explored());
    test::expect_eq(info.autorep(), 0U);
    test::expect_false(info.has_autoreport());
    test::expect_eq(info.tax(), 0U);
    test::expect_eq(info.newtax(), 0U);
    test::expect_eq(info.combat_readiness(), 0U);
    test::expect_eq(info.mob_set(), 0U);
    test::expect_eq(info.guns(), 0U);
    test::expect_eq(info.tech_invest(), 0);

    // Verify mutating tox_thresh with value, 0 normalization, and nullopt
    info.set_tox_thresh(35U);
    test::expect_true(info.tox_thresh().has_value());
    if (const auto thresh = info.tox_thresh()) {
      test::expect_eq(*thresh, 35U);
    }
    test::expect_eq(info.tox_thresh().value_or(0U), 35U);

    info.set_tox_thresh(0U);
    test::expect_false(info.tox_thresh().has_value());
    test::expect_eq(PlanetPersistence::from_struct(
                        colony_struct{.tox_thresh = Percentage{0}})
                        .tox_thresh(),
                    std::nullopt);

    info.set_tox_thresh(35U);
    info.set_tox_thresh(std::nullopt);
    test::expect_false(info.tox_thresh().has_value());
    test::expect_eq(info.tox_thresh().value_or(0U), 0U);

    // Verify autoreport toggling, consumption, and direct setter
    test::expect_false(info.consume_autoreport());
    test::expect_false(info.toggle_autoreport(0));
    test::expect_true(info.toggle_autoreport());
    test::expect_true(info.has_autoreport());
    test::expect_eq(info.autorep(), static_cast<std::uint32_t>(TELEG_MAX_AUTO));
    test::expect_false(info.toggle_autoreport());
    test::expect_false(info.has_autoreport());
    test::expect_eq(info.autorep(), 0U);

    info.set_autorep(2U);
    test::expect_true(info.consume_autoreport());
    test::expect_eq(info.autorep(), 1U);
    test::expect_true(info.consume_autoreport());
    test::expect_eq(info.autorep(), 0U);
    test::expect_false(info.consume_autoreport());

    // Verify 32-bit unsigned and encapsulated fiscal/policy fields
    info = PlanetPersistence::from_struct(
        colony_struct{.numsectsowned = 500, .comread = 85U, .guns = 19});
    info.set_tax(45U);
    info.set_newtax(50U);
    info.set_mob_set(95U);
    info.set_tech_invest(1200);
    info.set_autorep(63U);
    info.set_explored(true);
    test::expect_true(info.explored());
    test::expect_true(planet.is_explored_by(2));
    planet.clear_explored_by(2);
    test::expect_false(info.explored());
    test::expect_false(planet.is_explored_by(2));
    // clear_explored_by on an absent player does not insert a colony entry
    test::expect_false(planet.has_colony(9));
    planet.clear_explored_by(9);
    test::expect_false(planet.has_colony(9));
    info.set_explored(true);
    test::expect_eq(info.tax(), 45U);
    test::expect_eq(info.newtax(), 50U);
    test::expect_eq(info.mob_set(), 95U);
    test::expect_eq(info.tech_invest(), 1200);
    test::expect_eq(info.autorep(), 63U);
    test::expect_throws<std::invalid_argument>(
        [&] { info.set_tech_invest(-1); });
    test::expect_throws<std::invalid_argument>([] {
      (void)PlanetPersistence::from_struct(colony_struct{.tech_invest = -1});
    });
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.tax = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.newtax = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.mob_set = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.tech_invest = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.tox_thresh = std::nullopt; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.autorep = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.last_production = TurnProduction{}; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.explored = true; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.numsectsowned = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.popn = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.troops = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.mob_points = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.comread = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.guns = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(!std::is_aggregate_v<Colony>);

    // Verify 64-bit resource_t stockpile and TurnProduction fields
    static_assert(TurnProduction{} == TurnProduction{});
    info.deposit_stockpile({
        .resources = 1'000'000'000LL,
        .destruct = 250'000'000LL,
        .fuel = 500'000'000LL,
        .crystals = 100'000'000LL,
    });
    info.set_last_production(TurnProduction{
        .commodities = {.resources = 100'000LL,
                        .destruct = 70'000LL,
                        .fuel = 80'000LL,
                        .crystals = 60'000LL},
        .money = 12'500LL,
        .tech = 2.75,
        .estimated_capacity = 310.5,
    });

    test::expect_eq(info.commodity(CommodType::RESOURCE), 1'000'000'000LL);
    test::expect_eq(info.commodity(CommodType::FUEL), 500'000'000LL);
    test::expect_eq(info.commodity(CommodType::DESTRUCT), 250'000'000LL);
    test::expect_eq(info.commodity(CommodType::CRYSTAL), 100'000'000LL);
    test::expect_eq(info.last_production().commodities.resources, 100'000LL);
    test::expect_eq(info.last_production().commodities.fuel, 80'000LL);
    test::expect_eq(info.last_production().commodities.destruct, 70'000LL);
    test::expect_eq(info.last_production().commodities.crystals, 60'000LL);
    test::expect_eq(info.last_production().money, 12'500LL);
    test::expect_eq(info.last_production().tech, 2.75);
    test::expect_eq(info.last_production().estimated_capacity, 310.5);
    test::expect_eq(info.sectors_owned(), 500U);
    test::expect_true(info.has_sectors());

    // Verify TurnProduction validation and incremental mutators
    info.record_turn_commodities({.resources = 42, .fuel = 7});
    test::expect_eq(info.last_production().commodities.resources, 42);
    test::expect_eq(info.last_production().commodities.fuel, 7);
    info.add_estimated_capacity(10.5);
    info.add_estimated_capacity(-5.0);
    info.add_estimated_capacity(std::numeric_limits<double>::quiet_NaN());
    test::expect_eq(info.last_production().estimated_capacity, 321.0);
    test::expect_throws<std::invalid_argument>(
        [&] { info.record_turn_commodities({.resources = -1}); });
    test::expect_throws<std::invalid_argument>(
        [&] { info.set_last_production({.money = -1}); });
    test::expect_throws<std::invalid_argument>([&] {
      info.set_last_production(
          {.tech = std::numeric_limits<double>::quiet_NaN()});
    });
    test::expect_throws<std::invalid_argument>(
        [&] { info.set_last_production({.tech = -0.1}); });
    test::expect_throws<std::invalid_argument>([&] {
      info.set_last_production(
          {.estimated_capacity = std::numeric_limits<double>::infinity()});
    });
    test::expect_throws<std::invalid_argument>(
        [&] { info.set_last_production({.estimated_capacity = -0.1}); });
    test::expect_throws<std::invalid_argument>([] {
      (void)PlanetPersistence::from_struct(
          colony_struct{.last_production = {.money = -1}});
    });
  }

  // Test 8: Planet exploration timer and explored flag
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    test::expect_eq(planet.expltimer(), 0U);
    test::expect_false(planet.explored());

    planet.set_expltimer(5U);
    planet.set_explored(true);

    test::expect_eq(planet.expltimer(), 5U);
    test::expect_true(planet.explored());
  }

  // Test 10: Planet sparse colony map, non-inserting reads, and bounds checking
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    const Planet& cplanet = planet;
    Race r3{};
    r3.set_player_id(player_t{3});
    test::expect_true(PlanetPersistence::to_struct(cplanet).colonies.empty());
    test::expect_eq(cplanet.colony(player_t{42}).popn(), 0);
    test::expect_eq(planet.sectors_owned_by(player_t{3}), 0u);
    test::expect_eq(planet.sectors_owned_by(r3), 0u);
    test::expect_true(PlanetPersistence::to_struct(cplanet).colonies.empty());

    planet.admin_override_colony_demographics(
        player_t{3}, {.popn = 5000, .numsectsowned = 7});
    planet.admin_override_colony_demographics(player_t{2}, {.popn = 9999});

    test::expect_eq(cplanet.colony(player_t{3}).popn(), 5000);
    test::expect_eq(planet.sectors_owned_by(player_t{3}), 7u);
    test::expect_eq(planet.sectors_owned_by(r3), 7u);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 0u);
    test::expect_eq(cplanet.colony(player_t{2}).popn(), 9999);
    test::expect_eq(PlanetPersistence::to_struct(cplanet).colonies.size(), 2zu);

    test::expect_throws<std::out_of_range>(
        [&]() { (void)planet.ensure_colony(player_t{0}); });
    test::expect_eq(cplanet.colony(player_t{0}).popn(), 0);

    // Legacy info()/info_map()/has_info() accessors are removed
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& p) { p.info(player_t{2}); };
    }(std::type_identity<Planet>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& p) { p.info_map(); };
    }(std::type_identity<Planet>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(const T& p) { p.has_info(player_t{2}); };
    }(std::type_identity<Planet>{}));
  }

  // Test 11: Planet::update_climate and atmospheric effects lifecycle
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    planet.set_rtemp(75);

    planet.update_climate(10);
    test::expect_true(planet.temp() >= 80 && planet.temp() <= 90);

    planet.update_climate(-20);
    test::expect_true(planet.temp() >= 50 && planet.temp() <= 60);

    // Consteval & runtime verification of atmospheric effect summary/ticking
    static_assert(AtmosphericEffectsSummary{}.empty());
    static_assert(
        !AtmosphericEffectsSummary{.dust_count = 1, .greenhouse_count = 0}
             .empty());
    static_assert(
        !AtmosphericEffectsSummary{.dust_count = 0, .greenhouse_count = 1}
             .empty());

    test::expect_true(planet.atmospheric_effects().empty());
    test::expect_true(planet.summarize_atmospheric_effects().empty());
    test::expect_false(
        AtmosphericEffectsSummary{.dust_count = 0, .greenhouse_count = 1}
            .empty());

    // Order-independent clamping: 12 greenhouse + 1 dust -> +100 (clamped)
    for (int i = 0; i < 12; ++i) {
      planet.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
    }
    planet.add_atmospheric_effect(AtmosphericEffectKind::Dust);
    const auto sum = planet.summarize_atmospheric_effects();
    test::expect_false(sum.empty());
    test::expect_eq(sum.greenhouse_count, 12);
    test::expect_eq(sum.dust_count, 1);
    test::expect_eq(sum.temp_modifier, 100);

    // Lower clamp (-100) and expiration at DISSIPATE
    planet_struct expiring{};
    expiring.star_id = 1;
    expiring.planet_order = 1;
    expiring.atmospheric_effects = {
        {.kind = AtmosphericEffectKind::Dust, .age = DISSIPATE - 1},
        {.kind = AtmosphericEffectKind::Greenhouse, .age = DISSIPATE - 1},
        {.kind = AtmosphericEffectKind::Dust, .age = 0},
    };
    for (int i = 0; i < 11; ++i) {
      expiring.atmospheric_effects.push_back(
          {.kind = AtmosphericEffectKind::Dust, .age = 5});
    }
    Planet p_exp = PlanetPersistence::from_struct(expiring);
    const auto tick = p_exp.tick_atmospheric_effects();
    test::expect_eq(tick.dust_dissipated, 1);
    test::expect_eq(tick.greenhouse_dissipated, 1);
    test::expect_eq(tick.temp_modifier, -100);
    test::expect_eq(p_exp.atmospheric_effects().size(), 12U);
    test::expect_eq(p_exp.atmospheric_effects()[0].age, 1);

    // Hydration rejects out-of-range age (< 0 or >= DISSIPATE)
    planet_struct bad_neg{};
    bad_neg.star_id = 1;
    bad_neg.planet_order = 1;
    bad_neg.atmospheric_effects = {
        {.kind = AtmosphericEffectKind::Dust, .age = -1}};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad_neg); });

    planet_struct bad_high{};
    bad_high.star_id = 1;
    bad_high.planet_order = 1;
    bad_high.atmospheric_effects = {
        {.kind = AtmosphericEffectKind::Greenhouse, .age = DISSIPATE}};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad_high); });
  }

  // Test 12: Enslavement, revolt threshold, and slave liberation
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    test::expect_false(planet.is_enslaved());
    test::expect_false(planet.is_slave_revolt_triggered());

    planet.enslave_to(player_t{2});
    test::expect_true(planet.is_enslaved());
    test::expect_eq(planet.slaved_to(), player_t{2});

    planet.admin_override_demographics({.popn = 100'000});
    // Revolt threshold is planet.popn() / 1000 = 100
    planet.admin_override_colony_demographics(player_t{2}, {.popn = 101});
    test::expect_false(planet.is_slave_revolt_triggered());

    planet.admin_override_colony_demographics(player_t{2}, {.popn = 100});
    test::expect_true(planet.is_slave_revolt_triggered());

    planet.admin_override_colony_demographics(player_t{2}, {.popn = 50});
    test::expect_true(planet.is_slave_revolt_triggered());
    test::expect_eq(planet.calculate_revolt_devastation_count(), 100);

    planet.admin_override_demographics({.popn = 999});
    test::expect_eq(planet.calculate_revolt_devastation_count(), 0);
    planet.admin_override_demographics({.popn = 0});
    test::expect_eq(planet.calculate_revolt_devastation_count(), 0);

    planet.free_slaves();
    test::expect_false(planet.is_enslaved());
    test::expect_eq(planet.slaved_to(), std::nullopt);
    test::expect_false(planet.is_slave_revolt_triggered());
  }

  // Test 13: Colony::deposit_production
  {
    Colony info{};
    info.deposit_production(
        {.resources = 200, .destruct = 50, .fuel = 100, .crystals = 5});
    test::expect_eq(info.stockpile(), Stockpile{.resources = 200,
                                                .destruct = 50,
                                                .fuel = 100,
                                                .crystals = 5});

    info.deposit_production(
        {.resources = 100, .destruct = 25, .fuel = 50, .crystals = 2});
    test::expect_eq(info.stockpile(), Stockpile{.resources = 300,
                                                .destruct = 75,
                                                .fuel = 150,
                                                .crystals = 7});
  }

  // Test 14: Colony::collect_tax
  {
    // Case A: Tax rate increase capped at +5% per update
    Colony info = PlanetPersistence::from_struct(
        colony_struct{.popn = 10'000, .tax = 10, .newtax = 25});

    Race race{};
    race.set_gov_ship(100);
    race.leader().set_money(0);
    race.leader().reset_turn_ledgers();

    const money_t revenue = info.collect_tax(race.leader(), race);
    test::expect_gt(revenue, 0);
    test::expect_eq(info.last_production().money, revenue);
    test::expect_eq(race.leader().money(), revenue);
    test::expect_eq(race.leader().income(), revenue);
    test::expect_eq(info.tax(), 15U);  // 10 + 5 max increase

    // Case B: Tax rate decrease applies immediately
    info.set_newtax(5);
    info.collect_tax(race.leader(), race);
    test::expect_eq(info.tax(), 5U);

    // Case C: No government center disables tax collection
    Race anarchic_race{};
    anarchic_race.clear_gov_ship();
    info.collect_tax(anarchic_race.leader(), anarchic_race);
    test::expect_eq(info.last_production().money, 0);
    test::expect_eq(anarchic_race.leader().money(), 0);
  }

  // Test 15: Colony::invest_tech
  {
    Colony info = PlanetPersistence::from_struct(
        colony_struct{.popn = 5'000, .tech_invest = 100});

    Race race{};
    race.set_gov_ship(100);
    race.leader().set_money(500);
    race.leader().reset_turn_ledgers();
    race.set_tech(10.0);

    // Case A: Sufficient treasury with active government center
    const double tech_gain = info.invest_tech(race.leader(), race);
    test::expect_gt(tech_gain, 0.0);
    test::expect_eq(race.leader().money(), 400);
    test::expect_eq(race.leader().cost_tech(), 100);
    test::expect_gt(race.tech(), 10.0);
    test::expect_eq(info.last_production().tech, tech_gain);

    // Case B: Insufficient funds in treasury
    race.leader().set_money(50);  // Less than 100 needed
    const double zero_gain = info.invest_tech(race.leader(), race);
    test::expect_eq(zero_gain, 0.0);
    test::expect_eq(race.leader().money(), 50);
    test::expect_eq(info.last_production().tech, 0.0);

    // Case C: No government center
    Race anarchic_race{};
    anarchic_race.clear_gov_ship();
    anarchic_race.leader().set_money(500);
    const double no_gov_gain =
        info.invest_tech(anarchic_race.leader(), anarchic_race);
    test::expect_eq(no_gov_gain, 0.0);
    test::expect_eq(anarchic_race.leader().money(), 500);

    // Case D: Non-positive investment / population and > INT_MAX 64-bit scaling
    test::expect_eq(tech_prod(0, 5'000), 0.0);
    test::expect_eq(tech_prod(-50, 5'000), 0.0);
    test::expect_eq(tech_prod(100, 0), 0.0);
    info.set_tech_invest(0);
    test::expect_eq(info.invest_tech(race.leader(), race), 0.0);

    info = PlanetPersistence::from_struct(colony_struct{
        .popn = 3'000'000'000LL,
        .tech_invest = 3'000'000'000LL,
    });
    race.leader().set_money(5'000'000'000LL);
    const double large_gain = info.invest_tech(race.leader(), race);
    test::expect_true(std::isfinite(large_gain) && large_gain > 0.14);
    test::expect_true(std::isfinite(race.tech()));
    test::expect_eq(race.leader().money(), 2'000'000'000LL);
  }

  // Test 16: Colony::update_combat_readiness & Percentage clamping
  {
    Colony info =
        PlanetPersistence::from_struct(colony_struct{.numsectsowned = 25});

    info.update_combat_readiness(2000);  // 2000 mob points across 25 sectors
    test::expect_eq(info.mob_points(), 2000);
    test::expect_eq(info.combat_readiness(), 80U);  // 2000 / 25
    test::expect_eq(info.guns(), 2U);               // 2000 / 1000

    // Out-of-bounds average (> 100% per sector) clamps comread to 100%
    info = PlanetPersistence::from_struct(colony_struct{.numsectsowned = 4});
    info.update_combat_readiness(2000);
    test::expect_eq(info.combat_readiness(), 100U);
    test::expect_eq(info.guns(), 2U);

    info = PlanetPersistence::from_struct(colony_struct{.numsectsowned = 0});
    info.update_combat_readiness(0);
    test::expect_eq(info.combat_readiness(), 0U);
    test::expect_eq(info.guns(), 0U);

    // High mobilization caps guns at PLAN_FIRE_LIM
    info = PlanetPersistence::from_struct(colony_struct{.numsectsowned = 300});
    info.update_combat_readiness(25000);
    test::expect_eq(info.guns(), PLAN_FIRE_LIM);
    static_assert(planet_guns(-500) == 0);
    static_assert(planet_guns(0) == 0);
    static_assert(planet_guns(999) == 0);
    static_assert(planet_guns(1000) == 1);
    static_assert(planet_guns(19999) == PLAN_FIRE_LIM - 1);
    static_assert(planet_guns(20000) == PLAN_FIRE_LIM);
    static_assert(planet_guns(25000) == PLAN_FIRE_LIM);
    static_assert(planet_guns(1'000'000'000'000LL) == PLAN_FIRE_LIM);
    test::expect_eq(planet_guns(-500), 0);
    test::expect_eq(planet_guns(25000), PLAN_FIRE_LIM);

    // Percentage domain methods & clamping
    Percentage p{25};
    test::expect_eq(p.value(), 25);
    test::expect_eq(p.as_fraction(), 0.25);
    test::expect_eq(p.complement(), 75);
    test::expect_eq(p.complement().as_fraction(), 0.75);
    p.adjust(90);
    test::expect_eq(p, 100);
    p.adjust(-120);
    test::expect_eq(p, 0);

    // Saturating adjust / += / -= across INT_MAX and INT_MIN (no signed UB)
    static_assert(std::same_as<damage_t, Percentage>);
    static_assert(std::same_as<hit_odds_t, Percentage>);
    static_assert([] {
      Percentage sat{50};
      sat.adjust(std::numeric_limits<int>::max());
      const bool max_ok = (sat == 100);
      sat.adjust(std::numeric_limits<int>::min());
      const bool min_ok = (sat == 0);
      sat -= std::numeric_limits<int>::min();
      return max_ok && min_ok && (sat == 100);
    }());
    p = Percentage{50};
    p.adjust(std::numeric_limits<int>::max());
    test::expect_eq(p, 100);
    p.adjust(std::numeric_limits<int>::min());
    test::expect_eq(p, 0);
    p -= std::numeric_limits<int>::min();
    test::expect_eq(p, 100);
    p -= std::numeric_limits<int>::max();
    test::expect_eq(p, 0);

    Temperature t_sat{100};
    t_sat.adjust(std::numeric_limits<temp_delta_t>::max());
    test::expect_eq(t_sat, std::numeric_limits<int>::max());
    test::expect_eq(t_sat - Temperature{-273},
                    std::numeric_limits<temp_delta_t>::max());
    t_sat -= std::numeric_limits<temp_delta_t>::max();
    t_sat -= std::numeric_limits<temp_delta_t>::max();
    test::expect_eq(t_sat, Temperature::ABSOLUTE_ZERO_CELSIUS);
    t_sat -= std::numeric_limits<temp_delta_t>::min();
    test::expect_eq(t_sat, std::numeric_limits<int>::max() - 272);
    t_sat -= std::numeric_limits<temp_delta_t>::min();
    test::expect_eq(t_sat, std::numeric_limits<int>::max());

    // Percentage rejects bool and character types via std::saturate_cast
    static_assert(!std::constructible_from<Percentage, bool>);
    static_assert(!std::constructible_from<Percentage, char>);
    static_assert(!std::constructible_from<Percentage, wchar_t>);

    // Percentage::clamped saturates signed and unsigned integers without
    // logging invariant violations
    static_assert(Percentage::clamped(-15) == 0);
    static_assert(Percentage::clamped(std::int8_t{-10}) == 0);
    static_assert(Percentage::clamped(0) == 0);
    static_assert(Percentage::clamped(42) == 42);
    static_assert(Percentage::clamped(100) == 100);
    static_assert(Percentage::clamped(175) == 100);
    static_assert(Percentage::clamped(std::int64_t{3'000'000'000LL}) == 100);
    static_assert(Percentage::clamped(42U) == 42);
    static_assert(Percentage::clamped(250U) == 100);

    std::ostringstream clamped_logs;
    {
      GB::log::ScopedSink sink{clamped_logs};
      test::expect_eq(Percentage::clamped(-15), 0);
      test::expect_eq(Percentage::clamped(0), 0);
      test::expect_eq(Percentage::clamped(65), 65);
      test::expect_eq(Percentage::clamped(100), 100);
      test::expect_eq(Percentage::clamped(175), 100);
      test::expect_eq(Percentage::clamped(300U), 100);
      test::expect_eq(Percentage::clamped(42.6), 43);
      test::expect_eq(Percentage::clamped(-5.0), 0);
      test::expect_eq(Percentage::clamped(1e30), 100);
      test::expect_eq(Percentage::clamped(1e4000L), 100);
      test::expect_eq(Temperature::clamped(-500),
                      Temperature::ABSOLUTE_ZERO_CELSIUS);
      test::expect_eq(Temperature::clamped(std::int64_t{3'000'000'000LL}),
                      std::numeric_limits<int>::max());
      test::expect_eq(Temperature::clamped(24.6), 25);
      test::expect_eq(Temperature::clamped(-500.0),
                      Temperature::ABSOLUTE_ZERO_CELSIUS);
      test::expect_eq(Temperature::clamped(
                          static_cast<float>(std::numeric_limits<int>::max())),
                      std::numeric_limits<int>::max());
      test::expect_eq(Temperature::clamped(1e4000L),
                      std::numeric_limits<int>::max());
    }
    test::expect_eq(clamped_logs.str(), "");

    // try_from(), as_double(), NaN rejection, and bool/char/unsigned guards
    constexpr double nan_d = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf_d = std::numeric_limits<double>::infinity();
    constexpr auto can_pct_try = []<typename T>() consteval {
      return requires(T v) { Percentage::try_from(v); };
    };
    constexpr auto can_temp_try = []<typename T>() consteval {
      return requires(T v) { Temperature::try_from(v); };
    };
    static_assert(!can_pct_try.template operator()<bool>());
    static_assert(!can_pct_try.template operator()<char>());
    static_assert(!can_temp_try.template operator()<bool>());
    static_assert(!can_temp_try.template operator()<char>());
    static_assert(!can_temp_try.template operator()<unsigned int>());
    static_assert(can_pct_try.template operator()<unsigned int>());
    static_assert(Percentage{42}.as_double() == 42.0);
    static_assert(Temperature{-15}.as_double() == -15.0);

    const auto expect_some_val = [](const auto& opt, int expected) {
      test::expect_true(opt.has_value());
      if (opt.has_value()) {
        test::expect_eq(opt->value(), expected);
      }
    };
    expect_some_val(Percentage::try_from(0), 0);
    expect_some_val(Percentage::try_from(100U), 100);
    expect_some_val(Percentage::try_from(42.6), 43);
    expect_some_val(Percentage::try_from(-0.4), 0);
    expect_some_val(Percentage::try_from(100.4), 100);
    expect_some_val(Percentage::try_from(42.6L), 43);
    test::expect_false(Percentage::try_from(-1).has_value());
    test::expect_false(Percentage::try_from(101U).has_value());
    test::expect_false(
        Percentage::try_from(std::numeric_limits<std::uint64_t>::max())
            .has_value());
    test::expect_false(Percentage::try_from(-0.5).has_value());
    test::expect_false(Percentage::try_from(100.5).has_value());
    test::expect_false(Percentage::try_from(inf_d).has_value());
    test::expect_false(Percentage::try_from(nan_d).has_value());
    test::expect_false(Percentage::try_from(1e4000L).has_value());
    test::expect_throws<std::invalid_argument>(
        [] { (void)Percentage::clamped(nan_d); });

    expect_some_val(Temperature::try_from(Temperature::ABSOLUTE_ZERO_CELSIUS),
                    Temperature::ABSOLUTE_ZERO_CELSIUS);
    expect_some_val(Temperature::try_from(std::numeric_limits<int>::max()),
                    std::numeric_limits<int>::max());
    expect_some_val(Temperature::try_from(-273.49), -273);
    expect_some_val(Temperature::try_from(24.6L), 25);
    test::expect_false(Temperature::try_from(-274).has_value());
    test::expect_false(
        Temperature::try_from(std::int64_t{3'000'000'000LL}).has_value());
    test::expect_false(Temperature::try_from(-273.5).has_value());
    test::expect_false(Temperature::try_from(
                           static_cast<float>(std::numeric_limits<int>::max()))
                           .has_value());
    test::expect_false(Temperature::try_from(nan_d).has_value());
    test::expect_false(Temperature::try_from(1e4000L).has_value());
    test::expect_throws<std::invalid_argument>(
        [] { (void)Temperature::clamped(nan_d); });

    // Exact heterogeneous comparisons without narrowing or sign distortion
    test::expect_false(Temperature{300} == std::int8_t{44});
    test::expect_true(Temperature{300} > std::int8_t{44});
    test::expect_false(Temperature{-1} ==
                       std::numeric_limits<std::uint32_t>::max());
    test::expect_true(Temperature{-1} < 0U);
    test::expect_true(Temperature{std::numeric_limits<int>::max()} <
                      static_cast<float>(std::numeric_limits<int>::max()));
    test::expect_false(Temperature{std::numeric_limits<int>::max()} ==
                       static_cast<float>(std::numeric_limits<int>::max()));
    test::expect_true(Percentage{50} > -1);
    test::expect_true(Percentage{50} <
                      std::numeric_limits<std::uint64_t>::max());
    test::expect_true(Percentage{50} < 50.5);
    test::expect_false(Percentage{0} == nan_d);

    // Direct Percentage & Temperature construction fails fast on out-of-range
    // values and NaN, and rounds in-range floating-point inputs to nearest
    test::expect_eq(Percentage{42.6}, 43);
    test::expect_eq(Temperature{24.6}, 25);
    test::expect_throws<std::out_of_range>(
        [] { std::ignore = Percentage{-15}; });
    test::expect_throws<std::out_of_range>(
        [] { std::ignore = Percentage{175}; });
    test::expect_throws<std::out_of_range>(
        [] { std::ignore = Percentage{-5.0}; });
    test::expect_throws<std::out_of_range>(
        [] { std::ignore = Percentage{1e30}; });
    test::expect_throws<std::invalid_argument>(
        [&] { std::ignore = Percentage{nan_d}; });
    test::expect_throws<std::out_of_range>(
        [] { std::ignore = Temperature{-500}; });
    test::expect_throws<std::out_of_range>(
        [] { std::ignore = Temperature{std::int64_t{3'000'000'000LL}}; });
    test::expect_throws<std::out_of_range>(
        [] { std::ignore = Temperature{-500.0}; });
    test::expect_throws<std::out_of_range>(
        [] { std::ignore = Temperature{1e30}; });
    test::expect_throws<std::out_of_range>([] {
      std::ignore =
          Temperature{static_cast<float>(std::numeric_limits<int>::max())};
    });
    test::expect_throws<std::invalid_argument>(
        [&] { std::ignore = Temperature{nan_d}; });
    static_assert(Percentage{100} + 1 == 100);
    static_assert(Percentage{0} - 1 == 0);
    static_assert(Percentage{50} + std::numeric_limits<std::uint64_t>::max() ==
                  100);
    static_assert(Percentage{50} - std::numeric_limits<std::uint64_t>::max() ==
                  0);
    []<typename P = Percentage, typename T = Temperature>() consteval {
      static_assert(!std::convertible_to<P, int>);
      static_assert(!std::convertible_to<P, bool>);
      static_assert(!std::convertible_to<P, double>);
      static_assert(!std::convertible_to<T, int>);
      static_assert(!std::convertible_to<T, bool>);
      static_assert(!std::convertible_to<T, double>);
      static_assert(!requires(P pct) { pct == true; });
      static_assert(!requires(P pct) { pct + 'a'; });
      static_assert(!requires(T tmp) { tmp == true; });
      static_assert(!requires(T tmp) { tmp == 'a'; });
    }();

    // Sector constexpr construction/getters and maxsupport typing/scaling
    constexpr Sector csect{Coordinates{2, 3},
                           Percentage{49},
                           Percentage{80},
                           Percentage{10},
                           5,
                           200,
                           1000,
                           50,
                           player_t{2},
                           SectorType::SEC_LAND,
                           SectorType::SEC_LAND};
    static_assert(csect.coords() == Coordinates{2, 3});
    static_assert(csect.get_eff() == 49);
    static_assert(csect.get_fert() == 80);
    static_assert(csect.get_mobilization() == 10);
    static_assert(csect.get_crystals() == 5);
    static_assert(csect.get_resource() == 200);
    static_assert(csect.get_popn() == 1000);
    static_assert(csect.get_troops() == 50);
    static_assert(csect.get_type() == SectorType::SEC_LAND);
    static_assert((csect.get_eff().value() + 1) * csect.get_fert().value() ==
                  4000);

    Race support_race{};
    support_race.set_like(SectorType::SEC_LAND, 1.0);
    support_race.set_like(SectorType::SEC_SEA, 0.0);
    static_assert(std::same_as<decltype(maxsupport(support_race, csect, 100.0,
                                                   Percentage{0})),
                               population_t>);
    // (49 + 1) * 80 = 4000; 75% compat * (100 - 20)% non-toxic = 2400
    test::expect_eq(maxsupport(support_race, csect, 75.0, Percentage{20}),
                    population_t{2400});
    test::expect_eq(maxsupport(support_race, csect, 100.0, Percentage{100}),
                    population_t{0});
    constexpr Sector sea_sect{Coordinates{0, 0},
                              Percentage{50},
                              Percentage{80},
                              Percentage{0},
                              0,
                              100,
                              0,
                              0,
                              std::nullopt,
                              SectorType::SEC_SEA,
                              SectorType::SEC_SEA};
    test::expect_eq(maxsupport(support_race, sea_sect, 100.0, Percentage{0}),
                    population_t{0});
  }

  // Test 17: Stockpile value type & Colony atomic operations
  {
    Stockpile empty_stock{};
    test::expect_true(empty_stock.empty());

    Stockpile a{.resources = 100, .destruct = 50, .fuel = 200, .crystals = 10};
    test::expect_false(a.empty());

    Stockpile b{.resources = 20, .destruct = 30, .fuel = 50, .crystals = 5};
    a += b;
    test::expect_eq(a.resources, 120U);
    test::expect_eq(a.destruct, 80U);
    test::expect_eq(a.fuel, 250U);
    test::expect_eq(a.crystals, 15U);

    Stockpile limit{
        .resources = 100, .destruct = 100, .fuel = 200, .crystals = 10};
    const Stockpile clamped = a.clamp_to(limit);
    test::expect_eq(clamped.resources, 100U);
    test::expect_eq(clamped.destruct, 80U);
    test::expect_eq(clamped.fuel, 200U);
    test::expect_eq(clamped.crystals, 10U);

    a -= clamped;
    test::expect_eq(a.resources, 20U);
    test::expect_eq(a.destruct, 0U);
    test::expect_eq(a.fuel, 50U);
    test::expect_eq(a.crystals, 5U);

    Colony info{};
    info.deposit_stockpile(clamped);
    test::expect_eq(info.commodity(CommodType::RESOURCE), 100U);
    test::expect_eq(info.commodity(CommodType::DESTRUCT), 80U);
    test::expect_eq(info.commodity(CommodType::FUEL), 200U);
    test::expect_eq(info.commodity(CommodType::CRYSTAL), 10U);
    test::expect_eq(info.stockpile(), clamped);

    const Stockpile drained = info.drain_stockpile();
    test::expect_eq(drained, clamped);
    test::expect_eq(info.commodity(CommodType::RESOURCE), 0U);
    test::expect_eq(info.commodity(CommodType::DESTRUCT), 0U);
    test::expect_eq(info.commodity(CommodType::FUEL), 0U);
    test::expect_eq(info.commodity(CommodType::CRYSTAL), 0U);
    test::expect_true(info.stockpile().empty());

    // deposit_stockpile saturates on overflow and clamps negative adjustments
    // at 0, preserving Colony's non-negative stockpile invariant.
    constexpr auto max_res = std::numeric_limits<resource_t>::max();
    info.deposit_stockpile(
        {.resources = max_res, .destruct = 10, .fuel = 20, .crystals = 5});
    info.deposit_stockpile(
        {.resources = 100, .destruct = -50, .fuel = -5, .crystals = -99});
    test::expect_eq(info.stockpile(), Stockpile{.resources = max_res,
                                                .destruct = 0,
                                                .fuel = 15,
                                                .crystals = 0});
  }

  // Test 20: Planet system_coordinates and absolute_coordinates
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
    planet.set_system_coordinates({-120.0, 250.0});
    test::expect_eq(planet.system_coordinates(),
                    SystemCoordinates(-120.0, 250.0));

    planet.set_system_coordinates(SystemCoordinates(100.0, -200.0));
    test::expect_eq(planet.system_coordinates().x, 100.0);
    test::expect_eq(planet.system_coordinates().y, -200.0);
    test::expect_eq(planet.system_coordinates(),
                    SystemCoordinates(100.0, -200.0));

    Star star{1, "", {5000.0, 10000.0}};

    UniverseCoordinates abs_via_star = planet.absolute_coordinates(star);
    test::expect_eq(abs_via_star, UniverseCoordinates(5100.0, 9800.0));

    UniverseCoordinates abs_via_coords =
        planet.absolute_coordinates(star.coordinates());
    test::expect_eq(abs_via_coords, UniverseCoordinates(5100.0, 9800.0));
  }

  // Test 21: Planet compat_cost_multiplier & is_common_sector parity
  {
    Planet earth{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
    test::expect_true(earth.is_common_sector(SectorType::SEC_SEA));
    test::expect_true(earth.is_common_sector(SectorType::SEC_LAND));
    test::expect_false(earth.is_common_sector(SectorType::SEC_GAS));
    test::expect_false(earth.is_common_sector(SectorType::SEC_DESERT));
    test::expect_eq(earth.compat_cost_multiplier(SectorType::SEC_SEA), 1.0);
    test::expect_eq(earth.compat_cost_multiplier(SectorType::SEC_DESERT), 3.0);

    static_assert(
        Planet::is_common_sector(PlanetType::GASGIANT, SectorType::SEC_GAS));
    static_assert(
        !Planet::is_common_sector(PlanetType::GASGIANT, SectorType::SEC_LAND));
    static_assert(
        Planet::is_common_sector(PlanetType::WATER, SectorType::SEC_SEA));
    static_assert(
        !Planet::is_common_sector(PlanetType::WATER, SectorType::SEC_LAND));
    static_assert(
        Planet::is_common_sector(PlanetType::FOREST, SectorType::SEC_FOREST));
    static_assert(
        !Planet::is_common_sector(PlanetType::FOREST, SectorType::SEC_SEA));
    static_assert(
        Planet::is_common_sector(PlanetType::DESERT, SectorType::SEC_DESERT));
    static_assert(
        !Planet::is_common_sector(PlanetType::DESERT, SectorType::SEC_LAND));
    static_assert(
        !Planet::is_common_sector(PlanetType::DESERT, SectorType::SEC_MOUNT));
    static_assert(
        Planet::is_common_sector(PlanetType::MARS, SectorType::SEC_LAND));
    static_assert(
        Planet::is_common_sector(PlanetType::MARS, SectorType::SEC_MOUNT));
    static_assert(
        Planet::is_common_sector(PlanetType::MARS, SectorType::SEC_DESERT));
    static_assert(
        Planet::is_common_sector(PlanetType::ICEBALL, SectorType::SEC_ICE));
    static_assert(
        Planet::is_common_sector(PlanetType::ICEBALL, SectorType::SEC_MOUNT));
    static_assert(
        !Planet::is_common_sector(PlanetType::ICEBALL, SectorType::SEC_LAND));
    static_assert(
        !Planet::is_common_sector(PlanetType::ASTEROID, SectorType::SEC_LAND));

    for (PlanetType pt :
         {PlanetType::EARTH, PlanetType::ASTEROID, PlanetType::MARS,
          PlanetType::ICEBALL, PlanetType::GASGIANT, PlanetType::WATER,
          PlanetType::FOREST, PlanetType::DESERT}) {
      for (SectorType st :
           {SectorType::SEC_SEA, SectorType::SEC_LAND, SectorType::SEC_MOUNT,
            SectorType::SEC_GAS, SectorType::SEC_ICE, SectorType::SEC_FOREST,
            SectorType::SEC_DESERT, SectorType::SEC_PLATED,
            SectorType::SEC_WASTED}) {
        test::expect_eq(Planet::is_common_sector(pt, st),
                        Planet::compat_cost_multiplier(pt, st) == 1.0);
        if (st == SectorType::SEC_WASTED || pt == PlanetType::ASTEROID) {
          test::expect_false(Planet::is_common_sector(pt, st));
        }
      }
    }
  }

  // Test 22: is_enslaved_to_foreign predicate
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
    test::expect_false(planet.is_enslaved());
    test::expect_false(planet.is_enslaved_to_foreign(player_t{4}));
    test::expect_false(planet.is_enslaved_to_foreign(player_t{2}));

    planet.enslave_to(player_t{2});
    test::expect_true(planet.is_enslaved());
    test::expect_false(planet.is_enslaved_to_foreign(player_t{2}));
    test::expect_true(planet.is_enslaved_to_foreign(player_t{4}));
    test::expect_true(planet.is_enslaved_to_foreign(player_t{3}));

    planet.free_slaves();
    test::expect_false(planet.is_enslaved());
    test::expect_false(planet.is_enslaved_to_foreign(player_t{4}));
  }

  // Test 23: adjust_sector_population colonization and abandonment
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
    Sector sect{};
    sect.set_mobilization(25);
    test::expect_false(sect.is_owned());
    test::expect_true(sect.is_empty());

    // 1. Colonize unowned sector
    planet.adjust_sector_population(sect, player_t{2}, 100, 50);
    test::expect_eq(sect.get_owner(), 2);
    test::expect_eq(sect.get_popn(), 100);
    test::expect_eq(sect.get_troops(), 50);
    test::expect_eq(planet.popn(), 100);
    test::expect_eq(planet.troops(), 50);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 1U);
    test::expect_eq(planet.colony(2).mob_points(), 25);
    test::expect_eq(planet.colony(2).popn(), 100);
    test::expect_eq(planet.colony(2).troops(), 50);

    // 2. Increase population
    planet.adjust_sector_population(sect, player_t{2}, 50, 20);
    test::expect_eq(sect.get_popn(), 150);
    test::expect_eq(sect.get_troops(), 70);
    test::expect_eq(planet.popn(), 150);
    test::expect_eq(planet.troops(), 70);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 1U);

    // 3. Partial loss (does not empty)
    planet.adjust_sector_population(sect, player_t{2}, -50, -30);
    test::expect_eq(sect.get_popn(), 100);
    test::expect_eq(sect.get_troops(), 40);
    test::expect_eq(planet.popn(), 100);
    test::expect_eq(planet.troops(), 40);
    test::expect_eq(sect.get_owner(), 2);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 1U);

    // 4. Complete loss triggers automatic abandonment
    planet.adjust_sector_population(sect, player_t{2}, -100, -40);
    test::expect_eq(sect.get_popn(), 0);
    test::expect_eq(sect.get_troops(), 0);
    test::expect_true(sect.is_empty());
    test::expect_false(sect.is_owned());
    test::expect_eq(sect.get_owner(), 0);
    test::expect_eq(planet.popn(), 0);
    test::expect_eq(planet.troops(), 0);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 0U);
    test::expect_eq(planet.colony(2).mob_points(), 0);
    test::expect_eq(planet.colony(2).popn(), 0);
    test::expect_eq(planet.colony(2).troops(), 0);
  }

  // Test 24: move_sector_population between friendly and empty sectors
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
    Sector from_sect{};
    from_sect.set_mobilization(30);
    Sector to_sect{};
    to_sect.set_mobilization(20);

    // Seed origin sector
    planet.adjust_sector_population(from_sect, player_t{2}, 500, 200);
    test::expect_eq(planet.popn(), 500);
    test::expect_eq(planet.troops(), 200);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 1U);
    test::expect_eq(planet.colony(2).mob_points(), 30);

    // Move all civilians to unowned sector
    planet.move_sector_population(from_sect, to_sect, player_t{2}, 500,
                                  PopulationType::CIV);
    test::expect_eq(from_sect.get_popn(), 0);
    test::expect_eq(from_sect.get_troops(), 200);
    test::expect_eq(from_sect.get_owner(), 2);  // troops still hold it
    test::expect_eq(to_sect.get_popn(), 500);
    test::expect_eq(to_sect.get_owner(), 2);  // colonized!
    test::expect_eq(planet.popn(), 500);      // conserved
    test::expect_eq(planet.troops(), 200);    // conserved
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 2U);
    test::expect_eq(planet.colony(2).mob_points(), 50);  // 30 + 20

    // Move all troops out of from_sect, emptying it completely
    planet.move_sector_population(from_sect, to_sect, player_t{2}, 200,
                                  PopulationType::MIL);
    test::expect_true(from_sect.is_empty());
    test::expect_eq(from_sect.get_owner(), 0);  // abandoned!
    test::expect_eq(to_sect.get_troops(), 200);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 1U);
    test::expect_eq(planet.colony(2).mob_points(), 20);
  }

  // Test 25: sync_demographics full reconciliation from SectorMap
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5}};
    SectorMap smap(planet);

    // Setup 2 sectors for player 2, 1 sector for player 3
    auto& s1 = smap.get(Coordinates{1, 1});
    s1.set_owner(2);
    s1.set_popn_exact(300);
    s1.set_troops_exact(100);
    s1.set_mobilization(15);

    auto& s2 = smap.get(Coordinates{2, 2});
    s2.set_owner(2);
    s2.set_popn_exact(200);
    s2.set_troops_exact(50);
    s2.set_mobilization(25);

    auto& s3 = smap.get(Coordinates{3, 3});
    s3.set_owner(3);
    s3.set_popn_exact(150);
    s3.set_troops_exact(75);
    s3.set_mobilization(40);

    // Corrupt planet totals
    planet.admin_override_demographics({.popn = 9999, .troops = 8888});
    planet.admin_override_colony_demographics(player_t{2},
                                              {.popn = 0, .numsectsowned = 0});

    // Full synchronization from SectorMap
    planet.sync_demographics(smap);

    test::expect_eq(planet.popn(), 650);    // 300 + 200 + 150
    test::expect_eq(planet.troops(), 225);  // 100 + 50 + 75
    test::expect_eq(planet.colony(2).popn(), 500);
    test::expect_eq(planet.colony(2).troops(), 150);
    test::expect_eq(planet.sectors_owned_by(player_t{2}), 2U);
    test::expect_eq(planet.colony(2).mob_points(), 40);  // 15 + 25

    test::expect_eq(planet.colony(3).popn(), 150);
    test::expect_eq(planet.colony(3).troops(), 75);
    test::expect_eq(planet.sectors_owned_by(player_t{3}), 1U);
    test::expect_eq(planet.colony(3).mob_points(), 40);
  }

  // Test 26: Zero-dimension adjacent_coordinates and non-positive
  // move_sector_population
  {
    Planet zero_planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
    test::expect_true(zero_planet.adjacent_coordinates({2, 2}).empty());
    test::expect_eq(zero_planet.random_adjacent_coordinates({2, 2}),
                    Coordinates(2, 2));

    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5}};
    Sector s1{};
    Sector s2{};
    planet.adjust_sector_population(s1, player_t{2}, 100, 0);
    planet.move_sector_population(s1, s2, player_t{2}, 0, PopulationType::CIV);
    test::expect_eq(s1.get_popn(), 100);
    test::expect_eq(s2.get_popn(), 0);
  }

  // Test 27: Planet::revolt() demographic synchronization and troop suppression
  {
    TestContext ctx;
    const auto races = ctx.with_races();

    // Populate Mars (1, 2) sector (0,0) with empire civilians, 100% tax, 0
    // troops
    ctx.em.mutate_sectormap(1, 2, [&](SectorMap& smap) {
      auto& s0 = smap.get({0, 0});
      s0.set_owner(races.empire);
      s0.set_popn_exact(500);
      s0.set_troops(0);
      s0.set_mobilization(20);
    });
    ctx.em.mutate_planet(1, 2, [&](Planet& p) {
      p.sync_demographics(*ctx.em.peek_sectormap(1, 2));
      p.ensure_colony(races.empire).set_tax(100);
    });

    // High troop garrison suppresses revolt
    ctx.em.mutate_race(races.empire, [](Race& r) { r.set_fighters(10); });
    ctx.em.mutate_sectormap(
        1, 2, [](SectorMap& smap) { smap.get({0, 0}).set_troops_exact(500); });
    ctx.em.mutate_planet_and_sectors(1, 2, [&](Planet& p, SectorMap& smap) {
      p.sync_demographics(smap);
      const int suppressed =
          p.revolt(smap, *ctx.em.peek_race(races.empire), races.newcomer);
      test::expect_eq(suppressed, 0);
    });

    // Zero troops with 100% tax triggers revolt to newcomer and syncs
    // demographics
    ctx.em.mutate_sectormap(
        1, 2, [](SectorMap& smap) { smap.get({0, 0}).set_troops_exact(0); });
    ctx.em.mutate_planet_and_sectors(1, 2, [&](Planet& p, SectorMap& smap) {
      p.sync_demographics(smap);
      p.ensure_colony(races.empire).set_tax(100);
      const int revolted =
          p.revolt(smap, *ctx.em.peek_race(races.empire), races.newcomer);
      test::expect_eq(revolted, 1);
      test::expect_eq(p.sectors_owned_by(races.empire), 0U);
      test::expect_eq(p.sectors_owned_by(races.newcomer), 1U);
      test::expect_eq(p.colony(races.empire).popn(), 0);
      test::expect_eq(p.colony(races.newcomer).popn(), p.popn());
    });
    ctx.verify_universe_invariants();
  }

  // Test 28: moveplanet() Keplerian orbit update and co-orbiting ship
  // translation
  {
    TestContext ctx;
    ctx.with_galaxy();
    ctx.em.create_race(make_test_race({.player = 2}));

    const auto ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                             .owned_by(2, 1)
                             .in_planet_orbit(1, 1)
                             .build();

    const auto* star0 = ctx.em.peek_star(1);
    double old_px = 0.0;
    double old_py = 0.0;
    double old_sx = 0.0;
    double old_sy = 0.0;
    ctx.em.mutate_planet(1, 1, [&](Planet& p) {
      p.set_system_coordinates({100.0, 0.0});
      old_px = p.system_coordinates().x;
      old_py = p.system_coordinates().y;
      ctx.em.mutate_ship(ship_id, [&](Ship& s) {
        s.set_coordinates(p.absolute_coordinates(*star0));
        old_sx = s.coordinates().x;
        old_sy = s.coordinates().y;
      });

      moveplanet(ctx.em, *star0, p);
      test::expect_true(
          std::abs(p.system_coordinates().distance_to({0.0, 0.0}) - 100.0) <
          1e-4);
      test::expect_true(p.system_coordinates().x != old_px ||
                        p.system_coordinates().y != old_py);

      // Corrupted zero orbital radius fails fast instead of producing NaN
      Planet zero_p{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5}};
      zero_p.set_system_coordinates({0.0, 0.0});
      test::expect_throws<std::domain_error>(
          [&]() { moveplanet(ctx.em, *star0, zero_p); });
    });

    const auto* moved_ship = ctx.em.peek_ship(ship_id);
    const auto* moved_planet = ctx.em.peek_planet(1, 1);
    test::expect_true(
        std::abs((moved_ship->coordinates().x - old_sx) -
                 (moved_planet->system_coordinates().x - old_px)) < 1e-6);
    test::expect_true(
        std::abs((moved_ship->coordinates().y - old_sy) -
                 (moved_planet->system_coordinates().y - old_py)) < 1e-6);
  }

  // Test 28: temperature_t (Temperature) absolute-zero floor and affine delta
  // arithmetic
  {
    static_assert(!std::constructible_from<Temperature, bool>);
    static_assert(!std::constructible_from<Temperature, char>);
    static_assert(!std::constructible_from<Temperature, unsigned int>);
    static_assert(Temperature{std::int8_t{-50}}.value() == -50);

    Planet planet{PlanetId{1, 1}, PlanetType::ICEBALL, Coordinates{5, 5}};
    planet.set_rtemp(-200);
    planet.set_temp(-260);
    test::expect_eq(planet.rtemp().value(), -200);
    test::expect_eq(planet.temp().value(), -260);

    // Nuclear winter cooling saturates smoothly at absolute zero (-273 C)
    planet.adjust_temp(-50);
    test::expect_eq(planet.temp().value(), Temperature::ABSOLUTE_ZERO_CELSIUS);

    // Direct assignment below absolute zero fails fast; clamped() saturates at
    // -273 C
    test::expect_throws<std::out_of_range>([&] { planet.set_rtemp(-500); });
    planet.set_rtemp(Temperature::clamped(-500));
    test::expect_eq(planet.rtemp().value(), Temperature::ABSOLUTE_ZERO_CELSIUS);

    // Difference of two Temperature values yields temp_delta_t
    Race race{};
    race.set_temp(20);
    planet.set_temp(-80);
    const temp_delta_t delta = planet.temp() - race.temp();
    test::expect_eq(delta, -100);
  }

  // Test 29: Planet type symbols and classification names
  {
    static_assert(planet_type_symbol(PlanetType::EARTH) == '@');
    static_assert(planet_type_symbol(PlanetType::ASTEROID) == 'o');
    static_assert(planet_type_symbol(PlanetType::MARS) == 'O');
    static_assert(planet_type_symbol(PlanetType::ICEBALL) == '#');
    static_assert(planet_type_symbol(PlanetType::GASGIANT) == '~');
    static_assert(planet_type_symbol(PlanetType::WATER) == '.');
    static_assert(planet_type_symbol(PlanetType::FOREST) == ')');
    static_assert(planet_type_symbol(PlanetType::DESERT) == '-');
    []<typename Int = int, typename Sec = SectorType, typename SP = Stockpile> {
      static_assert(!requires(Int x) { planet_type_symbol(x); });
      static_assert(!requires(Sec st) { planet_type_symbol(st); });
      static_assert(!requires(SP& sp) { sp[0]; });
      static_assert(!requires(const SP& sp) { sp[0]; });
      static_assert(!requires(SP& sp, Sec st) { sp[st]; });
      static_assert(!requires(const SP& sp, Sec st) { sp[st]; });
    }();

    static_assert(to_string(PlanetType::EARTH) == "Earth");
    static_assert(to_string(PlanetType::ASTEROID) == "Asteroid");
    static_assert(to_string(PlanetType::MARS) == "Airless");
    static_assert(to_string(PlanetType::ICEBALL) == "Iceball");
    static_assert(to_string(PlanetType::GASGIANT) == "Jovian");
    static_assert(to_string(PlanetType::WATER) == "Waterball");
    static_assert(to_string(PlanetType::FOREST) == "Forest");
    static_assert(to_string(PlanetType::DESERT) == "Desert");

    test::expect_eq(std::format("{}", PlanetType::EARTH), "Earth");
    test::expect_eq(std::format("{:8}", PlanetType::EARTH), "Earth   ");
    test::expect_eq(std::format("{:d}", PlanetType::GASGIANT), "4");
    test::expect_eq(std::format("{}", SectorType::SEC_LAND), "land");
    test::expect_eq(std::format("{:8}", SectorType::SEC_LAND), "land    ");
    test::expect_eq(std::format("{:d}", SectorType::SEC_LAND), "1");
    test::expect_eq(parse_planet_type("j"), PlanetType::GASGIANT);
    test::expect_eq(parse_planet_type("g"), PlanetType::GASGIANT);
    test::expect_false(parse_planet_type("Earth").has_value());
    test::expect_false(parse_planet_type("J").has_value());
    test::expect_eq(parse_sector_type("ocean"), SectorType::SEC_SEA);
    test::expect_false(parse_sector_type("Ocean").has_value());
    test::expect_false(Race::is_valid_password(""));
    test::expect_false(Race::is_valid_password("has\ttab"));
    test::expect_true(Race::is_valid_password("cleanpass"));

    Planet planet{PlanetId{1, 1}, PlanetType::GASGIANT, Coordinates{5, 5}};
    test::expect_eq(planet.type_symbol(), '~');
    test::expect_eq(planet.type_name(), "Jovian");

    planet.set_type(PlanetType::FOREST);
    test::expect_eq(planet.type_symbol(), ')');
    test::expect_eq(planet.type_name(), "Forest");
    test::expect_false(planet.is_common_sector(SectorType::SEC_SEA));
    test::expect_true(planet.is_common_sector(SectorType::SEC_FOREST));
    test::expect_false(planet.is_common_sector(SectorType::SEC_LAND));

    planet.set_type(PlanetType::ICEBALL);
    test::expect_false(planet.is_common_sector(SectorType::SEC_LAND));
    test::expect_true(planet.is_common_sector(SectorType::SEC_MOUNT));
    test::expect_true(planet.is_common_sector(SectorType::SEC_ICE));
    test::expect_false(planet.is_common_sector(SectorType::SEC_SEA));
    planet.set_type(PlanetType::DESERT);
    test::expect_true(planet.is_common_sector(SectorType::SEC_DESERT));
    test::expect_false(planet.is_common_sector(SectorType::SEC_LAND));
    test::expect_false(planet.is_common_sector(SectorType::SEC_SEA));

    planet.admin_override_demographics({.popn = 200, .maxpopn = 100});
    planet.update_toxicity();
    test::expect_eq(planet.toxic(), 2);

    test::expect_throws<std::invalid_argument>([] { Planet{PlanetId{1, 0}}; });
    Planet zero_y{PlanetId{1, 1}, PlanetType::EARTH, {5, 0}};
    test::expect_true(zero_y.adjacent_coordinates({0, 0}).empty());

    Sector sect{};
    planet.adjust_sector_population(sect, 0, 10, 0);
    planet.adjust_sector_population(sect, 2, 0, 0);
    planet.adjust_sector_population(sect, 2, 0, 5);
    test::expect_eq(sect.get_owner(), player_t{2});

    SectorMap smap{planet};
    smap.get({0, 0}).claim(2);
    smap.get({0, 0}).set_popn_exact(0);
    Race r{};
    r.set_player_id(2);
    test::expect_eq(planet.revolt(smap, r, 3), 0);

    PlanetExplorationContext exp{Coordinates{4, 4}};
    test::expect_true(exp.in_bounds({1, 1}));
    test::expect_false(exp.in_bounds({-1, 1}));
    test::expect_false(exp.in_bounds({1, -1}));
    test::expect_false(exp.in_bounds({4, 1}));
    test::expect_false(exp.in_bounds({1, 4}));
  }

  // Test 30: Colony API, C++26 std::optional<Colony&>, & constexpr flat_map/set
  {
    static_assert(std::is_aggregate_v<Stockpile>);
    static_assert(std::is_aggregate_v<colony_struct>);
    static_assert(std::same_as<decltype(std::declval<Colony&>().stockpile()),
                               const Stockpile&>);
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.stockpile().resources = 1; };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(T& c) { c.resource; } || requires(T& c) { c.fuel; } ||
             requires(T& c) { c.destruct; } || requires(T& c) { c.crystals; };
    }(std::type_identity<Colony>{}));

    static_assert([]() consteval {
      std::flat_set<player_t> players{2, 4};
      if (!players.contains(2) || players.contains(3)) return false;

      Planet pl{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{4, 4}};
      if (pl.has_colony(2) || pl.colony(2).commodity(CommodType::RESOURCE) != 0)
        return false;
      if (pl.find_colony(2).has_value() || !pl.colonies().empty()) return false;

      pl.clear_explored_by(2);
      if (pl.has_colony(2)) return false;
      pl.mark_explored_by(2);
      pl.ensure_colony(3).deposit(CommodType::RESOURCE, 90);
      auto opt_mut = pl.find_colony_mut(2);
      if (!opt_mut || !opt_mut->explored()) return false;
      opt_mut->deposit(CommodType::RESOURCE, 250);
      // Assigning std::optional<Colony&> rebinds to player 3 without mutating 2
      opt_mut = pl.ensure_colony(3);
      const Stockpile drained = opt_mut->drain_stockpile();
      if (drained.resources != 90) return false;
      opt_mut->deposit(CommodType::RESOURCE, 400);

      const Planet& cpl = pl;
      const auto c2 = cpl.find_colony(2);
      if (!c2 || c2->commodity(CommodType::RESOURCE) != 250 ||
          cpl.colony(3).commodity(CommodType::RESOURCE) != 400) {
        return false;
      }
      if (!pl.remove_colony(2) || pl.remove_colony(2)) return false;
      return !pl.has_colony(2) && pl.colonies().size() == 1;
    }());

    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5}};
    const Planet& cplanet = planet;
    Race r{};
    r.set_player_id(2);

    // Non-inserting queries on uncolonized planet and player 0
    test::expect_false(cplanet.has_colony(2));
    test::expect_eq(cplanet.colony(2).commodity(CommodType::RESOURCE), 0);
    test::expect_eq(cplanet.colony(0).popn(), 0);
    test::expect_eq(cplanet.colony(r).commodity(CommodType::FUEL), 0);
    test::expect_false(cplanet.find_colony(2).has_value());
    test::expect_false(planet.find_colony_mut(2).has_value());
    test::expect_false(planet.remove_colony(2));
    test::expect_true(cplanet.colonies().empty());

    // Invalid player IDs (< 1) fail fast on insertion
    test::expect_throws<std::out_of_range>(
        [&] { (void)planet.ensure_colony(0); });
    test::expect_throws<std::out_of_range>(
        [&] { (void)planet.ensure_colony(-1); });
    test::expect_true(cplanet.colonies().empty());

    // Hydration rejects any negative stockpile commodity (MC/DC across all 4)
    {
      colony_struct valid{};
      valid.stockpile = {
          .resources = 10, .destruct = 20, .fuel = 30, .crystals = 40};
      const Colony hydrated = PlanetPersistence::from_struct(valid);
      test::expect_eq(hydrated.stockpile(), valid.stockpile);
      test::expect_eq(PlanetPersistence::to_struct(hydrated).stockpile,
                      valid.stockpile);

      colony_struct bad_res{};
      bad_res.stockpile.resources = -1;
      test::expect_throws<std::invalid_argument>(
          [&] { (void)PlanetPersistence::from_struct(bad_res); });

      colony_struct bad_dest{};
      bad_dest.stockpile.destruct = -1;
      test::expect_throws<std::invalid_argument>(
          [&] { (void)PlanetPersistence::from_struct(bad_dest); });

      colony_struct bad_fuel{};
      bad_fuel.stockpile.fuel = -1;
      test::expect_throws<std::invalid_argument>(
          [&] { (void)PlanetPersistence::from_struct(bad_fuel); });

      colony_struct bad_crys{};
      bad_crys.stockpile.crystals = -1;
      test::expect_throws<std::invalid_argument>(
          [&] { (void)PlanetPersistence::from_struct(bad_crys); });
    }

    // Mutation through ensure_colony / find_colony_mut and clean erasure
    planet.ensure_colony(r).deposit(CommodType::FUEL, 120);
    if (auto col = planet.find_colony_mut(2)) {
      col->deposit(CommodType::RESOURCE, 350);
      col->set_tax(25);
    }
    const auto found = cplanet.find_colony(2);
    test::expect_true(found.has_value());
    if (found) {
      test::expect_eq(found->commodity(CommodType::FUEL), 120);
    }
    test::expect_eq(cplanet.colony(r).commodity(CommodType::RESOURCE), 350);
    test::expect_eq(cplanet.colony(2).tax(), 25);
    test::expect_eq(cplanet.colonies().size(), 1U);
    test::expect_true(planet.remove_colony(2));
    test::expect_false(planet.remove_colony(2));
    test::expect_true(cplanet.colonies().empty());
  }

  // Test 30: infect_sector, enlist/demobilize_troops, recalculate_mobilization,
  // reset_turn_state, and admin_override_colony_demographics
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5}};
    Sector sect{};
    sect.set_mobilization(30);

    // infect_sector validation, unowned seeding, and enemy takeover census sync
    test::expect_throws<std::out_of_range>([&] {
      planet.infect_sector(sect, player_t{0}, 2, SectorType::SEC_LAND);
    });
    planet.infect_sector(sect, player_t{2}, 0, SectorType::SEC_LAND);
    test::expect_false(sect.is_owned());

    planet.infect_sector(sect, player_t{2}, 10, SectorType::SEC_FOREST);
    test::expect_eq(sect.get_owner(), player_t{2});
    test::expect_eq(sect.get_condition(), SectorType::SEC_FOREST);
    test::expect_eq(planet.popn(), 10);
    test::expect_eq(planet.colony(2).sectors_owned(), 1U);
    test::expect_eq(planet.colony(2).mob_points(), 30U);

    // enlist_troops & demobilize_troops (unowned, non-positive, clamped, full)
    Sector unowned{};
    planet.enlist_troops(unowned, 5);
    planet.demobilize_troops(unowned, 5);
    planet.enlist_troops(sect, 0);
    planet.demobilize_troops(sect, 0);
    planet.enlist_troops(sect, 20);  // clamps to all 10 civilians
    test::expect_eq(sect.get_owner(), player_t{2});
    test::expect_eq(sect.get_popn(), 0);
    test::expect_eq(sect.get_troops(), 10);
    test::expect_eq(planet.popn(), 0);
    test::expect_eq(planet.troops(), 10);
    test::expect_eq(planet.colony(2).popn(), 0);
    test::expect_eq(planet.colony(2).troops(), 10);
    planet.demobilize_troops(sect, 4);
    test::expect_eq(sect.get_popn(), 4);
    test::expect_eq(sect.get_troops(), 6);
    test::expect_eq(planet.colony(2).popn(), 4);
    test::expect_eq(planet.colony(2).troops(), 6);

    // Enemy spore takeover decrements previous owner and updates totals
    planet.infect_sector(sect, player_t{3}, 3, SectorType::SEC_DESERT);
    test::expect_eq(sect.get_owner(), player_t{3});
    test::expect_eq(sect.get_popn(), 3);
    test::expect_eq(sect.get_troops(), 0);
    test::expect_eq(planet.popn(), 3);
    test::expect_eq(planet.troops(), 0);
    test::expect_eq(planet.colony(2).sectors_owned(), 0U);
    test::expect_false(planet.colony(2).has_sectors());
    test::expect_eq(planet.colony(2).popn(), 0);
    test::expect_eq(planet.colony(2).troops(), 0);
    test::expect_eq(planet.colony(2).mob_points(), 0U);
    test::expect_eq(planet.colony(3).sectors_owned(), 1U);
    test::expect_true(planet.colony(3).has_sectors());
    test::expect_eq(planet.colony(3).popn(), 3);
    test::expect_eq(planet.colony(3).mob_points(), 30U);

    // recalculate_mobilization divides by owned sectors, not planet area (25),
    // and sync_demographics reconciles total_resources across all sectors
    SectorMap smap(planet);
    smap.get({0, 0}).colonize(player_t{2}, 100);
    smap.get({0, 0}).set_mobilization(40);
    smap.get({0, 0}).set_resource(35);
    smap.get({0, 1}).colonize(player_t{2}, 100);
    smap.get({0, 1}).set_mobilization(60);
    smap.get({0, 1}).set_resource(45);
    smap.get({1, 0}).set_resource(20);
    planet.admin_override_colony_demographics(3, {.comread = 80U, .guns = 5});
    planet.recalculate_mobilization(smap);
    test::expect_eq(planet.total_resources(), 100);
    test::expect_eq(planet.colony(2).combat_readiness(), 50U);
    test::expect_eq(planet.colony(2).guns(), planet_guns(100));
    test::expect_eq(planet.colony(3).combat_readiness(), 0U);
    test::expect_eq(planet.colony(3).guns(), 0);

    // admin_override_colony_demographics & Colony hydration validation
    planet.admin_override_colony_demographics(2, {.popn = 12,
                                                  .troops = 3,
                                                  .numsectsowned = 2U,
                                                  .mob_points = 70U,
                                                  .comread = 35U,
                                                  .guns = 7});
    planet.admin_override_colony_demographics(2, {});
    test::expect_eq(planet.colony(2).popn(), 12);
    test::expect_eq(planet.colony(2).troops(), 3);
    test::expect_eq(planet.colony(2).sectors_owned(), 2U);
    test::expect_eq(planet.colony(2).mob_points(), 70U);
    test::expect_eq(planet.colony(2).combat_readiness(), 35U);
    test::expect_eq(planet.colony(2).guns(), 7);
    test::expect_throws<std::out_of_range>(
        [&] { planet.admin_override_colony_demographics(0, {.popn = 1}); });
    test::expect_throws<std::invalid_argument>(
        [&] { planet.admin_override_colony_demographics(2, {.popn = -1}); });
    test::expect_throws<std::invalid_argument>(
        [&] { planet.admin_override_colony_demographics(2, {.troops = -1}); });
    test::expect_throws<std::invalid_argument>([&] {
      planet.admin_override_colony_demographics(2, {.numsectsowned = -1});
    });
    test::expect_throws<std::out_of_range>(
        [&] { planet.admin_override_colony_demographics(2, {.guns = -1}); });
    test::expect_throws<std::out_of_range>([&] {
      planet.admin_override_colony_demographics(
          2, {.guns = gun_count_t::max() + 1});
    });
    test::expect_throws<std::invalid_argument>([] {
      (void)PlanetPersistence::from_struct(colony_struct{.popn = -1});
    });
    test::expect_throws<std::invalid_argument>([] {
      (void)PlanetPersistence::from_struct(colony_struct{.troops = -1});
    });
    test::expect_throws<std::invalid_argument>([] {
      (void)PlanetPersistence::from_struct(colony_struct{.numsectsowned = -1});
    });
    test::expect_throws<std::out_of_range>([] {
      (void)PlanetPersistence::from_struct(colony_struct{.guns = -1});
    });
    test::expect_throws<std::out_of_range>([] {
      (void)PlanetPersistence::from_struct(
          colony_struct{.guns = gun_count_t::max() + 1});
    });

    // reset_turn_state clears planet & colony turn demographic accumulators
    planet.admin_override_demographics({.maxpopn = 500, .total_resources = 99});
    planet.ensure_colony(2).add_estimated_capacity(42.0);
    planet.reset_turn_state();
    test::expect_eq(planet.maxpopn(), 0);
    test::expect_eq(planet.popn(), 0);
    test::expect_eq(planet.troops(), 0);
    test::expect_eq(planet.total_resources(), 0);
    test::expect_eq(planet.colony(2).sectors_owned(), 0U);
    test::expect_false(planet.colony(2).has_sectors());
    test::expect_eq(planet.colony(2).popn(), 0);
    test::expect_eq(planet.colony(2).troops(), 0);
    test::expect_eq(planet.colony(2).last_production().estimated_capacity, 0.0);
  }

  // Test 31: Validated non-colony mutators (orbit, climate, toxicity,
  // atmosphere, exploration, type, slavery, maxpopn)
  {
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf = std::numeric_limits<double>::infinity();

    // System coordinates & Keplerian orbit
    planet.set_system_coordinates({100.0, 0.0});
    test::expect_eq(planet.system_coordinates(), SystemCoordinates{100.0, 0.0});
    test::expect_throws<std::invalid_argument>(
        [&] { planet.set_system_coordinates({nan, 0.0}); });
    test::expect_throws<std::invalid_argument>(
        [&] { planet.set_system_coordinates({0.0, inf}); });

    const SystemCoordinates delta = planet.advance_orbit(1.0);
    test::expect_eq(planet.system_coordinates(),
                    SystemCoordinates{100.0, 0.0} + delta);
    test::expect_true(
        std::abs(planet.system_coordinates().distance_to({0.0, 0.0}) - 100.0) <
        1e-9);
    test::expect_throws<std::domain_error>(
        [&] { (void)planet.advance_orbit(inf); });
    test::expect_throws<std::domain_error>(
        [&] { (void)planet.advance_orbit(0.0); });
    planet.set_system_coordinates({0.0, 0.0});
    test::expect_throws<std::domain_error>(
        [&] { (void)planet.advance_orbit(1.0); });
    planet.set_system_coordinates({1.5e308, 1.5e308});
    test::expect_throws<std::domain_error>(
        [&] { (void)planet.advance_orbit(1.0); });
    planet.set_system_coordinates({1e-300, 0.0});
    test::expect_throws<std::domain_error>(
        [&] { (void)planet.advance_orbit(1e300); });

    // Climate, toxicity, and waste extraction
    planet.set_rtemp(-200);
    planet.set_temp(-260);
    planet.adjust_temp(-50);
    test::expect_eq(planet.rtemp(), -200);
    test::expect_eq(planet.temp(), Temperature::ABSOLUTE_ZERO_CELSIUS);

    planet.set_toxic(35);
    planet.adjust_toxicity(10);
    test::expect_eq(planet.toxic(), 45);
    test::expect_eq(planet.extract_toxic_waste(0), 0);
    test::expect_eq(planet.extract_toxic_waste(-5), 0);
    test::expect_eq(planet.extract_toxic_waste(), TOXMAX);
    test::expect_eq(planet.toxic(), 45 - TOXMAX);
    test::expect_eq(planet.extract_toxic_waste(100), 45 - TOXMAX);
    test::expect_eq(planet.toxic(), 0);

    // Atmosphere setters & clamped shift_atmosphere_toward
    ConditionValues initial{};
    initial.oxygen = 20;
    initial.nitrogen = 50;
    planet.set_conditions(initial);
    planet.set_condition(AtmosphereConditions::CO2, 10);
    test::expect_eq(planet.conditions(AtmosphereConditions::CO2), 10);

    ConditionValues target{};
    target.oxygen = 80;
    target.nitrogen = 50;
    target.co2 = 0;
    planet.shift_atmosphere_toward(target, nan);
    planet.shift_atmosphere_toward(target, 0.0);
    planet.shift_atmosphere_toward(target, -0.5);
    test::expect_eq(planet.conditions(AtmosphereConditions::OXYGEN), 20);
    planet.shift_atmosphere_toward(target, 2.5);
    test::expect_eq(planet.conditions(), target);

    // Exploration timer, explored flag, planet type, slavery, maxpopn
    planet.set_expltimer(2);
    test::expect_eq(planet.decrement_expltimer(), 1U);
    test::expect_eq(planet.decrement_expltimer(), 0U);
    test::expect_eq(planet.decrement_expltimer(), 0U);
    planet.set_explored(true);
    test::expect_true(planet.explored());
    planet.set_explored(false);
    test::expect_false(planet.explored());

    planet.set_type(PlanetType::MARS);
    test::expect_eq(planet.type(), PlanetType::MARS);
    test::expect_throws<std::invalid_argument>(
        [&] { planet.set_type(static_cast<PlanetType>(99)); });

    test::expect_throws<std::out_of_range>(
        [&] { planet.enslave_to(player_t{0}); });
    test::expect_false(planet.is_enslaved());
    planet.enslave_to(player_t{2});
    test::expect_eq(planet.slaved_to(), player_t{2});

    planet.set_maxpopn(5000);
    test::expect_eq(planet.maxpopn(), 5000);
    test::expect_throws<std::invalid_argument>([&] { planet.set_maxpopn(-1); });

    // Compile-time check: read-only accessors return values or const references
    static_assert(!std::is_reference_v<decltype(planet.system_coordinates())>);
    static_assert(!std::is_reference_v<decltype(planet.dimensions())>);
    static_assert(!std::is_reference_v<decltype(planet.popn())>);
    static_assert(!std::is_reference_v<decltype(planet.troops())>);
    static_assert(!std::is_reference_v<decltype(planet.maxpopn())>);
    static_assert(!std::is_reference_v<decltype(planet.total_resources())>);
    static_assert(!std::is_reference_v<decltype(planet.slaved_to())>);
    static_assert(!std::is_reference_v<decltype(planet.type())>);
    static_assert(!std::is_reference_v<decltype(planet.expltimer())>);
    static_assert(!std::is_reference_v<decltype(planet.explored())>);
    static_assert(!std::is_reference_v<decltype(planet.rtemp())>);
    static_assert(!std::is_reference_v<decltype(planet.temp())>);
    static_assert(!std::is_reference_v<decltype(planet.toxic())>);
    static_assert(std::is_const_v<
                  std::remove_reference_t<decltype(planet.conditions())>>);
    static_assert(!std::is_reference_v<decltype(planet.conditions(
                      AtmosphereConditions::OXYGEN))>);
  }

  // Test 32: Dimension, demographic override, hydration, & exploration context
  // invariant enforcement
  {
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf = std::numeric_limits<double>::infinity();

    // set_dimensions bounds, overflow, and existing route preservation
    Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
    planet.configure_route(player_t{2}, 1,
                           {.active = true,
                            .destination = PlanetTarget{2, 1},
                            .landing_coords = Coordinates{4, 3}});
    test::expect_throws<std::invalid_argument>(
        [&] { planet.set_dimensions({-1, 10}); });
    test::expect_throws<std::invalid_argument>(
        [&] { planet.set_dimensions({10, -1}); });
    test::expect_throws<std::invalid_argument>(
        [&] { planet.set_dimensions({50'000, 50'000}); });
    test::expect_throws<std::invalid_argument>(
        [&] { planet.set_dimensions({MAX_X + 1, 10}); });
    test::expect_throws<std::invalid_argument>(
        [&] { planet.set_dimensions({10, MAX_Y + 1}); });
    test::expect_throws<std::out_of_range>(
        [&] { planet.set_dimensions({4, 10}); });
    test::expect_throws<std::out_of_range>(
        [&] { planet.set_dimensions({10, 3}); });
    test::expect_eq(planet.dimensions(), Coordinates{10, 10});
    planet.set_dimensions({MAX_X, MAX_Y});
    test::expect_eq(planet.dimensions(), Coordinates{MAX_X, MAX_Y});
    planet.set_dimensions({5, 4});
    test::expect_eq(planet.dimensions(), Coordinates{5, 4});

    // admin_override_demographics strong exception safety
    planet.admin_override_demographics(
        {.popn = 100, .troops = 20, .maxpopn = 500, .total_resources = 300});
    test::expect_throws<std::invalid_argument>([&] {
      planet.admin_override_demographics({.popn = -1, .troops = 99});
    });
    test::expect_throws<std::invalid_argument>([&] {
      planet.admin_override_demographics({.popn = 99, .troops = -1});
    });
    test::expect_throws<std::invalid_argument>([&] {
      planet.admin_override_demographics({.popn = 99, .maxpopn = -1});
    });
    test::expect_throws<std::invalid_argument>([&] {
      planet.admin_override_demographics({.popn = 99, .total_resources = -1});
    });
    test::expect_eq(planet.popn(), 100);
    test::expect_eq(planet.troops(), 20);
    test::expect_eq(planet.maxpopn(), 500);
    test::expect_eq(planet.total_resources(), 300);

    // Invalid atmospheric effect kind rejected on mutator & hydration
    test::expect_throws<std::invalid_argument>([&] {
      planet.add_atmospheric_effect(static_cast<AtmosphericEffectKind>(99));
    });

    // PlanetPersistence::from_struct / to_struct hydration, compile-time
    // guardrails, & round-trip checks
    static_assert(!std::is_default_constructible_v<Planet>);
    static_assert(!std::is_copy_constructible_v<Planet>);
    static_assert(!std::is_copy_assignable_v<Planet>);
    static_assert(std::is_move_constructible_v<Planet>);
    static_assert(std::is_move_assignable_v<Planet>);
    static_assert(!std::is_constructible_v<Planet, const planet_struct&>);
    static_assert(!std::is_constructible_v<Colony, const colony_struct&>);
    static_assert(!std::is_constructible_v<ShippingRoute, const route_struct&>);
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires { T{}; } || requires(const T& p) { T{p}; } ||
             requires(T& a, const T& b) { a = b; } ||
             requires(const T& p) { p.get_struct(); } ||
             requires { &T::validate_player_id; } ||
             requires { &T::validate_system_coordinates; } ||
             requires { &T::validate_dimensions; } ||
             requires { &T::validate_planet_type; } ||
             requires { &T::validate_non_negative; } ||
             requires { &T::validate_atmospheric_effect; } ||
             requires { &T::compute_atmospheric_temp_modifier; };
    }(std::type_identity<Planet>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(const T& c) { c.to_struct(); };
    }(std::type_identity<Colony>{}));
    static_assert(![]<typename T>(std::type_identity<T>) {
      return requires(const T& r) { r.to_struct(); };
    }(std::type_identity<ShippingRoute>{}));

    const auto make_valid = [] {
      return planet_struct{
          .system_coordinates = {10.0, 20.0},
          .dimensions = {5, 5},
          .slaved_to = player_t{2},
          .star_id = 1,
          .planet_order = 1,
      };
    };
    test::expect_eq(PlanetPersistence::from_struct(make_valid()).slaved_to(),
                    player_t{2});

    Planet source{PlanetId{1, 2}, PlanetType::MARS, Coordinates{6, 6}};
    source.set_system_coordinates({10.0, -20.0});
    source.enslave_to(player_t{2});
    source.add_atmospheric_effect(AtmosphericEffectKind::Dust);
    source.ensure_colony(player_t{3}).deposit(CommodType::FUEL, 40);
    source.configure_route(player_t{3}, 1,
                           {.active = true,
                            .destination = PlanetTarget{2, 1},
                            .load = CommodityManifest::parse("f"),
                            .landing_coords = {2, 3}});
    const planet_struct source_raw = PlanetPersistence::to_struct(source);
    const Planet restored = PlanetPersistence::from_struct(source_raw);
    test::expect_eq(restored, source);
    test::expect_eq(PlanetPersistence::to_struct(restored), source_raw);
    const auto& src_col = source.colony(player_t{3});
    const colony_struct col_raw = PlanetPersistence::to_struct(src_col);
    test::expect_eq(PlanetPersistence::from_struct(col_raw), src_col);
    const auto src_route = src_col.find_route(1);
    test::expect_true(src_route.has_value());
    if (src_route.has_value()) {
      const route_struct route_raw = PlanetPersistence::to_struct(*src_route);
      test::expect_eq(PlanetPersistence::from_struct(route_raw), *src_route);
    }

    auto bad = make_valid();
    bad.system_coordinates = {nan, 0.0};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.system_coordinates = {0.0, inf};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.dimensions = {-1, 5};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.dimensions = {5, -1};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.dimensions = {50'000, 50'000};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.dimensions = {MAX_X + 1, 5};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.dimensions = {5, MAX_Y + 1};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    {
      planet_struct max_valid = make_valid();
      max_valid.dimensions = {MAX_X, MAX_Y};
      const Planet hydrated_max = PlanetPersistence::from_struct(max_valid);
      test::expect_eq(hydrated_max.dimensions(), Coordinates{MAX_X, MAX_Y});
    }
    bad = make_valid();
    bad.type = static_cast<PlanetType>(99);
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.popn = -1;
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.troops = -1;
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.maxpopn = -1;
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.total_resources = -1;
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.slaved_to = player_t{0};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });
    bad = make_valid();
    bad.atmospheric_effects = {
        {.kind = static_cast<AtmosphericEffectKind>(99), .age = 0}};
    test::expect_throws<std::invalid_argument>(
        [&] { (void)PlanetPersistence::from_struct(bad); });

    // PlanetExplorationContext rejects negative or overflowing dimensions
    test::expect_throws<std::invalid_argument>(
        [] { (void)PlanetExplorationContext{Coordinates{-1, 5}}; });
    test::expect_throws<std::invalid_argument>(
        [] { (void)PlanetExplorationContext{Coordinates{5, -1}}; });
    test::expect_throws<std::invalid_argument>(
        [] { (void)PlanetExplorationContext{Coordinates{50'000, 50'000}}; });
    test::expect_throws<std::invalid_argument>(
        [] { (void)PlanetExplorationContext{Coordinates{MAX_X + 1, 5}}; });
    test::expect_throws<std::invalid_argument>(
        [] { (void)PlanetExplorationContext{Coordinates{5, MAX_Y + 1}}; });
    const PlanetExplorationContext max_ctx{Coordinates{MAX_X, MAX_Y}};
    test::expect_true(max_ctx.in_bounds(Coordinates{MAX_X - 1, MAX_Y - 1}));
  }

  std::println("Planet unit tests passed successfully!");
  return 0;
}
