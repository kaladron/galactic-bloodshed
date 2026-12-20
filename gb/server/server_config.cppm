// SPDX-License-Identifier: Apache-2.0

/// \file server_config.cppm
/// \brief Server configuration, CLI argument parsing, and startup schedule
/// helpers.

module;

import std;

export module server_config;

import gb.entities;
import gb.services;

export struct ServerConfig {
  std::string db_path{default_db_path().string()};
  int port{GB_PORT};
  std::chrono::minutes update_time{DEFAULT_UPDATE_TIME};
  int segments{MOVES_PER_UPDATE};
  CommandLogPolicy command_log_policy{};
  std::optional<std::string> log_file;
  bool show_help{false};
  bool show_version{false};
  bool has_error{false};
};

export ServerConfig parse_server_args(int argc, const char* const* argv);
export void print_server_usage(const char* prog_name);
export bool open_log_file(std::ofstream& stream, const std::string& path);
export bool reopen_log_file(std::ofstream& stream, const std::string& path);
export [[nodiscard]] std::string
format_startup_banner(std::time_t current_time);
export [[nodiscard]] std::vector<std::string>
format_startup_schedule_lines(const ServerState& state);
export void initialize_schedule_state(ServerState& state,
                                      const ServerConfig& config,
                                      std::time_t current_time);
export void initialize_block_data(EntityManager& entity_manager);
