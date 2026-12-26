// SPDX-License-Identifier: Apache-2.0

/// \file explore.cc
/// \brief Global census and exploration survey of known stars and worlds.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {
bool explore(CommandArgs args, GameObj& g) {
  const player_t Playernum = g.player();
  std::optional<starnum_t> target_star{std::nullopt};

  if (const auto loc = args.next()) {
    auto where =
        Place::resolve_visible(g.entity_manager, g.scope_context(), *loc);
    if (!where) {
      g.out << format_place_error(where.error());
      g.out << "explore: bad scope.\n";
      return false;
    }
    if (where->level == ScopeLevel::LEVEL_SHIP ||
        where->level == ScopeLevel::LEVEL_UNIV) {
      g.out << std::format("Bad scope '{}'\n", *loc);
      return false;
    }
    target_star = where->snum;
  }

  const auto& sdata = *g.entity_manager.peek_universe();
  GB::presentation::ExploreViewModel vm{
      .global_ap = sdata.get_AP(Playernum),
  };

  const auto viewer = g.scope_context();
  for (const Star& star_ref : StarList::readonly(g.entity_manager)) {
    if (target_star && (*target_star != star_ref.star_id())) {
      continue;
    }
    if (!viewer.can_see_star(star_ref)) {
      continue;
    }

    GB::presentation::ExploreStarEntry star_entry{
        .star_name = star_ref.get_name(),
        .stability = viewer.can_see(g.race().tech() >= TECH_SEE_STABILITY)
                         ? std::optional<int>{star_ref.stability()}
                         : std::nullopt,
        .ap = star_ref.AP(Playernum),
    };

    for (const Planet& pl :
         PlanetList::readonly(g.entity_manager, star_ref.star_id(), star_ref)) {
      const planetnum_t pnum = pl.planet_order();
      const auto& pinfo = pl.colony(Playernum);
      GB::presentation::ExplorePlanetRow row{
          .planet_order = pnum,
          .planet_name = star_ref.get_planet_name(pnum),
          .explored = viewer.can_see_planet(pl),
      };
      if (row.explored) {
        row.autorep = pinfo.has_autoreport();
        row.inhabited = pinfo.has_sectors();
        row.enslaved = pl.is_enslaved();
        for (const auto [other_player, info] : pl.colonies()) {
          if (other_player != Playernum && info.has_sectors()) {
            row.alien_owners.push_back(other_player);
          }
        }
        row.toxic = (pl.toxic() > 70);
        row.type_name = pl.type_name();
        row.compatibility = pl.compatibility(g.race());
      }
      star_entry.planets.push_back(std::move(row));
      vm.planet_views.push_back(GB::presentation::project_planet_view(
          g.entity_manager, viewer, star_ref.star_id(), pnum));
    }

    vm.stars.push_back(std::move(star_entry));
    vm.star_views.push_back(GB::presentation::project_star_view(
        g.entity_manager, viewer, star_ref.star_id()));
  }

  g.present(vm);
  return true;
}

const CommandDescriptor explore_cmd{
    .name = "explore",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "explore [<where>]",
    .description =
        "Global census and exploration survey of known stars and worlds",
    .handler = &explore,
};

}  // namespace GB::commands
