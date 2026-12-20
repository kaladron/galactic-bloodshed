// SPDX-License-Identifier: Apache-2.0

/// \file database_files.cc
/// \brief Helpers for inspecting and removing target SQLite database files.

module;

import std;

module gb.creator;

namespace GB::creator {

namespace {

enum class CandidateKind {
  Missing,
  File,
  Directory,
  Error,
};

struct CandidateInspection {
  CandidateKind kind{CandidateKind::Missing};
  std::string error_message;
};

// Inspect a single path without creating it; symlinks pointing to directories
// are classified as Directory so callers never treat them as database files.
CandidateInspection inspect_candidate(const std::filesystem::path& path) {
  std::error_code ec;
  const auto link_status = std::filesystem::symlink_status(path, ec);
  if (ec == std::errc::no_such_file_or_directory) {
    return {.kind = CandidateKind::Missing};
  }
  if (ec) {
    return {
        .kind = CandidateKind::Error,
        .error_message =
            std::format("Cannot inspect '{}': {}", path.string(), ec.message()),
    };
  }
  if (link_status.type() == std::filesystem::file_type::not_found) {
    return {.kind = CandidateKind::Missing};
  }
  if (link_status.type() == std::filesystem::file_type::directory) {
    return {.kind = CandidateKind::Directory};
  }
  if (link_status.type() == std::filesystem::file_type::symlink) {
    std::error_code target_ec;
    const auto target_status = std::filesystem::status(path, target_ec);
    if (!target_ec &&
        target_status.type() == std::filesystem::file_type::directory) {
      return {.kind = CandidateKind::Directory};
    }
  }
  return {.kind = CandidateKind::File};
}

}  // namespace

std::array<std::filesystem::path, 4>
database_file_paths(const std::filesystem::path& db_path) {
  const std::string base = db_path.string();
  return {
      db_path,
      std::filesystem::path(base + "-wal"),
      std::filesystem::path(base + "-shm"),
      std::filesystem::path(base + "-journal"),
  };
}

DatabasePathCheck inspect_database_path(std::string_view db_path) {
  if (db_path.empty()) {
    return {
        .status = DatabasePathStatus::EmptyPath,
        .error_message = "Database path must not be empty.",
    };
  }
  if (db_path == ":memory:") {
    return {.status = DatabasePathStatus::Available};
  }

  DatabasePathCheck result{};
  for (const auto& candidate :
       database_file_paths(std::filesystem::path(db_path))) {
    auto info = inspect_candidate(candidate);
    if (info.kind == CandidateKind::Missing) {
      continue;
    }
    if (info.kind == CandidateKind::Error) {
      return {
          .status = DatabasePathStatus::AccessError,
          .error_message = std::move(info.error_message),
      };
    }
    if (info.kind == CandidateKind::Directory) {
      return {
          .status = DatabasePathStatus::IsDirectory,
          .error_message = std::format("Database path '{}' is a directory.",
                                       candidate.string()),
      };
    }
    result.existing_files.push_back(candidate);
  }

  if (!result.existing_files.empty()) {
    result.status = DatabasePathStatus::Exists;
  }
  return result;
}

std::expected<std::size_t, std::string>
remove_database_files(std::string_view db_path) {
  const auto check = inspect_database_path(db_path);
  if (check.status == DatabasePathStatus::Available) {
    return 0;
  }
  if (check.status != DatabasePathStatus::Exists) {
    return std::unexpected(check.error_message);
  }

  std::size_t removed_count = 0;
  for (const auto& path : check.existing_files) {
    std::error_code ec;
    const bool removed = std::filesystem::remove(path, ec);
    if (ec) {
      return std::unexpected(std::format("Failed to remove '{}': {}",
                                         path.string(), ec.message()));
    }
    if (removed) {
      ++removed_count;
    }
  }
  return removed_count;
}

}  // namespace GB::creator
