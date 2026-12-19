// SPDX-License-Identifier: Apache-2.0

/// \file cs.cc
/// \brief Change current scope level or default home system.

module;

import gb.entities;
import gb.presentation.core;
import gb.services;
import std;

module commands;

namespace {

/**
 * @brief Reset the governor's current scope to their configured default home
 * scope.
 */
bool change_to_default_scope(GameObj& g) {
  g.set_default_scope(g.current_governor());
  g.set_system_center({0.0, 0.0});
  if (const auto star_id = g.enclosing_star()) {
    const auto& star = *g.entity_manager.peek_star(*star_id);
    g.set_universe_center(star.coordinates());
  } else {
    g.set_universe_center({0.0, 0.0});
  }
  return true;
}

/**
 * @brief Update viewport center coordinates when navigating away from a planet
 * scope.
 */
void update_viewport_from_planet(GameObj& g, const Place& where) {
  const auto& planet = *g.entity_manager.peek_planet(g.snum(), g.pnum());
  if (where.level == ScopeLevel::LEVEL_STAR && where.snum == g.snum()) {
    g.set_system_center(planet.system_coordinates());
  } else if (where.level == ScopeLevel::LEVEL_UNIV) {
    const auto& star = *g.entity_manager.peek_star(g.snum());
    g.set_universe_center(planet.absolute_coordinates(star));
  } else {
    g.set_system_center({0.0, 0.0});
  }
}

const Ship* try_peek_ship(EntityManager& em, shipnum_t shipno) {
  try {
    return em.peek_ship(shipno);
  } catch (const EntityNotFoundError&) {
    return nullptr;
  }
}

SystemCoordinates ship_system_viewport_offset(EntityManager& em, const Ship& s,
                                              const Place& where) {
  if (where.level == ScopeLevel::LEVEL_STAR &&
      s.whatorbits() >= ScopeLevel::LEVEL_STAR && s.storbits() == where.snum) {
    const auto& orbit_star = *em.peek_star(s.storbits());
    return s.coordinates() - orbit_star.coordinates();
  }
  if (where.level == ScopeLevel::LEVEL_PLAN &&
      s.whatorbits() == ScopeLevel::LEVEL_PLAN && s.storbits() == where.snum &&
      s.pnumorbits() == where.pnum) {
    const auto& planet = *em.peek_planet(s.storbits(), s.pnumorbits());
    const auto& orbit_star = *em.peek_star(s.storbits());
    return s.coordinates() - planet.absolute_coordinates(orbit_star);
  }
  return {0.0, 0.0};
}

/**
 * @brief Update viewport center coordinates when navigating away from a ship
 * scope.
 */
void update_viewport_from_ship(GameObj& g, const Place& where) {
  const Ship* s = try_peek_ship(g.entity_manager, g.shipno());
  if (!s || s->docked()) {
    g.set_system_center({0.0, 0.0});
    return;
  }

  if (where.level == ScopeLevel::LEVEL_UNIV) {
    g.set_universe_center(s->coordinates());
    return;
  }
  g.set_system_center(ship_system_viewport_offset(g.entity_manager, *s, where));
}

/**
 * @brief Update viewport center coordinates based on the origin and destination
 * scopes.
 */
void update_viewport_center(GameObj& g, const Place& where) {
  switch (g.level()) {
    case ScopeLevel::LEVEL_UNIV:
      g.set_system_center({0.0, 0.0});
      break;
    case ScopeLevel::LEVEL_STAR:
      if (where.level == ScopeLevel::LEVEL_UNIV) {
        const auto& star = *g.entity_manager.peek_star(g.snum());
        g.set_universe_center(star.coordinates());
      } else {
        g.set_system_center({0.0, 0.0});
      }
      break;
    case ScopeLevel::LEVEL_PLAN:
      update_viewport_from_planet(g, where);
      break;
    case ScopeLevel::LEVEL_SHIP:
      update_viewport_from_ship(g, where);
      break;
  }
}

/**
 * @brief Update the governor's persistent default home scope (`cs -d <scope>`).
 */
bool change_default_home_scope(GameObj& g, std::string_view target_arg) {
  const auto where =
      Place::resolve(g.entity_manager, g.scope_context(), target_arg);
  if (!where) {
    g.out << format_place_error(where.error());
    g.out << "cs: bad home system.\n";
    return false;
  }
  if (where->level == ScopeLevel::LEVEL_SHIP) {
    g.out << "cs: bad home system.\n";
    return false;
  }

  const player_t playernum = g.player();
  const governor_t governor = g.governor();
  g.entity_manager.mutate_race(playernum, [&](Race& race) {
    auto& gov = race.governor(governor);
    switch (where->level) {
      case ScopeLevel::LEVEL_UNIV:
        gov.set_default_scope_univ();
        break;
      case ScopeLevel::LEVEL_STAR:
        gov.set_default_scope_star(where->snum);
        break;
      case ScopeLevel::LEVEL_PLAN:
        gov.set_default_scope_planet(where->snum, where->pnum);
        break;
      case ScopeLevel::LEVEL_SHIP:
        std::unreachable();
    }
  });

  g.present(GB::presentation::make_output_message(std::format(
      "New home system is {}\n", where->to_string(g.entity_manager))));
  return true;
}

}  // namespace

namespace GB::commands {

bool cs(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  if (args.exhausted()) {
    return change_to_default_scope(g);
  }

  if (args.accept("-d")) {
    const std::string_view target = args.word("scope");
    args.expect_end();
    return change_default_home_scope(g, target);
  }

  const std::string_view target = args.word("scope");
  args.expect_end();

  const auto where =
      Place::resolve(g.entity_manager, g.scope_context(), target);
  if (!where) {
    g.out << format_place_error(where.error());
    g.out << "cs: bad scope.\n";
    return false;
  }

  update_viewport_center(g, *where);
  g.set_scope(*where);
  g.reconcile_scope();
  return true;
}

const CommandDescriptor cs_cmd{
    .name = "cs",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 3,
    .syntax = "cs [<scope> | -d <scope>]",
    .description = "Change current scope level or default home system",
    .handler = &cs,
};

}  // namespace GB::commands
