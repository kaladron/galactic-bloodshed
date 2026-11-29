// SPDX-License-Identifier: Apache-2.0

/// \file segment.cc
/// \brief Trigger segment movement (deity only).

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import gb.turn;
import std;

module commands;

namespace GB::commands {

bool segment(const command_t& argv, GameObj& g) {
  if (argv.size() > 2) {
    g.out << "Syntax: @@segment [seg_num]\n";
    return false;
  }

  std::optional<segments_t> seg_num;
  if (argv.size() == 2) {
    const auto* state = g.entity_manager.peek_server_state();
    const segments_t max_segs =
        state ? std::max<segments_t>(1, state->segments) : 1;
    auto res = parse_int<segments_t>(argv[1]);
    if (!res || *res < 0 || *res > max_segs) {
      g.out << "Invalid segment number.\n";
      return false;
    }
    if (*res > 0) {
      seg_num = *res;
    }
  }

  g.session_registry.flush_all();
  do_segment(g.entity_manager, g.session_registry, TurnTrigger::Forced,
             seg_num);
  g.present(GB::presentation::make_output_message(
      "Starting segment movement...\nSegment completed.\n"));
  return true;
}

const CommandDescriptor segment_cmd{
    .name = "@@segment",
    .roles = {.god_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .syntax = "@@segment [seg_num]",
    .description = "Trigger segment movement (deity only)",
    .handler = &segment,
    .transactional = false,
};

}  // namespace GB::commands
