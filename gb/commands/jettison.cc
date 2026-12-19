// SPDX-License-Identifier: Apache-2.0

/// \file jettison.cc
/// \brief Functions for jettisoning cargo into deep space.

module commands;

import gb.entities;
import gb.mechanics;
import gb.presentation.ship_ops;
import gb.services;
import std;

namespace GB::commands {
bool jettison(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  const std::string_view ship_selector = args.word("ship");
  const char commod = first_char(args.word("commodity"));

  std::int64_t requested_amount = 0;
  if (!args.exhausted()) {
    requested_amount = args.integer<std::int64_t>("amount");
  }

  bool success = false;

  for (auto ship_handle : ScopedCommandableShips(g, ship_selector)) {
    const double old_mass = ship_handle->mass();
    auto res = jettison_ship_cargo(*ship_handle, commod, requested_amount,
                                   g.race->mass());
    if (!res) {
      g.out << GB::presentation::render_jettison_error(res.error());
      if (res.error().reason == JettisonErrorReason::InvalidCommodity) {
        return false;
      }
      continue;
    }
    g.entity_manager.propagate_carried_mass_delta(
        *ship_handle, ship_handle->mass() - old_mass);
    g.present(*res);
    success = true;
  }
  return success;
}

const CommandDescriptor jettison_cmd{
    .name = "jettison",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 3,
    .max_args = 4,
    .syntax = "jettison <ship> <commodity> [<amount>]",
    .description = "Unload commodities from a ship into space",
    .handler = &jettison,
};

}  // namespace GB::commands
