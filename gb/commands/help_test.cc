// SPDX-License-Identifier: Apache-2.0

/// \file help_test.cc
/// \brief Unit tests for help command dispatch

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

struct ScopedTempDirAndCwd {
  std::filesystem::path orig_cwd;
  std::filesystem::path tmp_dir;

  ScopedTempDirAndCwd()
      : orig_cwd(std::filesystem::current_path()),
        tmp_dir(
            std::filesystem::temp_directory_path() /
            std::format(
                "gb_help_test_{}",
                std::chrono::steady_clock::now().time_since_epoch().count())) {
    std::filesystem::create_directories(tmp_dir);
  }

  ~ScopedTempDirAndCwd() {
    std::filesystem::current_path(orig_cwd);
    std::filesystem::remove_all(tmp_dir);
  }
};

void test_help_matrix() {
  TestContext ctx;
  const auto races = ctx.with_races();
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  TestCommandMatrix(ctx, "help")
      .with_valid_command("help")
      .with_invalid_command("help this_topic_does_not_exist")
      .with_expected_star_ap(0)
      .run_matrix(g);
}

// Test help command dispatch with valid and invalid topics
void test_help_command_dispatch() {
  TestContext ctx;
  const auto races = ctx.with_races();
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // 1. Happy Path: General help success
  ctx.assert_dispatch_success(g, "help");
  test::expect_false(g.out.str().empty());

  // 2. Happy Path: Topic and alias help success
  g.out.str("");
  ctx.assert_dispatch_success(g, "help build");
  test::expect_contains(g.out.str(), "Finished.");

  g.out.str("");
  ctx.assert_dispatch_success(g, "help dist");
  test::expect_contains(g.out.str(), "# DISTANCE");

  g.out.str("");
  ctx.assert_dispatch_success(g, "help relations");
  test::expect_contains(g.out.str(), "# RELATIONS");

  g.out.str("");
  ctx.assert_dispatch_success(g, "help relation");
  test::expect_contains(g.out.str(), "# RELATIONS");

  g.out.str("");
  ctx.assert_dispatch_success(g, "help :");
  test::expect_contains(g.out.str(), "# ANNOUNCE");

  g.out.str("");
  ctx.assert_dispatch_success(g, "help @@next");
  test::expect_contains(g.out.str(), "# NEXT");

  g.out.str("");
  ctx.assert_dispatch_success(g, "help @@segment");
  test::expect_contains(g.out.str(), "# SEGMENT");

  g.out.str("");
  ctx.assert_dispatch_success(g, "help @@shutdown");
  test::expect_contains(g.out.str(), "# SHUTDOWN");

  g.out.str("");
  ctx.assert_dispatch_success(g, "help !");
  test::expect_contains(g.out.str(), "# SHOUT");

  // Every registered command and alias in CommandRegistry resolves via help
  for (const auto [name, desc] : GB::commands::get_command_registry()) {
    g.out.str("");
    ctx.assert_dispatch_success(g, std::format("help {}", name));
    test::expect_false(g.out.str().empty());
  }

  // 3. Domain Error: Non-existent and empty topics
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "help this_topic_does_not_exist");
  test::expect_contains(g.out.str(), "Help on that subject unavailable.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "help @@");
  test::expect_contains(g.out.str(), "Help on that subject unavailable.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "help @@../help");
  test::expect_contains(g.out.str(), "Help on that subject unavailable.");

  // 4. Domain Error: Path traversal, overlong/invalid topics, and extra args
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "help ../help");
  test::expect_contains(g.out.str(), "Help on that subject unavailable.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g,
                               std::format("help {}", std::string(512, 'A')));
  test::expect_contains(g.out.str(), "Help on that subject unavailable.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "help \xff\xfe\xfd");
  test::expect_contains(g.out.str(), "Help on that subject unavailable.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "help build extra");
  test::expect_contains(g.out.str(), "Syntax: help [<topic>]");

  // 5. UiMode::JSON rendering for index and topic help
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "help");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("topic":"help")");

  g.out.str("");
  ctx.assert_dispatch_success(g, "help build");
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"("topic":"build")");

  ctx.verify_universe_invariants();
}

void test_help_dir_fallbacks() {
  TestContext ctx;
  const auto races = ctx.with_races();
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  ScopedTempDirAndCwd guard;
  const std::string tmp_dir_str = guard.tmp_dir.string();

  // 1. Empty help_dir_override falls back to HELP_DIR / dev_dir
  g.out.str("");
  test::expect_true(GB::commands::dispatch_help("help build", g, ""));
  test::expect_contains(g.out.str(), "Finished.");

  // 2. Empty directory override falls back to relative dev_dir
  g.out.str("");
  test::expect_true(GB::commands::dispatch_help("help build", g, tmp_dir_str));
  test::expect_contains(g.out.str(), "Finished.");

  // 3. Directory named *.md rejected & missing index reports Help file not
  // found
  std::filesystem::create_directories(guard.tmp_dir / "dir_topic.md");
  std::filesystem::current_path(guard.tmp_dir);

  g.out.str("");
  test::expect_false(
      GB::commands::dispatch_help("help dir_topic", g, tmp_dir_str));
  test::expect_contains(g.out.str(), "Help on that subject unavailable.");

  g.out.str("");
  test::expect_false(GB::commands::dispatch_help("help", g, tmp_dir_str));
  test::expect_contains(g.out.str(), "Help file not found.");
}

}  // namespace

int main() {
  test_help_matrix();
  test_help_command_dispatch();
  test_help_dir_fallbacks();

  std::println(std::cout, "✓ help_command_test passed!");
  return 0;
}
