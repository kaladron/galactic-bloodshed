// SPDX-License-Identifier: Apache-2.0

/// \file json_store_test.cc
/// \brief Unit tests for JsonStore JSON serialization and SQLite CRUD
/// operations.

import dallib;
import test;
import std;

int main() {
  std::println(std::cout, "Testing JsonStore class...");

  // Create in-memory database and initialize canonical schema
  Database db(":memory:");
  initialize_schema(db);

  JsonStore store(db);

  // Store and retrieve JSON
  {
    std::string json = R"({"name": "test", "value": 42})";
    bool stored = store.store("tbl_star", 1, json);
    test::expect_true(stored);
    std::println(std::cout, "✓ Can store JSON");

    auto retrieved = test::require_value(store.retrieve("tbl_star", 1));
    test::expect_eq(retrieved, json);
    std::println(std::cout, "✓ Can retrieve JSON");
  }

  // Update existing entry
  {
    std::string json_v2 = R"({"name": "test", "value": 100})";
    bool stored = store.store("tbl_star", 1, json_v2);
    test::expect_true(stored);

    auto retrieved = test::require_value(store.retrieve("tbl_star", 1));
    test::expect_eq(retrieved, json_v2);
    std::println(std::cout, "✓ Can update existing entry");
  }

  // Store multiple entries
  {
    store.store("tbl_star", 2, R"({"id": 2})");
    store.store("tbl_star", 3, R"({"id": 3})");
    store.store("tbl_star", 5, R"({"id": 5})");  // Gap at 4

    auto ids = store.list_ids("tbl_star");
    test::expect_eq(ids.size(), 4);
    test::expect_eq(ids[0], 1);
    test::expect_eq(ids[1], 2);
    test::expect_eq(ids[2], 3);
    test::expect_eq(ids[3], 5);
    std::println(std::cout, "✓ Can list all IDs");
  }

  // Find next available ID (monotonic high-water-mark)
  {
    auto next_id = store.find_next_available_id("tbl_star");
    test::expect_eq(next_id, 6);  // Next ID after max (5), ignoring gap at 4
    std::println(std::cout, "✓ Monotonic ID allocation returns max + 1 (6)");

    store.store("tbl_star", 6, R"({"id": 6})");

    next_id = store.find_next_available_id("tbl_star");
    test::expect_eq(next_id, 7);
    std::println(std::cout,
                 "✓ After inserting 6, returns next ID after max (7)");
  }

  // Remove entry
  {
    bool removed = store.remove("tbl_star", 2);
    test::expect_true(removed);

    auto retrieved = store.retrieve("tbl_star", 2);
    test::expect_false(retrieved.has_value());
    std::println(std::cout, "✓ Can remove entry");

    // Monotonic allocation does not reuse deleted gap at 2
    auto next_id = store.find_next_available_id("tbl_star");
    test::expect_eq(next_id, 7);
    std::println(std::cout,
                 "✓ Monotonic ID allocation does not reuse removed slot (7)");
  }

  // Multi-key operations (composite keys)
  {
    // Ensure parent star exists for composite planet key (star_id = 10)
    store.store("tbl_star", 10, R"({"star_id": 10, "name": "Sol"})");

    // Store with composite key
    std::vector<std::pair<std::string, KeyValue>> keys = {{"star_id", 10},
                                                          {"planet_order", 3}};
    std::string json = R"({"type": "planet", "name": "Earth"})";

    bool stored = store.store_multi("tbl_planet", keys, json);
    test::expect_true(stored);
    std::println(std::cout, "✓ Can store with composite key");

    // Retrieve with composite key
    auto retrieved =
        test::require_value(store.retrieve_multi("tbl_planet", keys));
    test::expect_eq(retrieved, json);
    std::println(std::cout, "✓ Can retrieve with composite key");

    // Store another entry with same star but different planet
    keys = {{"star_id", 10}, {"planet_order", 5}};
    stored = store.store_multi("tbl_planet", keys,
                               R"({"type": "planet", "name": "Mars"})");
    test::expect_true(stored);

    // Verify we can retrieve both
    keys = {{"star_id", 10}, {"planet_order", 3}};
    retrieved = test::require_value(store.retrieve_multi("tbl_planet", keys));
    test::expect_contains(retrieved, "Earth");

    keys = {{"star_id", 10}, {"planet_order", 5}};
    retrieved = test::require_value(store.retrieve_multi("tbl_planet", keys));
    test::expect_contains(retrieved, "Mars");
    std::println(std::cout,
                 "✓ Multiple entries with composite keys work correctly");
  }

  // Empty table behavior
  {
    // find_next_available_id should return 1 for empty table (tbl_ship)
    const auto next_id = store.find_next_available_id("tbl_ship");
    test::expect_eq(next_id, 1);
    std::println(std::cout, "✓ Empty table returns ID 1");

    auto ids = store.list_ids("tbl_ship");
    test::expect_true(ids.empty());
    std::println(std::cout, "✓ Empty table returns empty ID list");
  }

  // Non-existent key lookups
  {
    auto non_existent = store.retrieve("tbl_star", 9999);
    test::expect_false(non_existent.has_value());
    std::println(std::cout, "✓ retrieve on non-existent key returns nullopt");

    std::vector<std::pair<std::string, KeyValue>> non_existent_keys = {
        {"star_id", 999}, {"planet_order", 999}};
    auto non_existent_multi =
        store.retrieve_multi("tbl_planet", non_existent_keys);
    test::expect_false(non_existent_multi.has_value());
    std::println(
        std::cout,
        "✓ retrieve_multi on non-existent composite key returns nullopt");

    // Empty keys vector returns nullopt
    std::vector<std::pair<std::string, KeyValue>> empty_keys;
    auto empty_result = store.retrieve_multi("tbl_planet", empty_keys);
    test::expect_false(empty_result.has_value());
    std::println(std::cout, "✓ retrieve_multi with empty keys returns nullopt");
  }

  // Update overwrite on composite keys
  {
    std::vector<std::pair<std::string, KeyValue>> keys = {{"star_id", 10},
                                                          {"planet_order", 3}};
    std::string updated_json =
        R"({"type": "planet", "name": "Earth v2", "popn": 5000})";

    bool stored = store.store_multi("tbl_planet", keys, updated_json);
    test::expect_true(stored);

    auto retrieved =
        test::require_value(store.retrieve_multi("tbl_planet", keys));
    test::expect_eq(retrieved, updated_json);
    std::println(std::cout,
                 "✓ store_multi overwrites existing composite key entry");
  }

  // Transaction rollback with JsonStore
  {
    db.begin_transaction();
    bool stored = store.store("tbl_star", 888, R"({"trans": "temporary"})");
    test::expect_true(stored);
    test::expect_true(store.retrieve("tbl_star", 888).has_value());

    db.rollback();
    auto retrieved = store.retrieve("tbl_star", 888);
    test::expect_false(retrieved.has_value());
    std::println(std::cout,
                 "✓ JsonStore respects database transaction rollback");
  }

  // Dedicated JSON table for filtered query and 64-bit ID JsonStore tests
  db.prepare("CREATE TABLE t_json("
             "id INTEGER PRIMARY KEY AUTOINCREMENT CHECK (id >= 1), "
             "data TEXT NOT NULL CHECK (json_valid(data)), "
             "type INT GENERATED ALWAYS AS (json_extract(data, '$.type')) "
             "STORED, "
             "timestamp INT GENERATED ALWAYS AS "
             "(json_extract(data, '$.timestamp')) STORED)")
      .execute();

  // Filtered retrieve_where, count_where, and remove_where
  {
    store.store("t_json", 1,
                R"({"id":1,"type":1,"message":"War","timestamp":100})");
    store.store("t_json", 2,
                R"({"id":2,"type":1,"message":"Skirmish","timestamp":200})");
    store.store("t_json", 3,
                R"({"id":3,"type":2,"message":"Treaty","timestamp":300})");

    test::expect_eq(store.count_where("t_json"), 3);
    test::expect_eq(store.count_where("t_json", "type = ?", {1}), 2);

    auto filtered = store.retrieve_where(
        "t_json", "type = ? AND id > ? ORDER BY timestamp ASC", {1, 1});
    test::expect_eq(filtered.size(), 1u);
    test::expect_contains(filtered[0], "Skirmish");

    test::expect_true(store.remove_where("t_json", "type = ?", {1}));
    test::expect_eq(store.count_where("t_json"), 1);

    test::expect_true(store.remove_where("t_json"));
    test::expect_eq(store.count_where("t_json"), 0);
    std::println(
        std::cout,
        "✓ retrieve_where, count_where, and remove_where work correctly");
  }

  // Database error handling (SqliteError exception)
  {
    test::expect_throws<SqliteError>(
        [&] { store.retrieve("non_existent_table", 1); });
    std::println(std::cout,
                 "✓ SqliteError thrown on non-existent table retrieve");

    test::expect_throws<SqliteError>(
        [&] { store.store("non_existent_table", 1, R"({"test": 1})"); });
    std::println(std::cout, "✓ SqliteError thrown on non-existent table store");
  }

  // 64-bit ID preservation in list_ids() and query_ids() (including values
  // that would wrap negative or truncate if read via 32-bit sqlite3_column_int)
  {
    constexpr std::int64_t wrap_neg_id = 3'000'000'000LL;
    constexpr std::int64_t trunc_pos_id = 5'000'000'000LL;
    test::expect_true(
        store.store("t_json", wrap_neg_id, R"({"type":1,"timestamp":100})"));
    test::expect_true(
        store.store("t_json", trunc_pos_id, R"({"type":1,"timestamp":200})"));
    const auto all_ids = store.list_ids("t_json");
    test::expect_eq(all_ids.size(), 2u);
    test::expect_eq(all_ids[0], wrap_neg_id);
    test::expect_eq(all_ids[1], trunc_pos_id);

    const auto queried_ids =
        store.query_ids("t_json", "type = ? ORDER BY id", {1});
    test::expect_eq(queried_ids.size(), 2u);
    test::expect_eq(queried_ids[0], wrap_neg_id);
    test::expect_eq(queried_ids[1], trunc_pos_id);

    test::expect_true(store.remove("t_json", wrap_neg_id));
    test::expect_true(store.remove("t_json", trunc_pos_id));
  }

  // ReadOnlyScope blocks all 4 write methods and Database::optimize across
  // all JsonStore instances on the connection
  {
    JsonStore second_store(db);
    const auto before = db.total_changes();
    test::expect_false(store.is_read_only());
    {
      auto outer = store.create_read_only_scope();
      auto moved = std::move(outer);
      test::expect_true(db.is_read_only());
      test::expect_true(store.is_read_only());
      test::expect_true(second_store.is_read_only());
      test::expect_true(store.retrieve("tbl_star", 1).has_value());
      test::expect_eq(store.count_where("t_json"), 0);
      test::expect_throws<ReadOnlyError>([&] { db.optimize(); });
      test::expect_throws<ReadOnlyError>(
          [&] { store.store("tbl_star", 77, R"({"id":77})"); });
      test::expect_throws<ReadOnlyError>([&] {
        store.store_multi("tbl_planet", {{"star_id", 10}, {"planet_order", 9}},
                          R"({"name":"Blocked"})");
      });
      test::expect_throws<ReadOnlyError>([&] { store.remove("tbl_star", 1); });
      test::expect_throws<ReadOnlyError>(
          [&] { second_store.remove_where("tbl_star", "id = ?", {1}); });
      test::expect_eq(db.total_changes(), before);
    }
    test::expect_false(store.is_read_only());
    test::expect_true(store.store("tbl_star", 77, R"({"id":77})"));
  }

  // query_ids_recursive traverses arbitrary carrier depth, honors optional
  // child_where, and terminates with deduplicated sorted IDs on cycles.
  {
    Database tree_db(":memory:");
    initialize_schema(tree_db);
    JsonStore tree_store(tree_db);
    tree_store.store("tbl_race", 1, "{}");
    tree_store.store("tbl_race", 2, "{}");
    tree_store.store("tbl_star", 1, "{}");
    tree_store.store("tbl_star", 2, "{}");
    tree_store.store(
        "tbl_ship", 1,
        R"({"owner":1,"location":{"kind":"spaceborne","frame":{"kind":"in_star","star":1},"order":{"kind":"none"}},"alive":1})");
    tree_store.store(
        "tbl_ship", 2,
        R"({"owner":1,"location":{"kind":"berthed","carrier":1},"alive":1})");
    tree_store.store(
        "tbl_ship", 3,
        R"({"owner":2,"location":{"kind":"berthed","carrier":2},"alive":1})");
    tree_store.store(
        "tbl_ship", 4,
        R"({"owner":1,"location":{"kind":"spaceborne","frame":{"kind":"in_star","star":2},"order":{"kind":"none"}},"alive":1})");
    tree_store.store(
        "tbl_ship", 5,
        R"({"owner":1,"location":{"kind":"berthed","carrier":4},"alive":1})");
    tree_store.store(
        "tbl_ship", 6,
        R"({"owner":1,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}},"alive":1})");
    tree_store.store(
        "tbl_ship", 7,
        R"({"owner":1,"location":{"kind":"berthed","carrier":6},"alive":1})");

    const std::array<KeyValue, 1> star1{1};
    const std::array<KeyValue, 1> star99{99};
    test::expect_eq(tree_store.query_ids_recursive("tbl_ship", "orbit_star = ?",
                                                   "carrier_id", {}, star1),
                    (std::vector<std::int64_t>{1, 2, 3}));
    test::expect_eq(tree_store.query_ids_recursive("tbl_ship", "orbit_star = ?",
                                                   "carrier_id", "owner = 1",
                                                   star1),
                    (std::vector<std::int64_t>{1, 2}));
    test::expect_true(tree_store
                          .query_ids_recursive("tbl_ship", "orbit_star = ?",
                                               "carrier_id", "alive = 1",
                                               star99)
                          .empty());

    // Self-cycle terminates via UNION deduplication
    tree_store.store(
        "tbl_ship", 10,
        R"({"owner":1,"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}},"alive":1})");
    tree_store.store(
        "tbl_ship", 11,
        R"({"owner":1,"location":{"kind":"berthed","carrier":10},"alive":1})");
    tree_store.store(
        "tbl_ship", 10,
        R"({"owner":1,"location":{"kind":"berthed","carrier":11},"alive":1})");
    const std::array<KeyValue, 1> seed10{10};
    test::expect_eq(tree_store.query_ids_recursive("tbl_ship", "id = ?",
                                                   "carrier_id", {}, seed10),
                    (std::vector<std::int64_t>{10, 11}));
  }

  std::println(std::cout, "\nAll JsonStore tests passed!");
  return 0;
}
