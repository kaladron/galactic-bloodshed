// SPDX-License-Identifier: Apache-2.0

/// \file dock.cc
/// \brief Peacefully dock a ship with another ship.

module;

import std;
import gb.entities;
import gb.mechanics;
import gb.presentation.ship_ops;
import gb.services;

module commands;

namespace GB::commands {

bool dock(CommandArgs args, GameObj& g) {
  const std::string_view ship_selector = args.word("ship");
  const auto target_id = string_to_shipnum(args.word("target"));
  if (!target_id) {
    g.out << "Invalid ship number.\n";
    return false;
  }

  bool any_docked = false;
  for (auto ship_handle : ScopedCommandableShips(g, ship_selector)) {
    auto res = dock_single_ship(g.entity_manager, *ship_handle, *target_id,
                                g.player(), g.governor(), g.god());
    if (!res) {
      g.out << GB::presentation::render_peaceful_dock_error(res.error());
      if (res.error().abort_loop) {
        return any_docked;
      }
      continue;
    }

    g.present(*res);
    any_docked = true;
  }

  return any_docked;
}

const CommandDescriptor dock_cmd{
    .name = "dock",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 3,
    .max_args = 3,
    .syntax = "dock <ship> <target_ship>",
    .description = "Dock a ship with another ship",
    .handler = &dock,
};

}  // namespace GB::commands
