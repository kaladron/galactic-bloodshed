// SPDX-License-Identifier: Apache-2.0

/// \file entity_lists_test.cc
/// \brief Unit tests for RaceList, StarList, PlanetList, CommodList, and
/// ShipList iteration helpers.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

namespace {

void populate_base_entities(EntityManager& em, Database& db, JsonStore& store) {
  RaceRepository races(store);
  for (player_t i{2}; i <= 4; ++i) {
    races.save(make_test_race({
        .player = i,
        .name = std::format("TestRace{}", i.value),
        .money = static_cast<money_t>(i.value) * 1000L,
    }));
  }

  UniverseRepository universe_repo(store);
  Universe ud{};
  universe_repo.save(ud);

  StarRepository star_repo(store);
  for (starnum_t s = 1; s <= 2; s++) {
    Star star(s, std::format("Star{}", s));
    for (planetnum_t p = 1; p.value <= s.value; p++) {
      star.set_planet_name(p, std::format("Planet{}-{}", s, p));
    }
    star_repo.save(star);
  }

  PlanetRepository planet_repo(store);
  planet_repo.save(Planet{PlanetId{1, 1}});
  for (planetnum_t pn = 1; pn <= 2; pn++) {
    planet_repo.save(Planet{PlanetId{2, pn}});
  }

  CommodRepository commod_repo(db);
  commod_repo.save(
      Commod{1, 2, 1, CommodType::RESOURCE, 100, PlanetTarget{1, 1}});
  // IDs 2 and 3 intentionally absent to test sparse iteration
  commod_repo.save(
      Commod{4, 4, 1, CommodType::CRYSTAL, 400, PlanetTarget{2, 1}});

  em.clear_cache();
}

void test_race_list_readonly(EntityManager& em) {
  std::println(std::cout, "Testing RaceList...");
  int count = 0;
  std::vector<player_t> seen_players;

  auto readonly_races = RaceList::readonly(em);
  for (const Race& race : std::as_const(readonly_races)) {
    static_assert(std::is_same_v<decltype(race), const Race&>,
                  "RaceList::readonly() should yield const Race&");

    count++;
    seen_players.push_back(race.player_id());
    test::expect_eq(race.player_id().value, count + 1);
    test::expect_eq(race.leader().money(),
                    static_cast<money_t>(race.player_id().value) * 1000L);
  }

  test::expect_eq(count, 3);
  test::expect_eq(seen_players.size(), 3);
  test::expect_eq(seen_players[0], player_t{2});
  test::expect_eq(seen_players[1], player_t{3});
  test::expect_eq(seen_players[2], player_t{4});
  std::println(std::cout,
               "  RaceList: iterated {} races, all have correct Playernum",
               count);
}

void test_star_list_readonly(EntityManager& em) {
  std::println(std::cout, "Testing StarList...");
  int count = 0;
  std::vector<starnum_t> seen_stars;

  for (const Star& star : StarList::readonly(em)) {
    static_assert(std::is_same_v<decltype(star), const Star&>,
                  "StarList::readonly() should yield const Star&");

    count++;
    seen_stars.push_back(star.star_id());
    test::expect_eq(star.star_id(), static_cast<starnum_t>(count));
  }

  test::expect_eq(count, 2);
  test::expect_eq(seen_stars.size(), 2);
  test::expect_eq(seen_stars[0], 1);
  test::expect_eq(seen_stars[1], 2);
  std::println(std::cout,
               "  StarList: iterated {} stars, all have correct star_id",
               count);
}

void test_planet_list_readonly(EntityManager& em) {
  std::println(std::cout, "Testing PlanetList...");
  int total_planets = 0;

  for (const Star& star : StarList::readonly(em)) {
    auto star_id = star.star_id();

    int star_planet_count = 0;
    for (const Planet& planet : PlanetList::readonly(em, star_id, star)) {
      static_assert(std::is_same_v<decltype(planet), const Planet&>,
                    "PlanetList::readonly() should yield const Planet&");

      star_planet_count++;
      total_planets++;
      test::expect_eq(planet.star_id(), star_id);
      test::expect_eq(planet.planet_order(),
                      static_cast<planetnum_t>(star_planet_count));
    }

    test::expect_eq(star_planet_count, static_cast<int>(star_id.value));

    int convenience_count = 0;
    for (const Planet& planet : PlanetList::readonly(em, star_id)) {
      convenience_count++;
      test::expect_eq(planet.star_id(), star_id);
    }
    test::expect_eq(convenience_count, star_planet_count);
  }

  test::expect_eq(total_planets, 3);

  // Test PlanetList::readonly(em, snum, const Star&) overload
  const auto& star1 = *em.peek_star(1);
  int star1_planets = 0;
  for (const Planet& p : PlanetList::readonly(em, 1, star1)) {
    test::expect_eq(p.star_id(), 1);
    star1_planets++;
  }
  test::expect_eq(star1_planets, 1);

  std::println(std::cout,
               "  PlanetList: iterated {} total planets across all stars",
               total_planets);
}

void test_star_list_shuffle(EntityManager& em) {
  std::println(std::cout, "Testing StarList::shuffle...");
  int count = 0;
  std::vector<starnum_t> seen_stars;

  for (const Star& star : StarList::shuffle(em)) {
    static_assert(std::is_same_v<decltype(star), const Star&>,
                  "StarList::shuffle() should yield const Star&");

    count++;
    seen_stars.push_back(star.star_id());
  }

  test::expect_eq(count, 2);
  test::expect_eq(seen_stars.size(), 2);
  std::ranges::sort(seen_stars);
  test::expect_eq(seen_stars[0], 1);
  test::expect_eq(seen_stars[1], 2);

  // Test member method form on StarList instance
  StarList star_list(em);
  int member_count = 0;
  for (const Star& star : star_list.shuffle()) {
    static_assert(std::is_same_v<decltype(star), const Star&>,
                  "star_list.shuffle() should yield const Star&");
    member_count++;
  }
  test::expect_eq(member_count, 2);

  std::println(std::cout, "  StarList::shuffle: iterated {} stars, all present",
               count);
}

void test_planet_list_shuffle(EntityManager& em) {
  std::println(std::cout, "Testing PlanetList::shuffle...");
  int total_planets = 0;

  for (const Star& star : StarList::readonly(em)) {
    auto star_id = star.star_id();

    std::vector<planetnum_t> seen_planets;
    for (const Planet& planet : PlanetList::shuffle(em, star_id)) {
      static_assert(std::is_same_v<decltype(planet), const Planet&>,
                    "PlanetList::shuffle() should yield const Planet&");

      total_planets++;
      test::expect_eq(planet.star_id(), star_id);
      seen_planets.push_back(planet.planet_order());
    }

    test::expect_eq(seen_planets.size(),
                    static_cast<std::size_t>(star_id.value));
    std::ranges::sort(seen_planets);
    planetnum_t expected{1};
    for (const planetnum_t actual : seen_planets) {
      test::expect_eq(actual, expected);
      ++expected;
    }
  }

  test::expect_eq(total_planets, 3);
  std::println(
      std::cout,
      "  PlanetList::shuffle: iterated {} total planets across all stars",
      total_planets);
}

void test_commod_list_readonly(EntityManager& em) {
  std::println(std::cout, "Testing CommodList...");

  int count = 0;
  std::uint64_t total_amount = 0;
  std::vector<commodnum_t> seen_ids;

  const auto ro_list = CommodList::readonly(em);
  for (auto it = ro_list.begin(); it != ro_list.end(); ++it) {
    const Commod& commod = *it;
    static_assert(std::is_same_v<decltype(*it), const Commod&>,
                  "CommodList::readonly() should yield const Commod&");
    test::expect_eq(it->id(), commod.id());

    count++;
    total_amount += commod.amount();
    seen_ids.push_back(commod.id());
    test::expect_ne(commod.owner().value, 0);
    test::expect_ne(commod.amount(), 0);
  }

  test::expect_eq(count, 2);
  test::expect_eq(total_amount, 500);
  test::expect_eq(seen_ids.size(), 2);
  test::expect_eq(seen_ids[0], 1);
  test::expect_eq(seen_ids[1], 4);

  // Also exercise mutable CommodList and PlanetList iteration
  int mutable_commod_count = 0;
  for (auto commod_handle : CommodList(em)) {
    test::expect_ne(commod_handle->amount(), 0);
    mutable_commod_count++;
  }
  test::expect_eq(mutable_commod_count, 2);

  int mutable_planet_count = 0;
  for (auto planet_handle : PlanetList(em, starnum_t{2})) {
    test::expect_eq(planet_handle->star_id(), starnum_t{2});
    mutable_planet_count++;
  }
  test::expect_eq(mutable_planet_count, 2);

  std::println(std::cout, "  CommodList: iterated {} valid commodities", count);
}

void test_getracenum_and_get_player(EntityManager& em) {
  std::println(std::cout, "Testing getracenum and get_player...");

  em.mutate_race(2, [](Race& r) {
    r.set_password("rpass1");
    r.leader().password.clear();  // active leader (gov 1) with empty password
    r.appoint_governor({.name = "SubGov", .password = "gpass2"});
  });

  // 1. Wrong race password
  test::expect_false(getracenum(em, "wrong_race", "gpass2").has_value());
  // 2. Right race password, wrong governor password (skips empty gov 1 and
  // mismatches gov 2)
  test::expect_false(getracenum(em, "rpass1", "wrong_gov").has_value());
  // 3. Right race password and right governor password
  {
    const auto creds = test::require_value(getracenum(em, "rpass1", "gpass2"));
    test::expect_eq(creds.first, player_t{2});
    test::expect_eq(creds.second, governor_t{2});
  }
  // 4. Dissolved race credentials are rejected by getracenum
  em.mutate_race(2, [](Race& r) { r.set_dissolved(true); });
  test::expect_false(getracenum(em, "rpass1", "gpass2").has_value());
  em.mutate_race(2, [](Race& r) { r.set_dissolved(false); });

  // get_player found and not found
  test::expect_eq(get_player(em, "TestRace3"), player_t{3});
  test::expect_eq(get_player(em, "NoSuchRace"), player_t{0});
  std::println(std::cout, "  ✓ getracenum and get_player passed");
}

void test_playernum_indexing(EntityManager& em) {
  std::println(std::cout, "Testing array indexing via Playernum...");
  std::array<money_t, 3> power_values{};

  for (const Race& race : RaceList::readonly(em)) {
    power_values[race.player_id().value - 2] = race.leader().money();
  }

  test::expect_eq(power_values[0], 2000);
  test::expect_eq(power_values[1], 3000);
  test::expect_eq(power_values[2], 4000);
  std::println(std::cout, "  Array indexing via Playernum works correctly");
}

void populate_ships(EntityManager& em, JsonStore&) {
  for (shipnum_t i = 1; i <= 3; i++) {
    TestShipBuilder(em, ShipType::STYPE_SHUTTLE)
        .named(std::format("Ship{}", i))
        .owned_by(2, 1)
        .in_star_orbit(1)
        .with_max_fuel(500.0)
        .with_fuel(100.0 * static_cast<double>(i.value))
        .build();
  }

  em.clear_cache();
}

void test_ship_list_patterns(EntityManager& em) {
  std::println(std::cout, "Testing ShipList iteration patterns...");

  std::println(std::cout, "  Testing ShipList::readonly_in_star()...");
  int count = 0;
  double total_fuel = 0.0;

  for (const Ship& ship : ShipList::readonly_in_star(em, starnum_t{1})) {
    static_assert(std::is_same_v<decltype(ship), const Ship&>,
                  "ShipList::readonly() should yield const Ship&");
    count++;
    total_fuel += ship.fuel();
  }

  test::expect_eq(count, 3);
  test::expect_eq(total_fuel, 100.0 + 200.0 + 300.0);
  std::println(std::cout, "    Read-only iteration: {} ships, total fuel = {}",
               count, total_fuel);

  std::println(std::cout, "  Testing mutable ShipList (with modifications)...");
  count = 0;

  for (auto ship : ShipList::in_star(em, starnum_t{1})) {
    static_assert(std::is_same_v<decltype(ship), ShipHandle>,
                  "MutableIterator should return ShipHandle");

    ship->add_fuel(50.0);
    count++;
  }

  test::expect_eq(count, 3);
  std::println(std::cout, "    Mutable iteration: modified {} ships", count);

  em.clear_cache();
  {
    const Ship* s1 = em.peek_ship(1);
    const Ship* s2 = em.peek_ship(2);
    const Ship* s3 = em.peek_ship(3);
    test::expect_eq(s1->fuel(), 150.0);
    test::expect_eq(s2->fuel(), 250.0);
    test::expect_eq(s3->fuel(), 350.0);
    std::println(std::cout, "    Verified modifications were auto-saved");
  }

  std::println(std::cout,
               "  Testing mutable ShipList with dereference pattern...");
  ShipList shiplist = ShipList::in_star(em, starnum_t{1});

  for (auto ship_handle : shiplist) {
    Ship& s = *ship_handle;
    s.add_fuel(25.0);
  }

  em.clear_cache();
  {
    const Ship* s1 = em.peek_ship(1);
    test::expect_eq(s1->fuel(), 175.0);
    std::println(std::cout, "    Verified dereference pattern modifications");
  }

  std::println(std::cout, "  Testing spatial ShipList constructors...");
  {
    int univ_count = 0;
    for (const Ship& s : ShipList::readonly(em, ScopeLevel::LEVEL_UNIV)) {
      (void)s;
      univ_count++;
    }
    std::println(std::cout, "    Univ scope ship count: {}", univ_count);

    int star_count = 0;
    for (const Ship& s : ShipList::readonly(em, starnum_t{1})) {
      (void)s;
      star_count++;
    }
    std::println(std::cout, "    Star 1 ship count: {}", star_count);
  }
}

void test_sparse_entity_lists() {
  std::println(std::cout, "Testing sparse ID iteration in entity lists...");
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  // 1. Sparse races: player 2 and player 4 (gap at 3)
  {
    RaceRepository races(store);
    races.save(make_test_race({.player = 2, .name = "Empire2"}));
    races.save(make_test_race({.player = 4, .name = "Empire4"}));

    std::vector<player_t> visited_races;
    for (const Race& r : RaceList::readonly(em)) {
      visited_races.push_back(r.player_id());
    }
    test::expect_eq(visited_races.size(), 2);
    test::expect_eq(visited_races[0], player_t{2});
    test::expect_eq(visited_races[1], player_t{4});
    std::println(std::cout, "  ✓ Sparse RaceList iteration passed");
  }

  // 2. Sparse commods: lot 1, lot 6, and sparse 64-bit IDs (plus pending and
  // mid-iteration deletion skipping on both mutable and readonly iterators)
  {
    StarRepository(store).save(Star{1, "Star1"});
    PlanetRepository(store).save(Planet{PlanetId{1, 1}});
    CommodRepository commods(db);
    commods.save(Commod{1, 2, 1, CommodType::RESOURCE, 50, PlanetTarget{1, 1}});
    commods.save(Commod{6, 4, 1, CommodType::CRYSTAL, 200, PlanetTarget{1, 1}});
    commods.save(Commod{3'000'000'000LL, 2, 1, CommodType::FUEL, 10,
                        PlanetTarget{1, 1}});
    commods.save(Commod{5'000'000'000LL, 4, 1, CommodType::DESTRUCT, 20,
                        PlanetTarget{1, 1}});

    std::vector<commodnum_t> visited_commods;
    for (const Commod& c : CommodList::readonly(em)) {
      visited_commods.push_back(c.id());
    }
    test::expect_eq(visited_commods.size(), 4u);
    test::expect_eq(visited_commods[0], 1);
    test::expect_eq(visited_commods[1], 6);
    test::expect_eq(visited_commods[2], 3'000'000'000LL);
    test::expect_eq(visited_commods[3], 5'000'000'000LL);

    // Pending deletion filtered out of commods_all() / CommodList, and both
    // pending and hard mid-iteration deletions skipped cleanly by Iterator and
    // ConstIterator
    {
      auto barrier = em.create_deletion_barrier();
      em.delete_commod(6);
      test::expect_eq(em.commods_all().size(), 3u);

      std::vector<commodnum_t> mut_seen;
      for (auto h : CommodList(em)) {
        const commodnum_t id = h.read().id();
        mut_seen.push_back(id);
        if (id == 1) {
          em.delete_commod(3'000'000'000LL);
        }
      }
      test::expect_eq(mut_seen.size(), 2u);
      test::expect_eq(mut_seen[0], 1);
      test::expect_eq(mut_seen[1], 5'000'000'000LL);
    }
    // Exercise hard-deleted (drained) mid-iteration skip on both Iterator and
    // ConstIterator
    commods.save(Commod{6, 4, 1, CommodType::CRYSTAL, 200, PlanetTarget{1, 1}});
    {
      std::vector<commodnum_t> mut_hard_seen;
      for (auto h : CommodList(em)) {
        const commodnum_t id = h.read().id();
        mut_hard_seen.push_back(id);
        if (id == 1) {
          auto nested = em.create_deletion_barrier();
          em.delete_commod(6);
        }
      }
      test::expect_eq(mut_hard_seen.size(), 2u);
      test::expect_eq(mut_hard_seen[0], 1);
      test::expect_eq(mut_hard_seen[1], 5'000'000'000LL);
    }
    {
      std::vector<commodnum_t> ro_seen;
      for (const Commod& c : CommodList::readonly(em)) {
        ro_seen.push_back(c.id());
        if (c.id() == 1) {
          auto nested = em.create_deletion_barrier();
          em.delete_commod(5'000'000'000LL);
        }
      }
      test::expect_eq(ro_seen.size(), 1u);
      test::expect_eq(ro_seen[0], 1);
    }
    {
      commods.save(
          Commod{6, 4, 1, CommodType::CRYSTAL, 200, PlanetTarget{1, 1}});
      auto barrier = em.create_deletion_barrier();
      std::vector<commodnum_t> ro_pending_seen;
      for (const Commod& c : CommodList::readonly(em)) {
        ro_pending_seen.push_back(c.id());
        if (c.id() == 1) {
          em.delete_commod(6);
        }
      }
      test::expect_eq(ro_pending_seen.size(), 1u);
      test::expect_eq(ro_pending_seen[0], 1);
    }
    std::println(std::cout, "  ✓ Sparse CommodList iteration passed");
  }
}

void test_block_list(EntityManager& em, JsonStore& store) {
  BlockRepository repo(store);
  {
    Block b2{player_t{2}, "Federation"};
    b2.set_systems_owned(10);
    repo.save(b2);

    Block b4{player_t{4}, "Empire"};
    b4.set_systems_owned(25);
    repo.save(b4);
  }

  // Readonly iteration (sparse: blocks 2 and 4, skipping 3)
  std::vector<std::string> names;
  for (const Block& b : BlockList::readonly(em)) {
    names.push_back(b.name());
  }
  test::expect_eq(names.size(), 2);
  test::expect_eq(names[0], "Federation");
  test::expect_eq(names[1], "Empire");
  std::println(std::cout, "  ✓ BlockList::readonly passed");

  // Mutable iteration with auto-save
  for (auto block_handle : BlockList(em)) {
    block_handle->increment_systems_owned(5);
  }

  em.clear_cache();
  const auto* b2_peek = em.peek_block(2);
  test::expect_true(b2_peek != nullptr);
  test::expect_eq(b2_peek->VPs(), 150);

  const auto* b4_peek = em.peek_block(4);
  test::expect_true(b4_peek != nullptr);
  test::expect_eq(b4_peek->VPs(), 300);
  std::println(std::cout, "  ✓ Mutable BlockList auto-save passed");
}

void test_power_list(EntityManager& em, JsonStore& store) {
  PowerRepository repo(store);
  {
    repo.save(make_test_power(player_t{2},
                              {.troops = 1000, .popn = 50000, .money = 20000}));
    repo.save(make_test_power(player_t{3},
                              {.troops = 2000, .popn = 80000, .money = 40000}));
  }

  // Readonly iteration
  std::vector<population_t> troops;
  for (const Power& p : PowerList::readonly(em)) {
    troops.push_back(p.troops());
  }
  test::expect_eq(troops.size(), 2);
  test::expect_eq(troops[0], 1000);
  test::expect_eq(troops[1], 2000);
  std::println(std::cout, "  ✓ PowerList::readonly passed");

  // Mutable iteration with auto-save
  for (auto power_handle : PowerList(em)) {
    power_handle->set_troops(power_handle->troops() + 500);
  }

  em.clear_cache();
  const auto* p2_peek = em.peek_power(2);
  test::expect_true(p2_peek != nullptr);
  test::expect_eq(p2_peek->troops(), 1500);

  const auto* p3_peek = em.peek_power(3);
  test::expect_true(p3_peek != nullptr);
  test::expect_eq(p3_peek->troops(), 2500);
  std::println(std::cout, "  ✓ Mutable PowerList auto-save passed");
}

void test_default_initialized_types() {
  // Default-constructed ConstIterator must initialize em_ and ID indices
  // (ID<> has a trivial, uninitialized default constructor).
  StarList::ConstIterator iter_a;
  StarList::ConstIterator iter_b;
  const StarList::ConstIterator iter_copy = iter_a;
  test::expect_true(iter_a == iter_b);
  test::expect_false(iter_a != iter_b);
  test::expect_true(iter_copy == iter_a);

  // Default-constructed SessionInfo (without value-init braces) must leave
  // scalar and ID fields in a deterministic zero/false state.
  SessionInfo info;
  test::expect_eq(info.player, player_t{0});
  test::expect_eq(info.governor, governor_t{0});
  test::expect_eq(info.snum, starnum_t{0});
  test::expect_false(info.connected);
  test::expect_false(info.god);
}

}  // namespace

int main() {
  Database db(":memory:");
  initialize_schema(db);

  EntityManager em(db);
  JsonStore store(db);

  populate_base_entities(em, db, store);
  test_race_list_readonly(em);
  test_star_list_readonly(em);
  test_star_list_shuffle(em);
  test_planet_list_readonly(em);
  test_planet_list_shuffle(em);
  test_commod_list_readonly(em);
  test_getracenum_and_get_player(em);
  test_playernum_indexing(em);
  test_block_list(em, store);
  test_power_list(em, store);
  populate_ships(em, store);
  test_ship_list_patterns(em);
  test_sparse_entity_lists();
  test_default_initialized_types();

  static_assert(!std::is_copy_constructible_v<ShipHandle>);
  static_assert(!std::is_copy_assignable_v<ShipHandle>);
  static_assert(std::is_move_constructible_v<ShipHandle>);
  static_assert(std::is_move_assignable_v<ShipHandle>);

  std::println(std::cout, "All entity list tests passed!");
  return 0;
}
