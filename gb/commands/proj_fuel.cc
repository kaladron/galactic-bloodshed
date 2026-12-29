// SPDX-License-Identifier: Apache-2.0

/// \file proj_fuel.cc
/// \brief Fuel calculation projection command.

module;

import gb.entities;
import gb.mechanics;
import gb.presentation.navigation;
import gb.services;
import std;

module commands;

namespace {

struct FuelTripTarget {
  Place dest;
  UniverseCoordinates dest_coords;
  double dist = 0.0;
  double gravity_factor = 0.0;
  std::string launch_planet_name;
};

struct FuelSimulationResult {
  bool can_complete = false;
  segments_t segments = 0;
  double fuel_used = 0.0;
};

/**
 * @brief Parse and validate the ship argument and movement capability for fuel
 * projection.
 */
std::optional<const Ship&> validate_fuel_ship(std::string_view ship_arg,
                                              bool has_dest, GameObj& g) {
  if (ship_arg.front() != '#') {
    g.out << "Invalid first option.\n\"fuel #<shipnumber> [destination]\"...\n";
    return std::nullopt;
  }
  auto shipno = string_to_shipnum(ship_arg);
  if (!shipno) {
    g.out << std::format("fuel: no such ship {}\n", ship_arg);
    return std::nullopt;
  }
  const auto ship = g.entity_manager.find_ship(*shipno);
  if (!ship) {
    g.out << "Ship not found.\n";
    return std::nullopt;
  }
  if (!ship->alive()) {
    g.out << "Ship not found.\n";
    return std::nullopt;
  }
  if (!g.scope_context().owns_ship(*ship)) {
    g.out << "You do not own this ship.\n";
    return std::nullopt;
  }
  if (!std::holds_alternative<Spaceborne>(ship->location()) && !has_dest) {
    g.out << "You must specify a destination for landed or docked ships...\n";
    return std::nullopt;
  }
  if (ship->speed() == 0) {
    g.out << "That ship is not moving!\n";
    return std::nullopt;
  }
  if (ship->max_speed_capacity() == 0) {
    g.out << "That ship does not have a speed rating...\n";
    return std::nullopt;
  }
  return ship;
}

/**
 * @brief Resolve destination coordinates, exploration visibility, and launch
 * gravity for a fuel projection trip.
 */
std::optional<FuelTripTarget>
resolve_fuel_trip_target(std::optional<std::string_view> dest_arg, GameObj& g,
                         const Ship& ship) {
  double gravity_factor = 0.0;
  std::string plan_buf;
  if (const auto* landed = std::get_if<Landed>(&ship.location())) {
    const auto& p = *g.entity_manager.peek_planet(landed->planet);
    const auto& star = *g.entity_manager.peek_star(landed->planet.star());
    gravity_factor = p.gravity();
    plan_buf = std::format("/{}/{}", star.get_name(),
                           star.get_planet_name(landed->planet.planet()));
  }

  Place tmpdest = std::visit(
      overloaded{
          [](const NoDestination&) { return Place::universe(); },
          [](const StarDestination& s) { return Place::star(s.star); },
          [](const PlanetDestination& p) { return Place::planet(p.planet); },
          [](const ShipTarget& t) { return Place::ship(t.ship); },
      },
      ship.destination());
  if (dest_arg) {
    auto resolved = Place::resolve_any_target(g.entity_manager,
                                              g.scope_context(), *dest_arg);
    if (!resolved) {
      g.out << format_place_error(resolved.error());
      g.out << "fuel:  bad scope.\n";
      return std::nullopt;
    }
    tmpdest = *resolved;
  }
  if (tmpdest.level == ScopeLevel::LEVEL_UNIV) {
    g.out << (!dest_arg ? "That ship currently has no destination orders...\n"
                        : "Invalid ship destination.\n");
    return std::nullopt;
  }

  UniverseCoordinates dest_coords{};
  const auto viewer = g.scope_context();
  if (tmpdest.level == ScopeLevel::LEVEL_SHIP) {
    const auto tmpship = g.entity_manager.find_ship(tmpdest.shipno);
    if (!tmpship) {
      g.out << "Ship not found.\n";
      return std::nullopt;
    }
    if (!tmpship->alive()) {
      g.out << "Ship not found.\n";
      return std::nullopt;
    }
    if (!viewer.owns_ship(*tmpship)) {
      g.out << "Nice try.\n";
      return std::nullopt;
    }
    if (!viewer.god && !followable(g.entity_manager, ship, *tmpship)) {
      g.out << "The ship's destination is out of range.\n";
      return std::nullopt;
    }
    dest_coords = tmpship->coordinates();
  } else if (tmpdest.level == ScopeLevel::LEVEL_PLAN) {
    const auto& dest_star = *g.entity_manager.peek_star(tmpdest.snum);
    const auto ship_owner = ship.owner();
    const bool explored = ship_owner && dest_star.is_explored_by(*ship_owner);
    if (enclosing_star(g.entity_manager.effective_ship_orbit(ship)) !=
            tmpdest.snum &&
        !viewer.can_see(explored)) {
      g.out << "You haven't explored the destination system.\n";
      return std::nullopt;
    }
    const auto& p =
        *g.entity_manager.peek_planet(PlanetId{tmpdest.snum, tmpdest.pnum});
    if (!viewer.can_see_planet(p)) {
      g.out << std::format("You have not explored {} yet.\n",
                           dest_star.get_planet_name(tmpdest.pnum));
      return std::nullopt;
    }
    dest_coords = p.absolute_coordinates(dest_star);
  } else if (tmpdest.level == ScopeLevel::LEVEL_STAR) {
    const auto& dest_star = *g.entity_manager.peek_star(tmpdest.snum);
    dest_coords = dest_star.coordinates();
  }

  const double dist = ship.coordinates().distance_to(dest_coords);
  if (dist <= DIST_TO_LAND) {
    g.out << "That ship is within 10.0 units of the destination.\n";
    return std::nullopt;
  }

  return FuelTripTarget{
      .dest = tmpdest,
      .dest_coords = dest_coords,
      .dist = dist,
      .gravity_factor = gravity_factor,
      .launch_planet_name = std::move(plan_buf),
  };
}

/**
 * @brief Iteratively simulate the trip starting from maximum fuel capacity to
 * determine the minimum fuel required.
 */
FuelSimulationResult simulate_optimal_fuel(const Ship& ship,
                                           const FuelTripTarget& target,
                                           EntityManager& em) {
  auto level = static_cast<double>(ship.max_fuel());
  double fuel_usage = level;
  bool opt_settings = false;
  segments_t number_segments = 0;
  constexpr fuel_t fuel_solver_tolerance = 0.05;

  while (true) {
    SimulatedShip tmpship(ship);
    const auto [can_complete, segs] =
        do_trip(target.dest, tmpship, level, target.gravity_factor,
                target.dest_coords, em);
    if (!can_complete) {
      break;
    }
    number_segments = segs;
    fuel_usage = level;
    opt_settings = true;
    if (tmpship.fuel() < fuel_solver_tolerance) {
      break;
    }
    level -= tmpship.fuel();
  }

  return FuelSimulationResult{
      .can_complete = opt_settings,
      .segments = number_segments,
      .fuel_used = fuel_usage,
  };
}

/**
 * @brief Build current-cargo and optimum-level fuel projection view model.
 */
GB::presentation::ProjFuelViewModel
build_fuel_projections(EntityManager& em, const Ship& ship,
                       const FuelTripTarget& target,
                       const FuelSimulationResult& current_res,
                       const FuelSimulationResult& opt_res) {
  SimulatedShip tmpship(ship);
  GB::presentation::ProjFuelViewModel vm{
      .current_fuel_cargo = tmpship.fuel(),
      .optimum_fuel_level = opt_res.fuel_used,
  };
  domass(tmpship, em);
  if (current_res.can_complete) {
    vm.current_estimate = compute_trip_estimate(
        em, target.dist, current_res.fuel_used, target.gravity_factor,
        tmpship.mass(), current_res.segments, target.launch_planet_name);
  }

  if (opt_res.can_complete) {
    tmpship.set_simulated_fuel(opt_res.fuel_used);
    domass(tmpship, em);
    vm.optimum_estimate = compute_trip_estimate(
        em, target.dist, opt_res.fuel_used, target.gravity_factor,
        tmpship.mass(), opt_res.segments, target.launch_planet_name);
  }
  return vm;
}

}  // namespace

namespace GB::commands {

bool proj_fuel(CommandArgs args, GameObj& g) {
  const std::string_view ship_arg = args.word("ship");
  const auto dest_arg = args.next();
  const auto ship = validate_fuel_ship(ship_arg, dest_arg.has_value(), g);
  if (!ship) {
    return false;
  }

  auto target_opt = resolve_fuel_trip_target(dest_arg, g, *ship);
  if (!target_opt) {
    return false;
  }
  const FuelTripTarget& target = *target_opt;

  SimulatedShip fuelcheckship(*ship);
  const double initial_fuel = fuelcheckship.fuel();
  const auto [current_settings, current_segs] =
      do_trip(target.dest, fuelcheckship, initial_fuel, target.gravity_factor,
              target.dest_coords, g.entity_manager);
  const FuelSimulationResult current_res{
      .can_complete = current_settings,
      .segments = current_segs,
      .fuel_used =
          current_settings ? (initial_fuel - fuelcheckship.fuel()) : 0.0,
  };

  const FuelSimulationResult opt_res =
      simulate_optimal_fuel(*ship, target, g.entity_manager);
  g.present(build_fuel_projections(g.entity_manager, *ship, target, current_res,
                                   opt_res));
  return true;
}

const CommandDescriptor fuel_cmd{
    .name = "fuel",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 2,
    .max_args = 3,
    .syntax = "fuel <#ship> [<destination>]",
    .description = "Show fuel requirements and travel time for a trip",
    .handler = &proj_fuel,
};

}  // namespace GB::commands
