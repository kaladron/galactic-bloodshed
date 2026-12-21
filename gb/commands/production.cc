// SPDX-License-Identifier: Apache-2.0

/// \file production.cc
/// \brief Display planet and sector production estimates.

module;

import gb.entities;
import gb.presentation.planet_views;
import gb.services;
import std;

module commands;

namespace {

void append_planet_production(GameObj& g, const Star& star_ref,
                              const Planet& pl,
                              GB::presentation::ProductionReportViewModel& vm) {
  const auto& col = pl.colony(g.player());
  if (!col.explored() || !col.has_sectors() ||
      !star_ref.control(g.player(), g.governor())) {
    return;
  }
  vm.rows.push_back({
      .snum = star_ref.star_id(),
      .pnum = pl.planet_order(),
      .star_name = star_ref.get_name(),
      .planet_name = star_ref.get_planet_name(pl.planet_order()),
      .type_symbol = pl.type_symbol(),
      .autoreport = col.has_autoreport(),
      .governor = star_ref.governor(g.player()),
      .total_resources = pl.total_resources(),
      .production = col.last_production(),
      .tox_thresh = col.tox_thresh().value_or(0),
  });
  vm.planets.push_back(GB::presentation::project_planet_view(
      g.entity_manager, g.scope_context(), star_ref.star_id(),
      pl.planet_order()));
}

void append_star_production(GameObj& g, starnum_t star,
                            GB::presentation::ProductionReportViewModel& vm) {
  const auto& star_ref = *g.entity_manager.peek_star(star);
  if (!star_ref.is_explored_by(g.player())) return;

  for (const auto& pl :
       PlanetList::readonly(g.entity_manager, star, star_ref)) {
    append_planet_production(g, star_ref, pl, vm);
  }
}

}  // namespace

namespace GB::commands {
bool production(CommandArgs args, GameObj& g) {
  GB::presentation::ProductionReportViewModel vm{};

  if (args.exhausted()) {
    for (const Star& star : StarList::readonly(g.entity_manager)) {
      append_star_production(g, star.star_id(), vm);
    }
  } else {
    while (const auto arg = args.next()) {
      auto where =
          Place::resolve_visible(g.entity_manager, g.scope_context(), *arg);
      if (!where || where->level == ScopeLevel::LEVEL_UNIV ||
          where->level == ScopeLevel::LEVEL_SHIP) {
        vm.bad_locations.emplace_back(*arg);
        continue;
      }
      if (where->level == ScopeLevel::LEVEL_PLAN) {
        const auto& star_ref = *g.entity_manager.peek_star(where->snum);
        if (star_ref.is_explored_by(g.player())) {
          const auto& pl =
              *g.entity_manager.peek_planet(where->snum, where->pnum);
          append_planet_production(g, star_ref, pl, vm);
        }
      } else {
        append_star_production(g, where->snum, vm);
      }
    }
  }

  g.present(vm);
  return true;
}

const CommandDescriptor production_cmd{
    .name = "production",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .syntax = "production [<location> ...]",
    .description = "Display planet and sector production estimates",
    .handler = &production,
};

}  // namespace GB::commands
