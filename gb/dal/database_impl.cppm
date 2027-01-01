// SPDX-License-Identifier: Apache-2.0

/// \file database_impl.cppm
/// \brief Internal dallib partition holding the private SQLite connection
/// state.

module;

#include <sqlite3.h>

import std;

module dallib:impl;

/// Internal implementation struct holding the raw SQLite connection handle.
struct DatabaseImpl {
  sqlite3* conn = nullptr;
  int read_only_depth = 0;

  ~DatabaseImpl() {
    if (conn) {
      sqlite3_close(conn);
      conn = nullptr;
    }
  }
};

/// Internal implementation struct holding a prepared SQLite statement handle.
struct StatementImpl {
  DatabaseImpl* db = nullptr;
  sqlite3_stmt* stmt = nullptr;
  bool has_row = false;

  StatementImpl(DatabaseImpl* database, sqlite3_stmt* statement) noexcept
      : db(database), stmt(statement) {}
  StatementImpl(const StatementImpl&) = delete;
  StatementImpl& operator=(const StatementImpl&) = delete;
  StatementImpl(StatementImpl&&) = delete;
  StatementImpl& operator=(StatementImpl&&) = delete;

  ~StatementImpl() {
    if (stmt) {
      sqlite3_finalize(stmt);
      stmt = nullptr;
    }
  }
};
