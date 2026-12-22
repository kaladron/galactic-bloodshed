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

namespace {

bool exit_emulation(GameObj& g) {
  if (g.end_emulation() == SessionStatus::EmulationRestored) {
    g.present(GB::presentation::make_output_message(
        g.format_emulation_restored_message()));
    return true;
  }
  g.present(GB::presentation::make_output_message(
      "Your session is no longer active.\n"));
  return false;
}

const Race* validate_emulation_target(GameObj& g, player_t new_player,
                                      governor_t new_gov) {
  if (new_player == g.player()) {
    g.out << "You cannot emulate your own empire.\n";
    return nullptr;
  }
  const Race* race = nullptr;
  try {
    race = g.entity_manager.peek_race(new_player);
  } catch (const EntityNotFoundError&) {
    g.out << std::format("Player {} does not exist.\n", new_player);
    return nullptr;
  }
  if (race->dissolved()) {
    g.out << std::format("Player {} has dissolved.\n", new_player);
    return nullptr;
  }
  if (race->god()) {
    g.out << "You cannot emulate a deity empire.\n";
    return nullptr;
  }
  if (!race->has_governor(new_gov)) {
    g.out << std::format("Governor {} is not active.\n", new_gov);
    return nullptr;
  }
  if (g.session_registry.is_connected(new_player, new_gov)) {
    g.out << std::format("Player {} governor {} is currently connected.\n",
                         new_player, new_gov);
    return nullptr;
  }
  if (g.session_registry.is_emulated(new_player, new_gov)) {
    g.out << std::format("Player {} governor {} is already being emulated.\n",
                         new_player, new_gov);
    return nullptr;
  }
  return race;
}

}  // namespace

bool emulate(CommandArgs args, GameObj& g) {
  if (g.is_emulating()) {
    if (!args.exhausted()) {
      throw UsageError(
          "Already emulating another player; run 'emulate' with no arguments "
          "to exit.\n");
    }
    return exit_emulation(g);
  }
  if (args.exhausted()) {
    throw UsageError("Not currently emulating any player.\n");
  }

  const player_t new_player{args.positive<player_t::value_type>("player")};
  const governor_t new_gov{args.positive<governor_t::value_type>("governor")};
  args.expect_end();

  const Race* race = validate_emulation_target(g, new_player, new_gov);
  if (race == nullptr) {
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
    .roles = {.god_only = true, .allow_emulating_deity = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 3,
    .syntax = "emulate [<player> <governor>]",
    .description = "Emulate another player and governor (deity only)",
    .handler = &emulate,
};

}  // namespace GB::commands
