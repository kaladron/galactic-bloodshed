// SPDX-License-Identifier: Apache-2.0

/// \file emulate.cc
/// \brief Emulate another player and governor (deity only).

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool emulate(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  const player_t new_player{args.positive<player_t::value_type>("player")};
  const governor_t new_gov{args.positive<governor_t::value_type>("governor")};

  const Race* race = nullptr;
  try {
    race = g.entity_manager.peek_race(new_player);
  } catch (const EntityNotFoundError&) {
    g.out << std::format("Player {} does not exist.\n", new_player);
    return false;
  }
  if (race->dissolved()) {
    g.out << std::format("Player {} has dissolved.\n", new_player);
    return false;
  }
  if (!race->has_governor(new_gov)) {
    g.out << std::format("Governor {} is not active.\n", new_gov);
    return false;
  }

  // Switch to new player/governor while recording native deity identity
  g.emulate(new_player, new_gov);

  g.present(GB::presentation::make_output_message(
      std::format("Emulating {} \"{}\" [{},{}]\n", race->name(),
                  race->governor(new_gov).name, new_player, new_gov)));
  return true;
}

const CommandDescriptor emulate_cmd{
    .name = "emulate",
    .roles = {.god_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 3,
    .max_args = 3,
    .syntax = "emulate <player> <governor>",
    .description = "Emulate another player and governor (deity only)",
    .handler = &emulate,
};

}  // namespace GB::commands
