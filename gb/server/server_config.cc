// SPDX-License-Identifier: Apache-2.0

/// \file server_config.cc
/// \brief Implementation of server configuration, argument parsing, and
/// initialization.

module;

#include <cerrno>

import gb.entities;
import gb.log;
import gb.services;
import std;

module server_config;

namespace {

bool parse_port_option(ServerConfig& config, std::string_view val) {
  auto port = parse_int(val);
  if (!port) {
    GB::log::error("Invalid port number \"{}\".", val);
    config.has_error = true;
    return false;
  }
  config.port = *port;
  return true;
}

bool reject_log_commands_option(ServerConfig& config, std::string_view val) {
  GB::log::error("Invalid --log-commands value \"{}\"; expected off, all, or "
                 "comma-separated player IDs.",
                 val);
  config.has_error = true;
  return false;
}

bool parse_log_commands_option(ServerConfig& config, std::string_view val) {
  if (val == "off") {
    config.command_log_policy = CommandLogPolicy::off();
    return true;
  }
  if (val == "all") {
    config.command_log_policy = CommandLogPolicy::all();
    return true;
  }
  if (val.empty()) {
    return reject_log_commands_option(config, val);
  }
  std::flat_set<player_t> players;
  for (auto part : val | std::views::split(',')) {
    const std::string_view token{part};
    const auto parsed = parse_int<player_t::value_type>(token);
    if (!parsed || *parsed < 1) {
      return reject_log_commands_option(config, val);
    }
    players.insert(player_t{*parsed});
  }
  config.command_log_policy = CommandLogPolicy::for_players(std::move(players));
  return true;
}

bool parse_log_file_option(ServerConfig& config, std::string_view val) {
  if (val.empty()) {
    GB::log::error("Option \"--log-file\" requires a non-empty path.");
    config.has_error = true;
    return false;
  }
  config.log_file = std::string(val);
  return true;
}

bool handle_positional_arg(ServerConfig& config, int& positional_index,
                           std::string_view arg) {
  if (positional_index >= 3) {
    GB::log::error("Unexpected positional argument \"{}\".", arg);
    config.has_error = true;
    return false;
  }
  auto value = parse_int(arg);
  if (!value) {
    GB::log::error("Invalid numerical argument \"{}\".", arg);
    config.has_error = true;
    return false;
  }
  if (positional_index == 0) {
    config.port = *value;
  } else if (positional_index == 1) {
    config.update_time = std::chrono::minutes(*value);
  } else {
    config.segments = *value;
  }
  ++positional_index;
  return true;
}

}  // namespace

ServerConfig parse_server_args(int argc, const char* const* argv) {
  ServerConfig config{};
  int positional_index = 0;

  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];
    if (arg == "-h" || arg == "--help") {
      config.show_help = true;
      return config;
    }
    if (arg == "-v" || arg == "--version") {
      config.show_version = true;
      return config;
    }
    if (arg == "-p" || arg == "--port") {
      if (i + 1 >= argc) {
        GB::log::error("Option \"{}\" requires an argument.", arg);
        config.has_error = true;
        return config;
      }
      if (!parse_port_option(config, argv[++i])) return config;
    } else if (arg.starts_with("--port=")) {
      if (!parse_port_option(config,
                             arg.substr(std::string_view("--port=").size()))) {
        return config;
      }
    } else if (arg == "-d" || arg == "--database" || arg == "--db") {
      if (i + 1 >= argc) {
        GB::log::error("Option \"{}\" requires an argument.", arg);
        config.has_error = true;
        return config;
      }
      config.db_path = argv[++i];
    } else if (arg.starts_with("--database=")) {
      config.db_path = arg.substr(std::string_view("--database=").size());
    } else if (arg.starts_with("--db=")) {
      config.db_path = arg.substr(std::string_view("--db=").size());
    } else if (arg == "--log-commands") {
      if (i + 1 >= argc) {
        GB::log::error("Option \"{}\" requires an argument.", arg);
        config.has_error = true;
        return config;
      }
      if (!parse_log_commands_option(config, argv[++i])) return config;
    } else if (arg.starts_with("--log-commands=")) {
      if (!parse_log_commands_option(
              config, arg.substr(std::string_view("--log-commands=").size()))) {
        return config;
      }
    } else if (arg == "--log-file") {
      if (i + 1 >= argc) {
        GB::log::error("Option \"{}\" requires an argument.", arg);
        config.has_error = true;
        return config;
      }
      if (!parse_log_file_option(config, argv[++i])) return config;
    } else if (arg.starts_with("--log-file=")) {
      if (!parse_log_file_option(
              config, arg.substr(std::string_view("--log-file=").size()))) {
        return config;
      }
    } else if (arg.starts_with("-")) {
      GB::log::error("Unknown option \"{}\".", arg);
      config.has_error = true;
      return config;
    } else if (!handle_positional_arg(config, positional_index, arg)) {
      return config;
    }
  }
  return config;
}

void print_server_usage(const char* prog_name) {
  const char* name =
      (prog_name != nullptr && prog_name[0] != '\0') ? prog_name : "GB";
  std::println(std::cout, "Usage: {} [options] [port] [update_time] [segments]",
               name);
  std::println(std::cout, "");
  std::println(std::cout, "Options:");
  std::println(std::cout,
               "  -p, --port <port>           Port to listen on (default: {})",
               GB_PORT);
  std::println(std::cout,
               "  -d, --database, --db <path> Path to SQLite database "
               "(default: {})",
               default_db_path().string());
  std::println(
      std::cout,
      "      --log-commands <spec>   Log player commands: off, all, or "
      "comma-separated player IDs (default: off)");
  std::println(std::cout,
               "      --log-file <path>       Append plain-text logs to <path> "
               "(reopened on SIGHUP; default: stderr)");
  std::println(std::cout,
               "  -v, --version               Display version information and "
               "exit");
  std::println(std::cout,
               "  -h, --help                  Display this help message and "
               "exit");
}

bool open_log_file(std::ofstream& stream, const std::string& path) {
  errno = 0;
  std::ofstream opened(path, std::ios::app);
  if (!opened.is_open()) {
    const std::error_code ec{errno, std::generic_category()};
    GB::log::fatal("Failed to open log file '{}': {}.", path, ec.message());
    return false;
  }
  stream = std::move(opened);
  return true;
}

bool reopen_log_file(std::ofstream& stream, const std::string& path) {
  errno = 0;
  std::ofstream reopened(path, std::ios::app);
  if (!reopened.is_open()) {
    const std::error_code ec{errno, std::generic_category()};
    GB::log::error("Failed to reopen log file '{}' on SIGHUP ({}); keeping "
                   "existing log file.",
                   path, ec.message());
    return false;
  }
  // Move-assign only after the new descriptor opens so `stream` stays valid
  // (and its address held by ScopedSink stays unchanged) on failure.
  stream.flush();
  stream = std::move(reopened);
  GB::log::info("Reopened log file '{}'.", path);
  return true;
}

std::string format_startup_banner(std::time_t current_time) {
  return std::format("      ***   Galactic Bloodshed v{} ***\n\n      {}\n",
                     GB_VERSION, format_timestamp(current_time));
}

std::vector<std::string>
format_startup_schedule_lines(const ServerState& state) {
  std::vector<std::string> lines;
  lines.reserve(4);
  if (state.last_update_time != 0) {
    lines.push_back(std::format("Last Update {:3d} : {}", state.nupdates_done,
                                format_timestamp(state.last_update_time)));
  }
  if (state.last_segment_time != 0) {
    lines.push_back(std::format("Last Segment {:2d} : {}", state.nsegments_done,
                                format_timestamp(state.last_segment_time)));
  }
  lines.push_back(std::format("Next Update {:3d} : {}", state.nupdates_done + 1,
                              format_timestamp(state.next_update_time)));
  lines.push_back(std::format("Next Segment {:2d} : {}",
                              state.next_segment_number(),
                              format_timestamp(state.next_segment_time)));
  return lines;
}

void initialize_schedule_state(ServerState& state, const ServerConfig& config,
                               std::time_t current_time) {
  state.update_time_minutes =
      std::saturate_cast<int>(config.update_time.count());
  state.segments =
      (config.segments <= 1) ? 1U : static_cast<segments_t>(config.segments);
  state.record_server_start(current_time);

  const auto update_span = std::chrono::duration_cast<std::chrono::seconds>(
      std::chrono::minutes{state.update_time_minutes});
  if (state.next_update_time == 0) {
    state.next_update_time = current_time + update_span.count();
  }
  if (state.segments <= 1) {
    constexpr auto no_segments_schedule_offset = std::chrono::hours{144};
    state.next_segment_time =
        current_time +
        std::chrono::seconds{no_segments_schedule_offset}.count();
    state.nsegments_done = state.segments;
  } else {
    state.nsegments_done =
        std::clamp<segments_t>(state.nsegments_done, 1U, state.segments);
    if (state.next_segment_time == 0) {
      state.next_segment_time =
          current_time + (update_span / state.segments).count();
    }
    if (state.next_segment_time < current_time) {
      state.next_segment_time = state.next_update_time;
      state.nsegments_done = state.segments;
    }
  }
}

void initialize_block_data(EntityManager& entity_manager) {
  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t i = race.player_id();
    try {
      entity_manager.mutate_block(i, [&](Block& b) { b.add_member(i); });
    } catch (const EntityNotFoundError&) {
    }
  }
}
