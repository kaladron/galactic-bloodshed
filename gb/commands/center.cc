// SPDX-License-Identifier: Apache-2.0

/// \file center.cc
/// \brief Center scope on a star system.

module;

import gb.entities;
import gb.services;
import std;

module commands;

namespace {

void center_on_place(GameObj& g, const Place& where) {
  const auto& star = *g.entity_manager.peek_star(where.snum);
  g.set_universe_center(star.coordinates());
  if (where.level == ScopeLevel::LEVEL_PLAN) {
    const auto& planet =
        *g.entity_manager.peek_planet(PlanetId{where.snum, where.pnum});
    g.set_system_center(planet.system_coordinates());
  } else {
    g.set_system_center({0.0, 0.0});
  }
}

bool in_star_or_planet_scope(const GameObj& g) noexcept {
  return g.level() == ScopeLevel::LEVEL_STAR ||
         g.level() == ScopeLevel::LEVEL_PLAN;
}

}  // namespace

namespace GB::commands {
bool center(CommandArgs args, GameObj& g) {
  const auto target_opt = args.next();
  if (!target_opt) {
    if (in_star_or_planet_scope(g)) {
      center_on_place(g, Place(g.level(), g.snum(), g.pnum()));
    } else {
      g.set_universe_center({0.0, 0.0});
      g.set_system_center({0.0, 0.0});
    }
    return true;
  }

  const std::string_view target = *target_opt;
  auto where =
      Place::resolve_visible(g.entity_manager, g.scope_context(), target);

  if (!where && in_star_or_planet_scope(g) &&
      target.find('/') == std::string_view::npos) {
    const auto& current_star = *g.entity_manager.peek_star(g.snum());
    if (target == current_star.get_name()) {
      where = Place(ScopeLevel::LEVEL_STAR, g.snum(), 0);
    } else if (g.level() == ScopeLevel::LEVEL_PLAN &&
               target == current_star.get_planet_name(g.pnum())) {
      where = Place(ScopeLevel::LEVEL_PLAN, g.snum(), g.pnum());
    }
  }

  if (!where) {
    // Suppress distinct star/planet exploration errors so unexplored targets
    // fail identically to nonexistent ones without revealing names.
    const auto kind = where.error().kind;
    if (kind != PlaceErrorKind::StarUnexplored &&
        kind != PlaceErrorKind::NoSuchStar &&
        kind != PlaceErrorKind::PlanetUnexplored &&
        kind != PlaceErrorKind::NoSuchPlanet) {
      g.out << format_place_error(where.error());
    }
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
  center_on_place(g, *where);
  return true;
}

constexpr std::array<std::string_view, 1> center_aliases{"centre"};

const CommandDescriptor center_cmd{
    .name = "center",
    .aliases = center_aliases,
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "center [<star|planet>]",
    .description = "Change map centerpoint to a star, planet, or current scope",
    .handler = &center,
};

}  // namespace GB::commands
