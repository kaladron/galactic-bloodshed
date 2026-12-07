// SPDX-License-Identifier: Apache-2.0

/// \file center.cc
/// \brief Center scope on a star system.

module;

import gb.entities;
import gb.services;
import std;

module commands;

namespace GB::commands {
bool center(const command_t& argv, GameObj& g) {
  if (argv.size() != 2) {
    g.out << "center: which star?\n";
    return false;
  }
  auto where =
      Place::resolve(g.entity_manager, g.scope_context(), argv[1], true);

  if (!where) {
    g.out << format_place_error(where.error());
    g.out << "center: bad scope.\n";
    return false;
  }
  if (where->level == ScopeLevel::LEVEL_SHIP) {
    g.out << "CHEATER!!!\n";
    return false;
  }
  if (where->level == ScopeLevel::LEVEL_UNIV) {
    g.out << "center: bad scope.\n";
    return false;
  }
  const auto& star = *g.entity_manager.peek_star(where->snum);
  g.set_universe_center(star.coordinates());
  if (where->level == ScopeLevel::LEVEL_PLAN) {
    const auto& planet =
        *g.entity_manager.peek_planet(where->snum, where->pnum);
    g.set_system_center(planet.system_coordinates());
  } else {
    g.set_system_center({0.0, 0.0});
  }
  return true;
}

constexpr std::array<std::string_view, 1> center_aliases{"centre"};

const CommandDescriptor center_cmd{
    .name = "center",
    .aliases = center_aliases,
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 2,
    .syntax = "center <star>",
    .description = "Change global map centerpoint to another star",
    .handler = &center,
};

}  // namespace GB::commands
