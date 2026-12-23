// SPDX-License-Identifier: Apache-2.0

/// \file server_config_test.cc
/// \brief Unit tests for CLI parsing, server configuration, schedule
/// initialization, and block setup.

import gb.entities;
import gb.log;
import gb.services;
import gb.server;
import server_config;
import test;
import std;

namespace {

void test_parse_server_args_default() {
  const char* argv[] = {"GB"};
  ServerConfig config = parse_server_args(1, argv);
  test::expect_eq(config.db_path, default_db_path().string());
  test::expect_eq(config.port, GB_PORT);
  test::expect_eq(config.update_time, DEFAULT_UPDATE_TIME);
  test::expect_eq(config.segments, MOVES_PER_UPDATE);
  test::expect_eq(config.command_log_policy, CommandLogPolicy::off());
  test::expect_false(config.log_file.has_value());
}

void test_parse_server_args_custom_port() {
  const char* argv[] = {"GB", "2020"};
  ServerConfig config = parse_server_args(2, argv);
  test::expect_eq(config.port, 2020);
  test::expect_eq(config.update_time, DEFAULT_UPDATE_TIME);
  test::expect_eq(config.segments, MOVES_PER_UPDATE);
}

void test_parse_server_args_custom_update_time() {
  const char* argv[] = {"GB", "2020", "45"};
  ServerConfig config = parse_server_args(3, argv);
  test::expect_eq(config.port, 2020);
  test::expect_eq(config.update_time, std::chrono::minutes(45));
  test::expect_eq(config.segments, MOVES_PER_UPDATE);
}

void test_parse_server_args_custom_segments() {
  const char* argv[] = {"GB", "2020", "45", "6"};
  ServerConfig config = parse_server_args(4, argv);
  test::expect_eq(config.port, 2020);
  test::expect_eq(config.update_time, std::chrono::minutes(45));
  test::expect_eq(config.segments, 6);
}

void test_parse_server_args_flags() {
  {
    const char* argv[] = {"GB", "-p", "2025", "-d", "/tmp/custom.db"};
    ServerConfig config = parse_server_args(5, argv);
    test::expect_eq(config.port, 2025);
    test::expect_eq(config.db_path, std::string("/tmp/custom.db"));
    test::expect_false(config.show_help);
    test::expect_false(config.has_error);
  }
  {
    const char* argv[] = {"GB", "--port", "3000", "--database",
                          "/var/data/gb.sqlite"};
    ServerConfig config = parse_server_args(5, argv);
    test::expect_eq(config.port, 3000);
    test::expect_eq(config.db_path, std::string("/var/data/gb.sqlite"));
    test::expect_false(config.show_help);
    test::expect_false(config.has_error);
  }
  {
    const char* argv[] = {"GB", "--port=4000", "--db=/opt/gb.db"};
    ServerConfig config = parse_server_args(3, argv);
    test::expect_eq(config.port, 4000);
    test::expect_eq(config.db_path, std::string("/opt/gb.db"));
    test::expect_false(config.show_help);
    test::expect_false(config.has_error);
  }
}

void test_parse_server_args_help() {
  {
    const char* argv[] = {"GB", "-h"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_true(config.show_help);
    test::expect_false(config.show_version);
    test::expect_false(config.has_error);
  }
  {
    const char* argv[] = {"GB", "--help"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_true(config.show_help);
    test::expect_false(config.show_version);
    test::expect_false(config.has_error);
  }
}

void test_parse_server_args_version() {
  {
    const char* argv[] = {"GB", "-v"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_true(config.show_version);
    test::expect_false(config.show_help);
    test::expect_false(config.has_error);
  }
  {
    const char* argv[] = {"GB", "--version"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_true(config.show_version);
    test::expect_false(config.show_help);
    test::expect_false(config.has_error);
  }
}

void test_parse_server_args_errors() {
  {
    const char* argv[] = {"GB", "-p"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_true(config.has_error);
  }
  {
    const char* argv[] = {"GB", "--port", "abc"};
    ServerConfig config = parse_server_args(3, argv);
    test::expect_true(config.has_error);
  }
  {
    const char* argv[] = {"GB", "--unknown"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_true(config.has_error);
  }
}

void test_parse_server_args_log_commands() {
  {
    const char* argv[] = {"GB", "--log-commands", "off"};
    ServerConfig config = parse_server_args(3, argv);
    test::expect_false(config.has_error);
    test::expect_eq(config.command_log_policy, CommandLogPolicy::off());
  }
  {
    const char* argv[] = {"GB", "--log-commands", "all"};
    ServerConfig config = parse_server_args(3, argv);
    test::expect_false(config.has_error);
    test::expect_eq(config.command_log_policy, CommandLogPolicy::all());
  }
  {
    const char* argv[] = {"GB", "--log-commands", "2"};
    ServerConfig config = parse_server_args(3, argv);
    test::expect_false(config.has_error);
    test::expect_eq(config.command_log_policy,
                    CommandLogPolicy::for_players({player_t{2}}));
  }
  {
    const char* argv[] = {"GB", "--log-commands", "4,2,4"};
    ServerConfig config = parse_server_args(3, argv);
    test::expect_false(config.has_error);
    test::expect_eq(config.command_log_policy,
                    CommandLogPolicy::for_players({player_t{2}, player_t{4}}));
  }
  {
    const char* argv[] = {"GB", "--log-commands=3,5"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_false(config.has_error);
    test::expect_eq(config.command_log_policy,
                    CommandLogPolicy::for_players({player_t{3}, player_t{5}}));
  }

  // Missing argument and malformed player lists fail fast
  {
    const char* argv[] = {"GB", "--log-commands"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_true(config.has_error);
  }
  for (const char* bad : {"", "0", "-1", "abc", "2,", ",2", "2,,3", " 2",
                          "99999999999999999999"}) {
    const char* argv[] = {"GB", "--log-commands", bad};
    ServerConfig config = parse_server_args(3, argv);
    test::expect_true(config.has_error);

    const std::string eq_arg = std::format("--log-commands={}", bad);
    const char* eq_argv[] = {"GB", eq_arg.c_str()};
    ServerConfig eq_config = parse_server_args(2, eq_argv);
    test::expect_true(eq_config.has_error);
  }
}

void test_command_log_policy_invariants() {
  CommandLogPolicy policy = CommandLogPolicy::for_players({});
  test::expect_eq(policy.scope(), CommandLogScope::Off);
  test::expect_true(policy.players().empty());
  test::expect_false(policy.matches(player_t{1}));

  bool threw = false;
  try {
    (void)CommandLogPolicy::for_players({player_t{0}});
  } catch (const std::invalid_argument&) {
    threw = true;
  }
  test::expect_true(threw);

  test::expect_false(policy.add_player(player_t{0}));
  test::expect_false(policy.remove_player(player_t{1}));

  test::expect_true(policy.add_player(player_t{2}));
  test::expect_false(policy.add_player(player_t{2}));
  test::expect_true(policy.add_player(player_t{4}));
  test::expect_eq(policy.scope(), CommandLogScope::Selected);
  test::expect_true(policy.matches(player_t{2}));
  test::expect_false(policy.matches(player_t{3}));

  test::expect_false(policy.remove_player(player_t{3}));
  test::expect_true(policy.remove_player(player_t{2}));
  test::expect_eq(policy.scope(), CommandLogScope::Selected);
  test::expect_true(policy.remove_player(player_t{4}));
  test::expect_eq(policy.scope(), CommandLogScope::Off);
  test::expect_true(policy.players().empty());

  policy.set_all();
  test::expect_eq(policy.scope(), CommandLogScope::All);
  test::expect_true(policy.matches(player_t{99}));
  test::expect_false(policy.add_player(player_t{2}));
  test::expect_false(policy.remove_player(player_t{2}));

  policy.set_off();
  test::expect_eq(policy.scope(), CommandLogScope::Off);
  test::expect_false(policy.matches(player_t{1}));
}

std::string read_text_file(const std::filesystem::path& path) {
  std::ifstream in(path);
  std::ostringstream buf;
  buf << in.rdbuf();
  return buf.str();
}

void test_parse_server_args_log_file() {
  {
    const char* argv[] = {"GB", "--log-file", "/var/log/gb.log"};
    ServerConfig config = parse_server_args(3, argv);
    test::expect_false(config.has_error);
    test::expect_true(config.log_file.has_value());
    test::expect_eq(config.log_file.value_or(""),
                    std::string("/var/log/gb.log"));
  }
  {
    const char* argv[] = {"GB", "--log-file=/tmp/gb.log"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_false(config.has_error);
    test::expect_true(config.log_file.has_value());
    test::expect_eq(config.log_file.value_or(""), std::string("/tmp/gb.log"));
  }
  {
    const char* argv[] = {"GB", "--log-file"};
    ServerConfig config = parse_server_args(2, argv);
    test::expect_true(config.has_error);
  }
  {
    const char* argv[] = {"GB", "--log-file", ""};
    test::expect_true(parse_server_args(3, argv).has_error);
  }
  {
    const char* argv[] = {"GB", "--log-file="};
    test::expect_true(parse_server_args(2, argv).has_error);
  }
}

void test_open_and_reopen_log_file() {
  const auto dir =
      std::filesystem::temp_directory_path() / "gb_server_log_file_test";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const auto active = dir / "gb.log";
  const auto rotated = dir / "gb.log.1";
  const auto missing = dir / "no_such_dir" / "gb.log";

  std::ofstream stream;
  {
    std::ostringstream err_buf;
    GB::log::ScopedSink err_sink{err_buf};
    test::expect_false(open_log_file(stream, missing.string()));
    test::expect_false(stream.is_open());
    test::expect_contains(err_buf.str(), "Failed to open log file");
  }

  test::expect_true(open_log_file(stream, active.string()));
  {
    GB::log::ScopedSink sink{stream, GB::log::RecordFormat::Plain};
    GB::log::info("before rotation");

    // Reopen failure keeps the existing stream open and logs the error there.
    test::expect_false(reopen_log_file(stream, missing.string()));
    test::expect_true(stream.is_open());

    std::filesystem::rename(active, rotated);
    test::expect_true(reopen_log_file(stream, active.string()));
    GB::log::info("after rotation");
  }
  stream.close();

  const std::string old_text = read_text_file(rotated);
  const std::string new_text = read_text_file(active);
  test::expect_contains(old_text, "[INFO] before rotation\n");
  test::expect_contains(old_text, "[ERROR] Failed to reopen log file");
  test::expect_not_contains(old_text, "<6>");
  test::expect_not_contains(old_text, "after rotation");
  test::expect_contains(new_text, "[INFO] Reopened log file");
  test::expect_contains(new_text, "[INFO] after rotation\n");
  test::expect_not_contains(new_text, "<6>");
  test::expect_not_contains(new_text, "before rotation");

  std::filesystem::remove_all(dir);
}

void test_initialize_schedule_state_first_run() {
  ServerState state{};
  ServerConfig config{
      .port = 2020, .update_time = std::chrono::minutes(60), .segments = 4};

  std::time_t now = 1000000;
  initialize_schedule_state(state, config, now);

  test::expect_eq(state.update_time_minutes, 60);
  test::expect_eq(state.segments, 4);
  test::expect_eq(state.nsegments_done, 1);
  test::expect_eq(state.next_update_time, now + 3600);
  test::expect_eq(state.next_segment_time, now + 900);
}

void test_initialize_schedule_state_single_segment() {
  ServerState state{};
  ServerConfig config{
      .port = 2020, .update_time = std::chrono::minutes(60), .segments = 1};

  std::time_t now = 1000000;
  initialize_schedule_state(state, config, now);

  test::expect_eq(state.segments, 1);
  test::expect_eq(state.nsegments_done, 1);
  test::expect_eq(state.next_segment_time, now + (std::time_t{144} * 3600));
}

void test_initialize_schedule_state_clamps_segments() {
  // Non-positive config.segments clamps to 1 segment with nsegments_done = 1
  {
    ServerState state{};
    ServerConfig config{
        .port = 2020, .update_time = std::chrono::minutes(60), .segments = 0};
    initialize_schedule_state(state, config, 1000000);
    test::expect_eq(state.segments, 1);
    test::expect_eq(state.nsegments_done, 1);
  }

  // Persisted nsegments_done larger than new config.segments clamps cleanly
  {
    ServerState state{};
    state.nsegments_done = 5;
    state.next_update_time = 1003600;
    state.next_segment_time = 1000900;
    ServerConfig config{
        .port = 2020, .update_time = std::chrono::minutes(60), .segments = 3};
    initialize_schedule_state(state, config, 1000000);
    test::expect_eq(state.segments, 3);
    test::expect_eq(state.nsegments_done, 3);
  }
}

void test_initialize_schedule_state_catchup_past_segments() {
  ServerState state{};
  state.next_update_time = 1003600;
  state.next_segment_time = 900000;  // Past time (< now)

  ServerConfig config{
      .port = 2020, .update_time = std::chrono::minutes(60), .segments = 4};

  std::time_t now = 1000000;
  initialize_schedule_state(state, config, now);

  test::expect_eq(state.next_segment_time, state.next_update_time);
  test::expect_eq(state.nsegments_done, 4);
}

void test_initialize_block_data() {
  TestContext ctx;
  Race race1 = make_test_race({.player = 1, .name = "Race1"});

  Race race2 = make_test_race({.player = 2, .name = "Race2"});

  ctx.em.create_race(race1);
  ctx.em.create_race(race2);

  initialize_block_data(ctx.em);

  const auto* block1 = ctx.em.peek_block(1);
  test::expect_ne(block1, nullptr);
  test::expect_true(block1->is_invited(player_t{1}));
  test::expect_true(block1->is_pledged(player_t{1}));

  const auto* block2 = ctx.em.peek_block(2);
  test::expect_ne(block2, nullptr);
  test::expect_true(block2->is_invited(player_t{2}));
  test::expect_true(block2->is_pledged(player_t{2}));
}

void test_format_startup_banner() {
  const std::time_t now = 1700000000;
  const std::string expected_time = format_timestamp(now);
  const std::string banner = format_startup_banner(now);
  test::expect_contains(banner, GB_VERSION);
  test::expect_contains(banner, expected_time);
  test::expect_false(banner.contains("password is"));
  test::expect_false(banner.contains("%s"));
}

void test_format_startup_schedule_lines() {
  // Fresh server (last_update_time == 0, last_segment_time == 0): omits Last
  // lines instead of fabricating update 0 with startup timestamp
  {
    ServerState fresh{};
    fresh.segments = 3;
    fresh.nsegments_done = 1;
    fresh.nupdates_done = 0;
    fresh.next_update_time = 1700003600;
    fresh.next_segment_time = 1700001200;

    const auto lines = format_startup_schedule_lines(fresh);
    test::expect_eq(lines.size(), 2u);
    test::expect_eq(lines[0], std::format("Next Update   1 : {}",
                                          format_timestamp(1700003600)));
    test::expect_eq(lines[1], std::format("Next Segment  2 : {}",
                                          format_timestamp(1700001200)));
  }

  // Restarted server with persisted update/segment history and all segments
  // done (wraps Next Segment to 1)
  {
    ServerState restarted{};
    restarted.segments = 3;
    restarted.nsegments_done = 3;
    restarted.nupdates_done = 27;
    restarted.last_update_time = 1700000000;
    restarted.last_segment_time = 1700001000;
    restarted.next_update_time = 1700003600;
    restarted.next_segment_time = 1700003600;

    const auto lines = format_startup_schedule_lines(restarted);
    test::expect_eq(lines.size(), 4u);
    test::expect_eq(lines[0], std::format("Last Update  27 : {}",
                                          format_timestamp(1700000000)));
    test::expect_eq(lines[1], std::format("Last Segment  3 : {}",
                                          format_timestamp(1700001000)));
    test::expect_eq(lines[2], std::format("Next Update  28 : {}",
                                          format_timestamp(1700003600)));
    test::expect_eq(lines[3], std::format("Next Segment  1 : {}",
                                          format_timestamp(1700003600)));
  }
}

}  // namespace

int main() {
  test_parse_server_args_default();
  test_parse_server_args_custom_port();
  test_parse_server_args_custom_update_time();
  test_parse_server_args_custom_segments();
  test_parse_server_args_flags();
  test_parse_server_args_help();
  test_parse_server_args_version();
  test_parse_server_args_errors();
  test_parse_server_args_log_commands();
  test_command_log_policy_invariants();
  test_parse_server_args_log_file();
  test_open_and_reopen_log_file();
  test_initialize_schedule_state_first_run();
  test_initialize_schedule_state_single_segment();
  test_initialize_schedule_state_clamps_segments();
  test_initialize_schedule_state_catchup_past_segments();
  test_initialize_block_data();
  test_format_startup_banner();
  test_format_startup_schedule_lines();

  std::println(std::cout, "✓ server_config_test passed!");
  return 0;
}
