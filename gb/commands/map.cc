// SPDX-License-Identifier: Apache-2.0

/// \file map.cc
/// \brief Cartesian coordinate map of a planet's surface or orbit display.

module;

import gb.entities;
import gb.mechanics;
import gb.presentation.planet_views;
import gb.services;
import std;

module commands;

namespace GB::commands {
bool map(CommandArgs args, GameObj& g) {
  auto where = Place::resolve_visible(g.entity_manager, g.scope_context(),
                                      args.peek().value_or(std::string_view{}));
  if (!where) {
    g.out << format_place_error(where.error());
    return false;
  }

  switch (where->level) {
    case ScopeLevel::LEVEL_SHIP:
      g.out << "Bad scope.\n";
      return false;
    case ScopeLevel::LEVEL_PLAN: {
      const PlanetId planet_id{where->snum, where->pnum};
      const auto& p = *g.entity_manager.peek_planet(planet_id);
      const auto viewer = g.scope_context();
      if (g.ui_mode() == UiMode::ASCII && !viewer.can_see_planet(p) &&
          !has_planet_sight(g.entity_manager, planet_id, g.player(), g.god())) {
        const auto& star = *g.entity_manager.peek_star(planet_id.star());
        g.out << std::format("You have not explored {} yet.\n",
                             star.get_planet_name(planet_id.planet()));
        return false;
      }
      auto ascii_map = build_planet_map(g.entity_manager, p, g.player(),
                                        g.governor(), g.race(), g.god());
      ascii_map.use_color = g.color();
      g.present(GB::presentation::PlanetMapOutputViewModel{
          .ascii_map = std::move(ascii_map),
          .planet = GB::presentation::project_planet_view(g.entity_manager,
                                                          viewer, planet_id),
          .sectors = GB::presentation::project_sector_grid_view(
              g.entity_manager, viewer, planet_id),
      });
      return true;
    }
    case ScopeLevel::LEVEL_UNIV:
    case ScopeLevel::LEVEL_STAR:
      return present_orbit_map(args, g); /* make orbit map instead */
  }
}

const CommandDescriptor map_cmd{
    .name = "map",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "map [<path>]",
    .description =
        "Cartesian coordinate map of a planet's surface or orbit display",
    .handler = &map,
};

}  // namespace GB::commands
