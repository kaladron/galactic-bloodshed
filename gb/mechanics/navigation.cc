// SPDX-License-Identifier: Apache-2.0

/// \file navigation.cc
/// \brief Multi-entity ship movement, merchant routing, and location formatting
/// helpers.

module;

import std;

module gb.mechanics;

armor_t getdefense(EntityManager& em, const Ship& ship) {
  if (const auto* landed = std::get_if<Landed>(&ship.location())) {
    const auto* smap = em.peek_sectormap(landed->planet);
    const auto& sect = smap->get(landed->sector);
    return armor_t{LANDING_DEFENSE_MULTIPLIER * sect.defense_bonus()};
  }
  // No defense
  return armor_t{};
}

namespace {

void collect_captured_ships(EntityManager& em, const Ship& ship,
                            std::vector<CapturedShipEvent>& out) {
  for (auto ship_handle : ShipList::in_carrier(em, ship.number())) {
    Ship& s = *ship_handle;
    /* make sure he gets all of the ships landed on it */
    const Recipient cmd = ship.require_commander("collect_captured_ships");
    em.transfer_ship_ownership(s, cmd);
    collect_captured_ships(em, s, out); /* recursive call */
    out.push_back(CapturedShipEvent{
        .ship_number = s.number(),
        .ship_display = std::format("{}", s),
        .new_owner = cmd,
    });
  }
}

}  // namespace

CapturedShipsReport capture_stuff(EntityManager& em, const Ship& ship) {
  std::vector<CapturedShipEvent> captured;
  collect_captured_ships(em, ship, captured);
  return CapturedShipsReport{
      .captured_ships = std::move(captured),
  };
}

namespace {

struct CarriedHangarTotals {
  double mass{0.0};
  hangar_t hangar{0};
};

CarriedHangarTotals compute_carried_hangar_readonly(EntityManager& em,
                                                    shipnum_t carrier_id) {
  if (carrier_id == 0) return {};
  CarriedHangarTotals totals{};
  for (const Ship& nested : ShipList::readonly_in_carrier(em, carrier_id)) {
    const auto sub = compute_carried_hangar_readonly(em, nested.number());
    totals.mass += nested.local_mass() + sub.mass;
    totals.hangar += nested.size();
  }
  return totals;
}

}  // namespace

void domass(Ship& ship, EntityManager& entity_manager) {
  if (ship.is_simulation()) {
    const auto* sim = static_cast<const SimulatedShip*>(&ship);
    const auto totals = compute_carried_hangar_readonly(
        entity_manager, sim->source_ship_number());
    ship.sync_carried_hangar(totals.hangar, totals.mass);
    return;
  }

  double carried_mass = 0.0;
  hangar_t carried_hangar = 0;
  for (auto nested_ship : ShipList::in_carrier(entity_manager, ship.number())) {
    domass(*nested_ship, entity_manager); /* recursive call */
    carried_mass += nested_ship->mass();
    carried_hangar += nested_ship->size();
  }
  ship.sync_carried_hangar(carried_hangar, carried_mass);
}

void doown(Ship& ship, EntityManager& entity_manager) {
  for (auto nested_ship : ShipList::in_carrier(entity_manager, ship.number())) {
    entity_manager.transfer_ship_ownership(*nested_ship,
                                           ship.require_commander("doown"));
    doown(*nested_ship, entity_manager); /* recursive call */
  }
}

namespace {

[[nodiscard]] bool merchant_land_ship(EntityManager& em, Ship& s,
                                      const Planet& p,
                                      const Coordinates& dest_coords,
                                      std::string& telegram) {
  if (std::holds_alternative<Landed>(s.location())) return true;

  const double fuel = s.mass() * p.gravity() * LAND_GRAV_MASS_FACTOR;
  if (s.fuel() < fuel) {
    s.clear_destination();
    telegram += "\t\tNot enough fuel to land!\n";
    return false;
  }
  const auto& star = *em.peek_star(p.star_id());
  s.set_coordinates(p.absolute_coordinates(star));
  s.consume_fuel(fuel);
  s.land_on_planet(dest_coords);
  em.sync_carrier_descendants(s);
  telegram += std::format("\t\tLanded on sector {}\n", dest_coords);
  return true;
}

void merchant_load_cargo(Ship& s, Colony& colony, const CommodityManifest& load,
                         std::string& telegram) {
  if (!load.any()) return;

  telegram += "\t\t";
  if (load.fuel) {
    const resource_t amount =
        colony.withdraw_up_to(CommodType::FUEL, s.available_fuel_capacity());
    s.add_fuel(amount);
    telegram += std::format("{}f ", amount);
  }
  if (load.resources) {
    const resource_t amount = colony.withdraw_up_to(
        CommodType::RESOURCE, s.available_resource_capacity());
    s.add_resource(amount);
    telegram += std::format("{}r ", amount);
  }
  if (load.crystals) {
    const resource_t amount = colony.withdraw_up_to(
        CommodType::CRYSTAL, s.available_crystals_capacity());
    s.add_crystals(amount);
    telegram += std::format("{}x ", amount);
  }
  if (load.destruct) {
    const resource_t amount = colony.withdraw_up_to(
        CommodType::DESTRUCT, s.available_destruct_capacity());
    s.add_destruct(amount);
    telegram += std::format("{}d ", amount);
  }
  telegram += "loaded\n";
}

void merchant_unload_cargo(Ship& s, Colony& colony,
                           const CommodityManifest& unload,
                           std::string& telegram) {
  if (!unload.any()) return;

  telegram += "\t\t";
  if (unload.fuel) {
    const resource_t amount = s.fuel_units();
    colony.deposit(CommodType::FUEL, amount);
    telegram += std::format("{}f ", amount);
    s.consume_fuel(amount);
  }
  if (unload.resources) {
    const resource_t amount = s.resource();
    colony.deposit(CommodType::RESOURCE, amount);
    telegram += std::format("{}r ", amount);
    s.consume_resource(amount);
  }
  if (unload.crystals) {
    const resource_t amount = s.crystals();
    colony.deposit(CommodType::CRYSTAL, amount);
    telegram += std::format("{}x ", amount);
    s.consume_crystals(amount);
  }
  if (unload.destruct) {
    const resource_t amount = s.destruct();
    colony.deposit(CommodType::DESTRUCT, amount);
    telegram += std::format("{}d ", amount);
    s.consume_destruct(amount);
  }
  telegram += "unloaded\n";
}

void merchant_launch_to_next_stop(EntityManager& em, Ship& s, const Planet& p,
                                  const ShippingRoute& route,
                                  std::string& telegram) {
  const auto dest = route.destination();
  if (!dest) {
    return;
  }
  const double fuel = s.mass() * p.gravity() * LAUNCH_GRAV_MASS_FACTOR;
  if (s.fuel() < fuel) {
    telegram += "\t\tNot enough fuel to launch!\n";
    return;
  }
  s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
  s.set_planet_destination(*dest);
  s.consume_fuel(fuel);
  telegram +=
      std::format("\t\tDestination set to {}\n", format_ship_dest(em, s));
  if (s.hyper_drive().has && s.orbited_star() != dest->star()) {
    s.discharge_hyperdrive();
    s.engage_hyperdrive();
    telegram += "\t\tJump orders set\n";
  }
}

/* this routine will do landing, launching, loading, unloading, etc
        for merchant ships. The ship is within landing distance of
        the target Planet */
bool do_merchant(EntityManager& em, Ship& s, Planet& p, std::string& telegram) {
  const auto channel = s.merchant();
  if (!channel) {
    return false;
  }
  const auto owner = s.owner();
  if (!owner) {
    return false;
  }
  const auto route_opt = p.colony(*owner).find_route(*channel);
  if (!route_opt || !route_opt->active()) {
    return false;
  }
  const ShippingRoute route = *route_opt;
  const auto& smap = *em.peek_sectormap(p.id());
  const auto& sect = smap.get(route.landing_coords());
  if (sect.get_owner() != 0 && sect.get_owner() != *owner) {
    return false;
  }

  if (!merchant_land_ship(em, s, p, route.landing_coords(), telegram)) {
    return true;
  }
  auto& colony = p.ensure_colony(*owner);
  merchant_load_cargo(s, colony, route.load(), telegram);
  merchant_unload_cargo(s, colony, route.unload(), telegram);
  merchant_launch_to_next_stop(em, s, p, route, telegram);
  return true;
}

std::string format_ship_location(EntityManager& em, const Ship& ship,
                                 const bool brief) {
  if (const auto* berthed = std::get_if<Berthed>(&ship.location())) {
    return std::format("#{}", berthed->carrier);
  }
  return std::visit(
      overloaded{
          [](const DeepSpace&) { return std::string{"/"}; },
          [&](const InStar& in_star) {
            const auto& star = *em.peek_star(in_star.star);
            return brief ? std::format("/{0:4.4s}", star.get_name())
                         : std::format("/{0}", star.get_name());
          },
          [&](const OrbitingPlanet& orbiting) {
            const auto& star = *em.peek_star(orbiting.planet.star());
            const auto& pname = star.get_planet_name(orbiting.planet.planet());
            return brief ? std::format("/{0}/{1:4.4s}", star.get_name(), pname)
                         : std::format("/{0}/{1}", star.get_name(), pname);
          },
      },
      unberthed_frame(ship.location()).value_or(DeepSpace{}));
}

}  // namespace

std::string dispshiploc_brief(EntityManager& em, const Ship& ship) {
  return format_ship_location(em, ship, true);
}

std::string dispshiploc(EntityManager& em, const Ship& ship) {
  return format_ship_location(em, ship, false);
}

std::string prin_ship_orbits(EntityManager& em, const Ship& s) {
  if (const auto* berthed = std::get_if<Berthed>(&s.location())) {
    return prin_ship_orbits(em, *em.peek_ship(berthed->carrier));
  }
  return std::visit(
      overloaded{
          [&](const DeepSpace&) {
            return std::format("/({:0.0},{:1.0})", s.coordinates().x,
                               s.coordinates().y);
          },
          [&](const InStar& in_star) {
            return std::format("/{0}", em.peek_star(in_star.star)->get_name());
          },
          [&](const OrbitingPlanet& orbiting) {
            const auto& star = *em.peek_star(orbiting.planet.star());
            return std::format("/{0}/{1}", star.get_name(),
                               star.get_planet_name(orbiting.planet.planet()));
          },
      },
      unberthed_frame(s.location()).value_or(DeepSpace{}));
}

std::string format_ship_dest(EntityManager& em, const Ship& ship) {
  return std::visit(
      overloaded{
          [](const NoDestination&) { return std::string{"/"}; },
          [&](const StarDestination& star) {
            return std::format("/{}", em.peek_star(star.star)->get_name());
          },
          [&](const PlanetDestination& planet) {
            const auto& star = *em.peek_star(planet.planet.star());
            return std::format("/{}/{}", star.get_name(),
                               star.get_planet_name(planet.planet.planet()));
          },
          [](const ShipTarget& target) {
            return std::format("#{}", target.ship);
          },
      },
      ship.destination());
}

double compute_hyperjump_fuel(const Ship& s, double dist) noexcept {
  const double distfac = HYPER_DIST_FACTOR * (s.tech() + 100.0);
  const double ratio = dist / distfac;
  if (s.mounted() && dist > distfac) {
    return HYPER_DRIVE_FUEL_USE * std::sqrt(s.mass()) * ratio;
  }
  return HYPER_DRIVE_FUEL_USE * std::sqrt(s.mass()) * ratio * ratio;
}

namespace {

constexpr double DEGREES_TO_RADIANS = std::numbers::pi / 180.0;

void execute_hyperdrive_jump(EntityManager& em, Ship& s, bool is_update,
                             bool send_messages) {
  if (!is_update) return; /* we're not ready to jump until the update */

  const auto dest_star_id = destination_star(s.destination());
  if (!dest_star_id) {
    s.disengage_hyperdrive();
    return;
  }

  if (!s.hyper_drive().is_ready()) {
    s.charge_hyperdrive();
    return;
  }

  const auto* dest_star = em.peek_star(*dest_star_id);

  const double dist = s.coordinates().distance_to(dest_star->coordinates());
  const double fuse = compute_hyperjump_fuel(s, dist);
  if (s.fuel() < fuse) {
    if (send_messages) {
      if (const auto cmd = s.commander()) {
        push_telegram(em, cmd->player, cmd->governor,
                      std::format("{} at system {} does not have {:.1f}f to do "
                                  "hyperspace jump.",
                                  s, prin_ship_orbits(em, s), fuse));
      }
    }
    s.disengage_hyperdrive();
    return;
  }

  s.consume_fuel(fuse);
  const SystemCoordinates delta = dest_star->coordinates() - s.coordinates();
  const SystemCoordinates standoff =
      (dist > 0.0) ? delta * (0.9 * SYSTEMSIZE / dist)
                   : SystemCoordinates{0.0, 0.9 * SYSTEMSIZE};
  s.set_coordinates(dest_star->coordinates() - standoff);
  s.enter_star_orbit(*dest_star_id);
  s.set_planet_defense(false);
  s.complete_hyperjump();
  if (send_messages) {
    if (const auto cmd = s.commander()) {
      push_telegram(
          em, cmd->player, cmd->governor,
          std::format("{} arrived at {}.", s, prin_ship_orbits(em, s)));
    }
  }
}

[[nodiscard]] bool is_expendable_or_probe_ship(const Ship& s) noexcept {
  return s.build_cost() <= 50 || s.type() == ShipType::OTYPE_VN ||
         s.type() == ShipType::OTYPE_BERS;
}

void handle_sublight_out_of_fuel(EntityManager& em, Ship& s,
                                 bool send_messages) {
  if (!send_messages) return;

  msg_OOF(em, s);
  if (unberthed_frame(s.location()) == OrbitalFrame{DeepSpace{}} &&
      is_expendable_or_probe_ship(s)) {
    if (const auto cmd = s.commander()) {
      push_telegram(em, cmd->player, cmd->governor,
                    std::format("{} has been lost in deep space.", s));
    }
    kill_ship(em, s.owner(), s);
  }
}

void check_and_break_orbit(EntityManager& em, Ship& s) {
  const auto frame = unberthed_frame(s.location());
  if (!frame) return;
  std::visit(
      overloaded{
          [&](const OrbitingPlanet& orbiting) {
            const auto& ost = *em.peek_star(orbiting.planet.star());
            const auto& opl = *em.peek_planet(orbiting.planet);
            if (s.coordinates().distance_to(opl.absolute_coordinates(ost)) >
                PLORBITSIZE) {
              s.enter_star_orbit();
              s.set_planet_defense(false);
            }
          },
          [&](const InStar& in_star) {
            const auto& ost = *em.peek_star(in_star.star);
            if (s.coordinates().distance_to(ost.coordinates()) > SYSTEMSIZE) {
              s.enter_deep_space();
              s.set_evade(false);
              s.set_planet_defense(false);
            }
          },
          [](const DeepSpace&) {},
      },
      *frame);
}

void execute_navigation_step(EntityManager& em, Ship& s, NavigateCourse course,
                             double fuse, double mfactor) {
  const double heading = DEGREES_TO_RADIANS * course.bearing.as_double();
  s.consume_fuel(fuse);
  const double sn = std::sin(heading);
  const double cs = std::cos(heading);
  s.set_coordinates(s.coordinates() +
                    SystemCoordinates{sn * mfactor, -cs * mfactor});
  s.advance_navigation();
  check_and_break_orbit(em, s);
}

struct ResolvedDestination {
  ScopeLevel level{ScopeLevel::LEVEL_UNIV};
  starnum_t star{0};
  planetnum_t pnum{0};
  UniverseCoordinates coords;
  const Ship* target_ship{nullptr};
};

void resolve_ship_destination_target(EntityManager& em,
                                     const shipnum_t target_id, const Ship& s,
                                     ResolvedDestination& res) {
  res.target_ship = em.peek_ship(target_id);
  res.star = res.target_ship->orbited_star().value_or(0);
  res.pnum = res.target_ship->orbited_planet().value_or(0);
  res.coords = res.target_ship->coordinates();

  if (const auto dsh_frame = unberthed_frame(res.target_ship->location())) {
    std::visit(overloaded{
                   [&](const OrbitingPlanet& orbiting) {
                     if (s.orbited_planet_id() != orbiting.planet) {
                       res.level = ScopeLevel::LEVEL_PLAN;
                     }
                   },
                   [&](const InStar& in_star) {
                     if (s.orbited_star() != in_star.star) {
                       res.level = ScopeLevel::LEVEL_STAR;
                     }
                   },
                   [](const DeepSpace&) {},
               },
               *dsh_frame);
  }
}

[[nodiscard]] bool
needs_interstellar_approach(const Ship& s,
                            const ResolvedDestination& dest) noexcept {
  if (dest.level == ScopeLevel::LEVEL_STAR) return true;
  if (dest.level != ScopeLevel::LEVEL_PLAN) return false;
  return s.orbited_star() != dest.star;
}

[[nodiscard]] ResolvedDestination resolve_destination_target(EntityManager& em,
                                                             const Ship& s) {
  ResolvedDestination res{};
  std::visit(overloaded{
                 [](const NoDestination&) {},
                 [&](const StarDestination& star) {
                   res.level = ScopeLevel::LEVEL_STAR;
                   res.star = star.star;
                 },
                 [&](const PlanetDestination& planet) {
                   res.level = ScopeLevel::LEVEL_PLAN;
                   res.star = planet.planet.star();
                   res.pnum = planet.planet.planet();
                 },
                 [&](const ShipTarget& target) {
                   res.level = ScopeLevel::LEVEL_SHIP;
                   resolve_ship_destination_target(em, target.ship, s, res);
                 },
             },
             s.destination());

  if (needs_interstellar_approach(s, res)) {
    res.level = ScopeLevel::LEVEL_STAR;
    res.coords = em.peek_star(res.star)->coordinates();
  } else if (res.level == ScopeLevel::LEVEL_PLAN) {
    const auto& dest_star = *em.peek_star(res.star);
    const auto& dest_planet = *em.peek_planet(PlanetId{res.star, res.pnum});
    res.coords = dest_planet.absolute_coordinates(dest_star);
  }
  return res;
}

[[nodiscard]] bool can_ship_explore(const Ship& s,
                                    bool checking_fuel) noexcept {
  if (checking_fuel) return false;
  return s.popn() > 0 || s.type() == ShipType::OTYPE_PROBE;
}

void explore_arrived_star(EntityManager& em, const Ship& s,
                          starnum_t deststar) {
  const auto cmd = s.commander();
  if (!cmd) return;
  em.mutate_star(deststar, [&](Star& dst_star) {
    record_player_presence(dst_star, nullptr, *cmd);
  });
}

void handle_star_arrival(EntityManager& em, Ship& s, starnum_t deststar,
                         bool send_messages, bool checking_fuel) {
  const auto& dst = *em.peek_star(deststar);
  if (s.coordinates().distance_to(dst.coordinates()) > SYSTEMSIZE * 1.5) {
    return;
  }

  s.enter_star_orbit(deststar);
  s.set_planet_defense(false);
  if (can_ship_explore(s, checking_fuel)) {
    explore_arrived_star(em, s, deststar);
  }
  if (send_messages && s.type() != ShipType::OTYPE_VN) {
    if (const auto cmd = s.commander()) {
      push_telegram(
          em, cmd->player, cmd->governor,
          std::format("{} arrived at {}.", s, prin_ship_orbits(em, s)));
    }
  }
  if (std::holds_alternative<StarDestination>(s.destination())) {
    s.clear_destination();
  }
}

void explore_arrived_planet(EntityManager& em, const Ship& s, PlanetId dest) {
  const auto cmd = s.commander();
  if (!cmd) return;
  em.mutate_star(dest.star(), [&](Star& dst_star) {
    em.mutate_planet(
        dest, [&](Planet& p) { record_player_presence(dst_star, &p, *cmd); });
  });
}

void handle_planet_landing_distance(EntityManager& em, Ship& s, PlanetId dest,
                                    bool checking_fuel, std::string& telegram) {
  telegram += std::format("{} within landing distance of {}.", s,
                          prin_ship_orbits(em, s));
  em.mutate_planet(dest, [&](Planet& dpl_planet) {
    const bool merch =
        checking_fuel ? false : do_merchant(em, s, dpl_planet, telegram);
    if (!merch && std::holds_alternative<PlanetDestination>(s.destination()) &&
        !s.preserves_planet_destination_on_arrival()) {
      s.clear_destination();
    }
  });
}

void handle_planet_arrival(EntityManager& em, Ship& s, PlanetId dest,
                           bool send_messages, bool checking_fuel) {
  const auto& dst = *em.peek_star(dest.star());
  const auto& dpl = *em.peek_planet(dest);
  const double dist =
      s.coordinates().distance_to(dpl.absolute_coordinates(dst));
  if (dist > PLORBITSIZE) return;

  if (can_ship_explore(s, checking_fuel)) {
    explore_arrived_planet(em, s, dest);
  }
  s.enter_planet_orbit(dest);

  std::string telegram;
  if (dist <= DIST_TO_LAND) {
    handle_planet_landing_distance(em, s, dest, checking_fuel, telegram);
  } else {
    telegram += std::format("{} arriving at {}.", s, prin_ship_orbits(em, s));
  }
  if (s.type() == ShipType::STYPE_OAP) {
    telegram += "\nEnslavement of the planet is now possible.";
  }
  if (send_messages && s.type() != ShipType::OTYPE_VN) {
    if (const auto cmd = s.commander()) {
      push_telegram(em, cmd->player, cmd->governor, telegram);
    }
  }
}

void handle_ship_arrival(Ship& s, const Ship& dsh) {
  if (s.coordinates().distance_to(dsh.coordinates()) > PLORBITSIZE) return;

  if (const auto dsh_frame = unberthed_frame(dsh.location())) {
    std::visit(overloaded{
                   [&](const OrbitingPlanet& orbiting) {
                     s.enter_planet_orbit(orbiting.planet);
                   },
                   [&](const InStar& in_star) {
                     s.enter_star_orbit(in_star.star);
                     s.set_planet_defense(false);
                   },
                   [](const DeepSpace&) {},
               },
               *dsh_frame);
  }
}

[[nodiscard]] bool is_already_at_destination(const Ship& s,
                                             const ResolvedDestination& dest,
                                             double truedist) noexcept {
  if (truedist >= DIST_TO_LAND) return false;
  const auto frame = unberthed_frame(s.location());
  const ScopeLevel ship_level =
      frame ? frame_scope(*frame) : ScopeLevel::LEVEL_SHIP;
  if (ship_level != dest.level) return false;
  if (dest.level == ScopeLevel::LEVEL_STAR) {
    return s.orbited_star() == dest.star;
  }
  return s.orbited_planet() == dest.pnum;
}

[[nodiscard]] double adjust_approach_distance(const Ship& s,
                                              const ResolvedDestination& dest,
                                              double truedist) noexcept {
  if (dest.level == ScopeLevel::LEVEL_STAR && s.orbited_star() != dest.star) {
    return truedist - SYSTEMSIZE * 0.90;
  }
  const auto frame = unberthed_frame(s.location());
  if (dest.level == ScopeLevel::LEVEL_PLAN && frame &&
      std::holds_alternative<InStar>(*frame) && truedist >= PLORBITSIZE) {
    return truedist - PLORBITSIZE * 0.90;
  }
  return truedist;
}

void dispatch_destination_arrival(EntityManager& em, Ship& s,
                                  const ResolvedDestination& dest,
                                  bool send_messages, bool checking_fuel) {
  if (needs_interstellar_approach(s, dest)) {
    handle_star_arrival(em, s, dest.star, send_messages, checking_fuel);
  } else if (dest.level == ScopeLevel::LEVEL_PLAN) {
    handle_planet_arrival(em, s, PlanetId{dest.star, dest.pnum}, send_messages,
                          checking_fuel);
  } else if (dest.level == ScopeLevel::LEVEL_SHIP) {
    handle_ship_arrival(s, *dest.target_ship);
  }
}

void execute_destination_step(EntityManager& em, Ship& s, double fuse,
                              double mfactor, bool send_messages,
                              bool checking_fuel) {
  const auto dest = resolve_destination_target(em, s);

  const double truedist = s.coordinates().distance_to(dest.coords);
  if (is_already_at_destination(s, dest, truedist)) {
    return;
  }

  if (const auto target = destination_ship(s.destination());
      target && !followable(em, s, *dest.target_ship)) {
    const shipnum_t lost_dest = *target;
    s.clear_destination();
    s.set_evade(false);
    if (send_messages) {
      if (const auto cmd = s.commander()) {
        push_telegram(
            em, cmd->player, cmd->governor,
            std::format("{} at {} lost sight of destination ship #{}.", s,
                        prin_ship_orbits(em, s), lost_dest));
      }
    }
    return;
  }

  if (truedist > DIST_TO_LAND) {
    s.consume_fuel(fuse);
    const double movedist = adjust_approach_distance(s, dest, truedist);
    const double step = std::min(mfactor, movedist);
    const SystemCoordinates delta = dest.coords - s.coordinates();
    s.set_coordinates(s.coordinates() + delta * (step / truedist));
  }

  check_and_break_orbit(em, s);
  dispatch_destination_arrival(em, s, dest, send_messages, checking_fuel);
}

[[nodiscard]] bool can_ship_move_sublight(const Ship& s) noexcept {
  if (s.speed() == 0 || !std::holds_alternative<Spaceborne>(s.location()) ||
      !s.alive()) {
    return false;
  }
  return s.has_destination() || s.navigation_course().has_value();
}

}  // namespace

void moveship(EntityManager& em, Ship& s, bool is_update, bool send_messages,
              bool checking_fuel) {
  const auto* state = em.peek_server_state();

  if (std::holds_alternative<Spaceborne>(s.location()) && s.hyper_drive().has &&
      s.hyper_drive().on) {
    execute_hyperdrive_jump(em, s, is_update, send_messages);
    if (s.alive()) {
      em.sync_carrier_descendants(s);
    }
    return;
  }

  if (!can_ship_move_sublight(s)) {
    return;
  }

  // Normal sublight cruise burns 0.5x the fuel rate; evasive maneuvers
  // double fuel consumption to the full 1.0x rate.
  const double evade_multiplier = s.protect().evade ? 1.0 : 0.5;
  const double fuse = evade_multiplier * s.speed().as_double() * s.mass() *
                      FUEL_USE / static_cast<double>(state->segments);
  if (s.fuel() < fuse) {
    handle_sublight_out_of_fuel(em, s, send_messages);
    return;
  }

  const double mfactor = s.sublight_move_factor(state->segments);
  if (const auto course = s.navigation_course()) {
    execute_navigation_step(em, s, *course, fuse, mfactor);
  } else {
    execute_destination_step(em, s, fuse, mfactor, send_messages,
                             checking_fuel);
  }
  if (s.alive()) {
    em.sync_carrier_descendants(s);
  }
}

/* deliver an "out of fuel" message.  Used by a number of ship-updating
 *  code segments; so that code isn't duplicated.
 */
void msg_OOF(EntityManager& em, const Ship& s) {
  const auto cmd = s.commander();
  if (!cmd) return;
  std::string telegram =
      std::format("{} is out of fuel at {}.", s, prin_ship_orbits(em, s));
  push_telegram(em, cmd->player, cmd->governor, telegram);
}

/* followable: returns 1 iff s1 can follow s2 */
bool followable(EntityManager& em, const Ship& s1, const Ship& s2) {
  if (!s2.alive() || !s1.active() ||
      std::holds_alternative<Berthed>(s2.location()))
    return false;

  /* You can follow your own ships, your allies' ships, or nearby ships */
  if (same_owner(s1, s2)) return true;
  if (const auto s1_owner = s1.owner()) {
    if (const auto s2_owner = s2.owner();
        s2_owner && em.peek_race(*s2_owner)->is_allied_with(*s1_owner)) {
      return true;
    }
  }
  const double range = FOLLOW_RANGE_MULTIPLIER * gun_range(s1.tech());
  return s1.coordinates().distance_to(s2.coordinates()) <= range;
}

namespace {
[[nodiscard]] std::int64_t available_jettison_fuel(double fuel) noexcept {
  if (!std::isfinite(fuel) || fuel <= 0.0) {
    return 0;
  }
  const double floored = std::floor(fuel);
  if (floored >= std::ldexp(1.0, 63)) {
    return std::numeric_limits<std::int64_t>::max();
  }
  return static_cast<std::int64_t>(floored);
}

std::expected<std::int64_t, JettisonError>
resolve_jettison_amount(std::int64_t requested_amount,
                        std::int64_t max_available) {
  const std::int64_t amount =
      (requested_amount == 0) ? max_available : requested_amount;
  if (amount < 0) {
    return std::unexpected(
        JettisonError{.reason = JettisonErrorReason::NegativeAmount});
  }
  if (amount > max_available) {
    return std::unexpected(JettisonError{
        .reason = JettisonErrorReason::ExceedsAvailable,
        .max_available = max_available,
    });
  }
  if (amount == 0) {
    return std::unexpected(
        JettisonError{.reason = JettisonErrorReason::NothingToJettison});
  }
  return amount;
}

BoobytrapStatus compute_boobytrap_status(const Ship& s,
                                         resource_t old_destruct) noexcept {
  if (s.max_crew_capacity() != 0) {
    return BoobytrapStatus::Unchanged;
  }
  const resource_t new_destruct = s.destruct();
  if (old_destruct == 0) {
    return new_destruct > 0 ? BoobytrapStatus::Armed
                            : BoobytrapStatus::Unchanged;
  }
  if (new_destruct == 0) {
    return BoobytrapStatus::Disarmed;
  }
  if (new_destruct < old_destruct) {
    return BoobytrapStatus::StillArmed;
  }
  return BoobytrapStatus::Unchanged;
}
}  // namespace

std::expected<JettisonResult, JettisonError>
jettison_ship_cargo(Ship& ship, char commod, std::int64_t requested_amount,
                    double race_mass) {
  if (std::holds_alternative<Landed>(ship.location())) {
    return std::unexpected(
        JettisonError{.reason = JettisonErrorReason::ShipLanded});
  }
  if (!ship.active()) {
    return std::unexpected(JettisonError{
        .reason = JettisonErrorReason::ShipIrradiated,
        .ship_display = std::format("{}", ship),
    });
  }

  const auto cargo = char_to_ship_cargo(commod);
  if (!cargo) {
    return std::unexpected(
        JettisonError{.reason = JettisonErrorReason::InvalidCommodity});
  }

  switch (*cargo) {
    case ShipCargoType::Crystal: {
      auto amt = resolve_jettison_amount(requested_amount, ship.crystals());
      if (!amt) return std::unexpected(amt.error());
      ship.consume_crystals(*amt);
      return JettisonResult{
          .commodity = ShipCargoType::Crystal,
          .amount = *amt,
      };
    }
    case ShipCargoType::Crew: {
      auto amt = resolve_jettison_amount(requested_amount, ship.popn());
      if (!amt) return std::unexpected(amt.error());
      ship.remove_popn(*amt, race_mass);
      return JettisonResult{
          .commodity = ShipCargoType::Crew,
          .amount = *amt,
          .ship_display = std::format("{}", ship),
          .remaining_complement = ship.popn(),
      };
    }
    case ShipCargoType::Troops: {
      auto amt = resolve_jettison_amount(requested_amount, ship.troops());
      if (!amt) return std::unexpected(amt.error());
      ship.remove_troops(*amt, race_mass);
      return JettisonResult{
          .commodity = ShipCargoType::Troops,
          .amount = *amt,
          .ship_number = ship.number(),
          .remaining_complement = ship.troops(),
      };
    }
    case ShipCargoType::Destruct: {
      auto amt = resolve_jettison_amount(requested_amount, ship.destruct());
      if (!amt) return std::unexpected(amt.error());
      const resource_t old_destruct = ship.destruct();
      ship.consume_destruct(*amt);
      return JettisonResult{
          .commodity = ShipCargoType::Destruct,
          .amount = *amt,
          .ship_display = std::format("{}", ship),
          .boobytrap = compute_boobytrap_status(ship, old_destruct),
      };
    }
    case ShipCargoType::Fuel: {
      auto amt = resolve_jettison_amount(requested_amount,
                                         available_jettison_fuel(ship.fuel()));
      if (!amt) return std::unexpected(amt.error());
      ship.consume_fuel(static_cast<double>(*amt));
      return JettisonResult{
          .commodity = ShipCargoType::Fuel,
          .amount = *amt,
      };
    }
    case ShipCargoType::Resource: {
      auto amt = resolve_jettison_amount(requested_amount, ship.resource());
      if (!amt) return std::unexpected(amt.error());
      ship.consume_resource(*amt);
      return JettisonResult{
          .commodity = ShipCargoType::Resource,
          .amount = *amt,
      };
    }
  }
  std::unreachable();
}

std::expected<MountCrystalResult, MountCrystalError>
mount_ship_crystal(Ship& ship) {
  if (!ship.mount()) {
    return std::unexpected(MountCrystalError::NoCrystalMount);
  }
  if (ship.mounted()) {
    return std::unexpected(MountCrystalError::AlreadyMounted);
  }
  if (!ship.crystals()) {
    return std::unexpected(MountCrystalError::NoCrystalsOnBoard);
  }
  ship.mount_crystal();
  ship.consume_crystals(1);
  return MountCrystalResult{};
}

std::expected<DismountCrystalResult, DismountCrystalError>
dismount_ship_crystal(Ship& ship) {
  if (!ship.mount()) {
    return std::unexpected(DismountCrystalError::NoCrystalMount);
  }
  if (!ship.mounted()) {
    return std::unexpected(DismountCrystalError::NotMounted);
  }
  if (ship.crystals() >= ship.max_crystals_capacity()) {
    return std::unexpected(DismountCrystalError::MaxCrystalsOnBoard);
  }
  const auto dismount_effect = ship.dismount_crystal();
  ship.add_crystals(1);
  return DismountCrystalResult{
      .hyperdrive_discharged = dismount_effect.hyperdrive_discharged,
      .laser_deactivated = dismount_effect.laser_deactivated,
  };
}

GrantShipResult grant_ship_governor(EntityManager& em, Ship& ship,
                                    governor_t new_gov,
                                    std::string_view donor_gov_name,
                                    std::string_view recipient_gov_name) {
  ship.set_governor(new_gov);
  return GrantShipResult{
      .ship_display = std::format("{}", ship),
      .orbits_display = prin_ship_orbits(em, ship),
      .donor_governor_name = std::string(donor_gov_name),
      .recipient_governor_name = std::string(recipient_gov_name),
  };
}

CargoTransferLimits compute_planet_transfer_limits(EntityManager& em,
                                                   const Ship& s,
                                                   player_t player,
                                                   ShipCargoType cargo,
                                                   PlanetId planet) {
  switch (cargo) {
    case ShipCargoType::Crystal:
      return em.with_planet(planet, [&](const Planet& p) {
        return CargoTransferLimits{
            .lolim = -s.crystals(),
            .uplim = std::min(p.colony(player).commodity(CommodType::CRYSTAL),
                              s.available_crystals_capacity()),
        };
      });
    case ShipCargoType::Crew:
      return em.with_sectormap(planet, [&](const SectorMap& smap) {
        const auto& sect = smap.get(s.land_coords());
        return CargoTransferLimits{
            .lolim = -s.popn(),
            .uplim = std::min(sect.get_popn(), s.available_crew_capacity()),
        };
      });
    case ShipCargoType::Troops:
      return em.with_sectormap(planet, [&](const SectorMap& smap) {
        const auto& sect = smap.get(s.land_coords());
        return CargoTransferLimits{
            .lolim = -s.troops(),
            .uplim = std::min(sect.get_troops(), s.available_crew_capacity()),
        };
      });
    case ShipCargoType::Destruct:
      return em.with_planet(planet, [&](const Planet& p) {
        return CargoTransferLimits{
            .lolim = -s.destruct(),
            .uplim = std::min(p.colony(player).commodity(CommodType::DESTRUCT),
                              s.available_destruct_capacity()),
        };
      });
    case ShipCargoType::Fuel:
      return em.with_planet(planet, [&](const Planet& p) {
        return CargoTransferLimits{
            .lolim = -s.fuel_units(),
            .uplim = std::min(p.colony(player).commodity(CommodType::FUEL),
                              s.available_fuel_capacity()),
        };
      });
    case ShipCargoType::Resource:
      return em.with_planet(planet, [&](const Planet& p) {
        const resource_t avail =
            p.colony(player).commodity(CommodType::RESOURCE);
        return CargoTransferLimits{
            .lolim = -s.resource(),
            .uplim = s.can_strap_cargo_to_hull()
                         ? avail
                         : std::min(avail, s.available_resource_capacity()),
        };
      });
  }
}

namespace {

[[nodiscard]] constexpr CommodType
ship_cargo_to_commod(ShipCargoType cargo) noexcept {
  switch (cargo) {
    case ShipCargoType::Resource:
      return CommodType::RESOURCE;
    case ShipCargoType::Destruct:
      return CommodType::DESTRUCT;
    case ShipCargoType::Fuel:
      return CommodType::FUEL;
    case ShipCargoType::Crystal:
      return CommodType::CRYSTAL;
    case ShipCargoType::Crew:
    case ShipCargoType::Troops:
      std::unreachable();
  }
  std::unreachable();
}

AlienSectorAssaultResult
unload_onto_alien_sector(EntityManager& em, Planet& planet, SectorMap& smap,
                         Ship& ship, Sector& sect, PopulationType what,
                         population_t people, player_t attacker_player,
                         governor_t attacker_gov) {
  AlienSectorAssaultResult res{
      .attacker_type = what,
      .attacker = Recipient{attacker_player, attacker_gov},
      .ship_display = std::format("{}", ship),
      .sector_coords = ship.land_coords(),
      .sector_condition_symbol = sect.condition_symbol(),
  };

  if (people <= 0) {
    res.requires_unload = true;
    return res;
  }

  const player_t defender_owner = sect.get_owner();
  res.defender = Recipient{.player = defender_owner};
  res.unloaded_people = people;

  em.mutate_race(attacker_player, [&](Race& race) {
    em.mutate_race(defender_owner, [&](Race& alien) {
      em.mutate_star(planet.star_id(),
                     [&](Star& s) { s.record_ground_assault(race, alien); });

      alien.increase_translation(attacker_player);
      race.increase_translation(defender_owner);

      const auto& star = *em.peek_star(planet.star_id());
      res.defender = star.recipient_for(defender_owner);
      res.attacker_race_name = race.name();
      res.defender_race_name = alien.name();
      res.star_name = star.get_name();
      res.planet_name = star.get_planet_name(planet.planet_order());

      if (what == PopulationType::CIV) {
        ship.remove_popn(people, race.mass());
      } else {
        ship.remove_troops(people, race.mass());
      }
      res.ship_civ_after_unload = ship.popn();
      res.ship_mil_after_unload = ship.troops();

      const population_t initial_attacker_popn = people;
      const population_t initial_defender_civ = sect.get_popn();
      const population_t initial_defender_mil = sect.get_troops();
      res.initial_defender_civ = initial_defender_civ;
      res.initial_defender_mil = initial_defender_mil;

      const auto outcome = ground_attack({
          .attacker = race,
          .defender = alien,
          .attacker_force = people,
          .attacker_type = what,
          .defender_civ = initial_defender_civ,
          .defender_mil = initial_defender_mil,
          .attacker_defense_bonus = ship.armor().value(),
          .defender_defense_bonus = sect.defense_bonus(),
          .attacker_compatibility = ship.hull_efficiency(),
          .defender_compatibility = alien.sector_compatibility(sect),
      });
      const population_t surviving = outcome.surviving_attackers;
      sect.set_popn_exact(outcome.surviving_defender_civ);
      sect.set_troops(outcome.surviving_defender_mil);

      res.attack_strength = outcome.attack_strength;
      res.defense_strength = outcome.defense_strength;
      res.surviving_attackers = surviving;
      res.attacker_casualties = outcome.attacker_casualties;
      res.defender_civ_casualties = outcome.defender_civ_casualties;
      res.defender_mil_casualties = outcome.defender_mil_casualties;

      if (sect.is_empty()) {
        res.defender_wiped_out = true;
        population_t absorbed = 0;
        if (race.absorb()) {
          res.attacker_absorbed_bodies = true;
          absorbed =
              uniform_rand(0, initial_defender_civ + initial_defender_mil);
          res.absorbed_bodies = absorbed;
        }
        if (what == PopulationType::CIV) {
          sect.set_popn_exact(surviving + absorbed);
        } else {
          sect.set_popn_exact(absorbed);
          sect.set_troops(surviving);
        }
        if (!sect.is_empty()) {
          sect.set_owner(attacker_player);
          race.adjust_morale(alien, alien.fighters().value());
        } else {
          sect.clear_owner();
        }
      } else {
        res.defender_wiped_out = false;
        if (alien.absorb()) {
          res.defender_absorbed_bodies = true;
          const population_t absorbed =
              uniform_rand(0, initial_attacker_popn - surviving);
          res.absorbed_bodies = absorbed;
          sect.add_popn(absorbed);
        }
        if (what == PopulationType::CIV) {
          ship.add_popn(surviving, race.mass());
        } else {
          ship.add_troops(surviving, race.mass());
        }
        alien.adjust_morale(race, race.fighters().value());
      }

      res.attacker_won = (sect.get_owner() == attacker_player);
    });
  });

  planet.sync_demographics(smap);
  return res;
}

}  // namespace

PlanetCargoTransferResult execute_planet_cargo_transfer(
    EntityManager& em, Ship& s, player_t player, governor_t governor,
    PlanetId planet, ShipCargoType cargo, std::int64_t amt, double race_mass) {
  PlanetCargoTransferResult result{
      .commodity = cargo,
      .amount = amt,
      .ship_display = std::format("{}", s),
      .sector_coords = s.land_coords(),
  };

  struct PlanetCargoOutcome {
    PlanetSectorEvent sector_event{PlanetSectorEvent::None};
    std::optional<AlienSectorAssaultResult> assault{std::nullopt};
  };

  auto cargo_outcome = em.mutate_planet_and_sectors(
      planet, [&](Planet& p, SectorMap& smap) -> PlanetCargoOutcome {
        auto& sect = smap.get(s.land_coords());
        switch (cargo) {
          case ShipCargoType::Crew:
          case ShipCargoType::Troops: {
            const PopulationType what = (cargo == ShipCargoType::Crew)
                                            ? PopulationType::CIV
                                            : PopulationType::MIL;
            if (sect.get_owner() != 0 && sect.get_owner() != player) {
              return {
                  .assault = unload_onto_alien_sector(
                      em, p, smap, s, sect, what, -amt, player, governor),
              };
            }
            const bool was_empty = sect.is_empty();
            const population_t civ_delta =
                (cargo == ShipCargoType::Crew) ? -amt : 0;
            const population_t mil_delta =
                (cargo == ShipCargoType::Troops) ? -amt : 0;
            p.adjust_sector_population(sect, player, civ_delta, mil_delta);
            const bool is_now_empty = sect.is_empty();

            if (was_empty) {
              if (!is_now_empty) {
                return {
                    .sector_event = (cargo == ShipCargoType::Crew)
                                        ? PlanetSectorEvent::Colonized
                                        : PlanetSectorEvent::Occupied,
                };
              }
            } else if (is_now_empty) {
              return {.sector_event = PlanetSectorEvent::Evacuated};
            }
            return {};
          }
          case ShipCargoType::Destruct:
          case ShipCargoType::Crystal:
          case ShipCargoType::Fuel:
          case ShipCargoType::Resource:
            if (amt != 0) {
              p.ensure_colony(player).deposit(ship_cargo_to_commod(cargo),
                                              -amt);
            }
            return {};
        }
      });
  result.sector_event = cargo_outcome.sector_event;
  result.assault = std::move(cargo_outcome.assault);

  if (result.assault.has_value()) {
    result.resulting_popn = s.popn();
    result.resulting_troops = s.troops();
    return result;
  }

  const resource_t old_destruct = s.destruct();
  switch (cargo) {
    case ShipCargoType::Crew:
      s.add_popn(amt, race_mass);
      break;
    case ShipCargoType::Troops:
      s.add_troops(amt, race_mass);
      break;
    case ShipCargoType::Destruct:
      s.add_destruct(amt);
      break;
    case ShipCargoType::Crystal:
      s.add_crystals(amt);
      break;
    case ShipCargoType::Fuel:
      s.add_fuel(static_cast<double>(amt));
      break;
    case ShipCargoType::Resource:
      s.add_resource(amt);
      break;
  }

  result.resulting_popn = s.popn();
  result.resulting_troops = s.troops();
  result.boobytrap = compute_boobytrap_status(s, old_destruct);
  return result;
}

std::expected<ShipDockingStatus, ShipDockingError>
validate_ship_docking(EntityManager& em, const Ship& s, player_t player,
                      std::optional<PlanetId> scope_planet) {
  if (!s.active()) {
    return std::unexpected(ShipDockingError{
        .reason = ShipDockingErrorReason::Inactive,
        .ship_display = std::format("{}", s),
    });
  }
  const auto check_host = [&](const shipnum_t host_id,
                              const bool require_reciprocal)
      -> std::expected<ShipDockingStatus, ShipDockingError> {
    return em.with_ship(
        host_id,
        [&](const Ship& s2)
            -> std::expected<ShipDockingStatus, ShipDockingError> {
          if (require_reciprocal) {
            const auto* s2_moored = std::get_if<Moored>(&s2.location());
            if (s2_moored == nullptr || s2_moored->partner != s.number()) {
              return std::unexpected(ShipDockingError{
                  .reason = ShipDockingErrorReason::TargetNotDocked,
                  .ship_display = std::format("{}", s),
                  .target_ship_display = std::format("{}", s2),
              });
            }
          }
          if (s2.is_overloaded() &&
              std::holds_alternative<Berthed>(s2.location())) {
            return std::unexpected(ShipDockingError{
                .reason = ShipDockingErrorReason::TargetOverloaded,
                .ship_display = std::format("{}", s),
                .target_ship_display = std::format("{}", s2),
            });
          }
          return ShipDockingStatus{
              .ship_display = std::format("{}", s),
              .target =
                  ShipDockingTarget{
                      .host_id = host_id,
                      .target_ship_display = std::format("{}", s2),
                      .foreign_owner =
                          !s2.is_owned_by(player) ? s2.owner() : std::nullopt,
                  },
          };
        });
  };

  return std::visit(
      overloaded{
          [&](const Spaceborne&)
              -> std::expected<ShipDockingStatus, ShipDockingError> {
            return std::unexpected(ShipDockingError{
                .reason = ShipDockingErrorReason::NotLandedOrDocked,
                .ship_display = std::format("{}", s),
            });
          },
          [&](const Landed& landed)
              -> std::expected<ShipDockingStatus, ShipDockingError> {
            if (scope_planet != landed.planet) {
              return std::unexpected(ShipDockingError{
                  .reason = ShipDockingErrorReason::WrongPlanetScope,
                  .ship_display = std::format("{}", s),
                  .land_coords = landed.sector,
              });
            }
            return ShipDockingStatus{
                .ship_display = std::format("{}", s),
                .target = LandedDockingTarget{.land_coords = landed.sector},
            };
          },
          [&](const Berthed& berthed) {
            return check_host(berthed.carrier, false);
          },
          [&](const Moored& moored) {
            return check_host(moored.partner, true);
          },
      },
      s.location());
}

CargoTransferLimits compute_ship_transfer_limits(const Ship& s, const Ship& s2,
                                                 ShipCargoType cargo,
                                                 bool diff) {
  CargoTransferLimits lim{};
  switch (cargo) {
    case ShipCargoType::Crystal:
      lim.uplim =
          diff ? 0 : std::min(s2.crystals(), s.available_crystals_capacity());
      lim.lolim =
          diff ? 0 : -std::min(s.crystals(), s2.available_crystals_capacity());
      break;
    case ShipCargoType::Crew:
      lim.uplim = diff ? 0 : std::min(s2.popn(), s.available_crew_capacity());
      lim.lolim = diff ? 0 : -std::min(s.popn(), s2.available_crew_capacity());
      break;
    case ShipCargoType::Troops:
      lim.uplim = diff ? 0 : std::min(s2.troops(), s.available_crew_capacity());
      lim.lolim =
          diff ? 0 : -std::min(s.troops(), s2.available_crew_capacity());
      break;
    case ShipCargoType::Destruct:
      lim.uplim =
          diff ? 0 : std::min(s2.destruct(), s.available_destruct_capacity());
      lim.lolim = -std::min(s.destruct(), s2.available_destruct_capacity());
      break;
    case ShipCargoType::Fuel:
      lim.uplim =
          diff ? 0 : std::min(s2.fuel_units(), s.available_fuel_capacity());
      lim.lolim = -std::min(s.fuel_units(), s2.available_fuel_capacity());
      break;
    case ShipCargoType::Resource:
      if (s.can_strap_cargo_to_hull()) {
        lim.uplim = diff ? 0 : s2.resource();
      } else {
        lim.uplim =
            diff ? 0 : std::min(s2.resource(), s.available_resource_capacity());
      }
      if (s2.can_strap_cargo_to_hull()) {
        lim.lolim = -s.resource();
      } else {
        lim.lolim = -std::min(s.resource(), s2.available_resource_capacity());
      }
      break;
  }
  return lim;
}

ShipCargoTransferResult
execute_ship_to_ship_cargo_transfer(EntityManager& em, Ship& s,
                                    ShipCargoType cargo, std::int64_t amt,
                                    double race_mass, bool is_metamorph) {
  ShipCargoTransferResult result{
      .commodity = cargo,
      .amount = amt,
      .ship_display = std::format("{}", s),
      .is_metamorph = is_metamorph,
  };

  const resource_t old_destruct = s.destruct();
  const double old_s_mass = s.mass();
  const auto target_opt = s.docked_host_id();
  if (!target_opt) {
    throw std::logic_error(
        "execute_ship_to_ship_cargo_transfer called on ship without docked "
        "host");
  }
  const shipnum_t target_no = *target_opt;
  const double s2_delta = em.mutate_ship(target_no, [&](Ship& s2) {
    const double old_s2_mass = s2.mass();
    if (amt > 0) {
      s2.transfer_cargo_to(s, cargo, amt, race_mass);
    } else {
      s.transfer_cargo_to(s2, cargo, -amt, race_mass);
    }
    result.target_ship_display = std::format("{}", s2);
    result.target = s2.require_commander("execute_ship_to_ship_cargo_transfer");
    result.notify_target_owner = !same_owner(s2, s);
    return s2.mass() - old_s2_mass;
  });
  em.propagate_carried_mass_delta(s, s.mass() - old_s_mass);
  em.propagate_carried_mass_delta(*em.peek_ship(target_no), s2_delta);

  result.resulting_popn = s.popn();
  result.resulting_troops = s.troops();
  result.boobytrap = compute_boobytrap_status(s, old_destruct);
  return result;
}

std::expected<TransporterTransferResult, TransporterError>
execute_transporter_transfer(EntityManager& em, TransporterShip& s,
                             std::optional<PlanetId> scope_planet,
                             double race_mass, bool is_metamorph) {
  const auto* landed = std::get_if<Landed>(&s.location());
  if (landed == nullptr) {
    return std::unexpected(TransporterError::OriginNotLanded);
  }
  if (scope_planet != landed->planet) {
    return std::unexpected(TransporterError::WrongPlanetScope);
  }
  if (s.damage() > 0) {
    return std::unexpected(TransporterError::OriginDamaged);
  }
  if (!s.target_ship()) {
    return std::unexpected(TransporterError::HopperBlocked);
  }

  return em.mutate_ship(
      *s.target_ship(),
      [&](Ship& s2)
          -> std::expected<TransporterTransferResult, TransporterError> {
        if (s2.type() != ShipType::OTYPE_TRANSDEV || !s2.on()) {
          return std::unexpected(TransporterError::TargetNotReceiving);
        }
        if (!std::holds_alternative<Landed>(s2.location())) {
          return std::unexpected(TransporterError::TargetNotLanded);
        }
        if (s2.damage() > 0) {
          return std::unexpected(TransporterError::TargetDamaged);
        }

        TransporterTransferResult res{
            .sender_ship_display =
                std::format("{}", static_cast<const Ship&>(s)),
            .receiver_ship_display = std::format("{}", s2),
            .receiver = s2.require_commander("execute_transporter_transfer"),
            .notify_receiver = !same_owner(s2, s),
            .is_metamorph = is_metamorph,
        };

        const auto try_beam = [&](ShipCargoType type, std::int64_t amount,
                                  double mass) {
          if (amount <= 0) return;
          const auto transferred = s.transfer_cargo_to(s2, type, amount, mass);
          if (transferred > 0) {
            res.transfers.push_back(TransporterCommodityTransfer{
                .commodity = type,
                .amount = transferred,
            });
          }
        };

        try_beam(ShipCargoType::Resource, s.resource(), 0.0);
        try_beam(ShipCargoType::Fuel, s.fuel_units(), 0.0);
        try_beam(ShipCargoType::Destruct, s.destruct(), 0.0);
        if (same_owner(s2, s)) {
          try_beam(ShipCargoType::Crew, s.popn(), race_mass);
          try_beam(ShipCargoType::Troops, s.troops(), race_mass);
        }
        try_beam(ShipCargoType::Crystal, s.crystals(), 0.0);

        return res;
      });
}

namespace {

std::expected<LaunchShipResult, LaunchError>
launch_from_carrier(EntityManager& em, Ship& s, const shipnum_t carrier_id) {
  if (s.type() == ShipType::OTYPE_FACTORY && s.on()) {
    return std::unexpected(LaunchError{
        .reason = LaunchErrorReason::OnlineFactoryCannotLaunch,
    });
  }

  struct DispersedEffect {
    AtmosphericEffectKind kind;
    PlanetId planet;
  };
  const auto effect_kind = s.atmospheric_effect_kind();
  std::optional<DispersedEffect> dispersed;
  auto outcome = em.mutate_ship(
      carrier_id,
      [&](Ship& s2) -> std::expected<LaunchShipResult, LaunchError> {
        if (std::holds_alternative<Berthed>(s2.location())) {
          return std::unexpected(LaunchError{
              .reason = LaunchErrorReason::MothershipBerthed,
              .ship_display = std::format("{}", s),
              .target_ship_display = std::format("{}", s2),
          });
        }

        if (const auto* landed = std::get_if<Landed>(&s2.location())) {
          if (!s.can_deploy_to_planet_surface()) {
            return std::unexpected(LaunchError{
                .reason = LaunchErrorReason::NotDesignedToLaunch,
            });
          }
          const auto& star = *em.peek_star(landed->planet.star());
          const std::string planet_name =
              star.get_planet_name(landed->planet.planet());
          s.land_on_planet(s2);
          s2.unload_docked_craft(s);
          return LaunchShipResult{
              .mode = LaunchMode::DeployedFromLandedCarrier,
              .ship_display = std::format("{}", s),
              .target_ship_display = std::format("{}", s2),
              .orbit_scope = ScopeLevel::LEVEL_PLAN,
              .star_name = star.get_name(),
              .planet_name = planet_name,
          };
        }

        if (!s.can_launch_into_space()) {
          return std::unexpected(LaunchError{
              .reason = LaunchErrorReason::NotDesignedToLaunch,
          });
        }

        const OrbitalFrame frame =
            unberthed_frame(s2.location()).value_or(DeepSpace{});
        const auto planet_opt = enclosing_planet(frame);
        if (effect_kind && !planet_opt) {
          return std::unexpected(LaunchError{
              .reason = LaunchErrorReason::CanisterRequiresPlanetOrbit,
          });
        }

        LaunchShipResult res{
            .mode = LaunchMode::LaunchedFromOrbitingCarrier,
            .ship_display = std::format("{}", s),
            .target_ship_display = std::format("{}", s2),
            .orbit_scope = frame_scope(frame),
            .dispersed_effect = effect_kind,
        };
        s.launch_from_carrier_to_orbit(s2);
        s2.unload_docked_craft(s);

        if (planet_opt) {
          if (effect_kind) {
            dispersed = DispersedEffect{*effect_kind, *planet_opt};
          }
          const auto& star = *em.peek_star(planet_opt->star());
          res.star_name = star.get_name();
          res.planet_name = star.get_planet_name(planet_opt->planet());
        } else if (const auto star_opt = enclosing_star(frame)) {
          const auto& star = *em.peek_star(*star_opt);
          res.star_name = star.get_name();
        }
        return res;
      });
  if (dispersed) {
    em.mutate_planet(dispersed->planet, [&](Planet& p) {
      p.add_atmospheric_effect(dispersed->kind);
    });
    em.destroy_ship(s);
  } else if (outcome.has_value()) {
    em.sync_carrier_descendants(s);
  }
  return outcome;
}

std::expected<LaunchShipResult, LaunchError>
undock_moored_ship(EntityManager& em, Ship& s, const shipnum_t partner_id,
                   player_t player, bool god) {
  const auto* s2_peek = em.peek_ship(partner_id);

  const auto ap_ok = try_deduct_ap(
      em, player, god, enclosing_star(em.effective_ship_orbit(*s2_peek)), 1);
  if (!ap_ok) {
    return std::unexpected(LaunchError{
        .reason = ap_ok.error().pool == APPool::Universe
                      ? LaunchErrorReason::InsufficientUniverseAp
                      : LaunchErrorReason::InsufficientStarAp,
    });
  }

  const std::string s_str = std::format("{}", s);
  const std::string s2_str = std::format("{}", *s2_peek);
  em.mutate_ship(partner_id, [&](Ship& s2) { s.unmoor_together(s2); });

  return LaunchShipResult{
      .mode = LaunchMode::UndockedFromShip,
      .ship_display = s_str,
      .target_ship_display = s2_str,
  };
}

std::expected<LaunchShipResult, LaunchError>
launch_from_planet(EntityManager& em, Ship& s, PlanetId planet, player_t player,
                   bool god) {
  const auto& star = *em.peek_star(planet.star());
  const std::string star_name = star.get_name();
  const std::string planet_name = star.get_planet_name(planet.planet());

  auto outcome = em.mutate_planet(
      planet, [&](Planet& p) -> std::expected<LaunchShipResult, LaunchError> {
        const double gravity = p.gravity();
        const double fuel = gravity * s.mass() * LAUNCH_GRAV_MASS_FACTOR;
        if (s.fuel() < fuel) {
          return std::unexpected(LaunchError{
              .reason = LaunchErrorReason::InsufficientFuel,
              .ship_display = std::format("{}", s),
              .star_name = star_name,
              .planet_name = planet_name,
              .planet_gravity = gravity,
              .required_fuel = fuel,
          });
        }

        if (!try_deduct_ap(em, player, god, planet.star(), 1)) {
          return std::unexpected(LaunchError{
              .reason = LaunchErrorReason::InsufficientStarAp,
              .star_name = star_name,
              .planet_name = planet_name,
              .planet_gravity = gravity,
          });
        }

        const SystemCoordinates launch_offset{
            uniform_rand(-DIST_TO_LAND / 4.0, DIST_TO_LAND / 4.0),
            uniform_rand(-DIST_TO_LAND / 4.0, DIST_TO_LAND / 4.0)};
        s.set_coordinates(p.absolute_coordinates(star) + launch_offset);

        s.consume_fuel(fuel);
        s.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
        const auto effect_kind = s.atmospheric_effect_kind();
        if (effect_kind) {
          p.add_atmospheric_effect(*effect_kind);
        } else {
          em.sync_carrier_descendants(s);
        }
        s.set_notified(false);
        p.set_explored(true);

        LaunchShipResult res{
            .mode = LaunchMode::LaunchedFromPlanet,
            .ship_display = std::format("{}", s),
            .orbit_scope = ScopeLevel::LEVEL_PLAN,
            .star_name = star_name,
            .planet_name = planet_name,
            .planet_gravity = gravity,
            .fuel_used = fuel,
            .dispersed_effect = effect_kind,
        };

        for (const Race& race : RaceList::readonly(em)) {
          const player_t i = race.player_id();
          if (p.colony(i).has_sectors() && i != player) {
            res.observers.push_back(star.recipient_for(i));
          }
        }

        return res;
      });

  if (outcome && outcome->dispersed_effect) {
    em.destroy_ship(s);
  }
  return outcome;
}

}  // namespace

std::expected<LaunchShipResult, LaunchError>
launch_single_ship(EntityManager& em, Ship& s, player_t player, bool god) {
  return std::visit(
      overloaded{
          [&](const Spaceborne&)
              -> std::expected<LaunchShipResult, LaunchError> {
            return std::unexpected(LaunchError{
                .reason = LaunchErrorReason::NotLandedOrDocked,
                .ship_display = std::format("{}", s),
            });
          },
          [&](const Berthed& berthed) {
            return launch_from_carrier(em, s, berthed.carrier);
          },
          [&](const Moored& moored) {
            return undock_moored_ship(em, s, moored.partner, player, god);
          },
          [&](const Landed& landed)
              -> std::expected<LaunchShipResult, LaunchError> {
            if (!s.can_launch_into_space()) {
              return std::unexpected(LaunchError{
                  .reason = LaunchErrorReason::NotDesignedToLaunch,
              });
            }
            if (s.resource() > s.max_resource_capacity()) {
              return std::unexpected(LaunchError{
                  .reason = LaunchErrorReason::Overloaded,
                  .ship_display = std::format("{}", s),
              });
            }
            return launch_from_planet(em, s, landed.planet, player, god);
          },
      },
      s.location());
}

namespace {

std::expected<LandShipResult, LandError>
load_landed_onto_mothership(EntityManager& em, Ship& s,
                            const Ship& mothership) {
  const auto* mothership_landed = std::get_if<Landed>(&mothership.location());
  if (mothership_landed == nullptr) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::MothershipNotLanded,
        .target_ship_display = std::format("{}", mothership),
    });
  }
  if (s.orbited_star() != mothership_landed->planet.star()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotInSameStarSystem,
    });
  }
  if (s.orbited_planet() != mothership_landed->planet.planet()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotOnSamePlanet,
    });
  }
  if (mothership.land_coords() != s.land_coords()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotInSameSector,
    });
  }
  if (s.on()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::MustTurnOffBeforeLoading,
        .ship_display = std::format("{}", s),
    });
  }
  if (s.size() > mothership.hangar_space()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::InsufficientHangarSpace,
        .ship_size = s.size(),
    });
  }

  auto dock_res = em.dock_carrier(s.number(), mothership.number());
  if (!dock_res) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::CannotDockIntoParasite,
    });
  }
  return LandShipResult{
      .mode = LandMode::LoadedOntoMothership,
      .ship_display = std::format("{}", s),
      .target_ship_display = std::format("{}", mothership),
      .fuel_used = 0.0,
  };
}

std::expected<LandShipResult, LandError>
land_spaceborne_on_carrier(EntityManager& em, Ship& s, const Ship& carrier) {
  const auto ship_frame = unberthed_frame(s.location());
  const auto carrier_frame = unberthed_frame(carrier.location());
  if (std::holds_alternative<Landed>(carrier.location()) || !ship_frame ||
      !carrier_frame ||
      frame_scope(*ship_frame) != frame_scope(*carrier_frame)) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotInSameScope,
    });
  }
  if (enclosing_star(*ship_frame) != enclosing_star(*carrier_frame)) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotInSameStarSystem,
    });
  }
  if (enclosing_planet(*ship_frame) != enclosing_planet(*carrier_frame)) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotOnSamePlanet,
    });
  }
  if (s.on()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::MustTurnOffBeforeLoading,
        .ship_display = std::format("{}", s),
    });
  }

  const double dist = carrier.coordinates().distance_to(s.coordinates());
  if (dist > DIST_TO_DOCK) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::TooFarFromCarrier,
        .ship_display = std::format("{}", s),
        .target_ship_display = std::format("{}", carrier),
    });
  }

  const double fuel = s.docking_fuel_cost(carrier);
  if (s.fuel() < fuel) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::InsufficientFuel,
    });
  }
  if (s.size() > carrier.hangar_space()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::InsufficientHangarSpace,
        .ship_size = s.size(),
    });
  }

  s.consume_fuel(fuel);
  if (!em.dock_carrier(s.number(), carrier.number())) {
    s.add_fuel(fuel);
    return std::unexpected(LandError{
        .reason = LandErrorReason::CannotDockIntoParasite,
    });
  }

  return LandShipResult{
      .mode = LandMode::LandedOnCarrier,
      .ship_display = std::format("{}", s),
      .target_ship_display = std::format("{}", carrier),
      .fuel_used = fuel,
  };
}

std::expected<LandShipResult, LandError>
land_friendly_ship(EntityManager& em, Ship& s, std::string_view target_arg,
                   player_t player, governor_t governor, bool god) {
  auto ship2tmp = string_to_shipnum(target_arg);
  if (!ship2tmp) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::InvalidTargetShipFormat,
        .target_ship_input = std::string(target_arg),
    });
  }

  const auto ship2no = *ship2tmp;
  const auto s2_check = em.find_ship(ship2no);
  if (!s2_check) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::TargetShipNotFound,
        .target_ship_number = ship2no,
    });
  }

  if (auto cmd_res = validate_commandable(*s2_check, player, governor, god);
      !cmd_res) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::TargetNotCommandable,
        .target_ship_display = std::format("{}", *s2_check),
        .target_ship_number = s2_check->number(),
        .commandable_error = cmd_res.error(),
        .target_radiation = s2_check->rad(),
    });
  }
  if (s2_check->type() == ShipType::OTYPE_FACTORY) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::CannotLandOnFactory,
    });
  }
  if (std::holds_alternative<Landed>(s.location())) {
    return load_landed_onto_mothership(em, s, *s2_check);
  }
  return land_spaceborne_on_carrier(em, s, *s2_check);
}

void resolve_planetary_defense_fire(
    EntityManager& em, Ship& s, const Star& star, Planet& p, player_t player,
    std::vector<PlanetaryDefenseSalvo>& salvos) {
  for (const Race& alien_race : RaceList::readonly(em)) {
    if (!s.alive()) break;
    const player_t i = alien_race.player_id();
    if (i == player) continue;
    weapon_power_t strength = 0;
    {
      const auto defender = p.find_colony(i);
      if (!defender || defender->popn() <= 0) continue;
      strength = defender->defense_strength();
      if (strength <= 0) continue;
    }
    const auto ship_owner = s.owner();
    if (!ship_owner || !alien_race.is_at_war_with(*ship_owner)) continue;

    if (auto p2s_opt = shoot_planet_to_ship(em, alien_race, s, strength)) {
      salvos.push_back(PlanetaryDefenseSalvo{
          .defender = star.recipient_for(i),
          .shot = std::move(*p2s_opt),
      });
    }
    // Re-fetch after defense fire so mutations to Planet's flat_map of colonies
    // cannot invalidate a held Colony&.
    if (auto defender = p.find_colony_mut(i)) {
      std::ignore = defender->try_withdraw(CommodType::DESTRUCT, strength);
    }
  }
}

std::expected<LandShipResult, LandError>
land_on_planet_sector(EntityManager& em, Ship& s, std::string_view target_arg,
                      player_t player, std::optional<PlanetId> scope_planet,
                      bool god) {
  const auto* spaceborne = std::get_if<Spaceborne>(&s.location());
  if (spaceborne == nullptr) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::AlreadyLanded,
        .ship_display = std::format("{}", s),
    });
  }
  auto coords_opt = Coordinates::parse(target_arg);
  if (!coords_opt) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::InvalidCoordinatesFormat,
    });
  }
  const Coordinates target_coords = *coords_opt;
  const auto planet_opt = enclosing_planet(spaceborne->frame);
  if (!planet_opt) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotOrbitingPlanet,
        .ship_display = std::format("{}", s),
    });
  }
  const PlanetId planet_id = *planet_opt;
  if (!s.can_land()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotEquippedToLand,
    });
  }
  if (scope_planet != planet_id) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::WrongPlanetScope,
    });
  }
  if (s.max_speed_capacity() == 0) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotRatedForManeuvering,
    });
  }

  const auto& star = *em.peek_star(planet_id.star());
  const std::string star_name = star.get_name();
  const std::string planet_name = star.get_planet_name(planet_id.planet());

  return em.mutate_planet(
      planet_id, [&](Planet& p) -> std::expected<LandShipResult, LandError> {
        const double gravity = p.gravity();
        const double dist =
            s.coordinates().distance_to(p.absolute_coordinates(star));

        if (dist > DIST_TO_LAND) {
          return std::unexpected(LandError{
              .reason = LandErrorReason::TooFarFromPlanet,
              .ship_display = std::format("{}", s),
              .star_name = star_name,
              .planet_name = planet_name,
              .planet_gravity = gravity,
              .distance_to_planet = dist,
          });
        }

        if (!p.is_valid(target_coords)) {
          return std::unexpected(LandError{
              .reason = LandErrorReason::IllegalCoordinates,
              .star_name = star_name,
              .planet_name = planet_name,
              .planet_gravity = gravity,
              .distance_to_planet = dist,
          });
        }

        if (!try_deduct_ap(em, player, god, planet_id.star(), 1)) {
          return std::unexpected(LandError{
              .reason = LandErrorReason::InsufficientStarAp,
              .star_name = star_name,
              .planet_name = planet_name,
              .planet_gravity = gravity,
              .distance_to_planet = dist,
          });
        }

        const double fuel = s.mass() * gravity * LAND_GRAV_MASS_FACTOR;
        LandShipResult res{
            .mode = LandMode::LandedOnPlanet,
            .ship_display = std::format("{}", s),
            .star_id = planet_id.star(),
            .star_name = star_name,
            .planet_name = planet_name,
            .planet_gravity = gravity,
            .distance_to_planet = dist,
            .fuel_used = fuel,
            .target_coords = target_coords,
        };

        resolve_planetary_defense_fire(em, s, star, p, player,
                                       res.defense_salvos);
        if (!s.alive()) {
          res.mode = LandMode::DestroyedByDefenseFire;
          return res;
        }

        if (auto [did_crash, roll] = s.roll_landing_crash(fuel); did_crash) {
          const sector_count_t numdest =
              em.mutate_sectormap(planet_id, [&](SectorMap& smap) {
                auto result_opt = shoot_ship_to_planet(
                    em, s, p, round_rand<weapon_power_t>(s.destruct(), 3),
                    target_coords, smap, false, guntype_t::HEAVY);
                return result_opt ? result_opt->sectors_destroyed
                                  : sector_count_t{0};
              });

          for (const Race& race : RaceList::readonly(em)) {
            const player_t i = race.player_id();
            if (p.sectors_owned_by(i) || i == player) {
              res.observers.push_back(star.recipient_for(i));
            }
          }

          res.mode = LandMode::CrashedOnPlanet;
          res.sectors_destroyed = numdest;
          res.crash_roll = roll;
          res.ship_damage = s.damage();
          res.ship_fuel = s.fuel();
          res.required_fuel = fuel;
          kill_ship(em, s.owner(), s);
          return res;
        }

        s.set_coordinates(p.absolute_coordinates(star));
        s.consume_fuel(fuel);
        s.land_on_planet(target_coords);
        em.sync_carrier_descendants(s);

        struct LandSectorInfo {
          LandSectorStatus status{LandSectorStatus::Normal};
          std::string owner_name;
        };
        auto sector_info = em.with_sectormap(
            planet_id, [&](const SectorMap& smap) -> LandSectorInfo {
              const auto& sector = smap.get(target_coords);
              if (sector.is_wasted()) {
                return {.status = LandSectorStatus::Wasteland};
              }
              if (sector.get_owner() != 0 && sector.get_owner() != player) {
                const auto* alien = em.peek_race(sector.get_owner());
                const auto* caller_race = em.peek_race(player);
                const bool allied =
                    caller_race->is_allied_with(sector.get_owner()) &&
                    alien->is_allied_with(player);
                return {
                    .status = allied ? LandSectorStatus::AlliedSector
                                     : LandSectorStatus::AlienSector,
                    .owner_name = alien->name(),
                };
              }
              return {};
            });
        res.sector_status = sector_info.status;
        res.sector_owner_name = std::move(sector_info.owner_name);

        for (const Race& race : RaceList::readonly(em)) {
          const player_t i = race.player_id();
          if (p.sectors_owned_by(i) && i != player) {
            res.observers.push_back(star.recipient_for(i));
          }
        }

        return res;
      });
}

}  // namespace

std::expected<LandShipResult, LandError>
land_single_ship(EntityManager& em, Ship& s, std::string_view target_arg,
                 player_t player, governor_t governor,
                 std::optional<PlanetId> scope_planet, bool god) {
  if (s.is_overloaded()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::Overloaded,
        .ship_display = std::format("{}", s),
    });
  }
  if (s.type() == ShipType::OTYPE_QUARRY) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::CannotLoadQuarry,
    });
  }
  const bool docked_to_ship =
      std::visit(overloaded{
                     [](const Berthed&) { return true; },
                     [](const Moored&) { return true; },
                     [](const Spaceborne&) { return false; },
                     [](const Landed&) { return false; },
                 },
                 s.location());
  if (docked_to_ship) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::DockedToAnotherShip,
    });
  }

  if (target_arg.starts_with('#')) {
    return land_friendly_ship(em, s, target_arg, player, governor, god);
  }
  return land_on_planet_sector(em, s, target_arg, player, scope_planet, god);
}

void record_player_presence(Star& star, Planet* planet, Recipient recipient) {
  if (recipient.player < 1) return;
  if (!star.is_inhabited_by(recipient.player)) {
    star.set_governor(recipient.player, recipient.governor);
  }
  star.mark_explored_by(recipient.player);
  star.mark_inhabited_by(recipient.player);
  if (planet != nullptr) {
    planet->mark_explored_by(recipient.player);
  }
}
