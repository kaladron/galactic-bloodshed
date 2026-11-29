// SPDX-License-Identifier: Apache-2.0

/// \file next.cc
/// \brief Advance to the next movement segment or full update (deity only).

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import gb.turn;
import std;

module commands;

namespace GB::commands {

bool next(const command_t& argv, GameObj& g) {
  if (argv.size() > 1) {
    g.out << "Syntax: @@next\n";
    return false;
  }

  g.session_registry.flush_all();
  const TurnStepKind step =
      do_next_thing(g.entity_manager, g.session_registry, TurnTrigger::Forced);
  const auto& state = *g.entity_manager.peek_server_state();
  if (step == TurnStepKind::Segment) {
    g.present(GB::presentation::make_output_message(
        std::format("Starting segment movement...\nSegment {}/{} completed.\n",
                    state.nsegments_done, state.segments)));
  } else {
    g.present(GB::presentation::make_output_message(std::format(
        "Starting update...\nUpdate {} completed.\n", state.nupdates_done)));
  }
  return true;
}

const CommandDescriptor next_cmd{
    .name = "@@next",
    .roles = {.god_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .syntax = "@@next",
    .description =
        "Advance to the next movement segment or full update (deity only)",
    .handler = &next,
    .transactional = false,
};

}  // namespace GB::commands
