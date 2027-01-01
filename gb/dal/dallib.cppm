// SPDX-License-Identifier: Apache-2.0

/// \file dallib.cppm
/// \brief Data Access Layer module interface encapsulating SQLite persistence.

export module dallib;

export import types;
import std;

export class SqliteError : public std::runtime_error {
  int code_{0};

public:
  explicit SqliteError(const std::string& msg, int code = 0)
      : std::runtime_error(msg), code_(code) {}

  [[nodiscard]] int code() const noexcept {
    return code_;
  }
};

export class ReadOnlyError : public std::runtime_error {
public:
  explicit ReadOnlyError(const std::string& msg) : std::runtime_error(msg) {}
};

struct DatabaseImpl;
struct StatementImpl;
export class Database;
export class Statement;
export void initialize_schema(Database& db);

export class Database {
  std::unique_ptr<DatabaseImpl> impl_;

  friend class JsonStore;
  friend void initialize_schema(Database& db);

  void execute_sql(const char* sql, const char* action_name);

public:
  // Constructor: opens database connection
  // path defaults to ":memory:" for in-memory database
  explicit Database(const std::string& path = ":memory:");

  // Destructor: closes connection
  ~Database();

  // Delete copy, allow move
  Database(const Database&) = delete (
      "Database owns a SQLite connection handle; use std::move or pass "
      "by reference");
  Database& operator=(const Database&) = delete (
      "Database owns a SQLite connection handle; use std::move or pass "
      "by reference");
  Database(Database&&) noexcept;
  Database& operator=(Database&&) noexcept;

  // Transaction support
  void begin_transaction();
  void commit();
  void rollback();
  [[nodiscard]] bool is_in_transaction() const;

  // Run lightweight SQLite maintenance
  void optimize();

  // Atomically clone all pages of this database into dst (used for fast
  // in-memory test snapshots).
  void copy_to(Database& dst) const;

  // Scoped read-only enforcement across all operations on this connection
  class ReadOnlyScope {
    Database* db_{nullptr};

  public:
    explicit ReadOnlyScope(Database& db) noexcept;
    ~ReadOnlyScope() noexcept;
    ReadOnlyScope(const ReadOnlyScope&) =
        delete ("Database::ReadOnlyScope is a non-copyable RAII scope guard");
    ReadOnlyScope& operator=(const ReadOnlyScope&) =
        delete ("Database::ReadOnlyScope is a non-copyable RAII scope guard");
    ReadOnlyScope(ReadOnlyScope&& other) noexcept;
    ReadOnlyScope& operator=(ReadOnlyScope&&) = delete (
        "Database::ReadOnlyScope cannot be move-assigned while active; "
        "nest scopes lexically");
  };

  [[nodiscard]] ReadOnlyScope create_read_only_scope() noexcept {
    return ReadOnlyScope(*this);
  }
  [[nodiscard]] bool is_read_only() const noexcept;

  // Check if database is open
  [[nodiscard]] bool is_open() const noexcept;

  // Total row modifications (INSERT/UPDATE/DELETE) on this connection
  [[nodiscard]] std::int64_t total_changes() const noexcept;

  // Prepare a single SQL statement bound to this connection's lifetime
  [[nodiscard]] Statement prepare(std::string_view sql);

  // Planet queries
  int count_non_asteroid_planets();
};

/// RAII wrapper around a single prepared SQLite statement.
/// Must not outlive the owning `Database`; supports reuse via `reset()`.
export class Statement {
  std::unique_ptr<StatementImpl> impl_;

  friend class Database;
  explicit Statement(std::unique_ptr<StatementImpl> impl) noexcept;

public:
  ~Statement();

  Statement(const Statement&) = delete (
      "Statement owns a prepared SQLite statement handle; use std::move");
  Statement& operator=(const Statement&) = delete (
      "Statement owns a prepared SQLite statement handle; use std::move");
  Statement(Statement&&) noexcept;
  Statement& operator=(Statement&&) noexcept;

  // 1-based parameter bindings.
  void bind_null(int index);
  void bind_int(int index, std::int32_t value);
  void bind_int64(int index, std::int64_t value);
  void bind_bool(int index, bool value);
  void bind_text(int index, std::string_view value);
  void bind_optional_int(int index, std::optional<std::int32_t> value);
  void bind_optional_int64(int index, std::optional<std::int64_t> value);

  template <FixedString Tag, typename T>
  void bind_id(int index, ID<Tag, T> id) {
    if (!std::in_range<std::int64_t>(id.value)) {
      throw SqliteError("SQLite ID parameter exceeds int64 range");
    }
    bind_int64(index, static_cast<std::int64_t>(id.value));
  }

  template <FixedString Tag, typename T>
  void bind_optional_id(int index, std::optional<ID<Tag, T>> id) {
    if (id) {
      bind_id(index, *id);
    } else {
      bind_null(index);
    }
  }

  // Execution (enforces Database::ReadOnlyScope on write statements).
  [[nodiscard]] bool step();
  void execute();
  void reset();

  // 0-based column accessors (require an active row from step()).
  [[nodiscard]] bool is_null(int col) const;
  [[nodiscard]] std::int32_t column_int(int col) const;
  [[nodiscard]] std::int64_t column_int64(int col) const;
  [[nodiscard]] bool column_bool(int col) const;
  [[nodiscard]] std::string column_text(int col) const;
  [[nodiscard]] std::optional<std::int32_t> column_optional_int(int col) const;
  [[nodiscard]] std::optional<std::int64_t>
  column_optional_int64(int col) const;
};

export struct KeyValue {
  std::variant<std::uint32_t, std::int32_t, std::uint64_t, std::int64_t, double,
               std::string>
      val;

  template <typename T>
    requires std::integral<T>
  constexpr KeyValue(T v) : val(v) {}

  template <FixedString Tag, typename T>
  constexpr KeyValue(ID<Tag, T> id) : val(id.value) {}

  constexpr KeyValue(double v) : val(v) {}
  KeyValue(std::string v) : val(std::move(v)) {}
  KeyValue(const char* v) : val(std::string(v)) {}
};

export class JsonStore {
  Database& db;

public:
  explicit JsonStore(Database& database);

  using ReadOnlyScope = Database::ReadOnlyScope;

  [[nodiscard]] ReadOnlyScope create_read_only_scope() noexcept {
    return db.create_read_only_scope();
  }
  [[nodiscard]] bool is_read_only() const noexcept {
    return db.is_read_only();
  }

  // Generic CRUD operations
  bool store(std::string_view table, const KeyValue& id, std::string_view json);
  std::optional<std::string> retrieve(std::string_view table,
                                      const KeyValue& id);
  bool remove(std::string_view table, const KeyValue& id);

  // ID management
  std::vector<std::int64_t> list_ids(std::string_view table);
  std::int64_t find_next_available_id(std::string_view table);

  // Query operations
  std::vector<std::int64_t> query_ids(std::string_view table,
                                      std::string_view where_clause,
                                      std::span<const KeyValue> params = {});
  /// Returns sorted, deduplicated row IDs matching `seed_where` plus all
  /// transitive descendants joined on `child.<parent_column> = parent.id`
  /// (with optional `child_where`; the recursive CTE exposes only `id`).
  std::vector<std::int64_t>
  query_ids_recursive(std::string_view table, std::string_view seed_where,
                      std::string_view parent_column,
                      std::string_view child_where = {},
                      std::span<const KeyValue> params = {});
  std::vector<std::string>
  retrieve_where(std::string_view table, std::string_view where_clause = {},
                 std::span<const KeyValue> params = {});
  bool remove_where(std::string_view table, std::string_view where_clause = {},
                    std::span<const KeyValue> params = {});
  int count_where(std::string_view table, std::string_view where_clause = {},
                  std::span<const KeyValue> params = {});

  // Multi-key operations (for Sector, Planet with composite keys)
  bool store_multi(std::string_view table,
                   std::span<const std::pair<std::string, KeyValue>> keys,
                   std::string_view json);
  std::optional<std::string>
  retrieve_multi(std::string_view table,
                 std::span<const std::pair<std::string, KeyValue>> keys);
};

// Schema initialization
export void initialize_schema(Database& db);
