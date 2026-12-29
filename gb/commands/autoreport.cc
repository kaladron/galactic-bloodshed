// SPDX-License-Identifier: Apache-2.0

/// \file autoreport.cc
/// \brief Auto-report toggling command.
/// \brief Tell server to generate a report for each planet.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool autoreport(CommandArgs args, GameObj& g) {
  const auto target_planet = [&]() -> std::optional<PlanetId> {
    const auto loc = args.next();
    if (!loc) {
      if (g.level() != ScopeLevel::LEVEL_PLAN) {
        g.out << "Scope must be a planet.\n";
        return std::nullopt;
      }
      return PlanetId{g.snum(), g.pnum()};
    }
    auto place =
        Place::resolve_visible(g.entity_manager, g.scope_context(), *loc);
    if (!place) {
      g.out << format_place_error(place.error());
      g.out << "Scope must be a planet.\n";
      return std::nullopt;
    }
    if (place->level != ScopeLevel::LEVEL_PLAN) {
      g.out << "Scope must be a planet.\n";
      return std::nullopt;
    }
    return PlanetId{place->snum, place->pnum};
  }();
  if (!target_planet) {
    return false;
  }
  const PlanetId planet_id = *target_planet;

  const auto& target_star = *g.entity_manager.peek_star(planet_id.star());
  require_star_control(g, target_star);

  bool enabled = false;
  g.entity_manager.mutate_planet(planet_id, [&](Planet& p) {
    enabled = p.ensure_colony(g.player()).toggle_autoreport();
  });

  g.present(GB::presentation::make_output_message(
      std::format("Autoreport on {} has been {}.\n",
                  target_star.get_planet_name(planet_id.planet()),
                  enabled ? "set" : "unset")));
  return true;
}

const CommandDescriptor autoreport_cmd{
    .name = "autoreport",
    .roles = {},
    .scopes = AllowedScopes::non_universe(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "autoreport [<planet>]",
    .description = "Toggle automatic production reports for a planet",
    .handler = &autoreport,
};

}  // namespace GB::commands
