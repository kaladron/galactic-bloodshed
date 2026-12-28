// SPDX-License-Identifier: Apache-2.0

/// \file json_store.cc
/// \brief Key-value JSON document persistence backed by SQLite3 tables.

module;

#include <sqlite3.h>

import std;

module dallib;

import :impl;

namespace {
void bind_key(sqlite3_stmt* stmt, const KeyValue& key, int idx = 1) {
  std::visit(
      [stmt, idx](auto&& v) {
        using V = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<V, std::uint32_t> ||
                      std::is_same_v<V, std::int32_t>) {
          sqlite3_bind_int(stmt, idx, static_cast<int>(v));
        } else if constexpr (std::is_same_v<V, std::uint64_t> ||
                             std::is_same_v<V, std::int64_t>) {
          sqlite3_bind_int64(stmt, idx, static_cast<sqlite3_int64>(v));
        } else if constexpr (std::is_same_v<V, double>) {
          sqlite3_bind_double(stmt, idx, v);
        } else if constexpr (std::is_same_v<V, std::string>) {
          sqlite3_bind_text(stmt, idx, v.c_str(), -1, SQLITE_TRANSIENT);
        }
      },
      key.val);
}

void bind_keys(sqlite3_stmt* stmt,
               std::span<const std::pair<std::string, KeyValue>> keys) {
  for (std::size_t i = 0; i < keys.size(); ++i) {
    bind_key(stmt, keys[i].second, static_cast<int>(i + 1));
  }
}

void bind_params(sqlite3_stmt* stmt, std::span<const KeyValue> params) {
  for (std::size_t i = 0; i < params.size(); ++i) {
    bind_key(stmt, params[i], static_cast<int>(i + 1));
  }
}

struct SqliteStmtDeleter {
  void operator()(sqlite3_stmt* stmt) const {
    sqlite3_finalize(stmt);
  }
};

using SqliteStmtPtr = std::unique_ptr<sqlite3_stmt, SqliteStmtDeleter>;

SqliteStmtPtr prepare_table_stmt(sqlite3* conn, std::string_view table,
                                 const std::string& sql) {
  sqlite3_stmt* stmt = nullptr;
  const int rc = sqlite3_prepare_v2(conn, sql.c_str(), -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw SqliteError(std::format("SQLite prepare error in table '{}': {}",
                                  table, sqlite3_errmsg(conn)),
                      rc);
  }
  return SqliteStmtPtr(stmt);
}
}  // namespace

JsonStore::JsonStore(Database& database) : db(database) {}

namespace {
void require_writable(const JsonStore& store, std::string_view op,
                      std::string_view table) {
  if (store.is_read_only()) {
    throw ReadOnlyError(
        std::format("ReadOnlyScope blocked {} on '{}'", op, table));
  }
}
}  // namespace

bool JsonStore::store(std::string_view table, const KeyValue& id,
                      std::string_view json) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }
  require_writable(*this, "store", table);

  std::string sql =
      std::format("INSERT INTO {} (id, data) VALUES (?, ?) "
                  "ON CONFLICT(id) DO UPDATE SET data = excluded.data",
                  table);

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db.impl_->conn, sql.c_str(), -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw SqliteError(std::format("SQLite prepare error in table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      rc);
  }

  bind_key(stmt, id);
  sqlite3_bind_text(stmt, 2, json.data(), static_cast<int>(json.size()),
                    SQLITE_TRANSIENT);

  rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);

  if (rc != SQLITE_DONE) {
    throw SqliteError(std::format("SQLite step error storing to table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      rc);
  }

  return true;
}

std::optional<std::string> JsonStore::retrieve(std::string_view table,
                                               const KeyValue& id) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }

  std::string sql = std::format("SELECT data FROM {} WHERE id = ?", table);

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db.impl_->conn, sql.c_str(), -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw SqliteError(std::format("SQLite prepare error in table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      rc);
  }

  bind_key(stmt, id);

  int step_rc = sqlite3_step(stmt);
  std::optional<std::string> result;

  if (step_rc == SQLITE_ROW) {
    const char* data =
        reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    if (data) {
      result = std::string(data);
    }
  } else if (step_rc != SQLITE_DONE) {
    sqlite3_finalize(stmt);
    throw SqliteError(std::format("SQLite step error querying table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      step_rc);
  }

  sqlite3_finalize(stmt);
  return result;
}

bool JsonStore::remove(std::string_view table, const KeyValue& id) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }
  require_writable(*this, "remove", table);

  std::string sql = std::format("DELETE FROM {} WHERE id = ?", table);

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db.impl_->conn, sql.c_str(), -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw SqliteError(std::format("SQLite prepare error in table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      rc);
  }

  bind_key(stmt, id);

  rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);

  if (rc != SQLITE_DONE) {
    throw SqliteError(
        std::format("SQLite step error deleting from table '{}': {}", table,
                    sqlite3_errmsg(db.impl_->conn)),
        rc);
  }

  return true;
}

std::vector<std::int64_t> JsonStore::list_ids(std::string_view table) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }

  std::vector<std::int64_t> ids;
  std::string sql = std::format("SELECT id FROM {} ORDER BY id", table);

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db.impl_->conn, sql.c_str(), -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw SqliteError(std::format("SQLite prepare error in table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      rc);
  }

  int step_rc = sqlite3_step(stmt);
  while (step_rc == SQLITE_ROW) {
    ids.push_back(sqlite3_column_int64(stmt, 0));
    step_rc = sqlite3_step(stmt);
  }

  if (step_rc != SQLITE_DONE) {
    sqlite3_finalize(stmt);
    throw SqliteError(
        std::format("SQLite step error listing IDs in table '{}': {}", table,
                    sqlite3_errmsg(db.impl_->conn)),
        step_rc);
  }

  sqlite3_finalize(stmt);
  return ids;
}

std::int64_t JsonStore::find_next_available_id(std::string_view table) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }

  std::string sql = std::format(R"(
    SELECT MAX(
      IFNULL((SELECT MAX(id) FROM {}), 0),
      IFNULL((SELECT seq FROM sqlite_sequence WHERE name = '{}'), 0)
    ) + 1
  )",
                                table, table);

  auto stmt = prepare_table_stmt(db.impl_->conn, table, sql);

  std::int64_t result = 1;  // Default if no rows exist
  const int step_rc = sqlite3_step(stmt.get());
  if (step_rc == SQLITE_ROW) {
    result = sqlite3_column_int64(stmt.get(), 0);
  } else if (step_rc != SQLITE_DONE) {
    throw SqliteError(
        std::format(
            "SQLite step error in find_next_available_id for table '{}': {}",
            table, sqlite3_errmsg(db.impl_->conn)),
        step_rc);
  }

  return result;
}

bool JsonStore::store_multi(
    std::string_view table,
    std::span<const std::pair<std::string, KeyValue>> keys,
    std::string_view json) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }
  require_writable(*this, "store_multi", table);
  if (keys.empty()) return false;

  std::string key_columns;
  std::string placeholders;
  for (std::size_t i = 0; i < keys.size(); ++i) {
    if (i > 0) {
      key_columns += ", ";
      placeholders += ", ";
    }
    key_columns += keys[i].first;
    placeholders += "?";
  }
  std::string columns = key_columns + ", data";
  placeholders += ", ?";

  std::string sql =
      std::format("INSERT INTO {} ({}) VALUES ({}) "
                  "ON CONFLICT({}) DO UPDATE SET data = excluded.data",
                  table, columns, placeholders, key_columns);

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db.impl_->conn, sql.c_str(), -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw SqliteError(std::format("SQLite prepare error in table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      rc);
  }

  bind_keys(stmt, keys);
  sqlite3_bind_text(stmt, static_cast<int>(keys.size() + 1), json.data(),
                    static_cast<int>(json.size()), SQLITE_TRANSIENT);

  rc = sqlite3_step(stmt);
  sqlite3_finalize(stmt);

  if (rc != SQLITE_DONE) {
    throw SqliteError(
        std::format("SQLite step error storing multi to table '{}': {}", table,
                    sqlite3_errmsg(db.impl_->conn)),
        rc);
  }

  return true;
}

std::optional<std::string> JsonStore::retrieve_multi(
    std::string_view table,
    std::span<const std::pair<std::string, KeyValue>> keys) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }
  if (keys.empty()) return std::nullopt;

  std::string where;
  for (std::size_t i = 0; i < keys.size(); ++i) {
    if (i > 0) where += " AND ";
    where += std::format("{} = ?", keys[i].first);
  }

  std::string sql = std::format("SELECT data FROM {} WHERE {}", table, where);

  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(db.impl_->conn, sql.c_str(), -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw SqliteError(std::format("SQLite prepare error in table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      rc);
  }

  bind_keys(stmt, keys);

  int step_rc = sqlite3_step(stmt);
  std::optional<std::string> result;

  if (step_rc == SQLITE_ROW) {
    const char* data =
        reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    if (data) {
      result = std::string(data);
    }
  } else if (step_rc != SQLITE_DONE) {
    sqlite3_finalize(stmt);
    throw SqliteError(std::format("SQLite step error querying table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      step_rc);
  }

  sqlite3_finalize(stmt);
  return result;
}

namespace {

std::vector<std::int64_t> execute_id_query(sqlite3* conn,
                                           std::string_view table,
                                           const std::string& sql,
                                           std::span<const KeyValue> params) {
  auto stmt = prepare_table_stmt(conn, table, sql);
  bind_params(stmt.get(), params);

  std::vector<std::int64_t> ids;
  int rc = SQLITE_OK;
  while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
    ids.push_back(sqlite3_column_int64(stmt.get(), 0));
  }

  if (rc != SQLITE_DONE) {
    throw SqliteError(std::format("SQLite step error in table '{}': {}", table,
                                  sqlite3_errmsg(conn)),
                      rc);
  }

  return ids;
}

}  // namespace

std::vector<std::int64_t>
JsonStore::query_ids(std::string_view table, std::string_view where_clause,
                     std::span<const KeyValue> params) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }
  const std::string sql =
      std::format("SELECT id FROM {} WHERE {}", table, where_clause);
  return execute_id_query(db.impl_->conn, table, sql, params);
}

std::vector<std::int64_t> JsonStore::query_ids_recursive(
    std::string_view table, std::string_view seed_where,
    std::string_view parent_column, std::string_view child_where,
    std::span<const KeyValue> params) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }
  // UNION deduplicates IDs and guarantees finite termination even on cycles.
  const std::string sql =
      child_where.empty()
          ? std::format("WITH RECURSIVE tree(id) AS ("
                        "SELECT id FROM {} WHERE {} "
                        "UNION "
                        "SELECT child.id FROM {} child "
                        "JOIN tree parent ON child.{} = parent.id) "
                        "SELECT id FROM tree ORDER BY id",
                        table, seed_where, table, parent_column)
          : std::format("WITH RECURSIVE tree(id) AS ("
                        "SELECT id FROM {} WHERE {} "
                        "UNION "
                        "SELECT child.id FROM {} child "
                        "JOIN tree parent ON child.{} = parent.id "
                        "WHERE {}) "
                        "SELECT id FROM tree ORDER BY id",
                        table, seed_where, table, parent_column, child_where);
  return execute_id_query(db.impl_->conn, table, sql, params);
}

std::vector<std::string>
JsonStore::retrieve_where(std::string_view table, std::string_view where_clause,
                          std::span<const KeyValue> params) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }

  const std::string sql =
      where_clause.empty()
          ? std::format("SELECT data FROM {}", table)
          : std::format("SELECT data FROM {} WHERE {}", table, where_clause);
  auto stmt = prepare_table_stmt(db.impl_->conn, table, sql);
  bind_params(stmt.get(), params);

  std::vector<std::string> results;
  int rc = SQLITE_OK;
  while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
    if (const auto* data =
            reinterpret_cast<const char*>(sqlite3_column_text(stmt.get(), 0))) {
      results.emplace_back(data);
    }
  }

  if (rc != SQLITE_DONE) {
    throw SqliteError(std::format("SQLite step error querying table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      rc);
  }

  return results;
}

bool JsonStore::remove_where(std::string_view table,
                             std::string_view where_clause,
                             std::span<const KeyValue> params) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }
  require_writable(*this, "remove_where", table);

  const std::string sql =
      where_clause.empty()
          ? std::format("DELETE FROM {}", table)
          : std::format("DELETE FROM {} WHERE {}", table, where_clause);
  auto stmt = prepare_table_stmt(db.impl_->conn, table, sql);
  bind_params(stmt.get(), params);

  const int rc = sqlite3_step(stmt.get());
  if (rc != SQLITE_DONE) {
    throw SqliteError(
        std::format("SQLite step error deleting from table '{}': {}", table,
                    sqlite3_errmsg(db.impl_->conn)),
        rc);
  }

  return true;
}

int JsonStore::count_where(std::string_view table,
                           std::string_view where_clause,
                           std::span<const KeyValue> params) {
  if (!db.is_open()) {
    throw SqliteError("Database connection is not open");
  }

  const std::string sql = where_clause.empty()
                              ? std::format("SELECT COUNT(*) FROM {}", table)
                              : std::format("SELECT COUNT(*) FROM {} WHERE {}",
                                            table, where_clause);
  auto stmt = prepare_table_stmt(db.impl_->conn, table, sql);
  bind_params(stmt.get(), params);

  const int rc = sqlite3_step(stmt.get());
  if (rc == SQLITE_ROW) {
    return sqlite3_column_int(stmt.get(), 0);
  }
  if (rc != SQLITE_DONE) {
    throw SqliteError(std::format("SQLite step error counting table '{}': {}",
                                  table, sqlite3_errmsg(db.impl_->conn)),
                      rc);
  }
  return 0;
}
