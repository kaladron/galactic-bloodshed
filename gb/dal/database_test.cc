// SPDX-License-Identifier: Apache-2.0

/// \file database_test.cc
/// \brief Unit tests for Database class methods and SQLite operations.

import dallib;
import gb.entities;
import gb.repositories;
import test;
import std;

int main() {
  std::println(std::cout, "Testing Database class...");

  // Create in-memory database
  {
    Database db(":memory:");
    test::expect_true(db.is_open());
    std::println(std::cout, "✓ Can create in-memory database");
  }

  // Create file-based database
  {
    const std::string test_db = "/tmp/test_database.db";

    // Clean up if exists (ignore errors)
    std::remove(test_db.c_str());

    {
      Database db(test_db);
      test::expect_true(db.is_open());
      std::println(std::cout, "✓ Can create file-based database");
    }

    // Verify file was created
    std::FILE* file = std::fopen(test_db.c_str(), "r");
    test::expect_ne(file, nullptr);
    std::fclose(file);
    std::println(std::cout, "✓ Database file was created");

    // Clean up
    std::remove(test_db.c_str());
  }

  // Transaction support with rollback verification
  {
    Database db(":memory:");
    initialize_schema(db);
    NewsRepository news(db);

    // Initial state: news table is empty
    test::expect_true(news.get_since(NewsType::COMBAT).empty());
    test::expect_false(db.is_in_transaction());

    // Transaction 1: insert and commit
    db.begin_transaction();
    test::expect_true(db.is_in_transaction());
    const auto id1 = news.add(NewsType::COMBAT, "Committed news");
    test::expect_gt(id1.value, 0);
    db.commit();
    test::expect_false(db.is_in_transaction());

    auto news_committed = news.get_since(NewsType::COMBAT);
    test::expect_eq(news_committed.size(), 1);
    test::expect_eq(news_committed[0].message, "Committed news");
    std::println(std::cout, "✓ Transaction commit persists changes");

    // Transaction 2: insert and rollback
    db.begin_transaction();
    test::expect_true(db.is_in_transaction());
    const auto id2 = news.add(NewsType::COMBAT, "Rolled back news");
    test::expect_gt(id2.value, 0);
    db.rollback();
    test::expect_false(db.is_in_transaction());

    auto news_after_rollback = news.get_since(NewsType::COMBAT);
    test::expect_eq(news_after_rollback.size(), 1);
    test::expect_eq(news_after_rollback[0].message, "Committed news");
    std::println(std::cout,
                 "✓ Transaction rollback discards uncommitted changes");

    db.optimize();
    std::println(std::cout, "✓ Can optimize database");
  }

  // NewsRepository relational storage and AUTOINCREMENT monotonicity
  {
    Database db(":memory:");
    initialize_schema(db);
    NewsRepository news(db);

    const auto id1 =
        news.add(NewsType::DECLARATION, "First declaration of war");
    const auto id2 =
        news.add(NewsType::DECLARATION, "Second declaration of war");
    const auto id3 = news.add(NewsType::ANNOUNCE, "Peace treaty signed");
    test::expect_gt(id1.value, 0);
    test::expect_true(id2 > id1);
    test::expect_true(id3 > id2);
    std::println(std::cout, "✓ NewsRepository::add creates incrementing IDs");

    // Verify indexed type column query on relational tbl_news
    auto decl_stmt =
        db.prepare("SELECT id FROM tbl_news WHERE type = ? ORDER BY id");
    decl_stmt.bind_int(1, std::to_underlying(NewsType::DECLARATION));
    std::vector<std::int64_t> decl_ids;
    while (decl_stmt.step()) {
      decl_ids.push_back(decl_stmt.column_int64(0));
    }
    test::expect_eq(decl_ids.size(), 2u);

    auto decl_all = news.get_since(NewsType::DECLARATION);
    test::expect_eq(decl_all.size(), 2);
    test::expect_eq(decl_all[0].id, id1);
    test::expect_true(decl_all[0].type == NewsType::DECLARATION);
    test::expect_eq(decl_all[0].message, "First declaration of war");
    test::expect_gt(decl_all[0].timestamp, 0);

    auto decl_since = news.get_since(NewsType::DECLARATION, id1);
    test::expect_eq(decl_since.size(), 1);
    test::expect_eq(decl_since[0].id, id2);
    std::println(std::cout, "✓ NewsRepository::get_since filters by since_id");

    // Purge specific type
    test::expect_true(news.purge_type(NewsType::DECLARATION));
    test::expect_true(news.get_since(NewsType::DECLARATION).empty());
    test::expect_eq(news.get_since(NewsType::ANNOUNCE).size(), 1);
    std::println(std::cout,
                 "✓ NewsRepository::purge_type purges only specified type");

    // Purge all and verify AUTOINCREMENT monotonicity
    const auto id4 = news.add(NewsType::DECLARATION, "Another news");
    test::expect_true(id4 > id3);
    test::expect_true(news.purge_all());
    test::expect_true(news.get_since(NewsType::DECLARATION).empty());
    test::expect_true(news.get_since(NewsType::ANNOUNCE).empty());
    const auto id5 = news.add(NewsType::ANNOUNCE, "Post-purge news");
    test::expect_true(id5 > id4);  // AUTOINCREMENT never reuses purged IDs
    std::println(std::cout, "✓ NewsRepository::purge_all clears all news and "
                            "preserves monotonic IDs");
  }

  // TelegramRepository relational storage and AUTOINCREMENT monotonicity
  {
    Database db(":memory:");
    initialize_schema(db);
    JsonStore store(db);
    TelegramRepository telegrams(db);

    player_t p1{2};
    player_t p2{3};
    governor_t g1{1};
    governor_t g2{2};
    store.store("tbl_race", p1.value, "{}");
    store.store("tbl_race", p2.value, "{}");

    test::expect_eq(telegrams.count(p1, g1), 0);

    const auto t1 = telegrams.add(p1, g1, "Hello Governor 1");
    const auto t2 = telegrams.add(p1, g1, "Fleet arriving soon");
    const auto t3 = telegrams.add(p1, g2, "Governor 2 secret dispatch");
    const auto t4 = telegrams.add(p2, g1, "Message for Player 3");
    test::expect_gt(t1.value, 0);
    test::expect_true(t2 > t1 && t3 > t2 && t4 > t3);
    std::println(std::cout,
                 "✓ TelegramRepository::add successfully stores messages");

    test::expect_eq(telegrams.count(p1, g1), 2);
    test::expect_eq(telegrams.count(p1, g2), 1);
    test::expect_eq(telegrams.count(p2, g1), 1);
    test::expect_eq(telegrams.count(player_t{99}, g1), 0);
    std::println(
        std::cout,
        "✓ TelegramRepository::count returns correct counts per recipient");

    auto p1_g1_msgs = telegrams.get(p1, g1);
    test::expect_eq(p1_g1_msgs.size(), 2);
    test::expect_eq(p1_g1_msgs[0].id, t1);
    test::expect_eq(p1_g1_msgs[0].recipient_player, p1);
    test::expect_eq(p1_g1_msgs[0].recipient_governor, g1);
    test::expect_eq(p1_g1_msgs[0].message, "Hello Governor 1");
    test::expect_gt(p1_g1_msgs[0].timestamp, 0);

    test::expect_eq(p1_g1_msgs[1].id, t2);
    test::expect_eq(p1_g1_msgs[1].message, "Fleet arriving soon");
    std::println(std::cout, "✓ TelegramRepository::get retrieves messages in "
                            "chronological order");

    telegrams.delete_for_governor(p1, g1);
    test::expect_eq(telegrams.count(p1, g1), 0);
    test::expect_eq(telegrams.count(p1, g2), 1);
    test::expect_eq(telegrams.count(p2, g1), 1);
    std::println(std::cout,
                 "✓ TelegramRepository::delete_for_governor removes only "
                 "target recipient messages");

    test::expect_true(telegrams.purge_all());
    test::expect_eq(telegrams.count(p1, g2), 0);
    test::expect_eq(telegrams.count(p2, g1), 0);
    const auto t5 = telegrams.add(p1, g1, "Post-purge telegram");
    test::expect_true(t5 > t4);
    std::println(std::cout,
                 "✓ TelegramRepository::purge_all purges all messages and "
                 "preserves monotonic IDs");
  }

  // Planet query count_non_asteroid_planets
  {
    Database db(":memory:");
    initialize_schema(db);

    // Initial state: 0 planets
    test::expect_eq(db.count_non_asteroid_planets(), 0);

    // Store planets using PlanetRepository which serializes via Glaze
    JsonStore store(db);
    StarRepository stars(store);
    stars.save(Star{1, "Sol"});

    PlanetRepository planets(store);

    Planet earth{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
    planets.save(earth);

    Planet asteroid{PlanetId{1, 2}, PlanetType::ASTEROID, Coordinates{5, 5}};
    planets.save(asteroid);

    Planet forest{PlanetId{1, 3}, PlanetType::FOREST, Coordinates{10, 10}};
    planets.save(forest);

    test::expect_eq(db.count_non_asteroid_planets(), 2);
    std::println(std::cout,
                 "✓ count_non_asteroid_planets excludes PlanetType::ASTEROID");
  }

  // Move semantics
  {
    Database db1(":memory:");
    test::expect_true(db1.is_open());

    Database db2(std::move(db1));
    test::expect_true(db2.is_open());
    test::expect_false(db1.is_open());  // NOLINT(bugprone-use-after-move)
    std::println(std::cout, "✓ Move constructor works");

    Database db3(":memory:");
    db3 = std::move(db2);
    test::expect_true(db3.is_open());
    test::expect_false(db2.is_open());  // NOLINT(bugprone-use-after-move)
    std::println(std::cout, "✓ Move assignment works");
  }

  // Destructor closes connection
  {
    Database db(":memory:");
    test::expect_true(db.is_open());
  }
  std::println(std::cout, "✓ Destructor closes connection");

  // SqliteError exception throwing
  {
    Database db1(":memory:");
    Database db2(std::move(db1));  // db1 is now closed/moved-from

    // NOLINTBEGIN(bugprone-use-after-move) -- testing moved-from contract
    test::expect_throws<SqliteError>([&] { db1.begin_transaction(); });

    test::expect_throws<SqliteError>([&] { initialize_schema(db1); });
    // NOLINTEND(bugprone-use-after-move)

    std::println(std::cout, "✓ Database throws SqliteError on database errors");
  }

  // tbl_ship STORED generated columns and B-Tree indexes
  {
    Database db(":memory:");
    initialize_schema(db);
    JsonStore store(db);

    store.store("tbl_race", 2, "{}");
    store.store("tbl_race", 3, "{}");
    store.store("tbl_star", 2, "{}");
    store.store("tbl_star", 5, "{}");
    PlanetRepository(store).save(
        Planet{PlanetId{2, 3}, PlanetType::EARTH, Coordinates{5, 5}});

    // Ship 1: Player 2, spaceborne orbiting star 2 planet 3, no flight order
    store.store(
        "tbl_ship", 1,
        R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"orbiting_planet","planet":{"star":2,"planet":3}},"order":{"kind":"none"}}})");
    // Ship 2: Player 2, landed on star 2 planet 3 at (1, 2)
    store.store(
        "tbl_ship", 2,
        R"({"owner":2,"type":6,"location":{"kind":"landed","planet":{"star":2,"planet":3},"sector":{"x":1,"y":2}}})");
    // Ship 3: Player 3, spaceborne orbiting star 5, targeting ship 1
    store.store(
        "tbl_ship", 3,
        R"({"owner":3,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"in_star","star":5},"order":{"kind":"ship","ship":1}}})");
    // Ship 4: Player 2, berthed inside ship 1 (no cached orbit)
    store.store(
        "tbl_ship", 4,
        R"({"owner":2,"type":6,"location":{"kind":"berthed","carrier":1}})");
    // Ship 5: Player 2, moored to ship 1 in orbit of star 2 planet 3
    store.store(
        "tbl_ship", 5,
        R"({"owner":2,"type":6,"location":{"kind":"moored","frame":{"kind":"orbiting_planet","planet":{"star":2,"planet":3}},"partner":1}})");

    // Verify alive generated column and idx_ship_alive index were removed
    test::expect_throws<SqliteError>(
        [&] { (void)db.prepare("SELECT alive FROM tbl_ship"); });
    {
      auto idx_stmt = db.prepare(
          "SELECT name FROM sqlite_master WHERE type = 'index' AND name = ?");
      idx_stmt.bind_text(1, "idx_ship_alive");
      test::expect_false(idx_stmt.step());
    }

    // Verify generated columns extraction for Ship 1 via JsonStore::query_ids
    auto ship1_match = store.query_ids(
        "tbl_ship",
        "id = ? AND owner = ? AND type = ? AND location_kind = 'spaceborne' "
        "AND frame_kind = 'orbiting_planet' AND orbit_star = ? AND "
        "orbit_planet = ? AND carrier_id IS NULL AND moored_partner_id IS "
        "NULL AND order_kind = 'none' AND dest_star IS NULL AND dest_planet "
        "IS NULL AND dest_ship IS NULL",
        {1, 2, 6, 2, 3});
    test::expect_eq(ship1_match.size(), 1u);
    test::expect_eq(ship1_match[0], 1);
    std::println(std::cout, "✓ tbl_ship generated columns extract correctly");

    // Verify index by owner
    auto owner2_ships =
        store.query_ids("tbl_ship", "owner = ? ORDER BY id", {2});
    test::expect_eq(owner2_ships, (std::vector<std::int64_t>{1, 2, 4, 5}));
    std::println(std::cout, "✓ idx_ship_owner query matches expected rows");

    // Verify index by orbit (orbit_star, orbit_planet, location_kind)
    auto orbit_matches = store.query_ids(
        "tbl_ship",
        "orbit_star = ? AND orbit_planet = ? AND location_kind != 'berthed' "
        "ORDER BY id",
        {2, 3});
    test::expect_eq(orbit_matches, (std::vector<std::int64_t>{1, 2, 5}));
    // Verify find_in_star and find_on_planet seek idx_ship_orbit on
    // (orbit_star, orbit_planet) even without ANALYZE and never read tbl_ship
    // rows. SQLite 3.54 omits the COVERING label on indexes over STORED
    // generated columns and instead emits an unmaterialized DeferredSeek.
    for (const std::string_view select_sql : {
             "SELECT id FROM tbl_ship "
             "WHERE orbit_star = 5 AND orbit_planet IS NULL AND "
             "frame_kind = 'in_star' ORDER BY id",
             "SELECT id FROM tbl_ship "
             "WHERE orbit_star = 2 AND orbit_planet = 3 AND "
             "location_kind != 'berthed' ORDER BY id",
         }) {
      auto plan_stmt =
          db.prepare(std::format("EXPLAIN QUERY PLAN {}", select_sql));
      test::expect_true(plan_stmt.step());
      const std::string plan = plan_stmt.column_text(3);
      test::expect_contains(plan,
                            "idx_ship_orbit (orbit_star=? AND orbit_planet=?)");
      auto explain_stmt = db.prepare(std::format("EXPLAIN {}", select_sql));
      int deferred_table_cursor = -1;
      while (explain_stmt.step()) {
        const std::string opcode = explain_stmt.column_text(1);
        test::expect_ne(opcode, "SeekRowid");
        if (opcode == "DeferredSeek") {
          deferred_table_cursor = explain_stmt.column_int(4);
        } else if (opcode == "Column" && deferred_table_cursor >= 0) {
          test::expect_ne(explain_stmt.column_int(2), deferred_table_cursor);
        }
      }
    }
    std::println(std::cout,
                 "✓ idx_ship_orbit query returns matching spatial rows");

    // Verify distinct indexes for carrier_id, moored_partner_id, and dest_ship,
    // and that berthed ships extract NULL orbit_star/orbit_planet
    test::expect_eq(store.query_ids("tbl_ship",
                                    "carrier_id = ? AND orbit_star IS NULL AND "
                                    "orbit_planet IS NULL",
                                    {1}),
                    (std::vector<std::int64_t>{4}));
    test::expect_eq(store.query_ids("tbl_ship", "moored_partner_id = ?", {1}),
                    (std::vector<std::int64_t>{5}));
    test::expect_eq(store.query_ids("tbl_ship", "dest_ship = ?", {1}),
                    (std::vector<std::int64_t>{3}));
    std::println(std::cout, "✓ idx_ship_carrier, idx_ship_moored_partner, and "
                            "idx_ship_dest_ship separate ship references");
  }

  // Strict SQLite CHECK and FOREIGN KEY (REFERENCES) constraint enforcement
  {
    Database db(":memory:");
    initialize_schema(db);
    JsonStore store(db);

    // 0. Connection-level strictness flags (sqlite3_db_config) and STRICT on
    // all 13 schema tables
    test::expect_throws<SqliteError>(
        [&] { (void)db.prepare(R"(SELECT "hello")"); });
    test::expect_throws<SqliteError>([&] {
      db.prepare(R"(CREATE TABLE dqs_t(x TEXT CHECK (x = "hi")))").execute();
    });
    {
      auto ts_stmt = db.prepare("PRAGMA trusted_schema");
      test::expect_true(ts_stmt.step());
      test::expect_eq(ts_stmt.column_int(0), 0);
    }
    db.prepare("PRAGMA writable_schema = ON").execute();
    {
      auto ws_stmt = db.prepare("PRAGMA writable_schema");
      test::expect_true(ws_stmt.step());
      test::expect_eq(ws_stmt.column_int(0), 0);
    }
    test::expect_throws<SqliteError>(
        [&] { db.prepare("DELETE FROM sqlite_schema").execute(); });
    {
      auto strict_stmt =
          db.prepare("SELECT COUNT(*), SUM(strict) FROM pragma_table_list "
                     "WHERE schema = 'main' AND type = 'table' "
                     "AND name NOT LIKE 'sqlite_%'");
      test::expect_true(strict_stmt.step());
      test::expect_eq(strict_stmt.column_int(0), 13);
      test::expect_eq(strict_stmt.column_int(1), 13);
    }

    // 1. CHECK (id >= 1), STRICT column typing, and object-only JSON CHECK
    test::expect_throws<SqliteError>([&] { store.store("tbl_star", 0, "{}"); });
    test::expect_throws<SqliteError>([&] { store.store("tbl_race", 0, "{}"); });
    for (const std::string_view bad_typed_sql : {
             "INSERT INTO tbl_star(id, data) VALUES('abc', '{}')",
             "INSERT INTO tbl_star(id, data) VALUES(1.5, '{}')",
             "INSERT INTO tbl_star(id, data) VALUES(1, X'7b7d')",
         }) {
      test::expect_throws<SqliteError>(
          [&] { db.prepare(bad_typed_sql).execute(); });
    }
    for (const std::string_view bad_json :
         {"not-valid-json", "{a:1}", "123", R"("hi")", "[]", "null", "true"}) {
      test::expect_throws<SqliteError>(
          [&] { store.store("tbl_star", 1, std::string{bad_json}); });
    }
    test::expect_throws<SqliteError>(
        [&] { store.store("tbl_universe", 2, "{}"); });
    test::expect_throws<SqliteError>(
        [&] { store.store("tbl_server_state", 2, "{}"); });
    // tbl_ship_exam accepts ShipType bounds 0..45 and rejects out-of-range IDs
    store.store("tbl_ship_exam", 0, "{}");
    store.store("tbl_ship_exam", 45, "{}");
    for (const int bad_exam_id : {-1, 46}) {
      test::expect_throws<SqliteError>(
          [&] { store.store("tbl_ship_exam", bad_exam_id, "{}"); });
    }
    std::println(std::cout,
                 "✓ sqlite3_db_config, STRICT typing, CHECK (id), and "
                 "object-only JSON CHECK reject invalid rows");

    // 2. FOREIGN KEY enforcement on tbl_planet, tbl_sector, tbl_block,
    // tbl_power, tbl_commod, tbl_telegram, and tbl_race
    test::expect_throws<SqliteError>([&] {
      store.store_multi("tbl_planet", {{"star_id", 99}, {"planet_order", 1}},
                        "{}");
    });
    store.store("tbl_star", 1, "{}");
    test::expect_throws<SqliteError>([&] {
      store.store_multi("tbl_planet", {{"star_id", 1}, {"planet_order", 1}},
                        R"({"slaved_to":99})");
    });
    store.store("tbl_race", 2, "{}");
    store.store_multi("tbl_planet", {{"star_id", 1}, {"planet_order", 1}},
                      R"({"slaved_to":2})");

    SectorRepository sectors(db);
    test::expect_throws<SqliteError>([&] {
      (void)sectors.save_sector(make_test_sector({.coords = {0, 0}}),
                                PlanetId{1, 99}, 0, 0);
    });
    test::expect_throws<SqliteError>([&] {
      (void)sectors.save_sector(
          make_test_sector({.coords = {0, 0}, .owner = player_t{99}}),
          PlanetId{1, 1}, 0, 0);
    });

    test::expect_throws<SqliteError>(
        [&] { store.store("tbl_block", 99, "{}"); });
    test::expect_throws<SqliteError>(
        [&] { store.store("tbl_power", 99, "{}"); });
    TelegramRepository telegrams(db);
    test::expect_throws<SqliteError>(
        [&] { telegrams.add(player_t{99}, governor_t{1}, "Hi"); });
    test::expect_throws<SqliteError>(
        [&] { telegrams.add(player_t{2}, governor_t{0}, "Hi"); });
    // Missing NOT NULL columns and out-of-range NewsType rejected on tbl_news
    for (const std::string_view bad_news : {
             "INSERT INTO tbl_news(id) VALUES(1)",
             "INSERT INTO tbl_news(type, message, timestamp) "
             "VALUES(-1, 'x', 1)",
             "INSERT INTO tbl_news(type, message, timestamp) "
             "VALUES(4, 'x', 1)",
         }) {
      test::expect_throws<SqliteError>([&] { db.prepare(bad_news).execute(); });
    }

    // Orphan FKs, missing NOT NULL columns, invalid enum, and partial bids
    // (including bid_governor and bid_amount) rejected on tbl_commod
    for (const std::string_view bad_commod : {
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from) VALUES(1, 99, 1, 0, 10, 0, 1, "
             "1)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from) VALUES(1, 2, 1, 0, 10, 0, 1, "
             "99)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver) VALUES(1, 2, 1, 0, 10, 0)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from) VALUES(1, 2, 1, -1, 10, 0, 1, "
             "1)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from) VALUES(1, 2, 1, 4, 10, 0, 1, 1)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from, bidder, bid_governor, "
             "bid_amount, star_to, planet_to) "
             "VALUES(1, 2, 1, 0, 10, 0, 1, 1, 99, 1, 5, 1, 1)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from, bidder, bid_governor, "
             "bid_amount, star_to, planet_to) "
             "VALUES(1, 2, 1, 0, 10, 0, 1, 1, 2, 1, 5, 1, 99)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from, bidder) "
             "VALUES(1, 2, 1, 0, 10, 0, 1, 1, 2)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from, star_to, planet_to) "
             "VALUES(1, 2, 1, 0, 10, 0, 1, 1, 1, 1)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from, bidder, bid_amount, star_to, "
             "planet_to) VALUES(1, 2, 1, 0, 10, 0, 1, 1, 2, 5, 1, 1)",
             "INSERT INTO tbl_commod(id, owner, governor, type, amount, "
             "deliver, star_from, planet_from, bidder, bid_governor, star_to, "
             "planet_to) VALUES(1, 2, 1, 0, 10, 0, 1, 1, 2, 1, 1, 1)",
         }) {
      test::expect_throws<SqliteError>(
          [&] { db.prepare(bad_commod).execute(); });
    }
    test::expect_throws<SqliteError>(
        [&] { store.store("tbl_race", 3, R"({"Gov_ship":999})"); });
    std::println(
        std::cout,
        "✓ FOREIGN KEY constraints reject orphan references across tables");

    // 3. tbl_ship NOT NULL type, tag-conditional/aimed CHECKs, and FKs
    // Seed a valid host ship (#10) for attachment/target FK tests
    store.store(
        "tbl_ship", 10,
        R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})");
    // Missing or null type (even when owner is set), unknown location/order
    // kind, tag mismatches, and orphan aimed_pnum (MATCH SIMPLE) rejected
    for (
        std::string_view bad_json : {
            R"({"owner":2,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":null,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
            // Non-integer or out-of-range ShipType rejected by STRICT / CHECK
            R"({"owner":2,"type":"bad","location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":1.5,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":-1,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":46,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":6})",
            R"({"owner":2,"type":6,"location":{"kind":"bogus"}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"bogus"}}})",
            // deep_space with stray star or planet
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space","star":1},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space","planet":{"star":1,"planet":1}},"order":{"kind":"none"}}})",
            // spaceborne missing frame or with stray attachment IDs
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","order":{"kind":"none"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"},"carrier":10}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"},"partner":10}})",
            // in_star missing star or with planet or nonexistent star
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"in_star"},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"in_star","star":1,"planet":{"star":1,"planet":1}},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"in_star","star":99},"order":{"kind":"none"}}})",
            // orbiting_planet missing planet or nonexistent planet
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"orbiting_planet","planet":{"star":1}},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"orbiting_planet","planet":{"star":1,"planet":99}},"order":{"kind":"none"}}})",
            // landed missing planet, with stray frame, or with order
            R"({"owner":2,"type":6,"location":{"kind":"landed","planet":{"star":1}}})",
            R"({"owner":2,"type":6,"location":{"kind":"landed","frame":{"kind":"deep_space"},"planet":{"star":1,"planet":1}}})",
            R"({"owner":2,"type":6,"location":{"kind":"landed","planet":{"star":1,"planet":1},"order":{"kind":"none"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"landed","planet":{"star":1,"planet":1},"order":{"kind":"planet","planet":{"star":1,"planet":1}}}})",
            // moored missing frame/partner, orphan partner, or with order
            R"({"owner":2,"type":6,"location":{"kind":"moored","partner":10}})",
            R"({"owner":2,"type":6,"location":{"kind":"moored","frame":{"kind":"deep_space"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"moored","frame":{"kind":"deep_space"},"partner":999}})",
            R"({"owner":2,"type":6,"location":{"kind":"moored","frame":{"kind":"deep_space"},"partner":10,"order":{"kind":"star","star":1}}})",
            // berthed missing carrier, orphan carrier, stray frame/planet,
            // or with order
            R"({"owner":2,"type":6,"location":{"kind":"berthed"}})",
            R"({"owner":2,"type":6,"location":{"kind":"berthed","carrier":999}})",
            R"({"owner":2,"type":6,"location":{"kind":"berthed","carrier":10,"frame":{"kind":"in_star","star":1}}})",
            R"({"owner":2,"type":6,"location":{"kind":"berthed","carrier":10,"planet":{"star":1,"planet":1}}})",
            R"({"owner":2,"type":6,"location":{"kind":"berthed","carrier":10,"order":{"kind":"ship","ship":10}}})",
            // order tag and FK violations
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none","star":1}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"course","star":1}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"star"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"star","star":99}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"planet","planet":{"star":1}}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"planet","planet":{"star":1,"planet":99}}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"ship"}}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"ship","ship":999}}})",
            // aimed_pnum without aimed_snum or nonexistent aimed planet
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}},"special":{"snum":null,"pnum":999}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}},"special":{"pnum":1}})",
            R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}},"special":{"snum":1,"pnum":99}})",
        }) {
      test::expect_throws<SqliteError>(
          [&] { store.store("tbl_ship", 1, std::string{bad_json}); });
    }
    // Valid berthed row without cached orbit or order succeeds
    store.store(
        "tbl_ship", 11,
        R"({"owner":2,"type":6,"location":{"kind":"berthed","carrier":10}})");
    // Valid spaceborne row with course order succeeds and leaves dest_* NULL
    store.store(
        "tbl_ship", 12,
        R"({"owner":2,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"course","bearing":90,"turns":2}}})");
    test::expect_eq(
        store.query_ids(
            "tbl_ship",
            "id = 12 AND order_kind = 'course' AND dest_star IS NULL AND "
            "dest_planet IS NULL AND dest_ship IS NULL",
            {}),
        (std::vector<std::int64_t>{12}));
    // Valid aimed_snum alone and (aimed_snum, aimed_pnum) pair succeed
    store.store(
        "tbl_ship", 16,
        R"({"owner":2,"type":0,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}},"special":{"snum":1}})");
    store.store(
        "tbl_ship", 17,
        R"({"owner":2,"type":45,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}},"special":{"snum":1,"pnum":1}})");
    // NULL/omitted owner is permitted only for autonomous VN/Berserker hulls
    store.store(
        "tbl_ship", 13,
        std::format(
            R"({{"owner":null,"type":{},"location":{{"kind":"spaceborne","frame":{{"kind":"deep_space"}},"order":{{"kind":"none"}}}}}})",
            std::to_underlying(ShipType::OTYPE_VN)));
    store.store(
        "tbl_ship", 14,
        std::format(
            R"({{"type":{},"location":{{"kind":"spaceborne","frame":{{"kind":"deep_space"}},"order":{{"kind":"none"}}}}}})",
            std::to_underlying(ShipType::OTYPE_BERS)));
    test::expect_eq(
        store.query_ids("tbl_ship", "owner IS NULL ORDER BY id", {}),
        (std::vector<std::int64_t>{13, 14}));
    for (
        std::string_view bad_owner_json : {
            R"({"owner":null,"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
            R"({"type":6,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
            // Omitted or null type rejected by NOT NULL
            R"({"owner":null,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
            R"({"type":null,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}}})",
        }) {
      test::expect_throws<SqliteError>(
          [&] { store.store("tbl_ship", 15, std::string{bad_owner_json}); });
    }
    std::println(
        std::cout,
        "✓ tbl_ship NOT NULL type, tag/aimed CHECKs, and FKs enforced");
  }

  // Test SqliteError and KeyValue helpers from dallib
  {
    SqliteError err("Custom error", 42);
    test::expect_eq(err.code(), 42);
    test::expect_eq(std::string(err.what()), "Custom error");

    KeyValue kv_double(3.14159);
    test::expect_true(std::holds_alternative<double>(kv_double.val));
    test::expect_eq(std::get<double>(kv_double.val), 3.14159);

    KeyValue kv_str(std::string("hello"));
    test::expect_true(std::holds_alternative<std::string>(kv_str.val));
    test::expect_eq(std::get<std::string>(kv_str.val), "hello");

    KeyValue kv_cstr("world");
    test::expect_true(std::holds_alternative<std::string>(kv_cstr.val));
    test::expect_eq(std::get<std::string>(kv_cstr.val), "world");

    std::println(std::cout,
                 "✓ SqliteError and KeyValue helpers work as expected");
  }

  // Test Database::copy_to snapshot/restore and guard conditions
  {
    Database src(":memory:");
    initialize_schema(src);
    JsonStore src_store(src);
    StarRepository(src_store).save(Star{1, "Sol"});

    Database snap(":memory:");
    src.copy_to(snap);
    StarRepository(src_store).save(Star{1, "MutatedSol"});
    snap.copy_to(src);
    test::expect_eq(
        test::require_value(StarRepository(src_store).find_by_number(1))
            .get_name(),
        "Sol");

    {
      auto ro = snap.create_read_only_scope();
      test::expect_throws<ReadOnlyError>([&] { src.copy_to(snap); });
    }
    src.begin_transaction();
    test::expect_throws<SqliteError>([&] { src.copy_to(snap); });
    src.rollback();
    std::println(std::cout, "✓ Database::copy_to snapshot and guards work");
  }

  // Test Statement bindings, reuse, accessors, and error/read-only guards
  {
    Database db(":memory:");
    initialize_schema(db);

    // Reject empty, whitespace/comment-only, and multi-statement SQL
    test::expect_throws<SqliteError>([&] { (void)db.prepare(""); });
    test::expect_throws<SqliteError>([&] { (void)db.prepare("   "); });
    test::expect_throws<SqliteError>([&] { (void)db.prepare("-- only"); });
    test::expect_throws<SqliteError>(
        [&] { (void)db.prepare("SELECT 1; SELECT 2;"); });
    test::expect_throws<SqliteError>([&] { (void)db.prepare("SELECT FROM"); });

    // Prepare write statement once and reuse across rows with reset()
    db.prepare("CREATE TABLE t_stmt(id INTEGER PRIMARY KEY AUTOINCREMENT, "
               "i INT NOT NULL, i64 INT NOT NULL, b INT NOT NULL, "
               "txt TEXT NOT NULL, oi INT, oi64 INT, opt_id INT) STRICT")
        .execute();

    auto ins =
        db.prepare("INSERT INTO t_stmt(i, i64, b, txt, oi, oi64, opt_id) "
                   "VALUES(?, ?, ?, ?, ?, ?, ?) RETURNING id");
    ins.bind_int(1, -42);
    ins.bind_int64(2, 5'000'000'000LL);
    ins.bind_bool(3, true);
    ins.bind_text(4, "");
    ins.bind_optional_int(5, std::nullopt);
    ins.bind_optional_int64(6, 9'000'000'000LL);
    ins.bind_optional_id(7, std::optional<player_t>{std::nullopt});
    test::expect_true(ins.step());
    const std::int64_t row1 = ins.column_int64(0);
    test::expect_eq(row1, 1);
    test::expect_false(ins.step());

    ins.reset();
    ins.bind_id(1, player_t{7});
    ins.bind_int64(2, 12);
    ins.bind_bool(3, false);
    ins.bind_text(4, std::string_view("a\0b", 3));
    ins.bind_optional_int(5, 99);
    ins.bind_optional_int64(6, std::nullopt);
    ins.bind_optional_id(7, std::optional<player_t>{player_t{3}});
    // execute() rejects a statement that yields a row (RETURNING)
    test::expect_throws<SqliteError>([&] { ins.execute(); });

    // Read back both rows (empty text is non-NULL; embedded NUL is preserved)
    auto sel = db.prepare(
        "SELECT id, i, i64, b, txt, oi, oi64, opt_id FROM t_stmt ORDER BY id");
    // Accessing columns before step() throws
    test::expect_throws<SqliteError>([&] { (void)sel.column_int(0); });

    test::expect_true(sel.step());
    test::expect_eq(sel.column_int64(0), 1);
    test::expect_eq(sel.column_int(1), -42);
    test::expect_eq(sel.column_int64(2), 5'000'000'000LL);
    test::expect_true(sel.column_bool(3));
    test::expect_false(sel.is_null(4));
    test::expect_eq(sel.column_text(4), "");
    test::expect_true(sel.is_null(5));
    test::expect_throws<SqliteError>([&] { (void)sel.column_int(5); });
    test::expect_false(sel.column_optional_int(5).has_value());
    test::expect_eq(sel.column_optional_int64(6), 9'000'000'000LL);
    test::expect_false(sel.column_optional_int(7).has_value());
    // Out-of-range column index and int32 overflow fail fast
    test::expect_throws<SqliteError>([&] { (void)sel.column_int(-1); });
    test::expect_throws<SqliteError>([&] { (void)sel.column_int(8); });
    test::expect_throws<SqliteError>([&] { (void)sel.column_int(2); });

    test::expect_true(sel.step());
    test::expect_eq(sel.column_int(1), 7);
    test::expect_false(sel.column_bool(3));
    test::expect_eq(sel.column_text(4), std::string("a\0b", 3));
    test::expect_eq(sel.column_optional_int(5), 99);
    test::expect_false(sel.column_optional_int64(6).has_value());
    test::expect_eq(sel.column_optional_int(7), 3);
    test::expect_false(sel.step());
    test::expect_throws<SqliteError>([&] { (void)sel.column_int(0); });

    // Out-of-range bind index, uint64 ID overflow, and reuse after step error
    auto ins_plain =
        db.prepare("INSERT INTO t_stmt(i, i64, b, txt) VALUES(?, ?, ?, ?)");
    test::expect_throws<SqliteError>([&] { ins_plain.bind_int(5, 1); });
    test::expect_throws<SqliteError>([&] {
      ins_plain.bind_id(1,
                        shipnum_t{std::numeric_limits<std::uint64_t>::max()});
    });
    ins_plain.reset();
    ins_plain.bind_null(1);
    ins_plain.bind_int64(2, 0);
    ins_plain.bind_bool(3, false);
    ins_plain.bind_text(4, "bad");
    test::expect_throws<SqliteError>([&] { ins_plain.execute(); });
    ins_plain.reset();
    ins_plain.bind_int(1, 3);
    ins_plain.bind_int64(2, 4);
    ins_plain.bind_bool(3, true);
    ins_plain.bind_text(4, "ok");
    ins_plain.execute();

    // ReadOnlyScope blocks writes (including RETURNING) but allows SELECT
    {
      auto ro = db.create_read_only_scope();
      ins.reset();
      ins.bind_int(1, 1);
      ins.bind_int64(2, 1);
      ins.bind_bool(3, false);
      ins.bind_text(4, "blocked");
      ins.bind_null(5);
      ins.bind_null(6);
      ins.bind_null(7);
      test::expect_throws<ReadOnlyError>([&] { (void)ins.step(); });

      auto ro_sel = db.prepare("SELECT COUNT(*) FROM t_stmt");
      test::expect_true(ro_sel.step());
      test::expect_eq(ro_sel.column_int(0), 3);
    }

    // Move semantics (moved_db outlives moved_stmt in reverse destruction
    // order)
    ins = db.prepare("SELECT 1");
    test::expect_true(ins.step());
    test::expect_eq(ins.column_int(0), 1);
    sel.reset();
    {
      Database moved_db = std::move(db);
      auto moved_stmt = std::move(sel);
      ins = moved_db.prepare("SELECT 1");
      ins_plain = moved_db.prepare("SELECT 1");
      test::expect_true(moved_stmt.step());
      test::expect_eq(moved_stmt.column_int(0), 1);
      // NOLINTBEGIN(bugprone-use-after-move)
      test::expect_throws<SqliteError>([&] { sel.reset(); });
      test::expect_throws<SqliteError>([&] { (void)db.prepare("SELECT 1"); });
      // NOLINTEND(bugprone-use-after-move)
      // Finalize outer statements before moved_db closes at scope exit
      db = std::move(moved_db);
    }
    std::println(std::cout, "✓ Statement wrapper works and enforces guards");
  }

  static_assert(!std::is_copy_constructible_v<Database>);
  static_assert(!std::is_copy_constructible_v<Statement>);
  static_assert(!std::is_copy_assignable_v<Statement>);
  static_assert(std::is_move_constructible_v<Statement>);
  static_assert(std::is_move_assignable_v<Statement>);
  static_assert(!std::is_copy_assignable_v<Database>);
  static_assert(std::is_move_constructible_v<Database>);
  static_assert(std::is_move_assignable_v<Database>);
  static_assert(!std::is_copy_constructible_v<Database::ReadOnlyScope>);
  static_assert(!std::is_copy_assignable_v<Database::ReadOnlyScope>);
  static_assert(std::is_move_constructible_v<Database::ReadOnlyScope>);
  static_assert(!std::is_move_assignable_v<Database::ReadOnlyScope>);
  []<typename DRO = Database::ReadOnlyScope> {
    static_assert(!requires(DRO& a, DRO&& b) { a = std::move(b); });
  }();

  std::println(std::cout, "\nAll Database tests passed!");
  return 0;
}
