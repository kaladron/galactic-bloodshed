// SPDX-License-Identifier: Apache-2.0

/// \file arm.cc
/// \brief Arm sector civilian population into military troops.

module;

import gb.entities;
import gb.services;
import gb.mechanics;
import gb.presentation;
import std;

module commands;

namespace GB::commands {

bool arm(CommandArgs args, GameObj& g) {
  const auto coords_opt = Coordinates::parse(args.word("sector"));
  if (!coords_opt) {
    g.out << "Bad format for sector.\n";
    return false;
  }

  std::optional<population_t> requested_amount{std::nullopt};
  if (!args.exhausted()) {
    requested_amount = args.positive<population_t>("civilians");
  }

  auto res = arm_sector_militia(g.entity_manager, PlanetId{g.snum(), g.pnum()},
                                *coords_opt, requested_amount, g.player(),
                                g.governor());
  if (!res) {
    g.out << GB::presentation::format_militia_error(res.error());
    return false;
  }

  g.present(*res);
  return true;
}

const CommandDescriptor arm_cmd{
    .name = "arm",
    .roles = {.no_guests = true, .star_control = true},
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::free(),
    .min_args = 2,
    .max_args = 3,
    .syntax = "arm <sector x,y> [<# of civs>]",
    .description = "Convert civilian population to military units",
    .handler = &arm,
};

}  // namespace GB::commands