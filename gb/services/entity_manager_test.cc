// SPDX-License-Identifier: Apache-2.0

/// \file entity_manager_test.cc
/// \brief Unit tests for EntityManager lifecycle, caching, composite keys, and
/// CRUD operations.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

void test_entity_manager_basic() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager basic functionality");

  Race race = make_test_race({.player = 2, .name = "Test Race", .tech = 50.0});
  JsonStore store(db);
  RaceRepository races(store);
  races.save(race);

  em.mutate_race(2, [](Race& r) {
    test::expect_eq(r.name(), "Test Race");
    test::expect_eq(r.tech(), 50.0);
    r.set_tech(75.0);
    r.set_name("Updated Race");
  });

  const auto* updated_race = em.peek_race(2);
  test::expect_ne(updated_race, nullptr);
  test::expect_eq(updated_race->tech(), 75.0);
  test::expect_eq(updated_race->name(), "Updated Race");

  std::println(std::cout, "  ✓ Basic mutate/auto-save works");
}

void test_entity_manager_caching() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager caching");

  Race race = make_test_race({.player = 2, .name = "Cache Race"});
  JsonStore store(db);
  RaceRepository races(store);
  races.save(race);

  const Race* first_ptr = em.peek_race(2);
  const Race* second_ptr = em.peek_race(2);
  test::expect_eq(first_ptr, second_ptr);
  std::println(std::cout,
               "  ✓ Multiple peek calls return same cached instance");

  em.mutate_race(2, [](Race& r) { r.set_name("Modified in Mutate"); });
  test::expect_eq(first_ptr->name(), "Modified in Mutate");
  std::println(std::cout,
               "  ✓ Modifications visible across all peeks (same instance)");

  em.clear_cache();
  const auto* third_ptr = em.peek_race(2);
  test::expect_eq(third_ptr->name(), "Modified in Mutate");
  std::println(std::cout, "  ✓ Entity persists after cache clear");
}

void test_entity_manager_composite_keys() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager composite keys (Planet)");

  Planet planet{PlanetId{1, 2}};
  planet.admin_override_demographics({.popn = 10000});
  JsonStore store(db);
  StarRepository(store).save(Star{1, "Sol"});
  PlanetRepository planets(store);
  planets.save(planet);

  const auto* p1 = em.peek_planet(1, 2);
  const auto* p2 = em.peek_planet(1, 2);
  test::expect_eq(p1, p2);
  std::println(std::cout,
               "  ✓ Multiple peeks to same planet return identical instance");

  em.mutate_planet(
      1, 2, [](Planet& p) { p.admin_override_demographics({.popn = 20000}); });

  const auto* peek = em.peek_planet(1, 2);
  test::expect_ne(peek, nullptr);
  test::expect_eq(peek->popn(), 20000);
  std::println(std::cout, "  ✓ Composite keys work for Planet entities");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_planet(999, 999); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { em.mutate_planet(999, 999, [](Planet&) {}); });
  std::println(
      std::cout,
      "  ✓ peek_planet and mutate_planet throw EntityNotFoundError for "
      "missing planet");
}

void test_entity_manager_create_delete() {
  TestContext ctx;
  EntityManager& em = ctx.em;
  em.create_race(make_test_race({.player = 2}));

  std::println(std::cout, "Test: EntityManager create/delete");

  shipnum_t ship_num = TestShipBuilder(em, ShipType::STYPE_SHUTTLE)
                           .owned_by(2)
                           .with_fuel(100.0)
                           .build();
  std::println(std::cout, "  ✓ create_ship() creates and saves new ship");

  const auto* peek = em.peek_ship(ship_num);
  test::expect_ne(peek, nullptr);
  test::expect_eq(peek->fuel(), 100.0);

  // Calling delete_ship without barrier throws DeletionBarrierRequiredError
  test::expect_throws<DeletionBarrierRequiredError>(
      [&]() { em.delete_ship(ship_num); });
  std::println(
      std::cout,
      "  ✓ delete_ship() throws DeletionBarrierRequiredError without barrier");

  {
    auto barrier = em.create_deletion_barrier();
    em.delete_ship(ship_num);
    // Ship is still cached and peekable during barrier scope
    test::expect_ne(em.peek_ship(ship_num), nullptr);
  }
  // After barrier exit, ship is deleted
  test::expect_throws<EntityNotFoundError>([&]() { em.peek_ship(ship_num); });
  std::println(std::cout, "  ✓ delete_ship() with DeletionBarrier removes ship "
                          "from cache and database");
}

void test_entity_manager_read_only_access() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager read-only access");

  Race race = make_test_race({.player = 2, .name = "ReadOnly Race"});
  JsonStore store(db);
  RaceRepository races(store);
  races.save(race);

  const auto* peek_race = em.peek_race(2);
  test::expect_ne(peek_race, nullptr);
  test::expect_eq(peek_race->name(), "ReadOnly Race");
  std::println(std::cout,
               "  ✓ peek_race() provides read-only access to cached entity");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_race(999); });
  std::println(
      std::cout,
      "  ✓ peek_*() throws EntityNotFoundError for non-existent entities");

  test::expect_throws<EntityNotFoundError>(
      [&]() { em.mutate_race(999, [](Race&) {}); });
  std::println(
      std::cout,
      "  ✓ mutate_race() throws EntityNotFoundError for non-existent entities");
}

void test_entity_manager_get_ship_throws() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(
      std::cout,
      "Test: EntityManager mutate_ship() throwing on non-existent ship");

  test::expect_throws<EntityNotFoundError>(
      [&]() { em.mutate_ship(999, [](Ship&) {}); });
  std::println(
      std::cout,
      "  ✓ mutate_ship() throws EntityNotFoundError for non-existent ships");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_ship(999); });
  std::println(
      std::cout,
      "  ✓ peek_ship() throws EntityNotFoundError for non-existent ships");
}

void test_entity_manager_flush_all() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager flush_all");

  Race race = make_test_race({.player = 2, .name = "Flush Race"});
  JsonStore store(db);
  RaceRepository races(store);
  races.save(race);

  em.mutate_race(2, [](Race& r) { r.set_tech(100.0); });

  em.flush_all();

  auto direct_read = races.find_by_player(2);
  test::expect_true(direct_read.has_value());
  if (!direct_read) return;
  test::expect_eq(direct_read->tech(), 100.0);
  std::println(std::cout,
               "  ✓ flush_all() saves all cached entities immediately");
}

void test_entity_manager_clear_cache() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager clear_cache");

  Race race = make_test_race({.player = 2, .name = "ClearCache Race"});
  JsonStore store(db);
  RaceRepository races(store);
  races.save(race);

  em.mutate_race(2, [](Race& r) { r.set_tech(100.0); });

  em.clear_cache();

  const auto* peek = em.peek_race(2);
  test::expect_ne(peek, nullptr);
  test::expect_eq(peek->tech(), 100.0);
  std::println(std::cout, "  ✓ peek_* reloads from database after cache clear");

  em.mutate_race(2, [](Race& r) { r.set_name("Updated After Clear"); });

  const auto* peek_after = em.peek_race(2);
  test::expect_ne(peek_after, nullptr);
  test::expect_eq(peek_after->name(), "Updated After Clear");
  std::println(std::cout, "  ✓ Entities can be reloaded after cache clear");
}

void test_entity_manager_singleton_universe() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager singleton (Universe)");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_universe(); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { em.mutate_universe([](Universe&) {}); });
  std::println(
      std::cout,
      "  ✓ peek_universe and mutate_universe throw EntityNotFoundError "
      "when uninitialized");

  Universe univ{};
  univ.set_AP(2, 50);
  JsonStore store(db);
  UniverseRepository univ_repo(store);
  univ_repo.save(univ);

  const auto* u1 = em.peek_universe();
  const auto* u2 = em.peek_universe();
  test::expect_eq(u1, u2);
  test::expect_eq(u1->get_AP(2), 50);

  em.mutate_universe([](Universe& u) { u.set_AP(2, 75); });

  const auto* peek = em.peek_universe();
  test::expect_ne(peek, nullptr);
  test::expect_eq(peek->get_AP(2), 75);
  std::println(std::cout, "  ✓ Singleton Universe works correctly");
}

void test_entity_manager_singleton_server_state() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager singleton (ServerState)");

  ServerState state{};
  state.segments = 10;
  state.nsegments_done = 3;
  JsonStore store(db);
  ServerStateRepository server_repo(store);
  server_repo.save(state);

  const auto* s1 = em.peek_server_state();
  const auto* s2 = em.peek_server_state();
  test::expect_eq(s1, s2);
  test::expect_eq(s1->segments, 10);

  em.mutate_server_state([](ServerState& s) { s.segments = 15; });

  const auto* peek = em.peek_server_state();
  test::expect_ne(peek, nullptr);
  test::expect_eq(peek->segments, 15);

  // Absent ServerState and ShipExam rows initialize to defaults, while
  // unparseable rows throw std::runtime_error without caching or overwriting.
  {
    Database bad_db(":memory:");
    initialize_schema(bad_db);
    JsonStore bad_store(bad_db);
    EntityManager bad_em(bad_db);

    test::expect_eq(bad_em.peek_server_state()->segments,
                    ServerState{}.segments);
    test::expect_eq(bad_em.peek_ship_exam(ShipType::STYPE_POD)->ship_type,
                    ShipType::STYPE_POD);

    EntityManager fresh_em(bad_db);
    const std::string bad_state = R"({"segments":"bad"})";
    test::expect_true(bad_store.store("tbl_server_state", 1, bad_state));
    test::expect_throws<std::runtime_error>(
        [&]() { (void)fresh_em.peek_server_state(); });
    // Second peek still throws rather than serving a cached default.
    test::expect_throws<std::runtime_error>(
        [&]() { (void)fresh_em.peek_server_state(); });
    bool mutated = false;
    test::expect_throws<std::runtime_error>([&]() {
      fresh_em.mutate_server_state([&](ServerState&) { mutated = true; });
    });
    test::expect_false(mutated);
    test::expect_eq(bad_store.retrieve("tbl_server_state", 1),
                    std::optional<std::string>{bad_state});

    const std::string bad_exam = R"({"ship_type":"bad"})";
    const auto shuttle_id = std::to_underlying(ShipType::STYPE_SHUTTLE);
    test::expect_true(bad_store.store("tbl_ship_exam", shuttle_id, bad_exam));
    test::expect_throws<std::runtime_error>(
        [&]() { (void)fresh_em.peek_ship_exam(ShipType::STYPE_SHUTTLE); });
    test::expect_eq(bad_store.retrieve("tbl_ship_exam", shuttle_id),
                    std::optional<std::string>{bad_exam});
  }
  std::println(std::cout, "  ✓ Singleton ServerState works correctly");
}

void test_entity_manager_get_player() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager find_player_by_name()");

  Race race1 = make_test_race({.player = 2, .name = "Federation"});

  Race race2 = make_test_race({.player = 3, .name = "Empire"});

  JsonStore store(db);
  RaceRepository races(store);
  races.save(race1);
  races.save(race2);

  auto p1 = em.find_player_by_name("Federation");
  test::expect_true(p1.has_value() && *p1 == 2);
  auto p2 = em.find_player_by_name("Empire");
  test::expect_true(p2.has_value() && *p2 == 3);
  std::println(std::cout, "  ✓ find_player_by_name finds race by name");

  auto p1_by_num = em.find_player_by_name("2");
  test::expect_true(p1_by_num.has_value() && *p1_by_num == 2);
  auto p2_by_num = em.find_player_by_name("3");
  test::expect_true(p2_by_num.has_value() && *p2_by_num == 3);
  std::println(std::cout,
               "  ✓ find_player_by_name finds race by number string");

  test::expect_false(em.find_player_by_name("").has_value());
  std::println(std::cout,
               "  ✓ find_player_by_name returns nullopt for empty string");

  test::expect_false(em.find_player_by_name("Unknown").has_value());
  std::println(std::cout,
               "  ✓ find_player_by_name returns nullopt for non-existent race");

  test::expect_false(em.find_player_by_name("999").has_value());
  std::println(
      std::cout,
      "  ✓ find_player_by_name returns nullopt for out-of-range number");

  test::expect_false(em.find_player_by_name("0").has_value());
  test::expect_false(em.find_player_by_name("-1").has_value());
  std::println(
      std::cout,
      "  ✓ find_player_by_name returns nullopt for invalid player number");

  // Sparse player IDs (Race 5 exists, Race 4 does not; total race count == 3)
  Race race5 = make_test_race({.player = 5, .name = "Klingon"});
  races.save(race5);

  auto p5_by_name = em.find_player_by_name("Klingon");
  test::expect_true(p5_by_name.has_value() && *p5_by_name == 5);
  auto p5_by_num = em.find_player_by_name("5");
  test::expect_true(p5_by_num.has_value() && *p5_by_num == 5);
  test::expect_eq(get_player(em, "5"), player_t{5});
  test::expect_false(em.find_player_by_name("4").has_value());
  test::expect_eq(get_player(em, "4"), player_t{0});
  std::println(std::cout,
               "  ✓ find_player_by_name and get_player handle sparse player "
               "IDs and reject missing gap IDs");
}

void test_entity_manager_destroy_ship() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: EntityManager destroy_ship()");

  Race owner = make_test_race({.player = 2, .name = "Owner", .morale = 1000});

  JsonStore store(db);
  RaceRepository(store).save(owner);
  ShipRepository ships(store);

  auto fighter = TestShipBuilder(ShipType::STYPE_FIGHTER)
                     .numbered(100)
                     .owned_by(2)
                     .with_build_cost(50)
                     .build_in_memory();
  ships.save(*fighter);

  em.begin_mutation_tracking();
  em.destroy_ship(*fighter);
  DirtyEntitySet dirty = em.take_dirty_entities();
  test::expect_eq(fighter->alive(), 0);
  test::expect_eq(fighter->notified(), 0);
  test::expect_true(dirty.races.empty());
  test::expect_eq(em.peek_race(2)->morale(), 1000);

  // Gov_ship FK cleared across habitat, pod, and factory government ships
  for (auto [ship_id, ship_type] :
       {std::pair{shipnum_t{101}, ShipType::STYPE_POD},
        std::pair{shipnum_t{102}, ShipType::OTYPE_FACTORY},
        std::pair{shipnum_t{103}, ShipType::STYPE_HABITAT}}) {
    auto gov_ship = TestShipBuilder(ship_type)
                        .numbered(ship_id)
                        .owned_by(2)
                        .build_in_memory();
    ships.save(*gov_ship);
    em.mutate_race(2, [&](Race& r) { r.set_gov_ship(ship_id); });
    em.destroy_ship(*gov_ship);
    em.clear_cache();
    test::expect_eq(em.peek_race(2)->gov_ship(), std::nullopt);
  }
  std::println(std::cout,
               "  ✓ destroy_ship retires ships and clears Gov_ship across all "
               "ship types without altering morale");
}

void test_peek_star_throws_on_not_found() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(
      std::cout,
      "Test: peek_star and mutate_star throw EntityNotFoundError on not found");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_star(999); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { em.mutate_star(999, [](Star&) {}); });
  std::println(
      std::cout,
      "  ✓ peek_star and mutate_star throw EntityNotFoundError for invalid "
      "star_id");
}

void test_peek_planet_throws_on_not_found() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout,
               "Test: peek_planet throws EntityNotFoundError on not found");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_planet(5, 3); });
  std::println(std::cout,
               "  ✓ peek_planet throws EntityNotFoundError for invalid planet");
}

void test_peek_sectormap_throws_on_not_found() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout,
               "Test: peek_sectormap throws EntityNotFoundError on not found");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_sectormap(10, 5); });
  std::println(
      std::cout,
      "  ✓ peek_sectormap throws EntityNotFoundError for invalid planet");
}

void test_peek_caching_and_clear_cache() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "Test: peek caching and clear_cache eviction");

  JsonStore store(db);
  StarRepository stars(store);
  stars.save(Star{1, "TestStar"});

  {
    const auto* peek1 = em.peek_star(1);
    test::expect_ne(peek1, nullptr);
    test::expect_eq(peek1->get_name(), "TestStar");

    const auto* peek2 = em.peek_star(1);
    test::expect_eq(peek1, peek2);
    std::println(std::cout, "  ✓ Multiple peeks return same cached instance");
  }

  {
    Race race = make_test_race({.player = 2, .name = "TestRace", .tech = 50.0});
    RaceRepository races(store);
    races.save(race);

    const auto* peek_race = em.peek_race(2);
    test::expect_ne(peek_race, nullptr);
    test::expect_eq(peek_race->name(), "TestRace");

    // Modify in DB directly while peeked
    race.set_name("ModifiedInDB");
    races.save(race);

    // Still returns cached value before clear_cache
    const auto* peek_cached = em.peek_race(2);
    test::expect_eq(peek_cached->name(), "TestRace");

    // clear_cache must evict peeked entities (no refcount leak)
    em.clear_cache();

    // After clear_cache, peek_race reloads fresh data from DB
    const auto* peek_reloaded = em.peek_race(2);
    test::expect_ne(peek_reloaded, nullptr);
    test::expect_eq(peek_reloaded->name(), "ModifiedInDB");
    std::println(
        std::cout,
        "  ✓ peek does not leak refcount; clear_cache evicts peeked entities");
  }

  {
    auto ship = TestShipBuilder(ShipType::STYPE_CRUISER)
                    .numbered(100)
                    .owned_by(2)
                    .with_max_fuel(5000.0)
                    .with_fuel(1000.0)
                    .build_in_memory();
    ShipRepository ships(store);
    ships.save(*ship);

    const auto* peek_ship = em.peek_ship(100);
    test::expect_ne(peek_ship, nullptr);
    test::expect_eq(peek_ship->fuel(), 1000.0);

    // Modify directly in DB
    ship->add_fuel(1500.0);
    ships.save(*ship);

    em.clear_cache();

    const auto* peek_reloaded_ship = em.peek_ship(100);
    test::expect_ne(peek_reloaded_ship, nullptr);
    test::expect_eq(peek_reloaded_ship->fuel(), 2500.0);
    std::println(std::cout,
                 "  ✓ clear_cache successfully evicts peeked ship entities");
  }

  std::println(std::cout, "  ✅ All peek caching and eviction tests passed");
}

void test_entity_manager_commods() {
  TestContext ctx;
  ctx.with_races();
  Database& db = ctx.db;
  EntityManager& em = ctx.em;

  std::println(std::cout, "Test: EntityManager commod management");

  CommodRepository repo(db);

  Commod c{1, 2, 1, CommodType::FUEL, 500, PlanetTarget{1, 1}};
  c.place_bid(MarketBid{3, 1, 100, PlanetTarget{1, 1}});
  repo.save(c);

  const auto* peek = em.peek_commod(1);
  test::expect_ne(peek, nullptr);
  test::expect_eq(peek->amount(), 500);
  test::expect_eq(peek->bid(), 100);
  std::println(std::cout, "  ✓ peek_commod works");

  auto amount_read =
      em.with_commod(1, [](const Commod& cmd) { return cmd.amount(); });
  test::expect_eq(amount_read, 500);
  std::println(std::cout, "  ✓ with_commod works");

  em.mutate_commod(1, [](Commod& cmd) {
    cmd.mark_ready_for_delivery();
    cmd.place_bid(MarketBid{3, 1, 150, PlanetTarget{1, 1}});
  });

  auto updated = repo.find_by_id(1);
  test::expect_true(updated.has_value());
  if (updated) {
    test::expect_true(updated->deliver());
    test::expect_eq(updated->bid(), 150);
  }
  std::println(std::cout, "  ✓ mutate_commod auto-save persisted changes");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_commod(999); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { em.mutate_commod(999, [](Commod&) {}); });
  std::println(
      std::cout,
      "  ✓ peek_commod and mutate_commod throw EntityNotFoundError for "
      "missing commod");
}

void test_entity_manager_blocks() {
  TestContext ctx;
  Database& db = ctx.db;
  EntityManager& em = ctx.em;
  em.clear_cache();

  std::println(std::cout, "Test: EntityManager block management");

  JsonStore store(db);
  RaceRepository(store).save(make_test_race({.player = 2}));
  BlockRepository repo(store);

  Block b{player_t{2}, "Test Alliance"};
  b.set_systems_owned(50);
  repo.save(b);

  const auto* peek = em.peek_block(2);
  test::expect_ne(peek, nullptr);
  test::expect_eq(peek->name(), "Test Alliance");
  test::expect_eq(peek->VPs(), 500);
  std::println(std::cout, "  ✓ peek_block works");

  auto vps_read = em.with_block(2, [](const Block& blk) { return blk.VPs(); });
  test::expect_eq(vps_read, 500);
  std::println(std::cout, "  ✓ with_block works");

  em.mutate_block(2, [](Block& blk) { blk.set_systems_owned(100); });

  auto updated = test::require_value(repo.find_by_id(2));
  test::expect_eq(updated.VPs(), 1000);
  std::println(std::cout, "  ✓ mutate_block auto-save persisted changes");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_block(999); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { em.mutate_block(999, [](Block&) {}); });
  std::println(std::cout,
               "  ✓ peek_block and mutate_block throw EntityNotFoundError for "
               "missing block");
}

void test_entity_manager_powers() {
  TestContext ctx;
  Database& db = ctx.db;
  EntityManager& em = ctx.em;
  em.clear_cache();

  std::println(std::cout, "Test: EntityManager power management");

  JsonStore store(db);
  RaceRepository(store).save(make_test_race({.player = 2}));
  PowerRepository repo(store);

  repo.save(make_test_power(player_t{2}, {.troops = 1000, .popn = 50000}));

  const auto* peek = em.peek_power(2);
  test::expect_ne(peek, nullptr);
  test::expect_eq(peek->troops(), 1000);
  test::expect_eq(peek->popn(), 50000);
  std::println(std::cout, "  ✓ peek_power works");

  auto troops_read =
      em.with_power(2, [](const Power& pwr) { return pwr.troops(); });
  test::expect_eq(troops_read, 1000);
  std::println(std::cout, "  ✓ with_power works");

  em.mutate_power(2, [](Power& pwr) { pwr.set_troops(2500); });

  auto updated = test::require_value(repo.find_by_id(2));
  test::expect_eq(updated.troops(), 2500);
  std::println(std::cout, "  ✓ mutate_power auto-save persisted changes");

  test::expect_throws<EntityNotFoundError>([&]() { em.peek_power(999); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { em.mutate_power(999, [](Power&) {}); });
  std::println(std::cout,
               "  ✓ peek_power and mutate_power throw EntityNotFoundError for "
               "missing power");
}

void test_entity_manager_create_ship() {
  TestContext ctx;
  ctx.with_races();
  EntityManager& em = ctx.em;

  std::println(std::cout, "Test: EntityManager create_ship");

  shipnum_t new_ship_num;
  {
    auto new_ship_handle = TestShipBuilder(em, ShipType::OTYPE_PROBE)
                               .owned_by(4)
                               .named("Discovery")
                               .with_fuel(100.0)
                               .build_handle();
    test::expect_ne(new_ship_handle.get(), nullptr);
    new_ship_num = new_ship_handle->number();
    test::expect_gt(new_ship_num, 0);
    test::expect_eq(new_ship_handle->name(), "Discovery");
    test::expect_eq(new_ship_handle->fuel(), 100.0);
  }

  const auto* peek = em.peek_ship(new_ship_num);
  test::expect_ne(peek, nullptr);
  test::expect_eq(peek->name(), "Discovery");
  test::expect_eq(peek->owner(), 4);
  test::expect_eq(peek->fuel(), 100.0);

  // Test create_ship from template
  []<typename EM = EntityManager> {
    static_assert(!requires(EM& e) { e.create_ship(ShipType::STYPE_CARGO); });
    static_assert(!requires(EM& e) {
      e.create_ship(ShipType::STYPE_CARGO, player_t{2});
    });
  }();
  test::expect_throws<std::invalid_argument>([&] {
    (void)em.create_ship(ShipType::STYPE_CARGO,
                         Recipient{player_t{0}, governor_t{1}});
  });
  test::expect_throws<std::invalid_argument>([&] {
    (void)em.create_ship(ShipType::STYPE_CARGO,
                         Recipient{player_t{2}, governor_t{0}});
  });
  shipnum_t cargo_num;
  {
    auto cargo_handle = em.create_ship(ShipType::STYPE_CARGO,
                                       Recipient{player_t{2}, governor_t{3}});
    test::expect_ne(cargo_handle.get(), nullptr);
    cargo_num = cargo_handle->number();
    test::expect_gt(cargo_num, new_ship_num);
    test::expect_eq(cargo_handle->owner(), 2);
    test::expect_eq(cargo_handle->governor(), governor_t{3});
    test::expect_eq(cargo_handle->name(), "Cargo Ship");
    test::expect_eq(cargo_handle->max_resource(), 1000);
    test::expect_true(cargo_handle->alive());
  }

  em.clear_cache();
  const auto* peek_cargo = em.peek_ship(cargo_num);
  test::expect_ne(peek_cargo, nullptr);
  test::expect_eq(peek_cargo->owner(), 2);
  test::expect_eq(peek_cargo->governor(), governor_t{3});
  test::expect_eq(peek_cargo->type(), ShipType::STYPE_CARGO);
  test::expect_eq(peek_cargo->max_resource(), 1000);

  // Test create_ship from std::unique_ptr<Ship>
  shipnum_t battle_num;
  {
    auto ship_ptr = ShipFactory::create_from_template(
        ShipType::STYPE_BATTLE, Recipient{player_t{3}, Race::leader_id});
    auto battle_handle = em.create_ship(std::move(ship_ptr));
    test::expect_ne(battle_handle.get(), nullptr);
    battle_num = battle_handle->number();
    test::expect_gt(battle_num, cargo_num);
    test::expect_eq(battle_handle->owner(), 3);
    test::expect_eq(battle_handle->type(), ShipType::STYPE_BATTLE);
  }

  const auto* peek_battle = em.peek_ship(battle_num);
  test::expect_ne(peek_battle, nullptr);
  test::expect_eq(peek_battle->owner(), 3);
  test::expect_eq(peek_battle->type(), ShipType::STYPE_BATTLE);

  // Test create_ship with nullptr throws
  test::expect_throws<std::invalid_argument>(
      [&]() { em.create_ship(std::unique_ptr<Ship>{nullptr}); });

  // Explicit-ID create_ship rejects an already-cached ship without
  // invalidating existing pointers or overwriting the database row.
  {
    auto dup = ShipFactory::create_from_template(
        ShipType::STYPE_POD, Recipient{player_t{2}, Race::leader_id});
    test::expect_true(dup->set_number(battle_num));
    dup->set_name("Duplicate");
    test::expect_throws<std::logic_error>(
        [&]() { (void)em.create_ship(std::move(dup)); });
    test::expect_eq(em.peek_ship(battle_num), peek_battle);
    test::expect_eq(peek_battle->type(), ShipType::STYPE_BATTLE);
    JsonStore store(ctx.db);
    ShipRepository ships(store);
    const auto persisted = ships.find_ship(battle_num);
    test::expect_true(persisted != nullptr);
    test::expect_eq(persisted->type(), ShipType::STYPE_BATTLE);
  }

  std::println(std::cout,
               "  ✓ create_ship allocated ID and persisted successfully");
}

void test_entity_manager_with_scoped_peeks() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  std::println(std::cout, "Test: EntityManager with_* scoped peek helpers");

  // 1. with_race
  Race race =
      make_test_race({.player = 2, .name = "MonadicEmpire", .morale = 42});
  RaceRepository races(store);
  races.save(race);

  auto race_name = em.with_race(2, [](const Race& r) { return r.name(); });
  test::expect_eq(race_name, "MonadicEmpire");

  const auto morale = em.with_race(2, [](const Race& r) { return r.morale(); });
  test::expect_eq(morale, 42);

  // 2. with_star
  StarRepository stars(store);
  stars.save(Star{1, "AlphaCentauri"});

  auto star_name = em.with_star(1, [](const Star& s) { return s.get_name(); });
  test::expect_eq(star_name, "AlphaCentauri");

  // 3. with_planet
  Planet p{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5}};
  p.admin_override_demographics({.popn = 5000});
  PlanetRepository planets(store);
  planets.save(p);

  auto popn = em.with_planet(1, 1, [](const Planet& pl) { return pl.popn(); });
  test::expect_eq(popn, 5000);

  // 4. with_ship
  auto ship = TestShipBuilder(ShipType::STYPE_EXPLORER)
                  .numbered(77)
                  .owned_by(2)
                  .named("Voyager")
                  .with_max_fuel(500.0)
                  .with_fuel(300.0)
                  .build_in_memory();
  ShipRepository ship_repo(store);
  ship_repo.save(*ship);

  auto ship_fuel = em.with_ship(77, [](const Ship& s) { return s.fuel(); });
  test::expect_eq(ship_fuel, 300.0);

  // 5. with_sectormap
  SectorMap smap(p);
  smap.get(Coordinates{2, 3}).set_owner(player_t{2});
  SectorRepository sectors(db);
  sectors.save_map(smap);

  auto sect_owner = em.with_sectormap(1, 1, [](const SectorMap& map) {
    return map.get(Coordinates{2, 3}).get_owner();
  });
  test::expect_eq(sect_owner, player_t{2});

  // 6. with_universe
  Universe u{};
  u.set_AP(2, 10);
  UniverseRepository u_repo(store);
  u_repo.save(u);

  auto univ_ap =
      em.with_universe([](const Universe& univ) { return univ.get_AP(2); });
  test::expect_eq(univ_ap, 10);

  // 7. with_server_state
  ServerState state{};
  state.welcome_message = "Welcome to GB!";
  ServerStateRepository state_repo(store);
  state_repo.save(state);

  auto msg = em.with_server_state(
      [](const ServerState& st) { return st.welcome_message; });
  test::expect_eq(msg, "Welcome to GB!");

  // 8. with_ship_exam (pure read-only default synthesis, zero DB writes)
  const auto before_exam = db.total_changes();
  auto exam_name = em.with_ship_exam(
      ShipType::OTYPE_PROBE, [](const ShipExam& ex) { return ex.name; });
  test::expect_eq(exam_name, "Space Probe");
  test::expect_eq(db.total_changes(), before_exam);

  // 9. with_planet_and_sectors
  bool paired_check = em.with_planet_and_sectors(
      1, 1, [](const Planet& pl, const SectorMap& map) {
        return pl.popn() == 5000 &&
               map.get(Coordinates{2, 3}).get_owner() == player_t{2};
      });
  test::expect_true(paired_check);

  std::println(std::cout, "  ✓ All with_* scoped peek helpers passed");
}

void test_entity_manager_mutate_planet_and_sectors() {
  TestContext ctx;
  ctx.with_races();

  std::println(std::cout, "Test: EntityManager mutate_planet_and_sectors");

  ctx.em.mutate_planet_and_sectors(1, 1, [](Planet& pl, SectorMap& map) {
    pl.admin_override_demographics({.popn = 2500});
    map.get(Coordinates{1, 1}).set_owner(player_t{2});
  });

  // Verify persistence beyond cache
  ctx.em.clear_cache();

  test::expect_eq(ctx.em.peek_planet(1, 1)->popn(), 2500);
  test::expect_eq(
      ctx.em.peek_sectormap(1, 1)->get(Coordinates{1, 1}).get_owner(),
      player_t{2});

  // Verify throws on non-existent planet or sectors
  test::expect_throws<EntityNotFoundError>([&]() {
    ctx.em.mutate_planet_and_sectors(999, 999, [](Planet&, SectorMap&) {});
  });
  test::expect_throws<EntityNotFoundError>([&]() {
    ctx.em.with_planet_and_sectors(
        999, 999, [](const Planet&, const SectorMap&) { return 0; });
  });

  std::println(
      std::cout,
      "  ✓ mutate_planet_and_sectors atomic coordination and auto-save passed");
}

void test_deletion_barrier() {
  TestContext ctx;
  ctx.with_galaxy();
  EntityManager& em = ctx.em;
  em.create_race(make_test_race({.player = 2}));

  std::println(std::cout, "Test: EntityManager DeletionBarrier");

  // 1. Mandatory barrier checks
  test::expect_false(em.is_deletion_barrier_active());
  test::expect_throws<DeletionBarrierRequiredError>(
      [&]() { em.delete_ship(1); });
  test::expect_throws<DeletionBarrierRequiredError>(
      [&]() { em.delete_commod(1); });
  std::println(std::cout, "  ✓ delete_ship() and delete_commod() throw "
                          "DeletionBarrierRequiredError "
                          "when inactive");

  // 2. Anti-recursion / non-nesting
  {
    auto barrier = em.create_deletion_barrier();
    test::expect_true(em.is_deletion_barrier_active());
    test::expect_throws<std::logic_error>(
        [&]() { auto nested = em.create_deletion_barrier(); });
    std::println(std::cout,
                 "  ✓ creating nested DeletionBarrier throws std::logic_error");
  }
  test::expect_false(em.is_deletion_barrier_active());

  // 3. Deferred ship deletion and pointer stability
  shipnum_t ship_id = TestShipBuilder(em, ShipType::STYPE_SHUTTLE)
                          .owned_by(2)
                          .with_fuel(50.0)
                          .build();
  {
    auto barrier = em.create_deletion_barrier();
    const auto* peek1 = em.peek_ship(ship_id);
    test::expect_ne(peek1, nullptr);
    test::expect_eq(peek1->fuel(), 50.0);

    em.delete_ship(ship_id);

    // Still accessible and pointer is stable during barrier
    const auto* peek2 = em.peek_ship(ship_id);
    test::expect_eq(peek1, peek2);
  }
  // Evicted from cache and database after barrier exits
  test::expect_throws<EntityNotFoundError>([&]() { em.peek_ship(ship_id); });
  std::println(
      std::cout,
      "  ✓ deferred ship deletion preserves cache and pointer stability until "
      "barrier exit");

  // 4. Deferred commodity deletion
  commodnum_t commod_id{0};
  {
    auto new_commod =
        em.create_commod(2, 1, CommodType::RESOURCE, 123, PlanetTarget{1, 1});
    commod_id = new_commod->id();
  }
  {
    auto barrier = em.create_deletion_barrier();
    const auto* peek1 = em.peek_commod(commod_id);
    test::expect_ne(peek1, nullptr);
    test::expect_eq(peek1->amount(), 123);

    em.delete_commod(commod_id);

    const auto* peek2 = em.peek_commod(commod_id);
    test::expect_eq(peek1, peek2);
  }
  test::expect_throws<EntityNotFoundError>(
      [&]() { em.peek_commod(commod_id); });
  std::println(
      std::cout,
      "  ✓ deferred commod deletion preserves cache until barrier exit");

  // 5. Active handle at drain time throws EntityInUseError
  shipnum_t handle_ship_id;
  {
    auto new_ship = em.create_ship(ShipType::STYPE_SHUTTLE,
                                   Recipient{player_t{2}, Race::leader_id});
    handle_ship_id = new_ship->number();
  }
  em.mutate_ship(handle_ship_id, [&](Ship&) {
    // Inside mutate_ship callback, an EntityHandle is active on the stack
    test::expect_throws<EntityInUseError>([&]() {
      auto barrier = em.create_deletion_barrier();
      em.delete_ship(handle_ship_id);
      // Scope exit triggers ~DeletionBarrier -> refcount > 0 throws
      // EntityInUseError
    });
  });
  std::println(std::cout, "  ✓ DeletionBarrier drain throws EntityInUseError "
                          "if active handles exist");

  // 6. Safe inline deletion during ShipList iteration
  shipnum_t s1, s2, s3;
  {
    auto ship1 = em.create_ship(ShipType::STYPE_SHUTTLE,
                                Recipient{player_t{2}, Race::leader_id});
    s1 = ship1->number();

    auto ship2 = em.create_ship(ShipType::STYPE_SHUTTLE,
                                Recipient{player_t{2}, Race::leader_id});
    s2 = ship2->number();

    auto ship3 = em.create_ship(ShipType::STYPE_SHUTTLE,
                                Recipient{player_t{2}, Race::leader_id});
    s3 = ship3->number();
  }
  {
    auto barrier = em.create_deletion_barrier();
    for (const Ship& s : ShipList::readonly(em, ShipList::IterationType::All)) {
      if (s.number() == s2) {
        em.delete_ship(s.number());
      }
    }
  }
  test::expect_ne(em.peek_ship(s1), nullptr);
  test::expect_throws<EntityNotFoundError>([&]() { em.peek_ship(s2); });
  test::expect_ne(em.peek_ship(s3), nullptr);
  std::println(std::cout, "  ✓ inline deletion during ShipList iteration "
                          "successfully cleans up ships");

  // 7. flush_all throws EntityInUseError when a pending ship or commodity
  // deletion still has a live handle, without freeing it underneath the handle.
  const shipnum_t held_ship =
      TestShipBuilder(em, ShipType::STYPE_SHUTTLE).owned_by(2).build();
  const shipnum_t idle_ship =
      TestShipBuilder(em, ShipType::STYPE_SHUTTLE).owned_by(2).build();
  commodnum_t held_commod{0};
  {
    auto created =
        em.create_commod(2, 1, CommodType::RESOURCE, 50, PlanetTarget{1, 1});
    held_commod = created->id();
  }
  em.mutate_ship(held_ship, [&](Ship& ship_ref) {
    test::expect_throws<EntityInUseError>([&]() {
      auto barrier = em.create_deletion_barrier();
      em.delete_ship(idle_ship);
      em.delete_ship(held_ship);
      em.flush_all();
    });
    // Neither ship was evicted or deleted underneath the active handle.
    test::expect_eq(ship_ref.number(), held_ship);
    test::expect_eq(em.peek_ship(idle_ship)->number(), idle_ship);
    test::expect_eq(em.peek_ship(held_ship)->number(), held_ship);
  });
  em.mutate_commod(held_commod, [&](Commod& commod_ref) {
    test::expect_throws<EntityInUseError>([&]() {
      auto barrier = em.create_deletion_barrier();
      em.delete_commod(held_commod);
      em.flush_all();
    });
    test::expect_eq(commod_ref.id(), held_commod);
    test::expect_eq(em.peek_commod(held_commod)->amount(), 50);
  });
  // drain_pending_deletions also checks all handles before deleting any entry.
  em.mutate_ship(held_ship, [&](Ship&) {
    test::expect_throws<EntityInUseError>([&]() {
      auto txn = em.begin_transaction();
      auto barrier = em.create_deletion_barrier();
      em.delete_ship(idle_ship);
      em.delete_ship(held_ship);
    });
  });
  test::expect_eq(em.peek_ship(idle_ship)->number(), idle_ship);
  test::expect_eq(em.peek_ship(held_ship)->number(), held_ship);
  std::println(std::cout,
               "  ✓ flush_all and drain reject pending deletions with active "
               "handles without partial eviction");
}

void test_entity_handle_exception_safety_and_preconditions() {
  // 1. Null and moved-from handles reject dereference and stay non-dirty.
  int save_calls = 0;
  int release_calls = 0;
  int value = 7;
  auto make_handle = [&]() {
    return EntityHandle<int>(
        nullptr, &value, [&](int&) { ++save_calls; },
        [&]() { ++release_calls; });
  };

  {
    EntityHandle<int> null_handle(
        nullptr, nullptr, [&](int&) { ++save_calls; },
        [&]() { ++release_calls; }, /*initial_dirty=*/true);
    const EntityHandle<int>& const_null = null_handle;
    test::expect_false(static_cast<bool>(null_handle));
    test::expect_eq(null_handle.get(), nullptr);
    test::expect_eq(const_null.get(), nullptr);
    null_handle.save();
    test::expect_throws<std::logic_error>([&]() { (void)*null_handle; });
    test::expect_throws<std::logic_error>([&]() { (void)*const_null; });
    test::expect_throws<std::logic_error>(
        [&]() { (void)null_handle.operator->(); });
    test::expect_throws<std::logic_error>(
        [&]() { (void)const_null.operator->(); });
    test::expect_throws<std::logic_error>([&]() { (void)null_handle.read(); });
  }
  test::expect_eq(save_calls, 0);
  test::expect_eq(release_calls, 0);

  // 2. Const access and read() do not dirty the handle; moved-from throws.
  {
    auto original = make_handle();
    const auto& const_orig = original;
    test::expect_eq(*const_orig, 7);
    test::expect_eq(const_orig.operator->(), &value);
    test::expect_eq(const_orig.get(), &value);
    test::expect_eq(original.read(), 7);
    auto moved = std::move(original);
    // NOLINTBEGIN(bugprone-use-after-move) -- testing moved-from contract
    test::expect_false(static_cast<bool>(original));
    test::expect_throws<std::logic_error>([&]() { (void)*original; });
    // NOLINTEND(bugprone-use-after-move)
    test::expect_eq(moved.read(), 7);
  }
  test::expect_eq(save_calls, 0);
  test::expect_eq(release_calls, 1);

  // 3. Throwing release propagates on normal exit; throwing save still runs
  // release and propagates its exception (a double-fault terminates).
  test::expect_throws<std::runtime_error>([&]() {
    EntityHandle<int> throwing_release(
        nullptr, &value, [&](int&) { ++save_calls; },
        [&]() {
          ++release_calls;
          throw std::runtime_error("release boom");
        });
    *throwing_release = 8;
  });
  test::expect_eq(save_calls, 1);
  test::expect_eq(release_calls, 2);

  test::expect_throws<std::invalid_argument>([&]() {
    EntityHandle<int> save_throws(
        nullptr, &value,
        [&](int&) { throw std::invalid_argument("save boom"); },
        [&]() { ++release_calls; });
    *save_throws = 9;
  });
  test::expect_eq(release_calls, 3);

  // 4. Handles created during outer stack unwinding still save on normal local
  // exit, and skip saving (while still releasing) if a new exception fires.
  int nested_saves = 0;
  int nested_releases = 0;
  struct UnwindRunner {
    std::function<void()> on_destroy;
    ~UnwindRunner() noexcept(false) {
      on_destroy();
    }
  };
  try {
    UnwindRunner runner{[&]() {
      {
        EntityHandle<int> nested_ok(
            nullptr, &value, [&](int&) { ++nested_saves; },
            [&]() { ++nested_releases; });
        *nested_ok = 10;
      }
      try {
        EntityHandle<int> nested_fail(
            nullptr, &value, [&](int&) { ++nested_saves; },
            [&]() { ++nested_releases; });
        *nested_fail = 11;
        throw std::domain_error("inner unwind");
      } catch (const std::domain_error&) {
      }
    }};
    throw std::runtime_error("outer unwind");
  } catch (const std::runtime_error&) {
  }
  test::expect_eq(nested_saves, 1);
  test::expect_eq(nested_releases, 2);

  // 5. Throwing delete_ship during EntityHandle::~EntityHandle propagates
  // SqliteError and rolls back the enclosing Transaction instead of aborting.
  TestContext ctx;
  ctx.with_galaxy();
  ctx.with_races();
  const shipnum_t doomed = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                               .owned_by(player_t{2})
                               .build();
  ctx.em.mutate_race(player_t{2}, [](Race& r) { r.set_tech(42.0); });
  // Point player 3's gov_ship FK at player 2's ship so destroy_ship does not
  // scrub it and SQLite rejects delete_ship with a foreign-key SqliteError.
  ctx.em.mutate_race(player_t{3}, [&](Race& r) { r.set_gov_ship(doomed); });
  test::expect_throws<SqliteError>([&]() {
    auto txn = ctx.em.begin_transaction();
    ctx.em.mutate_race(player_t{2}, [](Race& r) { r.set_tech(99.0); });
    ctx.em.mutate_ship(doomed, [&](Ship& s) { ctx.em.destroy_ship(s); });
  });
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_race(player_t{2})->tech(), 42.0);
  test::expect_true(ctx.em.peek_ship(doomed)->alive());

  // 6. mutate_as does not dirty a ship whose subclass does not match.
  ctx.em.begin_mutation_tracking();
  test::expect_false(
      ctx.em.mutate_as<FactoryShip>(doomed, [](FactoryShip&) {}));
  test::expect_true(ctx.em.take_dirty_entities().ships.empty());
  ctx.em.stop_mutation_tracking();

  std::println(std::cout, "  ✓ EntityHandle exception safety, unwinding, and "
                          "preconditions passed");
}

void test_entity_manager_count_non_asteroid_planets() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);
  StarRepository stars(store);
  stars.save(Star{1, "Star1"});
  stars.save(Star{2, "Star2"});
  PlanetRepository planets(store);

  std::println(std::cout, "Test: EntityManager count_non_asteroid_planets");

  test::expect_eq(em.count_non_asteroid_planets(), 0);

  Planet earth{PlanetId{1, 1}, PlanetType::EARTH};
  planets.save(earth);

  test::expect_eq(em.count_non_asteroid_planets(), 1);

  Planet asteroid{PlanetId{1, 2}, PlanetType::ASTEROID};
  planets.save(asteroid);

  // Asteroid must not increment the non-asteroid count
  test::expect_eq(em.count_non_asteroid_planets(), 1);

  Planet gas_giant{PlanetId{2, 1}, PlanetType::GASGIANT};
  planets.save(gas_giant);

  test::expect_eq(em.count_non_asteroid_planets(), 2);
  std::println(std::cout,
               "  ✓ count_non_asteroid_planets correctly excludes asteroids");
}

void test_entity_manager_create_race() {
  TestContext ctx;
  ctx.with_races();

  std::println(std::cout, "Test: EntityManager create_race auto-seeding");

  // Verify archetype races (players 1..4) auto-seeded blocks & powers
  for (player_t pid : {player_t{1}, player_t{2}, player_t{3}, player_t{4}}) {
    const auto* r = ctx.em.peek_race(pid);
    test::expect_ne(r, nullptr);
    const auto* b = ctx.em.peek_block(pid);
    test::expect_ne(b, nullptr);
    test::expect_eq(b->Playernum(), pid);
    test::expect_eq(b->name(), r->name());
    const auto* p = ctx.em.peek_power(pid);
    test::expect_ne(p, nullptr);
    test::expect_eq(p->id(), pid);
  }

  // Create an additional race (Player 5)
  Race race = make_test_race({.player = 0, .name = "Martians"});

  player_t p5{0};
  {
    auto race_handle = ctx.em.create_race(race);
    p5 = race_handle->player_id();
    test::expect_eq(p5, 5);

    const auto* created_race = ctx.em.peek_race(p5);
    test::expect_ne(created_race, nullptr);
    test::expect_eq(created_race->name(), "Martians");
    test::expect_eq(created_race->player_id(), p5);

    // Auto-seeded block and power checks in cache
    const auto* created_block = ctx.em.peek_block(p5);
    test::expect_ne(created_block, nullptr);
    test::expect_eq(created_block->Playernum(), p5);
    test::expect_eq(created_block->name(), "Martians");

    const auto* created_power = ctx.em.peek_power(p5);
    test::expect_ne(created_power, nullptr);
    test::expect_eq(created_power->id(), p5);

    // Re-seeding over an already-cached Race/Block/Power preserves live
    // EntityHandle<Race> pointer stability without heap-use-after-free
    Race r5_cached = make_test_race({.player = p5, .name = "MartiansCached"});
    (void)ctx.em.create_race(r5_cached);
    test::expect_eq(race_handle->name(), "MartiansCached");
    test::expect_eq(ctx.em.peek_block(p5)->name(), "MartiansCached");
  }

  // Persistence check across cache flush/clear and DB-only re-seeding
  ctx.em.clear_cache();

  const auto* persisted_race = ctx.em.peek_race(p5);
  test::expect_ne(persisted_race, nullptr);
  test::expect_eq(persisted_race->name(), "MartiansCached");

  const auto* persisted_block = ctx.em.peek_block(p5);
  test::expect_ne(persisted_block, nullptr);
  test::expect_eq(persisted_block->Playernum(), p5);
  test::expect_eq(persisted_block->name(), "MartiansCached");

  const auto* persisted_power = ctx.em.peek_power(p5);
  test::expect_ne(persisted_power, nullptr);
  test::expect_eq(persisted_power->id(), p5);

  ctx.em.clear_cache();
  Race r5_db = make_test_race({.player = p5, .name = "MartiansDb"});
  (void)ctx.em.create_race(r5_db);
  test::expect_eq(ctx.em.peek_block(p5)->name(), "MartiansDb");

  std::println(
      std::cout,
      "  ✓ create_race correctly creates and auto-seeds block and power");
}

void test_entity_manager_mutation_tracking() {
  std::println(std::cout,
               "Test: EntityManager mutation tracking and DirtyEntitySet");

  TestContext ctx;
  ctx.with_galaxy();
  EntityManager& em = ctx.em;
  em.create_race(make_test_race({.player = 2}));

  // 1. Initial state
  test::expect_false(em.is_tracking_mutations());
  em.begin_mutation_tracking();
  test::expect_true(em.is_tracking_mutations());

  // 2. Track mutations on various entities
  // Star
  em.mutate_star(1, [](Star& s) { s.set_name("Sol Prime"); });
  // Planet
  em.mutate_planet(
      1, 1, [](Planet& p) { p.admin_override_demographics({.popn = 12345}); });
  // SectorMap with dirty changes
  em.mutate_sectormap(1, 1, [](SectorMap& sm) {
    sm.get(Coordinates{0, 0}).set_popn_exact(999);
    sm.get(Coordinates{1, 0}).set_popn_exact(888);
  });
  // SectorMap with NO dirty changes (should not add to dirty sectors)
  em.mutate_sectormap(1, 1, [](SectorMap& /*sm*/) {
    // No modifications
  });
  // Race
  em.mutate_race(2, [](Race& r) { r.adjust_morale(10); });
  // Block
  em.mutate_block(2, [](Block& b) { b.set_name("Modified Block"); });
  // Universe
  em.mutate_universe([](Universe& u) { u.set_AP(2, 75); });
  // ServerState
  em.mutate_server_state([](ServerState& ss) { ss.segments = 15; });

  // Create & mutate ship
  shipnum_t ship_id = 0;
  {
    auto sh = em.create_ship(ShipType::STYPE_SHUTTLE,
                             Recipient{player_t{2}, Race::leader_id});
    ship_id = sh->number();
  }
  em.mutate_ship(ship_id, [](Ship& s) { s.set_name("MutatedShip1"); });

  // Create & mutate commod
  commodnum_t commod_id{0};
  {
    auto ch =
        em.create_commod(2, 1, CommodType::RESOURCE, 100, PlanetTarget{1, 1});
    commod_id = ch->id();
  }
  em.mutate_commod(commod_id, [](Commod& c) {
    c.place_bid(MarketBid{2, 1, 200, PlanetTarget{1, 1}});
  });

  // Create race
  player_t new_player{0};
  {
    Race new_r = make_test_race({.player = 0, .name = "MutTrackers"});
    auto rh = em.create_race(new_r);
    new_player = rh->player_id();
  }

  // Inspect dirty entity set
  DirtyEntitySet dirty = em.take_dirty_entities();
  test::expect_true(dirty.stars.contains(1));
  test::expect_true(dirty.planets.contains({1, 1}));
  test::expect_true(dirty.sectors.contains({1, 1}));
  test::expect_eq(dirty.sectors[{1, 1}].size(), 2);
  test::expect_true(dirty.sectors[{1, 1}].contains(Coordinates{0, 0}));
  test::expect_true(dirty.sectors[{1, 1}].contains(Coordinates{1, 0}));
  test::expect_true(dirty.races.contains(2));
  test::expect_true(dirty.races.contains(new_player));
  test::expect_true(dirty.blocks.contains(2));
  test::expect_true(dirty.ships.contains(ship_id));
  test::expect_true(dirty.commods.contains(commod_id));
  test::expect_true(dirty.universe_dirty);
  test::expect_true(dirty.server_state_dirty);

  // After take_dirty_entities(), EntityManager's dirty set is empty
  DirtyEntitySet empty_set = em.take_dirty_entities();
  test::expect_true(empty_set.stars.empty());
  test::expect_false(empty_set.universe_dirty);
  test::expect_false(empty_set.server_state_dirty);

  // 3. Test ship and commod deletion superseding mutation
  em.mutate_ship(ship_id, [](Ship& s) { s.set_name("MutatedShip2"); });
  em.mutate_commod(commod_id, [](Commod& c) {
    c.place_bid(MarketBid{2, 1, 300, PlanetTarget{1, 1}});
  });
  // Verify they are in dirty set
  DirtyEntitySet pre_del = em.take_dirty_entities();
  test::expect_true(pre_del.ships.contains(ship_id));
  test::expect_true(pre_del.commods.contains(commod_id));

  // Now delete them under DeletionBarrier (evict ship_id first to exercise
  // uncached snapshot capture, duplicate delete_ship, and missing ship ID).
  em.mutate_ship(ship_id, [](Ship& s) {
    s.set_name("MutatedShip3");
    s.enter_planet_orbit(PlanetId{1, 1});
  });
  em.mutate_commod(commod_id, [](Commod& c) {
    c.place_bid(MarketBid{2, 1, 400, PlanetTarget{1, 1}});
  });
  em.clear_cache();
  {
    auto barrier = em.create_deletion_barrier();
    em.delete_ship(ship_id);
    em.delete_ship(ship_id);
    em.delete_ship(shipnum_t{9999});
    em.delete_commod(commod_id);
  }
  // After barrier drain, deleted_ships / deleted_commods are populated and
  // ships / commods are cleared
  DirtyEntitySet post_del = em.take_dirty_entities();
  test::expect_false(post_del.ships.contains(ship_id));
  test::expect_true(post_del.deleted_ships.contains(ship_id));
  test::expect_eq(post_del.deleted_ships.at(ship_id),
                  (ShipContactSnapshot{.owner = 2,
                                       .level = ScopeLevel::LEVEL_PLAN,
                                       .snum = 1,
                                       .pnum = 1,
                                       .type = ShipType::STYPE_SHUTTLE,
                                       .landed = false}));
  test::expect_false(post_del.deleted_ships.contains(shipnum_t{9999}));
  test::expect_false(post_del.commods.contains(commod_id));
  test::expect_true(post_del.deleted_commods.contains(commod_id));

  // Test release_ship deletion when not in barrier (e.g. destroy_ship on an
  // alive ship)
  shipnum_t ship2_id = 0;
  {
    auto sh2 = em.create_ship(ShipType::STYPE_SHUTTLE,
                              Recipient{player_t{2}, Race::leader_id});
    ship2_id = sh2->number();
  }
  // Mutate ship2
  em.mutate_ship(ship2_id, [](Ship& s) { s.set_name("Ship2"); });
  // destroy_ship without DeletionBarrier triggers immediate deletion via
  // release_ship
  em.mutate_ship(ship2_id, [&](Ship& s) { em.destroy_ship(s); });
  DirtyEntitySet post_kill = em.take_dirty_entities();
  test::expect_false(post_kill.ships.contains(ship2_id));
  test::expect_true(post_kill.deleted_ships.contains(ship2_id));
  test::expect_eq(post_kill.deleted_ships.at(ship2_id).owner, player_t{2});

  // 4. Test clear_dirty_entities()
  em.mutate_star(1, [](Star& s) { s.set_name("Sol Clear"); });
  em.clear_dirty_entities();
  test::expect_true(em.take_dirty_entities().stars.empty());

  // 5. Test stop_mutation_tracking()
  em.stop_mutation_tracking();
  test::expect_false(em.is_tracking_mutations());
  em.mutate_star(1, [](Star& s) { s.set_name("Sol Stopped"); });
  test::expect_true(em.take_dirty_entities().stars.empty());

  // 6. Test DeferredWriteScope skips mutation tracking
  em.begin_mutation_tracking();
  {
    auto scope = em.create_deferred_write_scope();
    em.mutate_star(1, [](Star& s) { s.set_name("Sol Deferred"); });
    em.mutate_planet(1, 1, [](Planet& p) {
      p.admin_override_demographics({.popn = 55555});
    });
    scope.commit();
  }
  // While deferred write scope was active, save_fn was not called, so dirty
  // entities remained empty
  DirtyEntitySet scope_dirty = em.take_dirty_entities();
  test::expect_true(scope_dirty.stars.empty());
  test::expect_true(scope_dirty.planets.empty());

  std::println(
      std::cout,
      "  ✓ EntityManager mutation tracking and DirtyEntitySet verified");
}

void test_entity_manager_read_only_scope() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore raw_store(db);
  em.create_race(make_test_race({.player = 2, .name = "GuestRace"}));
  StarRepository(raw_store).save(Star{1, "Sol"});
  const shipnum_t sid = em.create_ship(ShipType::OTYPE_PROBE,
                                       Recipient{player_t{2}, Race::leader_id})
                            ->number();
  auto probe_copy = TestShipBuilder(ShipType::OTYPE_PROBE)
                        .numbered(sid)
                        .owned_by(2)
                        .build_in_memory();
  const auto before = db.total_changes();
  {
    auto guard = em.create_read_only_scope();
    test::expect_true(em.is_read_only());
    test::expect_eq(em.peek_star(1)->get_name(), "Sol");
    bool lambda_ran = false;
    test::expect_throws<ReadOnlyError>(
        [&] { em.mutate_star(1, [&](Star&) { lambda_ran = true; }); });
    test::expect_false(lambda_ran);
    test::expect_throws<ReadOnlyError>([&] {
      em.create_ship(ShipType::OTYPE_PROBE,
                     Recipient{player_t{2}, Race::leader_id});
    });
    test::expect_throws<ReadOnlyError>([&] { em.delete_ship(sid); });
    test::expect_throws<ReadOnlyError>([&] { em.destroy_ship(*probe_copy); });
    test::expect_true(probe_copy->alive());
    test::expect_throws<ReadOnlyError>(
        [&] { em.post_news(NewsType::ANNOUNCE, "blocked"); });
    test::expect_throws<ReadOnlyError>(
        [&] { em.post_telegram(2, 1, "blocked"); });
    test::expect_throws<ReadOnlyError>(
        [&] { raw_store.store("tbl_star", 1, R"({"name":"Bypass"})"); });
    test::expect_eq(db.total_changes(), before);
  }
  // Nested and move-constructed ReadOnlyScope preserve depth counting
  {
    auto outer = em.create_read_only_scope();
    auto moved_outer = std::move(outer);
    {
      auto inner = em.create_read_only_scope();
      test::expect_true(em.is_read_only());
    }
    test::expect_true(em.is_read_only());
    (void)moved_outer;
  }
  test::expect_false(em.is_read_only());

  // DAL-initiated ReadOnlyScope synchronizes with EntityManager::is_read_only()
  {
    auto dal_guard = db.create_read_only_scope();
    test::expect_true(em.is_read_only());
    test::expect_throws<ReadOnlyError>(
        [&] { em.mutate_star(1, [](Star&) {}); });
  }
  test::expect_false(em.is_read_only());
  em.mutate_star(1, [](Star& s) { s.set_name("WritableAgain"); });
  test::expect_eq(em.peek_star(1)->get_name(), "WritableAgain");
}

void test_entity_manager_create_and_seed_gateways() {
  std::println(std::cout,
               "Test: EntityManager create_star, create_planet, seed_universe, "
               "and seed_ship_exams");
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  em.begin_mutation_tracking();

  test::expect_eq(em.next_available_star_id(), starnum_t{1});
  Star sol{em.next_available_star_id(), "Sol"};
  sol.set_planet_name(planetnum_t{1}, "Earth");
  {
    auto star_handle = em.create_star(sol);
    test::expect_eq(star_handle->star_id(), starnum_t{1});
  }
  test::expect_eq(em.next_available_star_id(), starnum_t{2});
  test::expect_eq(em.peek_star(1)->get_name(), "Sol");

  // Mismatched SectorMap fails fast
  Planet bad_planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, 2}};
  Planet other_planet{PlanetId{1, 2}, PlanetType::MARS, Coordinates{2, 2}};
  SectorMap wrong_smap(other_planet);
  test::expect_throws<std::invalid_argument>(
      [&] { em.create_planet(std::move(bad_planet), std::move(wrong_smap)); });

  // Empty name preserves existing Star::pnames slot
  Planet earth{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, 2}};
  SectorMap earth_smap(earth);
  earth_smap.get(Coordinates{0, 0}).set_coords({0, 0});
  {
    auto p_handle = em.create_planet(std::move(earth), std::move(earth_smap));
    test::expect_eq(p_handle->planet_order(), planetnum_t{1});
  }
  test::expect_eq(em.peek_star(1)->get_planet_name(planetnum_t{1}), "Earth");
  test::expect_eq(em.peek_sectormap(1, 1)->dimensions(), Coordinates{2, 2});

  // Empty name auto-fills unset slot; explicit name overrides
  Planet mars{PlanetId{1, 2}, PlanetType::MARS, Coordinates{2, 2}};
  SectorMap mars_smap(mars);
  mars_smap.get(Coordinates{0, 0}).set_coords({0, 0});
  em.create_planet(std::move(mars), std::move(mars_smap));
  test::expect_eq(em.peek_star(1)->get_planet_name(planetnum_t{2}), "Planet-2");

  Planet venus{PlanetId{1, 3}, PlanetType::DESERT, Coordinates{2, 2}};
  SectorMap venus_smap(venus);
  venus_smap.get(Coordinates{0, 0}).set_coords({0, 0});
  em.create_planet(std::move(venus), std::move(venus_smap), "Venus");
  test::expect_eq(em.peek_star(1)->get_planet_name(planetnum_t{3}), "Venus");

  // seed_universe persists, populates/updates cache, and marks universe dirty
  Universe univ;
  univ.set_AP(player_t{2}, ap_t{42});
  em.seed_universe(univ);
  test::expect_eq(em.peek_universe()->get_AP(player_t{2}), ap_t{42});
  Universe univ2;
  univ2.set_AP(player_t{2}, ap_t{99});
  em.seed_universe(univ2);
  test::expect_eq(em.peek_universe()->get_AP(player_t{2}), ap_t{99});

  DirtyEntitySet dirty = em.take_dirty_entities();
  test::expect_true(dirty.stars.contains(starnum_t{1}));
  test::expect_true(dirty.planets.contains({starnum_t{1}, planetnum_t{1}}));
  test::expect_true(dirty.planets.contains({starnum_t{1}, planetnum_t{2}}));
  test::expect_true(dirty.planets.contains({starnum_t{1}, planetnum_t{3}}));
  test::expect_true(dirty.sectors.contains({starnum_t{1}, planetnum_t{1}}));
  test::expect_true(dirty.universe_dirty);

  // seed_ship_exams rejects missing file and loads valid catalog
  test::expect_false(em.seed_ship_exams("/nonexistent/exam.dat"));
  const std::string data_dir =
      std::getenv("GB_DATADIR") ? std::getenv("GB_DATADIR") : "data";
  test::expect_true(em.seed_ship_exams(data_dir + "/exam.dat"));
  test::expect_false(
      em.peek_ship_exam(ShipType::OTYPE_PROBE)->description.empty());

  std::println(std::cout,
               "  ✓ EntityManager create/seed gateways verified successfully");
}

void test_entity_manager_retired_ships() {
  TestContext ctx;
  const TestRaces races = ctx.with_races();
  EntityManager& em = ctx.em;
  JsonStore store(ctx.db);
  ShipRepository ships(store);

  const auto make_ship = [&](std::string_view name) {
    return TestShipBuilder(em, ShipType::STYPE_POD)
        .owned_by(races.empire, governor_t{1})
        .in_star_orbit(starnum_t{1})
        .named(name)
        .build();
  };

  // 1. Outside Transaction and DeferredWriteScope, destroyed ships are freed
  //    immediately rather than retained.
  const shipnum_t unscoped_id = make_ship("Unscoped");
  em.mutate_ship(unscoped_id, [&](Ship& s) { em.destroy_ship(s); });
  test::expect_eq(em.retired_ship_count(), 0u);
  test::expect_true(ships.find_ship(unscoped_id) == nullptr);

  // 2. Inside a Transaction (including after moving the Transaction), evicted
  //    Ship storage stays alive even across clear_cache() and ID reuse, while
  //    cache/DB lookups treat it as deleted, until commit() reclaims it.
  const shipnum_t doomed_id = make_ship("Doomed");
  const shipnum_t barrier_id = make_ship("BarrierShip");
  const shipnum_t uncached_id = make_ship("UncachedShip");
  {
    auto txn = em.begin_transaction();
    const Ship* doomed_ptr = em.peek_ship(doomed_id);
    em.mutate_ship(doomed_id, [&](Ship& s) { em.destroy_ship(s); });
    test::expect_eq(em.retired_ship_count(), 1u);
    test::expect_false(doomed_ptr->alive());
    test::expect_eq(doomed_ptr->name(), "Doomed");
    test::expect_throws<EntityNotFoundError>(
        [&]() { (void)em.peek_ship(doomed_id); });
    test::expect_true(ships.find_ship(doomed_id) == nullptr);

    em.clear_cache();
    test::expect_eq(em.retired_ship_count(), 1u);
    test::expect_false(doomed_ptr->alive());

    auto replacement = ShipFactory::create_from_template(
        ShipType::STYPE_POD, Recipient{races.empire, Race::leader_id});
    test::expect_true(replacement->set_number(doomed_id));
    replacement->set_name("Reborn");
    (void)em.create_ship(std::move(replacement));
    const Ship* reborn_ptr = em.peek_ship(doomed_id);
    test::expect_ne(reborn_ptr, doomed_ptr);
    test::expect_true(reborn_ptr->alive());
    test::expect_eq(reborn_ptr->name(), "Reborn");
    test::expect_false(doomed_ptr->alive());

    // Inner DeletionBarrier retains a cached evicted ship and ignores an
    // uncached ship evicted directly from SQLite.
    const Ship* barrier_ptr = em.peek_ship(barrier_id);
    {
      auto barrier = em.create_deletion_barrier();
      em.delete_ship(barrier_id);
      em.delete_ship(uncached_id);
    }
    test::expect_eq(em.retired_ship_count(), 2u);
    test::expect_eq(barrier_ptr->name(), "BarrierShip");

    auto moved_txn = std::move(txn);
    test::expect_eq(em.retired_ship_count(), 2u);
    moved_txn.commit();
  }
  test::expect_eq(em.retired_ship_count(), 0u);

  // 3. Transaction::rollback() reclaims retired ships and restores the DB row.
  const shipnum_t rollback_id = make_ship("RollbackShip");
  {
    auto txn = em.begin_transaction();
    const Ship* ptr = em.peek_ship(rollback_id);
    em.mutate_ship(rollback_id, [&](Ship& s) { em.destroy_ship(s); });
    test::expect_eq(em.retired_ship_count(), 1u);
    test::expect_false(ptr->alive());
    txn.rollback();
  }
  test::expect_eq(em.retired_ship_count(), 0u);
  test::expect_true(em.peek_ship(rollback_id)->alive());

  // 4. Nested DeferredWriteScope retains retired ships until the outermost
  //    scope finishes (both rollback and commit paths).
  const shipnum_t deferred_id = make_ship("DeferredShip");
  {
    auto outer = em.create_deferred_write_scope();
    const Ship* ptr = em.peek_ship(deferred_id);
    {
      auto inner = em.create_deferred_write_scope();
      em.mutate_ship(deferred_id, [&](Ship& s) { em.destroy_ship(s); });
      test::expect_eq(em.retired_ship_count(), 1u);
      em.clear_cache();
      test::expect_eq(em.retired_ship_count(), 1u);
      inner.rollback();
    }
    test::expect_eq(em.retired_ship_count(), 1u);
    test::expect_false(ptr->alive());
    outer.commit();
  }
  test::expect_eq(em.retired_ship_count(), 0u);

  std::println(std::cout,
               "  ✓ Retired ships stay alive for enclosing transaction/scope");
}

void test_entity_manager_find_methods() {
  TestContext ctx;
  const TestRaces races = ctx.with_races();
  EntityManager& em = ctx.em;

  const shipnum_t ship_id = TestShipBuilder(em, ShipType::STYPE_POD)
                                .owned_by(races.empire, governor_t{1})
                                .in_star_orbit(starnum_t{1})
                                .named("FinderPod")
                                .build();
  const commodnum_t commod_id =
      em.create_commod(races.empire, governor_t{1}, CommodType::RESOURCE, 40,
                       PlanetTarget{starnum_t{1}, planetnum_t{1}})
          ->id();
  em.clear_cache();

  // 1. Found lookups succeed under ReadOnlyScope with zero writes and match
  //    the cached entity address returned by peek_*().
  em.begin_mutation_tracking();
  const auto changes_before = ctx.db.total_changes();
  {
    auto ro = em.create_read_only_scope();
    const auto r = em.find_race(races.empire);
    const auto s = em.find_ship(ship_id);
    const auto st = em.find_star(starnum_t{1});
    const auto c = em.find_commod(commod_id);
    const auto b = em.find_block(races.empire);
    const auto pw = em.find_power(races.empire);
    test::expect_true(r.has_value());
    test::expect_true(s.has_value());
    test::expect_true(st.has_value());
    test::expect_true(c.has_value());
    test::expect_true(b.has_value());
    test::expect_true(pw.has_value());
    if (r && s && st && c && b && pw) {
      test::expect_eq(std::addressof(*r), em.peek_race(races.empire));
      test::expect_eq(std::addressof(*s), em.peek_ship(ship_id));
      test::expect_eq(s->name(), "FinderPod");
      test::expect_eq(std::addressof(*st), em.peek_star(starnum_t{1}));
      test::expect_eq(std::addressof(*c), em.peek_commod(commod_id));
      test::expect_eq(std::addressof(*b), em.peek_block(races.empire));
      test::expect_eq(std::addressof(*pw), em.peek_power(races.empire));
      test::expect_eq(pw->troops(), em.peek_power(races.empire)->troops());
    }

    // 2. Absent and zero IDs return std::nullopt without throwing.
    test::expect_false(em.find_race(player_t{0}).has_value());
    test::expect_false(em.find_race(player_t{999}).has_value());
    test::expect_false(em.find_ship(shipnum_t{0}).has_value());
    test::expect_false(em.find_ship(shipnum_t{999}).has_value());
    test::expect_false(em.find_star(starnum_t{0}).has_value());
    test::expect_false(em.find_star(starnum_t{999}).has_value());
    test::expect_false(em.find_commod(commodnum_t{0}).has_value());
    test::expect_false(em.find_commod(commodnum_t{999}).has_value());
    test::expect_false(em.find_block(player_t{0}).has_value());
    test::expect_false(em.find_block(player_t{999}).has_value());
    test::expect_false(em.find_power(player_t{0}).has_value());
    test::expect_false(em.find_power(player_t{999}).has_value());
  }
  test::expect_eq(ctx.db.total_changes(), changes_before);
  const DirtyEntitySet dirty = em.take_dirty_entities();
  em.stop_mutation_tracking();
  test::expect_true(dirty.stars.empty() && dirty.planets.empty() &&
                    dirty.sectors.empty() && dirty.ships.empty() &&
                    dirty.deleted_ships.empty() && dirty.races.empty() &&
                    dirty.blocks.empty() && dirty.commods.empty() &&
                    dirty.deleted_commods.empty() && !dirty.universe_dirty &&
                    !dirty.server_state_dirty);

  // 3. Pending-deletion ships and commodities return std::nullopt (both cached
  //    and uncached), while peek_* keeps returning cached barrier entries.
  const shipnum_t uncached_ship_id = TestShipBuilder(em, ShipType::STYPE_POD)
                                         .owned_by(races.empire, governor_t{1})
                                         .in_star_orbit(starnum_t{1})
                                         .build();
  const commodnum_t uncached_commod_id =
      em.create_commod(races.empire, governor_t{1}, CommodType::FUEL, 10,
                       PlanetTarget{starnum_t{1}, planetnum_t{1}})
          ->id();
  em.clear_cache();
  const Ship* cached_ship = em.peek_ship(ship_id);
  const Commod* cached_commod = em.peek_commod(commod_id);
  {
    auto barrier = em.create_deletion_barrier();
    em.delete_ship(ship_id);
    em.delete_ship(uncached_ship_id);
    em.delete_commod(commod_id);
    em.delete_commod(uncached_commod_id);

    test::expect_false(em.find_ship(ship_id).has_value());
    test::expect_false(em.find_ship(uncached_ship_id).has_value());
    test::expect_false(em.find_commod(commod_id).has_value());
    test::expect_false(em.find_commod(uncached_commod_id).has_value());

    test::expect_eq(em.peek_ship(ship_id), cached_ship);
    test::expect_eq(em.peek_commod(commod_id), cached_commod);
    test::expect_throws<EntityNotFoundError>(
        [&]() { (void)em.peek_ship(uncached_ship_id); });
    test::expect_throws<EntityNotFoundError>(
        [&]() { (void)em.peek_commod(uncached_commod_id); });
  }
  test::expect_false(em.find_ship(ship_id).has_value());
  test::expect_false(em.find_commod(commod_id).has_value());

  // 4. Ships destroyed inside DeferredWriteScope or an active mutate_ship
  //    return std::nullopt immediately, even before SQLite deletion flushes.
  {
    auto scope = em.create_deferred_write_scope();
    const shipnum_t deferred_id = TestShipBuilder(em, ShipType::STYPE_POD)
                                      .owned_by(races.empire, governor_t{1})
                                      .in_star_orbit(starnum_t{1})
                                      .build();
    em.mutate_ship(deferred_id, [&](Ship& s) {
      em.destroy_ship(s);
      test::expect_false(em.find_ship(deferred_id).has_value());
    });
    test::expect_false(em.find_ship(deferred_id).has_value());
    scope.commit();
    test::expect_false(em.find_ship(deferred_id).has_value());
  }

  std::println(std::cout,
               "  ✓ EntityManager find_* lookups verified successfully");
}

void test_entity_manager_next_available_player_id() {
  std::println(std::cout, "Test: EntityManager next_available_player_id");
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  // Empty database starts at player 1
  test::expect_eq(em.next_available_player_id(), player_t{1});

  // Populated and gapped IDs advance monotonically
  (void)em.create_race(
      make_test_race({.player = 1, .name = "Deity", .role = RaceRole::God}));
  test::expect_eq(em.next_available_player_id(), player_t{2});

  (void)em.create_race(make_test_race({.player = 5, .name = "Gapped"}));
  test::expect_eq(em.next_available_player_id(), player_t{6});

  // create_race() with player_id == 0 delegates to next_available_player_id()
  const auto auto_id =
      em.create_race(make_test_race({.player = 0, .name = "Auto"}))
          ->player_id();
  test::expect_eq(auto_id, player_t{6});
  test::expect_eq(em.next_available_player_id(), player_t{7});

  // Exhausting player_t throws std::overflow_error instead of wrapping
  const player_t max_id{std::numeric_limits<player_t::value_type>::max()};
  (void)em.create_race(make_test_race({.player = max_id, .name = "Max"}));
  test::expect_throws<std::overflow_error>(
      [&] { (void)em.next_available_player_id(); });
  test::expect_throws<std::overflow_error>([&] {
    (void)em.create_race(make_test_race({.player = 0, .name = "Overflow"}));
  });

  std::println(std::cout,
               "  ✓ EntityManager next_available_player_id verified");
}

void test_entity_manager_planet_id_overloads() {
  std::println(std::cout,
               "Test: EntityManager PlanetId overloads and GameObj::planet_id");
  TestContext ctx;
  const TestRaces races = ctx.with_races();
  EntityManager& em = ctx.em;
  const PlanetId pid{starnum_t{1}, planetnum_t{1}};
  const PlanetId missing{starnum_t{99}, planetnum_t{99}};

  // PlanetId and 2-arg (star, planet) lookups share the same cache entries
  const Planet* planet_by_id = em.peek_planet(pid);
  test::expect_eq(planet_by_id, em.peek_planet(starnum_t{1}, planetnum_t{1}));
  test::expect_eq(planet_by_id->id(), pid);
  const SectorMap* map_by_id = em.peek_sectormap(pid);
  test::expect_eq(map_by_id, em.peek_sectormap(starnum_t{1}, planetnum_t{1}));

  // Single-entity mutate_* and with_* overloads persist and read via PlanetId
  em.mutate_planet(
      pid, [](Planet& pl) { pl.admin_override_demographics({.popn = 1234}); });
  em.mutate_sectormap(pid, [&](SectorMap& sm) {
    sm.get(Coordinates{0, 0}).set_owner(races.empire);
  });
  em.clear_cache();
  test::expect_eq(
      em.with_planet(pid, [](const Planet& pl) { return pl.popn(); }),
      population_t{1234});
  test::expect_eq(
      em.with_sectormap(pid,
                        [](const SectorMap& sm) {
                          return sm.get(Coordinates{0, 0}).get_owner();
                        }),
      races.empire);

  // Combined planet + sector overloads persist and read via PlanetId
  em.mutate_planet_and_sectors(pid, [&](Planet& pl, SectorMap& sm) {
    pl.admin_override_demographics({.popn = 4321});
    sm.get(Coordinates{1, 0}).set_owner(races.nomad);
  });
  em.clear_cache();
  const auto [popn, owner] = em.with_planet_and_sectors(
      pid, [](const Planet& pl, const SectorMap& sm) {
        return std::pair{pl.popn(), sm.get(Coordinates{1, 0}).get_owner()};
      });
  test::expect_eq(popn, population_t{4321});
  test::expect_eq(owner, races.nomad);

  // Missing valid PlanetId throws EntityNotFoundError
  test::expect_throws<EntityNotFoundError>(
      [&] { (void)em.peek_planet(missing); });
  test::expect_throws<EntityNotFoundError>(
      [&] { (void)em.peek_sectormap(missing); });
  test::expect_throws<EntityNotFoundError>(
      [&] { em.mutate_planet(missing, [](Planet&) {}); });
  test::expect_throws<EntityNotFoundError>(
      [&] { em.mutate_sectormap(missing, [](SectorMap&) {}); });

  // Zero coordinates fail validation via the forwarding 2-arg overloads
  test::expect_throws<std::invalid_argument>(
      [&] { (void)em.peek_planet(starnum_t{0}, planetnum_t{1}); });
  test::expect_throws<std::invalid_argument>(
      [&] { (void)em.peek_planet(starnum_t{1}, planetnum_t{0}); });
  test::expect_throws<std::invalid_argument>(
      [&] { (void)em.peek_sectormap(starnum_t{0}, planetnum_t{1}); });
  test::expect_throws<std::invalid_argument>(
      [&] { (void)em.peek_sectormap(starnum_t{1}, planetnum_t{0}); });

  // GameObj::planet_id tracks the enclosing planet across scope levels
  auto& registry = get_test_session_registry();
  GameObj g(em, registry, races.empire, governor_t{1});
  g.set_scope_univ();
  test::expect_eq(g.planet_id(), std::nullopt);
  g.set_scope_star(starnum_t{1});
  test::expect_eq(g.planet_id(), std::nullopt);
  g.set_scope_planet(PlanetId{starnum_t{1}, planetnum_t{1}});
  test::expect_eq(g.planet_id(), pid);

  const shipnum_t star_ship = TestShipBuilder(em, ShipType::STYPE_POD)
                                  .owned_by(races.empire, governor_t{1})
                                  .in_star_orbit(starnum_t{1})
                                  .build();
  const shipnum_t plan_ship = TestShipBuilder(em, ShipType::STYPE_POD)
                                  .owned_by(races.empire, governor_t{1})
                                  .in_planet_orbit(starnum_t{1}, planetnum_t{1})
                                  .build();
  g.set_scope_ship(star_ship);
  test::expect_eq(g.planet_id(), std::nullopt);
  g.set_scope_ship(plan_ship);
  test::expect_eq(g.planet_id(), pid);

  std::println(std::cout,
               "  ✓ EntityManager PlanetId overloads and GameObj::planet_id "
               "verified");
}

void test_entity_manager_mutate_all() {
  std::println(std::cout, "Test: EntityManager mutate_all");
  TestContext ctx;
  const TestRaces races = ctx.with_races();
  EntityManager& em = ctx.em;
  const PlanetId pid{starnum_t{1}, planetnum_t{1}};

  shipnum_t ship_id{0};
  {
    auto sh = em.create_ship(ShipType::STYPE_SHUTTLE,
                             Recipient{races.empire, Race::leader_id});
    ship_id = sh->number();
  }
  commodnum_t commod_id{0};
  {
    auto ch = em.create_commod(races.empire, Race::leader_id,
                               CommodType::RESOURCE, 100, PlanetTarget{1, 1});
    commod_id = ch->id();
  }

  // 1. Two distinct same-type entities persist atomically (void and value
  //    returns, lvalue const keys, move-only return, and const value return).
  const EntityKey<Race> empire_key{races.empire};
  const EntityKey<Race> nomad_key{races.nomad};
  const int sum =
      em.mutate_all(empire_key, nomad_key, [](Race& emp, Race& nom) {
        emp.set_name("EmpireA");
        nom.set_name("NomadB");
        return 42;
      });
  test::expect_eq(sum, 42);
  em.clear_cache();
  test::expect_eq(em.peek_race(races.empire)->name(), "EmpireA");
  test::expect_eq(em.peek_race(races.nomad)->name(), "NomadB");

  auto boxed = em.mutate_all(empire_key, nomad_key, [](Race&, Race&) {
    return std::make_unique<int>(99);
  });
  test::expect_eq(*boxed, 99);

  int captures = 0;
  const std::string tag =
      em.mutate_all(empire_key, nomad_key,
                    [captures](Race&, Race&) mutable -> const std::string {
                      ++captures;
                      return std::format("ok-{}", captures);
                    });
  test::expect_eq(tag, "ok-1");

  // 2. All 11 entity types, including shared ID types (Planet/SectorMap via
  //    PlanetId; Race/Block/Power via player_t) and both distinct singletons.
  em.mutate_all(EntityKey<Ship>{ship_id}, EntityKey<Planet>{pid},
                EntityKey<SectorMap>{pid}, EntityKey<Star>{starnum_t{1}},
                [&](Ship& s, Planet& pl, SectorMap& sm, Star& st) {
                  s.set_name("ShuttleX");
                  pl.admin_override_demographics({.popn = 2500});
                  sm.get(Coordinates{0, 0}).set_popn_exact(77);
                  st.set_name("StarX");
                });
  em.mutate_all(EntityKey<Race>{races.newcomer},
                EntityKey<Block>{races.newcomer},
                EntityKey<Power>{races.newcomer}, EntityKey<Commod>{commod_id},
                EntityKey<ShipExam>{ShipType::STYPE_POD}, EntityKey<Universe>{},
                EntityKey<ServerState>{},
                [](Race& r, Block& b, Power& p, Commod& c, ShipExam& ex,
                   Universe& u, ServerState& ss) {
                  r.set_name("NewcomerX");
                  b.set_name("BlockX");
                  p.set_troops(123);
                  c.place_bid(MarketBid{player_t{2}, Race::leader_id, 200,
                                        PlanetTarget{1, 1}});
                  ex.name = "PodExamX";
                  u.set_AP(player_t{2}, 55);
                  ss.segments = 19;
                });
  em.clear_cache();
  test::expect_eq(em.peek_ship(ship_id)->name(), "ShuttleX");
  test::expect_eq(em.peek_planet(pid)->popn(), population_t{2500});
  test::expect_eq(em.peek_sectormap(pid)->get(Coordinates{0, 0}).get_popn(),
                  population_t{77});
  test::expect_eq(em.peek_star(starnum_t{1})->get_name(), "StarX");
  test::expect_eq(em.peek_race(races.newcomer)->name(), "NewcomerX");
  test::expect_eq(em.peek_block(races.newcomer)->name(), "BlockX");
  test::expect_eq(em.peek_power(races.newcomer)->troops(), 123);
  test::expect_eq(em.peek_commod(commod_id)->bid(), money_t{200});
  test::expect_eq(em.peek_ship_exam(ShipType::STYPE_POD)->name, "PodExamX");
  test::expect_eq(em.peek_universe()->AP(player_t{2}), 55);
  test::expect_eq(em.peek_server_state()->segments, 19);

  // 3. Standalone rollback on throw reverts both SQLite and in-memory cache,
  //    including nested mutations on other entities, without leaking refcounts.
  test::expect_throws<std::runtime_error>([&]() {
    em.mutate_all(empire_key, nomad_key, [&](Race& emp, Race& nom) {
      emp.set_name("RolledBackEmp");
      nom.set_name("RolledBackNom");
      em.mutate_star(starnum_t{1}, [](Star& st) { st.set_name("BadStar"); });
      throw std::runtime_error("abort mutate_all");
    });
  });
  test::expect_eq(em.peek_race(races.empire)->name(), "EmpireA");
  test::expect_eq(em.peek_race(races.nomad)->name(), "NomadB");
  test::expect_eq(em.peek_star(starnum_t{1})->get_name(), "StarX");
  em.clear_cache();
  test::expect_eq(em.peek_race(races.empire)->name(), "EmpireA");
  test::expect_eq(em.peek_race(races.nomad)->name(), "NomadB");
  test::expect_eq(em.peek_star(starnum_t{1})->get_name(), "StarX");

  // 4. Reuses an active outer Transaction (including nested disjoint
  //    mutate_all) without triggering non-reentrant transaction errors.
  {
    auto txn = em.begin_transaction();
    em.mutate_all(empire_key, nomad_key, [&](Race& emp, Race& nom) {
      emp.set_name("TxnEmp");
      nom.set_name("TxnNom");
      em.mutate_all(EntityKey<Ship>{ship_id}, EntityKey<Star>{starnum_t{1}},
                    [](Ship& s, Star& st) {
                      s.set_name("TxnShip");
                      st.set_name("TxnStar");
                    });
    });
    txn.commit();
  }
  em.clear_cache();
  test::expect_eq(em.peek_race(races.empire)->name(), "TxnEmp");
  test::expect_eq(em.peek_ship(ship_id)->name(), "TxnShip");
  test::expect_eq(em.peek_star(starnum_t{1})->get_name(), "TxnStar");

  test::expect_throws<std::runtime_error>([&]() {
    auto txn = em.begin_transaction();
    em.mutate_all(empire_key, nomad_key, [](Race& emp, Race& nom) {
      emp.set_name("TxnAbortEmp");
      nom.set_name("TxnAbortNom");
      throw std::runtime_error("abort inside txn");
    });
    txn.commit();
  });
  test::expect_eq(em.peek_race(races.empire)->name(), "TxnEmp");
  test::expect_eq(em.peek_race(races.nomad)->name(), "TxnNom");

  // 5. Reuses an active DeferredWriteScope (defers flush and rolls back on
  //    unwind without throwing).
  {
    auto deferred = em.create_deferred_write_scope();
    const auto changes_before = ctx.db.total_changes();
    em.mutate_all(empire_key, nomad_key, [](Race& emp, Race& nom) {
      emp.set_name("DefEmp");
      nom.set_name("DefNom");
    });
    test::expect_eq(ctx.db.total_changes(), changes_before);
    deferred.commit();
  }
  em.clear_cache();
  test::expect_eq(em.peek_race(races.empire)->name(), "DefEmp");
  test::expect_eq(em.peek_race(races.nomad)->name(), "DefNom");

  test::expect_throws<std::runtime_error>([&]() {
    auto deferred = em.create_deferred_write_scope();
    em.mutate_all(empire_key, nomad_key, [](Race& emp, Race& nom) {
      emp.set_name("DefAbortEmp");
      nom.set_name("DefAbortNom");
      throw std::runtime_error("abort inside deferred");
    });
    deferred.commit();
  });
  test::expect_eq(em.peek_race(races.empire)->name(), "DefEmp");
  test::expect_eq(em.peek_race(races.nomad)->name(), "DefNom");

  // 6. Duplicate-ID guard rejects adjacent, non-adjacent, trailing, PlanetId,
  //    ShipType, and missing-ID duplicates before invoking fn or loading rows.
  bool called = false;
  auto mark_called = [&](auto&...) { called = true; };
  test::expect_throws<std::invalid_argument>(
      [&]() { em.mutate_all(empire_key, empire_key, mark_called); });
  test::expect_throws<std::invalid_argument>([&]() {
    em.mutate_all(empire_key, EntityKey<Star>{starnum_t{1}}, empire_key,
                  mark_called);
  });
  test::expect_throws<std::invalid_argument>([&]() {
    em.mutate_all(EntityKey<Star>{starnum_t{1}}, nomad_key, nomad_key,
                  mark_called);
  });
  test::expect_throws<std::invalid_argument>([&]() {
    em.mutate_all(EntityKey<Race>{player_t{999}},
                  EntityKey<Race>{player_t{999}}, mark_called);
  });
  test::expect_throws<std::invalid_argument>([&]() {
    em.mutate_all(EntityKey<Planet>{pid}, EntityKey<Planet>{pid}, mark_called);
  });
  test::expect_throws<std::invalid_argument>([&]() {
    em.mutate_all(EntityKey<ShipExam>{ShipType::STYPE_POD},
                  EntityKey<ShipExam>{ShipType::STYPE_POD}, mark_called);
  });
  test::expect_false(called);

  // 7. Already-active outer mutable handles throw EntityInUseError for every
  //    entity kind without invoking fn.
  em.mutate_race(races.empire, [&](Race&) {
    test::expect_throws<EntityInUseError>(
        [&]() { em.mutate_all(empire_key, nomad_key, mark_called); });
  });
  em.mutate_ship(ship_id, [&](Ship&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(empire_key, EntityKey<Ship>{ship_id}, mark_called);
    });
  });
  em.mutate_planet(pid, [&](Planet&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(EntityKey<Planet>{pid}, nomad_key, mark_called);
    });
  });
  em.mutate_star(starnum_t{1}, [&](Star&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(EntityKey<Star>{starnum_t{1}}, nomad_key, mark_called);
    });
  });
  em.mutate_sectormap(pid, [&](SectorMap&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(EntityKey<SectorMap>{pid}, nomad_key, mark_called);
    });
  });
  em.mutate_commod(commod_id, [&](Commod&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(EntityKey<Commod>{commod_id}, nomad_key, mark_called);
    });
  });
  em.mutate_block(races.empire, [&](Block&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(EntityKey<Block>{races.empire}, nomad_key, mark_called);
    });
  });
  em.mutate_power(races.empire, [&](Power&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(EntityKey<Power>{races.empire}, nomad_key, mark_called);
    });
  });
  em.mutate_ship_exam(ShipType::STYPE_POD, [&](ShipExam&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(EntityKey<ShipExam>{ShipType::STYPE_POD}, nomad_key,
                    mark_called);
    });
  });
  em.mutate_universe([&](Universe&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(EntityKey<Universe>{}, EntityKey<ServerState>{},
                    mark_called);
    });
  });
  em.mutate_server_state([&](ServerState&) {
    test::expect_throws<EntityInUseError>([&]() {
      em.mutate_all(EntityKey<Universe>{}, EntityKey<ServerState>{},
                    mark_called);
    });
  });
  test::expect_false(called);

  // 8. Missing entity throws EntityNotFoundError without invoking fn or
  //    leaking earlier handles' refcounts.
  test::expect_throws<EntityNotFoundError>([&]() {
    em.mutate_all(empire_key, EntityKey<Race>{player_t{999}}, mark_called);
  });
  test::expect_false(called);

  // 9. ReadOnlyScope blocks mutate_all (including ahead of duplicate-key
  //    rejection) with zero DB writes.
  {
    auto ro = em.create_read_only_scope();
    const auto changes_before = ctx.db.total_changes();
    test::expect_throws<ReadOnlyError>(
        [&]() { em.mutate_all(empire_key, nomad_key, mark_called); });
    test::expect_throws<ReadOnlyError>(
        [&]() { em.mutate_all(empire_key, empire_key, mark_called); });
    test::expect_eq(ctx.db.total_changes(), changes_before);
  }
  test::expect_false(called);

  // Confirm no refcounts leaked from any failed call above.
  em.mutate_all(empire_key, nomad_key,
                [](Race& emp, Race&) { emp.set_name("FinalEmp"); });
  test::expect_eq(em.peek_race(races.empire)->name(), "FinalEmp");

  std::println(std::cout, "  ✓ EntityManager mutate_all verified");
}

int main() {
  test_entity_manager_basic();
  test_entity_manager_caching();
  test_entity_manager_composite_keys();
  test_entity_manager_create_delete();
  test_entity_manager_read_only_access();
  test_entity_manager_get_ship_throws();
  test_entity_manager_flush_all();
  test_entity_manager_clear_cache();
  test_entity_manager_singleton_universe();
  test_entity_manager_singleton_server_state();
  test_entity_manager_get_player();
  test_entity_manager_destroy_ship();
  test_peek_star_throws_on_not_found();
  test_peek_planet_throws_on_not_found();
  test_peek_sectormap_throws_on_not_found();
  test_peek_caching_and_clear_cache();
  test_entity_manager_commods();
  test_entity_manager_blocks();
  test_entity_manager_powers();
  test_entity_manager_create_ship();
  test_entity_manager_with_scoped_peeks();
  test_entity_manager_mutate_planet_and_sectors();
  test_deletion_barrier();
  test_entity_handle_exception_safety_and_preconditions();
  test_entity_manager_count_non_asteroid_planets();
  test_entity_manager_create_race();
  test_entity_manager_mutation_tracking();
  test_entity_manager_read_only_scope();
  test_entity_manager_create_and_seed_gateways();
  test_entity_manager_retired_ships();
  test_entity_manager_find_methods();
  test_entity_manager_next_available_player_id();
  test_entity_manager_planet_id_overloads();
  test_entity_manager_mutate_all();

  static_assert(std::same_as<decltype(std::declval<EntityManager&>().find_race(
                                 player_t{2})),
                             std::optional<const Race&>>);
  static_assert(std::same_as<decltype(std::declval<EntityManager&>().find_ship(
                                 shipnum_t{1})),
                             std::optional<const Ship&>>);
  static_assert(!std::is_copy_constructible_v<EntityHandle<Star>>);
  static_assert(!std::is_copy_assignable_v<EntityHandle<Star>>);
  static_assert(std::is_move_constructible_v<EntityHandle<Star>>);
  static_assert(std::is_move_assignable_v<EntityHandle<Star>>);
  static_assert(!std::is_copy_constructible_v<EntityManager>);
  static_assert(!std::is_copy_assignable_v<EntityManager>);
  static_assert(!std::is_move_constructible_v<EntityManager>);
  static_assert(!std::is_move_assignable_v<EntityManager>);
  static_assert(!std::is_copy_constructible_v<EntityManager::Transaction>);
  static_assert(!std::is_copy_assignable_v<EntityManager::Transaction>);
  static_assert(std::is_move_constructible_v<EntityManager::Transaction>);
  static_assert(!std::is_move_assignable_v<EntityManager::Transaction>);
  static_assert(
      !std::is_copy_constructible_v<EntityManager::DeferredWriteScope>);
  static_assert(!std::is_copy_assignable_v<EntityManager::DeferredWriteScope>);
  static_assert(
      std::is_move_constructible_v<EntityManager::DeferredWriteScope>);
  static_assert(!std::is_move_assignable_v<EntityManager::DeferredWriteScope>);
  static_assert(!std::is_copy_constructible_v<EntityManager::DeletionBarrier>);
  static_assert(!std::is_copy_assignable_v<EntityManager::DeletionBarrier>);
  static_assert(std::is_move_constructible_v<EntityManager::DeletionBarrier>);
  static_assert(!std::is_move_assignable_v<EntityManager::DeletionBarrier>);
  static_assert(!std::is_copy_constructible_v<EntityManager::ReadOnlyScope>);
  static_assert(!std::is_copy_assignable_v<EntityManager::ReadOnlyScope>);
  static_assert(std::is_move_constructible_v<EntityManager::ReadOnlyScope>);
  static_assert(!std::is_move_assignable_v<EntityManager::ReadOnlyScope>);
  // SafeEntityReturn accepts owning values and void, and rejects borrowing
  // return types (including nested wrappers and containers).
  static_assert(SafeEntityReturn<void>);
  static_assert(SafeEntityReturn<const void>);
  static_assert(SafeEntityReturn<int>);
  static_assert(SafeEntityReturn<const int>);
  static_assert(SafeEntityReturn<player_t>);
  static_assert(SafeEntityReturn<std::optional<player_t>>);
  static_assert(SafeEntityReturn<Percentage>);
  static_assert(SafeEntityReturn<Temperature>);
  static_assert(SafeEntityReturn<compass_octant_t>);
  static_assert(SafeEntityReturn<std::string>);
  static_assert(SafeEntityReturn<const std::string>);
  static_assert(SafeEntityReturn<std::optional<int>>);
  static_assert(SafeEntityReturn<std::optional<std::string>>);
  static_assert(SafeEntityReturn<std::expected<int, DockError>>);
  static_assert(SafeEntityReturn<std::expected<void, DockError>>);
  static_assert(SafeEntityReturn<std::pair<int, std::string>>);
  static_assert(SafeEntityReturn<std::tuple<int, double, std::string>>);
  static_assert(SafeEntityReturn<std::variant<int, std::string>>);
  static_assert(SafeEntityReturn<std::array<int, 3>>);
  static_assert(SafeEntityReturn<std::vector<std::string>>);
  static_assert(SafeEntityReturn<std::unique_ptr<int>>);
  static_assert(SafeEntityReturn<std::filesystem::path>);

  static_assert(!SafeEntityReturn<int&>);
  static_assert(!SafeEntityReturn<const std::string&>);
  static_assert(!SafeEntityReturn<std::string&&>);
  static_assert(!SafeEntityReturn<const Ship*>);
  static_assert(!SafeEntityReturn<Ship*>);
  static_assert(!SafeEntityReturn<int* const>);
  static_assert(!SafeEntityReturn<const char*>);
  static_assert(!SafeEntityReturn<std::string_view>);
  static_assert(!SafeEntityReturn<const std::string_view>);
  static_assert(!SafeEntityReturn<std::span<int>>);
  static_assert(!SafeEntityReturn<std::span<const int, 4>>);
  static_assert(!SafeEntityReturn<const std::span<const int>>);
  static_assert(!SafeEntityReturn<std::reference_wrapper<const Race>>);
  static_assert(!SafeEntityReturn<std::ranges::subrange<int*>>);
  static_assert(!SafeEntityReturn<std::ranges::iota_view<int, int>>);
  static_assert(!SafeEntityReturn<std::vector<int>::iterator>);
  static_assert(!SafeEntityReturn<std::vector<bool>::iterator>);
  static_assert(!SafeEntityReturn<std::string::const_iterator>);
  static_assert(!SafeEntityReturn<std::flat_map<int, int>::iterator>);
  static_assert(!SafeEntityReturn<std::back_insert_iterator<std::vector<int>>>);
  static_assert(!SafeEntityReturn<std::ranges::iterator_t<SectorMap>>);
  static_assert(!SafeEntityReturn<std::ranges::iterator_t<const SectorMap>>);
  static_assert(!SafeEntityReturn<std::optional<const int&>>);
  static_assert(!SafeEntityReturn<std::optional<const Ship*>>);
  static_assert(!SafeEntityReturn<std::optional<std::string_view>>);
  static_assert(
      !SafeEntityReturn<std::optional<std::reference_wrapper<const int>>>);
  static_assert(!SafeEntityReturn<std::expected<const Ship*, DockError>>);
  static_assert(!SafeEntityReturn<std::expected<int, std::string_view>>);
  static_assert(!SafeEntityReturn<std::expected<void, const char*>>);
  static_assert(!SafeEntityReturn<std::pair<int, std::string_view>>);
  static_assert(!SafeEntityReturn<std::tuple<int&, double>>);
  static_assert(!SafeEntityReturn<std::variant<int, const Ship*>>);
  static_assert(!SafeEntityReturn<std::array<std::string_view, 2>>);
  static_assert(!SafeEntityReturn<std::vector<const Ship*>>);
  static_assert(!SafeEntityReturn<std::vector<std::string_view>>);

  // Every with_* / mutate_* / peek_as template rejects borrowing returns and
  // accepts void/value returns.
  using BadRef = decltype([]<typename... Args>(Args&&...) -> const int& {
    static constexpr int zero = 0;
    return zero;
  });
  using BadView = decltype([]<typename... Args>(Args&&...) -> std::string_view {
    return {};
  });
  using OkVoid = decltype([]<typename... Args>(Args&&...) {});
  using OkVal = decltype([]<typename... Args>(Args&&...) {
    return std::optional<int>{42};
  });
  []<typename EM = EntityManager, typename Bad = BadRef,
     typename View = BadView, typename Ok = OkVoid, typename Val = OkVal,
     typename Sub = SpaceMirrorShip> {
    static_assert(requires(EM& em, Ok fn) { em.with_race(2, fn); });
    static_assert(requires(EM& em, Val fn) { em.with_race(2, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.with_race(2, fn); });
    static_assert(!requires(EM& em, View fn) { em.with_race(2, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.with_ship(1, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.with_planet(1, 1, fn); });
    static_assert(
        !requires(EM& em, PlanetId pid, Bad fn) { em.with_planet(pid, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.with_star(1, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.with_sectormap(1, 1, fn); });
    static_assert(!requires(EM& em, PlanetId pid, Bad fn) {
      em.with_sectormap(pid, fn);
    });
    static_assert(
        requires(EM& em, Val fn) { em.with_planet_and_sectors(1, 1, fn); });
    static_assert(
        !requires(EM& em, Bad fn) { em.with_planet_and_sectors(1, 1, fn); });
    static_assert(!requires(EM& em, PlanetId pid, Bad fn) {
      em.with_planet_and_sectors(pid, fn);
    });
    static_assert(!requires(EM& em, Bad fn) { em.with_universe(fn); });
    static_assert(!requires(EM& em, Bad fn) { em.with_server_state(fn); });
    static_assert(!requires(EM& em, Bad fn) {
      em.with_ship_exam(ShipType::STYPE_POD, fn);
    });
    static_assert(!requires(EM& em, Bad fn) { em.with_commod(1, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.with_block(2, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.with_power(2, fn); });

    static_assert(requires(EM& em, Ok fn) { em.mutate_race(2, fn); });
    static_assert(requires(EM& em, Val fn) { em.mutate_race(2, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_race(2, fn); });
    static_assert(!requires(EM& em, View fn) { em.mutate_race(2, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_ship(1, fn); });
    static_assert(
        requires(EM& em, Ok fn) { em.template mutate_as<Sub>(1, fn); });
    static_assert(
        !requires(EM& em, Bad fn) { em.template mutate_as<Sub>(1, fn); });
    static_assert(requires(EM& em, Ok fn) { em.template peek_as<Sub>(1, fn); });
    static_assert(
        !requires(EM& em, Bad fn) { em.template peek_as<Sub>(1, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_planet(1, 1, fn); });
    static_assert(
        !requires(EM& em, PlanetId pid, Bad fn) { em.mutate_planet(pid, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_star(1, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_sectormap(1, 1, fn); });
    static_assert(!requires(EM& em, PlanetId pid, Bad fn) {
      em.mutate_sectormap(pid, fn);
    });
    static_assert(
        requires(EM& em, Val fn) { em.mutate_planet_and_sectors(1, 1, fn); });
    static_assert(
        !requires(EM& em, Bad fn) { em.mutate_planet_and_sectors(1, 1, fn); });
    static_assert(!requires(EM& em, PlanetId pid, Bad fn) {
      em.mutate_planet_and_sectors(pid, fn);
    });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_commod(1, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_block(2, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_power(2, fn); });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_universe(fn); });
    static_assert(!requires(EM& em, Bad fn) { em.mutate_server_state(fn); });
    static_assert(!requires(EM& em, Bad fn) {
      em.mutate_ship_exam(ShipType::STYPE_POD, fn);
    });

    // mutate_all enforces EntityKey arguments, >= 2 keys, distinct singletons,
    // matching callback signatures, and SafeEntityReturn.
    static_assert(!std::is_default_constructible_v<EntityKey<Race>>);
    static_assert(!std::is_constructible_v<EntityKey<Race>, shipnum_t>);
    static_assert(std::is_trivially_copyable_v<EntityKey<Race>>);
    static_assert(std::is_default_constructible_v<EntityKey<Universe>>);
    static_assert(requires(EM& em, Ok fn) {
      em.mutate_all(EntityKey<Race>{2}, EntityKey<Race>{3}, fn);
    });
    static_assert(requires(EM& em, Val fn) {
      em.mutate_all(EntityKey<Race>{2}, EntityKey<Star>{1}, fn);
    });
    static_assert(requires(EM& em, Ok fn) {
      em.mutate_all(EntityKey<Universe>{}, EntityKey<ServerState>{}, fn);
    });
    static_assert(std::same_as<decltype(std::declval<EM&>().mutate_all(
                                   EntityKey<Race>{2}, EntityKey<Race>{3},
                                   std::declval<Ok>())),
                               void>);
    static_assert(std::same_as<decltype(std::declval<EM&>().mutate_all(
                                   EntityKey<Race>{2}, EntityKey<Race>{3},
                                   std::declval<Val>())),
                               std::optional<int>>);
    static_assert(!requires(EM& em, Ok fn) { em.mutate_all(fn); });
    static_assert(
        !requires(EM& em, Ok fn) { em.mutate_all(EntityKey<Race>{2}, fn); });
    static_assert(!requires(EM& em) {
      em.mutate_all(EntityKey<Race>{2}, EntityKey<Race>{3});
    });
    static_assert(!requires(EM& em, Ok fn) {
      em.mutate_all(EntityKey<Universe>{}, EntityKey<Universe>{}, fn);
    });
    static_assert(!requires(EM& em, Ok fn) {
      em.mutate_all(EntityKey<ServerState>{}, EntityKey<Race>{2},
                    EntityKey<ServerState>{}, fn);
    });
    static_assert(!requires(EM& em, Ok fn) {
      em.mutate_all(player_t{2}, player_t{3}, fn);
    });
    using RacePairFn = decltype([](Race&, Race&) {});
    static_assert(!requires(EM& em, RacePairFn fn) {
      em.mutate_all(EntityKey<Race>{2}, EntityKey<Star>{1}, fn);
    });
    static_assert(!requires(EM& em, Bad fn) {
      em.mutate_all(EntityKey<Race>{2}, EntityKey<Race>{3}, fn);
    });
    static_assert(!requires(EM& em, View fn) {
      em.mutate_all(EntityKey<Race>{2}, EntityKey<Race>{3}, fn);
    });
  }();

  []<typename EM = EntityManager, typename Sim = SimulatedShip,
     typename RO = EntityManager::ReadOnlyScope> {
    static_assert(!requires(EM& em, std::unique_ptr<Sim> sim) {
      em.create_ship(std::move(sim));
    });
    static_assert(!requires(RO& a, RO&& b) { a = std::move(b); });
  }();

  std::println(std::cout, "\n✅ All EntityManager tests passed!");
  return 0;
}
