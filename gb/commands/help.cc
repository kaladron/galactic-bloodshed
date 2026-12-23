// SPDX-License-Identifier: Apache-2.0

/// \file help.cc
/// \brief Display game documentation and help.

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import std;

module commands;

namespace GB::commands {

namespace {

constexpr std::size_t max_help_topic_len = 64;

[[nodiscard]] bool is_safe_help_filename_char(char ch) noexcept {
  return is_ascii_alnum(ch) || ch == '_' || ch == '-';
}

[[nodiscard]] bool is_existing_regular_file(const std::filesystem::path& path) {
  std::error_code ec;
  return std::filesystem::is_regular_file(path, ec) && !ec;
}

std::optional<std::filesystem::path>
resolve_help_file(std::string_view topic, std::string_view help_dir_override) {
  if (topic.empty() || topic.size() > max_help_topic_len ||
      !std::ranges::all_of(topic, is_safe_help_filename_char)) {
    return std::nullopt;
  }
  std::filesystem::path help_dir =
      !help_dir_override.empty() ? std::filesystem::path{help_dir_override}
                                 : std::filesystem::path{HELP_DIR};
  auto path = help_dir / std::format("{}.md", topic);
  if (is_existing_regular_file(path)) {
    return path;
  }
  for (const auto& dev_dir : {"help", "../help", "../../help"}) {
    auto dev_path =
        std::filesystem::path(dev_dir) / std::format("{}.md", topic);
    if (is_existing_regular_file(dev_path)) {
      return dev_path;
    }
  }
  return std::nullopt;
}

std::optional<std::filesystem::path>
resolve_help_path(std::string_view topic, std::string_view help_dir_override) {
  if (auto path = resolve_help_file(topic, help_dir_override)) {
    return path;
  }
  if (topic.starts_with("@@")) {
    return resolve_help_file(topic.substr(2), help_dir_override);
  }
  if (const auto* desc = find_command_descriptor(topic);
      desc != nullptr && desc->name != topic) {
    return resolve_help_path(desc->name, help_dir_override);
  }
  return std::nullopt;
}

// TODO(C++26): Replace runtime filesystem reads under HELP_DIR with
// compile-time #embed + static asset lookup once Clang supports P1967R14
// #embed in -std=c++26 without -Wc23-extensions.
std::optional<std::string> load_help_topic(std::string_view topic,
                                           std::string_view help_dir_override) {
  auto path = resolve_help_path(topic, help_dir_override);
  if (!path) {
    return std::nullopt;
  }
  std::ifstream f(*path);
  std::string content;
  std::string line;
  while (std::getline(f, line)) {
    content += line;
    content.push_back('\n');
  }
  return content;
}

thread_local std::optional<std::string_view> help_dir_override_for_dispatch;

class ScopedHelpDirOverride {
public:
  explicit ScopedHelpDirOverride(std::string_view dir) noexcept
      : prev_(std::exchange(help_dir_override_for_dispatch, dir)) {}
  ~ScopedHelpDirOverride() {
    help_dir_override_for_dispatch = prev_;
  }
  ScopedHelpDirOverride(const ScopedHelpDirOverride&) = delete;
  ScopedHelpDirOverride& operator=(const ScopedHelpDirOverride&) = delete;

private:
  std::optional<std::string_view> prev_;
};

}  // namespace

bool help(CommandArgs args, GameObj& g) {
  std::string_view help_dir_override;
  if (help_dir_override_for_dispatch.has_value()) {
    help_dir_override = *help_dir_override_for_dispatch;
  } else if (const char* env_help = std::getenv("GB_HELPDIR")) {
    help_dir_override = env_help;
  }

  const auto topic_arg = args.next();
  const bool is_index = !topic_arg.has_value();
  const std::string_view topic = topic_arg.value_or("help");
  auto content = load_help_topic(topic, help_dir_override);
  if (!content) {
    g.out << (is_index ? "Help file not found.\n"
                       : "Help on that subject unavailable.\n");
    return false;
  }

  g.present(GB::presentation::HelpViewModel{
      .topic = std::string{topic},
      .is_index = is_index,
      .content = *std::move(content),
  });
  return true;
}

const CommandDescriptor help_cmd{
    .name = "help",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "help [<topic>]",
    .description = "Display general help or documentation for a specific topic",
    .handler = &help,
};

bool dispatch_help(std::string_view command_line, GameObj& g,
                   std::string_view help_dir_override) {
  ScopedHelpDirOverride guard(help_dir_override);
  return dispatch_command(g, help_cmd, command_line);
}

}  // namespace GB::commands
