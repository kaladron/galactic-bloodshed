// SPDX-License-Identifier: Apache-2.0

/// \file commod_json_test.cc
/// \brief Unit tests for Commod entity SQLite persistence and EntityManager
/// integration.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import gb.turn;
import test;
import std;

int main() {
  TestContext ctx;
  ctx.with_races();

  // Create JsonStore and Repository for initial save
  JsonStore store(ctx.db);
  PlanetRepository(store).save(Planet{PlanetId{1, 2}});
  PlanetRepository(store).save(Planet{PlanetId{2, 3}});
  CommodRepository commod_repo(ctx.db);

  Commod test_commod{42, 2, 2, CommodType::RESOURCE, 500, PlanetTarget{1, 2}};
  test_commod.mark_ready_for_delivery();
  test_commod.place_bid(MarketBid{3, 4, 100, PlanetTarget{2, 3}});

  static_assert(std::is_same_v<decltype(test_commod.id()), commodnum_t>,
                "Commod::id() must return strong commodnum_t");
  const commodnum_t commodnum{42};

  // Test CommodRepository::save - stores in SQLite relationally
  commod_repo.save(test_commod);

  // Test EntityManager::peek_commod - reads from SQLite
  const auto* retrieved_commod = ctx.em.peek_commod(commodnum);
  test::expect_ne(retrieved_commod, nullptr);
  test::expect_eq(retrieved_commod->id(), commodnum);

  // Verify key fields
  test::expect_eq(retrieved_commod->owner(), test_commod.owner());
  test::expect_eq(retrieved_commod->governor(), test_commod.governor());
  test::expect_eq(retrieved_commod->type(), test_commod.type());
  test::expect_eq(retrieved_commod->amount(), test_commod.amount());
  test::expect_eq(retrieved_commod->deliver(), test_commod.deliver());
  test::expect_eq(retrieved_commod->bid(), test_commod.bid());
  test::expect_eq(retrieved_commod->bidder(), test_commod.bidder());
  test::expect_eq(retrieved_commod->origin(), test_commod.origin());
  test::expect_eq(retrieved_commod->active_bid(), test_commod.active_bid());

  // Verify min_next_bid() normal scaling, unbid minimum of 1, and INT64_MAX
  // unoutbiddable nullopt
  test::expect_eq(retrieved_commod->min_next_bid(),
                  std::optional<money_t>{100 + UP_BID.value()});
  Commod zero_bid_commod{
      43, 2, 1, CommodType::RESOURCE, 10, PlanetTarget{1, 2}};
  test::expect_eq(zero_bid_commod.min_next_bid(), std::optional<money_t>{1});
  Commod max_bid_commod{44, 2, 1, CommodType::RESOURCE, 10, PlanetTarget{1, 2}};
  max_bid_commod.place_bid(
      MarketBid{3, 1, std::numeric_limits<money_t>::max(), PlanetTarget{2, 3}});
  test::expect_eq(max_bid_commod.min_next_bid(), std::nullopt);

  // Verify 64-bit commodnum_t round-trips through SQLite, max_commod_id(),
  // next_available_commod_id(), and live-ID CommodList without 32-bit
  // truncation or negative wrapping
  constexpr commodnum_t wrap_id{3'000'000'000LL};
  constexpr commodnum_t wide_id{5'000'000'000LL};
  test::expect_true(commod_repo.save(
      Commod{wrap_id, 2, 1, CommodType::FUEL, 5, PlanetTarget{1, 2}}));
  test::expect_true(commod_repo.save(
      Commod{wide_id, 2, 1, CommodType::CRYSTAL, 15, PlanetTarget{1, 2}}));
  const auto* wide_peek = ctx.em.peek_commod(wide_id);
  test::expect_ne(wide_peek, nullptr);
  test::expect_eq(wide_peek->id(), wide_id);
  test::expect_eq(ctx.em.max_commod_id(), wide_id);
  test::expect_eq(ctx.em.next_available_commod_id(),
                  commodnum_t{wide_id.value + 1});
  std::vector<commodnum_t> live_ids;
  for (const Commod& c : CommodList::readonly(ctx.em)) {
    live_ids.push_back(c.id());
  }
  test::expect_eq(live_ids.size(), 3u);
  test::expect_eq(live_ids[0], commodnum);
  test::expect_eq(live_ids[1], wrap_id);
  test::expect_eq(live_ids[2], wide_id);
  commod_repo.delete_commod(wrap_id);
  commod_repo.delete_commod(wide_id);
  test::expect_false(commod_repo.find_by_id(wide_id).has_value());

  // planet_target_struct defaults to (0, 0) so omitted JSON fields fail fast
  // instead of fabricating (1, 1).
  static_assert(planet_target_struct{}.star == starnum_t{0});
  static_assert(planet_target_struct{}.planet == planetnum_t{0});
  test::expect_throws<std::invalid_argument>(
      [] { (void)PlanetTarget{planet_target_struct{}}; });
  test::expect_throws<std::invalid_argument>(
      [] { (void)PlanetTarget{planet_target_struct{.star = starnum_t{1}}}; });
  test::expect_throws<std::invalid_argument>([] {
    (void)PlanetTarget{planet_target_struct{.planet = planetnum_t{1}}};
  });

  // Database connection will be cleaned up automatically by Sql destructor

  std::println(std::cout, "Commod SQLite storage test passed!");
  return 0;
}