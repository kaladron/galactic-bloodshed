// SPDX-License-Identifier: Apache-2.0

/// \file database.cc
/// \brief SQLite3 database connection and transaction management.

module;

#include <sqlite3.h>

import std;

module dallib;

import :impl;

namespace {
struct SqliteDeleter {
  void operator()(char* ptr) const {
    sqlite3_free(ptr);
  }
  void operator()(sqlite3_stmt* stmt) const {
    sqlite3_finalize(stmt);
  }
};

using SqliteErrorPtr = std::unique_ptr<char, SqliteDeleter>;
using SqliteStmtPtr = std::unique_ptr<sqlite3_stmt, SqliteDeleter>;

void exec_sql(sqlite3* db, const char* sql, const char* action_name) {
  char* raw_errmsg = nullptr;
  int rc = sqlite3_exec(db, sql, nullptr, nullptr, &raw_errmsg);
  SqliteErrorPtr errmsg(raw_errmsg);
  if (rc != SQLITE_OK) {
    std::string error = errmsg ? errmsg.get() : "Unknown error";
    throw SqliteError(std::format("{}: {}", action_name, error), rc);
  }
}

SqliteStmtPtr prepare_stmt(sqlite3* conn, const char* sql) {
  sqlite3_stmt* stmt = nullptr;
  int rc = sqlite3_prepare_v2(conn, sql, -1, &stmt, nullptr);
  if (rc != SQLITE_OK) {
    throw SqliteError(
        std::format("SQLite prepare error: {}", sqlite3_errmsg(conn)), rc);
  }
  return SqliteStmtPtr(stmt);
}

// Configure SQLite connection flags that fail fast on SQL coding errors and
// block unsafe schema-level operations.
void apply_db_config(sqlite3* db) {
  struct DbConfigOption {
    int op;
    int value;
    std::string_view name;
  };
  constexpr std::array<DbConfigOption, 4> options{{
      {SQLITE_DBCONFIG_DQS_DML, 0, "DQS_DML"},
      {SQLITE_DBCONFIG_DQS_DDL, 0, "DQS_DDL"},
      {SQLITE_DBCONFIG_DEFENSIVE, 1, "DEFENSIVE"},
      {SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, "TRUSTED_SCHEMA"},
  }};
  for (const auto& [op, value, name] : options) {
    int actual = -1;
    const int rc = sqlite3_db_config(db, op, value, &actual);
    if (rc != SQLITE_OK || actual != value) {
      throw SqliteError(
          std::format("Failed to set SQLITE_DBCONFIG_{} to {}: {}", name, value,
                      sqlite3_errmsg(db)),
          rc);
    }
  }
}

// Apply connection pragmas for foreign-key enforcement, WAL mode, and caching.
void apply_pragmas(sqlite3* db) {
  const char* pragmas[] = {
      "PRAGMA foreign_keys = ON;",       "PRAGMA journal_mode = WAL;",
      "PRAGMA synchronous = NORMAL;",    "PRAGMA temp_store = MEMORY;",
      "PRAGMA mmap_size = 30000000000;", "PRAGMA page_size = 4096;",
      "PRAGMA cache_size = -64000;",  // 64MB cache
  };

  for (const char* pragma : pragmas) {
    exec_sql(db, pragma, "Failed to apply pragma");
  }
}
}  // namespace

Database::Database(const std::string& path)
    : impl_(std::make_unique<DatabaseImpl>()) {
  int rc = sqlite3_open(path.c_str(), &impl_->conn);
  if (rc != SQLITE_OK) {
    std::string error =
        impl_->conn ? sqlite3_errmsg(impl_->conn) : "Unknown error";
    impl_.reset();
    throw SqliteError(
        std::format("Failed to open database '{}': {}", path, error), rc);
  }

  // Apply SQLite connection hardening and pragmas for performance and safety
  try {
    apply_db_config(impl_->conn);
    apply_pragmas(impl_->conn);
  } catch (...) {
    impl_.reset();
    throw;
  }
}

Database::~Database() = default;

Database::Database(Database&& other) noexcept = default;

Database& Database::operator=(Database&& other) noexcept = default;

bool Database::is_open() const noexcept {
  return impl_ && impl_->conn != nullptr;
}

Database::ReadOnlyScope::ReadOnlyScope(Database& db) noexcept : db_(&db) {
  if (db_->impl_) {
    ++db_->impl_->read_only_depth;
  }
}

Database::ReadOnlyScope::~ReadOnlyScope() noexcept {
  if (db_ && db_->impl_) {
    --db_->impl_->read_only_depth;
  }
}

Database::ReadOnlyScope::ReadOnlyScope(ReadOnlyScope&& other) noexcept
    : db_(std::exchange(other.db_, nullptr)) {}

bool Database::is_read_only() const noexcept {
  return impl_ && impl_->read_only_depth > 0;
}

std::int64_t Database::total_changes() const noexcept {
  if (!is_open()) {
    return 0;
  }
  return sqlite3_total_changes64(impl_->conn);
}

void Database::execute_sql(const char* sql, const char* action_name) {
  if (!is_open()) {
    throw SqliteError("Database connection is not open");
  }
  exec_sql(impl_->conn, sql, action_name);
}

void Database::begin_transaction() {
  if (!is_open()) {
    throw SqliteError("Database not open");
  }
  if (is_in_transaction()) {
    throw SqliteError(
        "Transaction already active (transactions are not reentrant)");
  }
  exec_sql(impl_->conn, "BEGIN TRANSACTION", "Failed to begin transaction");
}

void Database::commit() {
  if (!is_open()) {
    throw SqliteError("Database not open");
  }
  exec_sql(impl_->conn, "COMMIT", "Failed to commit transaction");
}

void Database::rollback() {
  if (!is_open()) {
    throw SqliteError("Database not open");
  }
  exec_sql(impl_->conn, "ROLLBACK", "Failed to rollback transaction");
}

bool Database::is_in_transaction() const {
  if (!is_open()) {
    return false;
  }
  return sqlite3_get_autocommit(impl_->conn) == 0;
}

void Database::optimize() {
  if (!is_open()) {
    throw SqliteError("Database not open");
  }
  if (is_read_only()) {
    throw ReadOnlyError("ReadOnlyScope blocked Database::optimize");
  }
  exec_sql(impl_->conn, "PRAGMA optimize;", "Failed to optimize database");
}

void Database::copy_to(Database& dst) const {
  if (!is_open() || !dst.is_open()) {
    throw SqliteError("Database connection is not open");
  }
  if (dst.is_read_only()) {
    throw ReadOnlyError("ReadOnlyScope blocked Database::copy_to");
  }
  if (is_in_transaction() || dst.is_in_transaction()) {
    throw SqliteError("Cannot copy database while a transaction is active");
  }
  if (this == &dst) {
    return;
  }

  sqlite3_backup* backup =
      sqlite3_backup_init(dst.impl_->conn, "main", impl_->conn, "main");
  if (!backup) {
    throw SqliteError(std::format("Failed to init SQLite backup: {}",
                                  sqlite3_errmsg(dst.impl_->conn)),
                      sqlite3_errcode(dst.impl_->conn));
  }
  const int step_rc = sqlite3_backup_step(backup, -1);
  const int finish_rc = sqlite3_backup_finish(backup);
  if (step_rc != SQLITE_DONE || finish_rc != SQLITE_OK) {
    throw SqliteError(std::format("Failed to copy SQLite database: {}",
                                  sqlite3_errmsg(dst.impl_->conn)),
                      finish_rc != SQLITE_OK ? finish_rc : step_rc);
  }
}

int Database::count_non_asteroid_planets() {
  if (!is_open()) {
    throw SqliteError("Database connection is not open");
  }
  sqlite3* conn = impl_->conn;

  // 1 = PlanetType::ASTEROID (pinned in gb/entities/domain_types.cppm).
  const char* sql = "SELECT COUNT(*) FROM tbl_planet WHERE "
                    "json_extract(data, '$.type') != 1";

  SqliteStmtPtr stmt = prepare_stmt(conn, sql);

  int count = 0;
  int step_rc = sqlite3_step(stmt.get());
  if (step_rc == SQLITE_ROW) {
    count = sqlite3_column_int(stmt.get(), 0);
  } else if (step_rc != SQLITE_DONE) {
    throw SqliteError(
        std::format("SQLite step error counting non-asteroid planets: {}",
                    sqlite3_errmsg(conn)),
        step_rc);
  }

  return count;
}

Statement Database::prepare(std::string_view sql) {
  if (!is_open()) {
    throw SqliteError("Database connection is not open");
  }
  if (sql.empty()) {
    throw SqliteError("SQLite prepare error: empty SQL statement");
  }
  if (sql.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
    throw SqliteError("SQLite prepare error: SQL statement exceeds int limit");
  }

  sqlite3_stmt* raw_stmt = nullptr;
  const char* tail = nullptr;
  const int rc = sqlite3_prepare_v2(
      impl_->conn, sql.data(), static_cast<int>(sql.size()), &raw_stmt, &tail);
  if (rc != SQLITE_OK) {
    throw SqliteError(
        std::format("SQLite prepare error: {}", sqlite3_errmsg(impl_->conn)),
        rc);
  }
  SqliteStmtPtr stmt(raw_stmt);
  if (tail != nullptr) {
    const std::string_view remaining(
        tail, static_cast<std::size_t>((sql.data() + sql.size()) - tail));
    const bool has_trailing = std::ranges::any_of(remaining, [](char c) {
      return !std::isspace(static_cast<unsigned char>(c));
    });
    if (has_trailing) {
      throw SqliteError(
          "SQLite prepare error: expected a single SQL statement");
    }
  }
  if (!stmt) {
    throw SqliteError("SQLite prepare error: empty SQL statement");
  }

  auto impl = std::make_unique<StatementImpl>(impl_.get(), nullptr);
  impl->stmt = stmt.release();
  return Statement(std::move(impl));
}

namespace {

StatementImpl& require_stmt(const std::unique_ptr<StatementImpl>& impl) {
  if (!impl || !impl->stmt || !impl->db || !impl->db->conn) {
    throw SqliteError("SQLite statement is not initialized");
  }
  return *impl;
}

void check_bind(const StatementImpl& impl, int rc) {
  if (rc != SQLITE_OK) {
    throw SqliteError(
        std::format("SQLite bind error: {}", sqlite3_errmsg(impl.db->conn)),
        rc);
  }
}

void require_column(const StatementImpl& impl, int col) {
  if (!impl.has_row) {
    throw SqliteError("SQLite column access without an active row");
  }
  if (col < 0 || col >= sqlite3_column_count(impl.stmt)) {
    throw SqliteError(std::format("SQLite column index {} out of range", col));
  }
}

void require_non_null_column(const StatementImpl& impl, int col) {
  require_column(impl, col);
  if (sqlite3_column_type(impl.stmt, col) == SQLITE_NULL) {
    throw SqliteError(
        std::format("SQLite column {} is unexpectedly NULL", col));
  }
}

}  // namespace

Statement::Statement(std::unique_ptr<StatementImpl> impl) noexcept
    : impl_(std::move(impl)) {}

Statement::~Statement() = default;

Statement::Statement(Statement&&) noexcept = default;

Statement& Statement::operator=(Statement&&) noexcept = default;

void Statement::bind_null(int index) {
  auto& s = require_stmt(impl_);
  check_bind(s, sqlite3_bind_null(s.stmt, index));
}

void Statement::bind_int(int index, std::int32_t value) {
  auto& s = require_stmt(impl_);
  check_bind(s, sqlite3_bind_int(s.stmt, index, value));
}

void Statement::bind_int64(int index, std::int64_t value) {
  auto& s = require_stmt(impl_);
  check_bind(s, sqlite3_bind_int64(s.stmt, index, value));
}

void Statement::bind_bool(int index, bool value) {
  bind_int(index, value ? 1 : 0);
}

void Statement::bind_text(int index, std::string_view value) {
  auto& s = require_stmt(impl_);
  if (value.size() >
      static_cast<std::size_t>(std::numeric_limits<int>::max())) {
    throw SqliteError("SQLite bind error: text parameter exceeds int limit");
  }
  // Passing nullptr with length 0 would bind SQL NULL instead of empty text.
  const char* data = value.empty() ? "" : value.data();
  check_bind(s, sqlite3_bind_text(s.stmt, index, data,
                                  static_cast<int>(value.size()),
                                  SQLITE_TRANSIENT));
}

void Statement::bind_optional_int(int index,
                                  std::optional<std::int32_t> value) {
  if (value) {
    bind_int(index, *value);
  } else {
    bind_null(index);
  }
}

void Statement::bind_optional_int64(int index,
                                    std::optional<std::int64_t> value) {
  if (value) {
    bind_int64(index, *value);
  } else {
    bind_null(index);
  }
}

bool Statement::step() {
  auto& s = require_stmt(impl_);
  if (s.db->read_only_depth > 0 && sqlite3_stmt_readonly(s.stmt) == 0) {
    throw ReadOnlyError("ReadOnlyScope blocked write statement");
  }
  const int rc = sqlite3_step(s.stmt);
  if (rc == SQLITE_ROW) {
    s.has_row = true;
    return true;
  }
  s.has_row = false;
  if (rc == SQLITE_DONE) {
    return false;
  }
  throw SqliteError(
      std::format("SQLite step error: {}", sqlite3_errmsg(s.db->conn)), rc);
}

void Statement::execute() {
  if (step()) {
    throw SqliteError("SQLite execute error: statement unexpectedly returned "
                      "a row");
  }
}

void Statement::reset() {
  auto& s = require_stmt(impl_);
  s.has_row = false;
  // sqlite3_reset repeats any prior step() error while still resetting the VM,
  // so ignore its return code to allow reuse after catching a step error.
  (void)sqlite3_reset(s.stmt);
  const int rc = sqlite3_clear_bindings(s.stmt);
  if (rc != SQLITE_OK) {
    throw SqliteError(
        std::format("SQLite reset error: {}", sqlite3_errmsg(s.db->conn)), rc);
  }
}

bool Statement::is_null(int col) const {
  const auto& s = require_stmt(impl_);
  require_column(s, col);
  return sqlite3_column_type(s.stmt, col) == SQLITE_NULL;
}

std::int32_t Statement::column_int(int col) const {
  const std::int64_t value = column_int64(col);
  if (!std::in_range<std::int32_t>(value)) {
    throw SqliteError(std::format(
        "SQLite column {} value {} exceeds int32 range", col, value));
  }
  return static_cast<std::int32_t>(value);
}

std::int64_t Statement::column_int64(int col) const {
  const auto& s = require_stmt(impl_);
  require_non_null_column(s, col);
  return sqlite3_column_int64(s.stmt, col);
}

bool Statement::column_bool(int col) const {
  return column_int64(col) != 0;
}

std::string Statement::column_text(int col) const {
  const auto& s = require_stmt(impl_);
  require_non_null_column(s, col);
  const auto* raw = sqlite3_column_text(s.stmt, col);
  const int bytes = sqlite3_column_bytes(s.stmt, col);
  if (!raw || bytes == 0) {
    return {};
  }
  return std::string(reinterpret_cast<const char*>(raw),
                     static_cast<std::size_t>(bytes));
}

std::optional<std::int32_t> Statement::column_optional_int(int col) const {
  if (is_null(col)) {
    return std::nullopt;
  }
  return column_int(col);
}

std::optional<std::int64_t> Statement::column_optional_int64(int col) const {
  if (is_null(col)) {
    return std::nullopt;
  }
  return column_int64(col);
}
