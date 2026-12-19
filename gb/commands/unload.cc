// SPDX-License-Identifier: Apache-2.0

/// \file unload.cc
/// \brief Unload commodities from ships onto planets or docked vessels.

module;

import gb.entities;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool unload(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  const std::string_view ship_selector = args.word("ship");
  const std::string_view commod_arg = args.word("commodity");
  if (commod_arg.empty()) {
    g.out << "Unload what?\n";
    return false;
  }

  std::int64_t requested_amt = 0;
  if (!args.exhausted()) {
    requested_amt = args.integer<std::int64_t>("amount");
    if (requested_amt == std::numeric_limits<std::int64_t>::min()) {
      throw UsageError("Invalid amount: expected an integer.\n");
    }
  }

  const char commod = first_char(commod_arg);
  bool success = false;
  for (auto ship_handle : ScopedCommandableShips(g, ship_selector)) {
    bool should_return_early = false;
    if (dispatch_cargo_transfer(*ship_handle, commod, -requested_amt, true, g,
                                should_return_early)) {
      success = true;
      if (should_return_early) {
        return true;
      }
    }
  }
  return success;
}

const CommandDescriptor unload_cmd{
    .name = "unload",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::dynamic(),
    .min_args = 3,
    .max_args = 4,
    .syntax = "unload <ship> <commodity> [<amount>]",
    .description = "Unload commodities from a ship",
    .handler = &unload,
};

}  // namespace GB::commands
