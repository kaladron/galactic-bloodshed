// SPDX-License-Identifier: Apache-2.0

/// \file repair.cc
/// \brief Repair ships and structures.

module commands;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

namespace GB::commands {
bool repair(const command_t& argv, GameObj& g) {
  const player_t Playernum = g.player();

  Place where = g.place();
  bool has_coords = false;
  if (argv.size() > 1) {
    if (std::isdigit(static_cast<unsigned char>(first_char(argv[1]))) &&
        argv[1].contains(',')) {
      has_coords = true;
    } else {
      auto resolved =
          Place::resolve(g.entity_manager, g.scope_context(), argv[1]);
      if (!resolved) {
        g.out << format_place_error(resolved.error());
        return false;
      }
      if (resolved->level != ScopeLevel::LEVEL_PLAN) {
        g.out << "Scope must be a planet.\n";
        return false;
      }
      where = *resolved;
    }
  }

  const auto& planet_ref =
      *g.entity_manager.peek_planet(where.snum, where.pnum);
  if (!g.god()) {
    const auto& star_ref = *g.entity_manager.peek_star(where.snum);
    if (!star_ref.control(Playernum, g.governor())) {
      g.out << "You are not authorized to do that in this system.\n";
      return false;
    }
    if (const auto enslaver = planet_ref.slaved_to();
        enslaver && *enslaver != Playernum) {
      g.out << std::format("This planet is enslaved to player {}.\n",
                           *enslaver);
      return false;
    }
  }
  if (!planet_ref.colony(Playernum).has_sectors()) {
    g.out << "You don't own any sectors on this planet.\n";
    return false;
  }

  std::pair<Coordinates, Coordinates> bounds{
      Coordinates{0, 0}, planet_ref.dimensions() - Coordinates{1, 1}};
  if (has_coords) {
    auto coords = get4args(argv[1]);
    if (!coords) {
      g.out << "Invalid coordinate format. Use: x,y or xl:xh,yl:yh\n";
      return false;
    }
    bounds = *coords;
  }

  const auto [low, high] = bounds;
  int sectors = 0;
  resource_t cost = 0;
  g.entity_manager.mutate_sectormap(
      where.snum, where.pnum, [&](SectorMap& smap) {
        g.entity_manager.mutate_planet(where.snum, where.pnum, [&](Planet& p) {
          auto colony = p.find_colony_mut(Playernum);
          if (!colony) {
            return;
          }
          for (Sector& s : smap.within_box(low, high)) {
            if (s.is_repairable_by(Playernum) &&
                colony->try_withdraw(CommodType::RESOURCE,
                                     SECTOR_REPAIR_COST)) {
              s.repair();
              cost += SECTOR_REPAIR_COST;
              sectors += 1;
            }
          }
        });
      });

  g.present(GB::presentation::make_output_message(std::format(
      "{} sectors repaired at a cost of {} resources.\n", sectors, cost)));
  return true;
}

const CommandDescriptor repair_cmd{
    .name = "repair",
    .roles = {.star_control = true, .forbid_enslaved_planet = true},
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::free(),
    .min_args = 1,
    .syntax = "repair [<coords>]",
    .description = "Repair wasted sectors on a planet",
    .handler = &repair,
};

}  // namespace GB::commands
