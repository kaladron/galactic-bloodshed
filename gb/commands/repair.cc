// SPDX-License-Identifier: Apache-2.0

/// \file repair.cc
/// \brief Repair ships and structures.

module commands;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

namespace GB::commands {
bool repair(CommandArgs args, GameObj& g) {
  const player_t Playernum = g.player();

  Place where = g.place();
  std::optional<std::string_view> coords_arg;
  if (const auto target = args.next()) {
    if (std::isdigit(static_cast<unsigned char>(target->front())) &&
        target->contains(',')) {
      coords_arg = *target;
    } else {
      auto resolved =
          Place::resolve_visible(g.entity_manager, g.scope_context(), *target);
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
  const auto& star_ref = *g.entity_manager.peek_star(where.snum);
  require_star_control(g, star_ref);
  require_not_foreign_enslaved(g, planet_ref);
  if (!planet_ref.colony(Playernum).has_sectors()) {
    g.out << "You don't own any sectors on this planet.\n";
    return false;
  }

  std::pair<Coordinates, Coordinates> bounds{
      Coordinates{0, 0}, planet_ref.dimensions() - Coordinates{1, 1}};
  if (coords_arg) {
    auto coords = get4args(*coords_arg);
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
    .roles = {},
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "repair [<coords>]",
    .description = "Repair wasted sectors on a planet",
    .handler = &repair,
};

}  // namespace GB::commands
