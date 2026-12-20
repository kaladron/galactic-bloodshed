// SPDX-License-Identifier: Apache-2.0

/// \file log.cc
/// \brief View or update in-memory player command logging (deity only).

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import std;

module commands;

namespace GB::commands {
namespace {

using GB::presentation::make_output_message;

std::string format_player_entry(EntityManager& em, player_t id) {
  if (em.find_player_by_name(std::format("{}", id))) {
    const auto& race = *em.peek_race(id);
    if (race.dissolved()) {
      return std::format("{} [{}] (dissolved)", race.name(), id);
    }
    return std::format("{} [{}]", race.name(), id);
  }
  return std::format("[{}]", id);
}

player_t resolve_remove_target(GameObj& g, const CommandLogPolicy& policy,
                               std::string_view token) {
  // Accept active or dissolved races by name/ID, plus any currently selected
  // numeric ID (e.g. passed via --log-commands for a slot with no race row).
  if (const auto found = g.entity_manager.find_player_by_name(token)) {
    return *found;
  }
  if (const auto parsed = parse_int<player_t::value_type>(token);
      parsed && *parsed >= 1) {
    const player_t id{*parsed};
    if (policy.matches(id)) {
      return id;
    }
  }
  throw CommandRejected("No such player.\n");
}

bool handle_status(const CommandArgs& args, GameObj& g) {
  args.expect_end();
  const auto& policy = g.session_registry.command_log_policy();
  switch (policy.scope()) {
    case CommandLogScope::Off:
      g.present(make_output_message(
          "Command logging: off (in-memory; resets on restart).\n"));
      return true;
    case CommandLogScope::All:
      g.present(make_output_message(
          "Command logging: all players (in-memory; resets on restart).\n"));
      return true;
    case CommandLogScope::Selected:
      break;
  }
  std::string list;
  for (const player_t id : policy.players()) {
    if (!list.empty()) list += ", ";
    list += format_player_entry(g.entity_manager, id);
  }
  g.present(make_output_message(std::format(
      "Command logging: players {} (in-memory; resets on restart).\n", list)));
  return true;
}

bool handle_all(const CommandArgs& args, GameObj& g) {
  args.expect_end();
  g.session_registry.mutable_command_log_policy().set_all();
  g.present(make_output_message("Command logging enabled for all players "
                                "(in-memory; resets on restart).\n"));
  return true;
}

bool handle_off(const CommandArgs& args, GameObj& g) {
  args.expect_end();
  g.session_registry.mutable_command_log_policy().set_off();
  g.present(make_output_message("Command logging disabled.\n"));
  return true;
}

bool handle_add(CommandArgs& args, GameObj& g) {
  const std::string_view token = args.word("player");
  args.expect_end();
  auto& policy = g.session_registry.mutable_command_log_policy();
  if (policy.scope() == CommandLogScope::All) {
    g.present(make_output_message(
        "Command logging is already enabled for all players; run 'log off' "
        "first to log individual players.\n"));
    return false;
  }
  const player_t target = require_active_player(g, token);
  const std::string label = format_player_entry(g.entity_manager, target);
  if (!policy.add_player(target)) {
    g.present(make_output_message(
        std::format("Command logging is already enabled for {}.\n", label)));
    return false;
  }
  g.present(make_output_message(
      std::format("Command logging enabled for {}.\n", label)));
  return true;
}

bool handle_remove(CommandArgs& args, GameObj& g) {
  const std::string_view token = args.word("player");
  args.expect_end();
  auto& policy = g.session_registry.mutable_command_log_policy();
  if (policy.scope() == CommandLogScope::Off) {
    g.present(make_output_message("Command logging is already off.\n"));
    return false;
  }
  if (policy.scope() == CommandLogScope::All) {
    g.present(make_output_message(
        "Command logging is enabled for all players; run 'log off' first to "
        "select individual players.\n"));
    return false;
  }
  const player_t target = resolve_remove_target(g, policy, token);
  const std::string label = format_player_entry(g.entity_manager, target);
  if (!policy.remove_player(target)) {
    g.present(make_output_message(
        std::format("Command logging is not enabled for {}.\n", label)));
    return false;
  }
  if (policy.scope() == CommandLogScope::Off) {
    g.present(make_output_message(
        std::format("Command logging disabled for {} (now off).\n", label)));
    return true;
  }
  g.present(make_output_message(
      std::format("Command logging disabled for {}.\n", label)));
  return true;
}

}  // namespace

bool log(CommandArgs args, GameObj& g) {
  const auto action = args.next();
  if (!action || *action == "status") return handle_status(args, g);
  if (*action == "all") return handle_all(args, g);
  if (*action == "off") return handle_off(args, g);
  if (*action == "add") return handle_add(args, g);
  if (*action == "remove") return handle_remove(args, g);
  throw UsageError(std::format("Unknown log action '{}'.\n", *action));
}

const CommandDescriptor log_cmd{
    .name = "log",
    .roles = {.god_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 3,
    .syntax = "log [status | all | off | add <player> | remove <player>]",
    .description = "View or update in-memory command logging (deity only)",
    .handler = &log,
};

}  // namespace GB::commands
