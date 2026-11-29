// SPDX-License-Identifier: Apache-2.0

/// \file navigation.cc
/// \brief Multi-entity ship movement, merchant routing, and location formatting
/// helpers.

module;

import std;

module gb.mechanics;

armor_t getdefense(EntityManager& em, const Ship& ship) {
  if (ship.is_landed()) {
    const auto* smap = em.peek_sectormap(ship.storbits(), ship.pnumorbits());
    if (!smap) return 0;
    const auto& sect = smap->get(ship.land_coords());
    return LANDING_DEFENSE_MULTIPLIER * sect.defense_bonus();
  }
  // No defense
  return 0;
}

namespace {

void collect_captured_ships(EntityManager& em, const Ship& ship,
                            std::vector<CapturedShipEvent>& out) {
  for (auto ship_handle : ShipList::in_carrier(em, ship.number())) {
    Ship& s = *ship_handle;
    /* make sure he gets all of the ships landed on it */
    em.transfer_ship_ownership(s, ship.owner(), ship.governor());
    collect_captured_ships(em, s, out); /* recursive call */
    out.push_back(CapturedShipEvent{
        .ship_number = s.number(),
        .ship_display = std::format("{}", s),
        .new_owner = s.owner(),
        .new_governor = s.governor(),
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
  hangar_t hanger{0};
};

CarriedHangarTotals compute_carried_hangar_readonly(EntityManager& em,
                                                    shipnum_t carrier_id) {
  if (carrier_id == 0) return {};
  CarriedHangarTotals totals{};
  for (const Ship& nested : ShipList::readonly_in_carrier(em, carrier_id)) {
    double rmass = 1.0;
    if (nested.owner() != 0) {
      if (const auto* race = em.peek_race(nested.owner())) {
        rmass = race->mass;
      }
    }
    const auto sub = compute_carried_hangar_readonly(em, nested.number());
    totals.mass += nested.local_mass(rmass) + sub.mass;
    totals.hanger += nested.size();
  }
  return totals;
}

}  // namespace

void domass(Ship& ship, EntityManager& entity_manager) {
  // Get race mass from EntityManager
  double rmass = 1.0;
  if (ship.owner() != 0) {
    const auto* race = entity_manager.peek_race(ship.owner());
    if (race) {
      rmass = race->mass;
    }
  }

  if (ship.is_simulation()) {
    const auto* sim = static_cast<const SimulatedShip*>(&ship);
    const auto totals = compute_carried_hangar_readonly(
        entity_manager, sim->source_ship_number());
    ship.hanger() = totals.hanger;
    ship.set_mass(ship.local_mass(rmass) + totals.mass);
    return;
  }

  double carried_mass = 0.0;
  hangar_t carried_hanger = 0;
  for (auto nested_ship : ShipList::in_carrier(entity_manager, ship.number())) {
    domass(*nested_ship, entity_manager); /* recursive call */
    carried_mass += nested_ship->mass();
    carried_hanger += nested_ship->size();
  }
  ship.hanger() = carried_hanger;
  ship.set_mass(ship.local_mass(rmass) + carried_mass);
}

void doown(Ship& ship, EntityManager& entity_manager) {
  for (auto nested_ship : ShipList::in_carrier(entity_manager, ship.number())) {
    entity_manager.transfer_ship_ownership(*nested_ship, ship.owner(),
                                           ship.governor());
    doown(*nested_ship, entity_manager); /* recursive call */
  }
}

namespace {

[[nodiscard]] bool merchant_land_ship(EntityManager& em, Ship& s,
                                      const Planet& p,
                                      const Coordinates& dest_coords,
                                      std::string& telegram) {
  if (s.is_landed()) return true;

  const double fuel = s.mass() * p.gravity() * LAND_GRAV_MASS_FACTOR;
  if (s.fuel() < fuel) {
    s.clear_destination();
    telegram += "\t\tNot enough fuel to land!\n";
    return false;
  }
  s.set_land_coords(dest_coords);
  std::format_to(std::back_inserter(telegram), "\t\tLanded on sector {}\n",
                 s.land_coords());
  const auto& star = *em.peek_star(s.storbits());
  s.set_coordinates(p.absolute_coordinates(star));
  s.consume_fuel(fuel);
  s.land_on_planet();
  em.sync_carrier_descendants(s);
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
    std::format_to(std::back_inserter(telegram), "{}f ", amount);
  }
  if (load.resources) {
    const resource_t amount = colony.withdraw_up_to(
        CommodType::RESOURCE, s.available_resource_capacity());
    s.add_resource(amount);
    std::format_to(std::back_inserter(telegram), "{}r ", amount);
  }
  if (load.crystals) {
    const resource_t amount = colony.withdraw_up_to(
        CommodType::CRYSTAL, s.available_crystals_capacity());
    s.add_crystals(amount);
    std::format_to(std::back_inserter(telegram), "{}x ", amount);
  }
  if (load.destruct) {
    const resource_t amount = colony.withdraw_up_to(
        CommodType::DESTRUCT, s.available_destruct_capacity());
    s.add_destruct(amount);
    std::format_to(std::back_inserter(telegram), "{}d ", amount);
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
    std::format_to(std::back_inserter(telegram), "{}f ", amount);
    s.consume_fuel(amount);
  }
  if (unload.resources) {
    const resource_t amount = s.resource();
    colony.deposit(CommodType::RESOURCE, amount);
    std::format_to(std::back_inserter(telegram), "{}r ", amount);
    s.consume_resource(amount);
  }
  if (unload.crystals) {
    const resource_t amount = s.crystals();
    colony.deposit(CommodType::CRYSTAL, amount);
    std::format_to(std::back_inserter(telegram), "{}x ", amount);
    s.consume_crystals(amount);
  }
  if (unload.destruct) {
    const resource_t amount = s.destruct();
    colony.deposit(CommodType::DESTRUCT, amount);
    std::format_to(std::back_inserter(telegram), "{}d ", amount);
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
  s.set_planet_destination(dest->star(), dest->planet());
  s.consume_fuel(fuel);
  std::format_to(std::back_inserter(telegram), "\t\tDestination set to {}\n",
                 format_ship_dest(em, s));
  if (s.hyper_drive().has && s.storbits() != s.deststar()) {
    s.navigate().on = false;
    s.hyper_drive().on = true;
    s.hyper_drive().charge = s.mounted() ? HYPER_DRIVE_READY_CHARGE : 0;
    telegram += "\t\tJump orders set\n";
  }
}

/* this routine will do landing, launching, loading, unloading, etc
        for merchant ships. The ship is within landing distance of
        the target Planet */
bool do_merchant(EntityManager& em, Ship& s, Planet& p, std::string& telegram) {
  const int channel = s.merchant();
  if (channel < 1 || channel > MAX_ROUTES) {
    return false;
  }
  if (!s.can_land()) {
    return false;
  }
  const player_t owner = s.owner();
  const auto route_opt = p.colony(owner).find_route(channel);
  if (!route_opt || !route_opt->active()) {
    return false;
  }
  const ShippingRoute route = *route_opt;
  const auto& smap = *em.peek_sectormap(s.storbits(), s.pnumorbits());
  const auto& sect = smap.get(route.landing_coords());
  if (sect.get_owner() != 0 && sect.get_owner() != owner) {
    return false;
  }

  if (!merchant_land_ship(em, s, p, route.landing_coords(), telegram)) {
    return true;
  }
  auto& colony = p.ensure_colony(owner);
  merchant_load_cargo(s, colony, route.load(), telegram);
  merchant_unload_cargo(s, colony, route.unload(), telegram);
  merchant_launch_to_next_stop(em, s, p, route, telegram);
  return true;
}

}  // namespace

std::string dispshiploc_brief(EntityManager& em, const Ship& ship) {
  switch (ship.whatorbits()) {
    case ScopeLevel::LEVEL_STAR: {
      const auto& star = *em.peek_star(ship.storbits());
      return std::format("/{0:4.4s}", star.get_name());
    }
    case ScopeLevel::LEVEL_PLAN: {
      const auto& star = *em.peek_star(ship.storbits());
      return std::format("/{0}/{1:4.4s}", star.get_name(),
                         star.get_planet_name(ship.pnumorbits()));
    }
    case ScopeLevel::LEVEL_SHIP:
      return std::format("#{0}", ship.destshipno().value_or(0));
    case ScopeLevel::LEVEL_UNIV:
      return "/";
  }
}

std::string dispshiploc(EntityManager& em, const Ship& ship) {
  switch (ship.whatorbits()) {
    case ScopeLevel::LEVEL_STAR: {
      const auto* star = em.peek_star(ship.storbits());
      return std::format("/{0}", star->get_name());
    }
    case ScopeLevel::LEVEL_PLAN: {
      const auto* star = em.peek_star(ship.storbits());
      return std::format("/{0}/{1}", star->get_name(),
                         star->get_planet_name(ship.pnumorbits()));
    }
    case ScopeLevel::LEVEL_SHIP:
      return std::format("#{0}", ship.destshipno().value_or(0));
    case ScopeLevel::LEVEL_UNIV:
      return "/";
  }
}

std::string prin_ship_orbits(EntityManager& em, const Ship& s) {
  switch (s.whatorbits()) {
    case ScopeLevel::LEVEL_UNIV:
      return std::format("/({:0.0},{:1.0})", s.coordinates().x,
                         s.coordinates().y);
    case ScopeLevel::LEVEL_STAR:
      if (const auto* star = em.peek_star(s.storbits())) {
        return std::format("/{0}", star->get_name());
      }
      return "/";
    case ScopeLevel::LEVEL_PLAN:
      if (const auto* star = em.peek_star(s.storbits())) {
        return std::format("/{0}/{1}", star->get_name(),
                           star->get_planet_name(s.pnumorbits()));
      }
      return "/";
    case ScopeLevel::LEVEL_SHIP:
      if (s.destshipno()) {
        if (const auto* mothership = em.peek_ship(*s.destshipno())) {
          return prin_ship_orbits(em, *mothership);
        }
      }
      return "/";
  }
}

std::string format_ship_dest(EntityManager& em, const Ship& ship) {
  switch (ship.whatdest()) {
    case ScopeLevel::LEVEL_UNIV:
      return "/";
    case ScopeLevel::LEVEL_STAR:
      if (const auto* star = em.peek_star(ship.deststar())) {
        return std::format("/{}", star->get_name());
      }
      return "/";
    case ScopeLevel::LEVEL_PLAN:
      if (const auto* star = em.peek_star(ship.deststar())) {
        return std::format("/{}/{}", star->get_name(),
                           star->get_planet_name(ship.destpnum()));
      }
      return "/";
    case ScopeLevel::LEVEL_SHIP:
      return std::format("#{}", ship.destshipno().value_or(0));
  }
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

void charge_hyperdrive_capacitor(Ship& s) noexcept {
  if (s.mounted()) {
    s.hyper_drive().charge = HYPER_DRIVE_READY_CHARGE;
  } else if (s.hyper_drive().charge < HYPER_DRIVE_READY_CHARGE) {
    s.hyper_drive().charge += 1;
  }
}

void execute_hyperdrive_jump(EntityManager& em, Ship& s, bool is_update,
                             bool send_messages) {
  if (!is_update) return; /* we're not ready to jump until the update */

  if (s.docked() || !s.has_celestial_destination()) {
    s.hyper_drive().on = false;
    return;
  }

  if (!s.hyper_drive().is_ready()) {
    charge_hyperdrive_capacitor(s);
    return;
  }

  const auto* dest_star = em.peek_star(s.deststar());
  if (!dest_star) return;

  const double dist = s.coordinates().distance_to(dest_star->coordinates());
  const double fuse = compute_hyperjump_fuel(s, dist);
  if (s.fuel() < fuse) {
    if (send_messages) {
      push_telegram(em, s.owner(), s.governor(),
                    std::format("{} at system {} does not have {:.1f}f to do "
                                "hyperspace jump.",
                                s, prin_ship_orbits(em, s), fuse));
    }
    s.hyper_drive().on = false;
    return;
  }

  s.consume_fuel(fuse);
  const SystemCoordinates delta = dest_star->coordinates() - s.coordinates();
  const SystemCoordinates standoff =
      (dist > 0.0) ? delta * (0.9 * SYSTEMSIZE / dist)
                   : SystemCoordinates{0.0, 0.9 * SYSTEMSIZE};
  s.set_coordinates(dest_star->coordinates() - standoff);
  s.enter_star_orbit(s.deststar());
  s.protect().planet = false;
  s.hyper_drive().on = false;
  s.hyper_drive().charge = 0;
  if (send_messages) {
    push_telegram(em, s.owner(), s.governor(),
                  std::format("{} arrived at {}.", s, prin_ship_orbits(em, s)));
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
  if (s.whatorbits() == ScopeLevel::LEVEL_UNIV &&
      is_expendable_or_probe_ship(s)) {
    push_telegram(em, s.owner(), s.governor(),
                  std::format("{} has been lost in deep space.", s));
    kill_ship(em, s.owner(), s);
  }
}

void check_and_break_orbit(EntityManager& em, Ship& s) {
  if (s.whatorbits() == ScopeLevel::LEVEL_PLAN) {
    const auto& ost = *em.peek_star(s.storbits());
    const auto& opl = *em.peek_planet(s.storbits(), s.pnumorbits());
    if (s.coordinates().distance_to(opl.absolute_coordinates(ost)) >
        PLORBITSIZE) {
      s.enter_star_orbit();
      s.protect().planet = false;
    }
  } else if (s.whatorbits() == ScopeLevel::LEVEL_STAR) {
    const auto& ost = *em.peek_star(s.storbits());
    if (s.coordinates().distance_to(ost.coordinates()) > SYSTEMSIZE) {
      s.enter_deep_space();
      s.protect().evade = false;
      s.protect().planet = false;
    }
  }
}

void execute_navigation_step(EntityManager& em, Ship& s, double fuse,
                             double mfactor) {
  const double heading = DEGREES_TO_RADIANS * s.navigate().bearing;
  s.consume_fuel(fuse);
  const double sn = std::sin(heading);
  const double cs = std::cos(heading);
  s.set_coordinates(s.coordinates() +
                    SystemCoordinates{sn * mfactor, -cs * mfactor});
  s.navigate().turns--;
  if (!s.navigate().turns) {
    s.navigate().on = false;
  }
  check_and_break_orbit(em, s);
}

struct ResolvedDestination {
  ScopeLevel level{ScopeLevel::LEVEL_UNIV};
  starnum_t star{0};
  planetnum_t pnum{0};
  UniverseCoordinates coords{};
  const Ship* target_ship{nullptr};
  bool valid{true};
};

void resolve_ship_destination_target(EntityManager& em, Ship& s,
                                     ResolvedDestination& res) {
  res.target_ship = s.destshipno() ? em.peek_ship(*s.destshipno()) : nullptr;
  if (!res.target_ship) {
    s.clear_destination();
    s.protect().evade = false;
    res.valid = false;
    return;
  }
  s.sync_followed_ship_orbit(*res.target_ship);
  res.star = s.deststar();
  res.pnum = s.destpnum();
  res.coords = res.target_ship->coordinates();

  const ScopeLevel dsh_orbit = res.target_ship->whatorbits();
  if (dsh_orbit == ScopeLevel::LEVEL_PLAN &&
      (s.storbits() != res.target_ship->storbits() ||
       s.pnumorbits() != res.target_ship->pnumorbits())) {
    res.level = ScopeLevel::LEVEL_PLAN;
  } else if (dsh_orbit == ScopeLevel::LEVEL_STAR &&
             s.storbits() != res.target_ship->storbits()) {
    res.level = ScopeLevel::LEVEL_STAR;
  }
}

[[nodiscard]] bool needs_interstellar_approach(const Ship& s,
                                               ScopeLevel level) noexcept {
  if (level == ScopeLevel::LEVEL_STAR) return true;
  if (level != ScopeLevel::LEVEL_PLAN) return false;
  return s.storbits() != s.deststar();
}

[[nodiscard]] ResolvedDestination resolve_destination_target(EntityManager& em,
                                                             Ship& s) {
  ResolvedDestination res{
      .level = s.whatdest(),
      .star = s.deststar(),
      .pnum = s.destpnum(),
  };

  if (res.level == ScopeLevel::LEVEL_SHIP) {
    resolve_ship_destination_target(em, s, res);
    if (!res.valid) return res;
  }

  if (needs_interstellar_approach(s, res.level)) {
    res.level = ScopeLevel::LEVEL_STAR;
    res.star = s.deststar();
    res.coords = em.peek_star(res.star)->coordinates();
  } else if (res.level == ScopeLevel::LEVEL_PLAN) {
    res.level = ScopeLevel::LEVEL_PLAN;
    res.star = s.deststar();
    res.pnum = s.destpnum();
    const auto& dest_star = *em.peek_star(res.star);
    const auto& dest_planet = *em.peek_planet(res.star, res.pnum);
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
  em.mutate_star(deststar, [&](Star& dst_star) {
    record_player_presence(dst_star, nullptr, s.owner(), s.governor());
  });
}

void handle_star_arrival(EntityManager& em, Ship& s, starnum_t deststar,
                         bool send_messages, bool checking_fuel) {
  const auto& dst = *em.peek_star(deststar);
  if (s.coordinates().distance_to(dst.coordinates()) > SYSTEMSIZE * 1.5) {
    return;
  }

  s.enter_star_orbit(deststar);
  s.protect().planet = false;
  if (can_ship_explore(s, checking_fuel)) {
    explore_arrived_star(em, s, deststar);
  }
  if (send_messages && s.type() != ShipType::OTYPE_VN) {
    push_telegram(em, s.owner(), s.governor(),
                  std::format("{} arrived at {}.", s, prin_ship_orbits(em, s)));
  }
  if (s.whatdest() == ScopeLevel::LEVEL_STAR) {
    s.clear_destination();
  }
}

void explore_arrived_planet(EntityManager& em, const Ship& s,
                            starnum_t deststar, planetnum_t destpnum) {
  em.mutate_star(deststar, [&](Star& dst_star) {
    em.mutate_planet(deststar, destpnum, [&](Planet& p) {
      record_player_presence(dst_star, &p, s.owner(), s.governor());
    });
  });
}

void handle_planet_landing_distance(EntityManager& em, Ship& s,
                                    starnum_t deststar, planetnum_t destpnum,
                                    bool checking_fuel, std::string& telegram) {
  std::format_to(std::back_inserter(telegram),
                 "{} within landing distance of {}.", s,
                 prin_ship_orbits(em, s));
  em.mutate_planet(deststar, destpnum, [&](Planet& dpl_planet) {
    const bool merch =
        checking_fuel ? false : do_merchant(em, s, dpl_planet, telegram);
    if (!merch && s.whatdest() == ScopeLevel::LEVEL_PLAN &&
        !s.preserves_planet_destination_on_arrival()) {
      s.clear_destination();
    }
  });
}

void handle_planet_arrival(EntityManager& em, Ship& s, starnum_t deststar,
                           planetnum_t destpnum, bool send_messages,
                           bool checking_fuel) {
  const auto& dst = *em.peek_star(deststar);
  const auto& dpl = *em.peek_planet(deststar, destpnum);
  const double dist =
      s.coordinates().distance_to(dpl.absolute_coordinates(dst));
  if (dist > PLORBITSIZE) return;

  if (can_ship_explore(s, checking_fuel)) {
    explore_arrived_planet(em, s, deststar, destpnum);
  }
  s.enter_planet_orbit(destpnum);

  std::string telegram;
  if (dist <= DIST_TO_LAND) {
    handle_planet_landing_distance(em, s, deststar, destpnum, checking_fuel,
                                   telegram);
  } else {
    std::format_to(std::back_inserter(telegram), "{} arriving at {}.", s,
                   prin_ship_orbits(em, s));
  }
  if (s.type() == ShipType::STYPE_OAP) {
    telegram += "\nEnslavement of the planet is now possible.";
  }
  if (send_messages && s.type() != ShipType::OTYPE_VN) {
    push_telegram(em, s.owner(), s.governor(), telegram);
  }
}

void handle_ship_arrival(Ship& s, const Ship& dsh) {
  if (s.coordinates().distance_to(dsh.coordinates()) > PLORBITSIZE) return;

  if (dsh.whatorbits() == ScopeLevel::LEVEL_PLAN) {
    s.enter_planet_orbit(dsh.storbits(), dsh.pnumorbits());
  } else if (dsh.whatorbits() == ScopeLevel::LEVEL_STAR) {
    s.enter_star_orbit(dsh.storbits());
    s.protect().planet = false;
  }
}

[[nodiscard]] bool is_already_at_destination(const Ship& s,
                                             const ResolvedDestination& dest,
                                             double truedist) noexcept {
  if (truedist >= DIST_TO_LAND) return false;
  if (s.whatorbits() != dest.level) return false;
  if (dest.level == ScopeLevel::LEVEL_STAR) {
    return s.storbits() == dest.star;
  }
  return s.pnumorbits() == dest.pnum;
}

[[nodiscard]] double adjust_approach_distance(const Ship& s,
                                              const ResolvedDestination& dest,
                                              double truedist) noexcept {
  if (dest.level == ScopeLevel::LEVEL_STAR && s.storbits() != dest.star) {
    return truedist - SYSTEMSIZE * 0.90;
  }
  if (dest.level == ScopeLevel::LEVEL_PLAN &&
      s.whatorbits() == ScopeLevel::LEVEL_STAR && truedist >= PLORBITSIZE) {
    return truedist - PLORBITSIZE * 0.90;
  }
  return truedist;
}

void dispatch_destination_arrival(EntityManager& em, Ship& s,
                                  const ResolvedDestination& dest,
                                  bool send_messages, bool checking_fuel) {
  if (needs_interstellar_approach(s, dest.level)) {
    handle_star_arrival(em, s, dest.star, send_messages, checking_fuel);
  } else if (dest.level == ScopeLevel::LEVEL_PLAN) {
    handle_planet_arrival(em, s, dest.star, dest.pnum, send_messages,
                          checking_fuel);
  } else if (dest.level == ScopeLevel::LEVEL_SHIP) {
    handle_ship_arrival(s, *dest.target_ship);
  }
}

void execute_destination_step(EntityManager& em, Ship& s, double fuse,
                              double mfactor, bool send_messages,
                              bool checking_fuel) {
  const auto dest = resolve_destination_target(em, s);
  if (!dest.valid) return;

  const double truedist = s.coordinates().distance_to(dest.coords);
  if (is_already_at_destination(s, dest, truedist)) {
    return;
  }

  if (s.whatdest() == ScopeLevel::LEVEL_SHIP &&
      !followable(em, s, *dest.target_ship)) {
    const auto lost_dest = s.destshipno().value_or(0);
    s.clear_destination();
    s.protect().evade = false;
    if (send_messages) {
      push_telegram(em, s.owner(), s.governor(),
                    std::format("{} at {} lost sight of destination ship #{}.",
                                s, prin_ship_orbits(em, s), lost_dest));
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
  if (!s.speed() || s.docked() || !s.alive()) {
    return false;
  }
  return s.whatdest() != ScopeLevel::LEVEL_UNIV || s.navigate().on;
}

}  // namespace

void moveship(EntityManager& em, Ship& s, bool is_update, bool send_messages,
              bool checking_fuel) {
  const auto* state = em.peek_server_state();
  if (!state) return;  // Can't move ships without knowing segments

  if (s.hyper_drive().has && s.hyper_drive().on) {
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
  const double fuse = evade_multiplier * s.speed() * s.mass() * FUEL_USE /
                      static_cast<double>(state->segments);
  if (s.fuel() < fuse) {
    handle_sublight_out_of_fuel(em, s, send_messages);
    return;
  }

  const double mfactor = s.sublight_move_factor(state->segments);
  if (s.navigate().on) {
    execute_navigation_step(em, s, fuse, mfactor);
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
  std::string telegram =
      std::format("{} is out of fuel at {}.", s, prin_ship_orbits(em, s));
  push_telegram(em, s.owner(), s.governor(), telegram);
}

/* followable: returns 1 iff s1 can follow s2 */
bool followable(EntityManager& em, const Ship& s1, const Ship& s2) {
  if (!s2.alive() || !s1.active() || s2.whatorbits() == ScopeLevel::LEVEL_SHIP)
    return false;

  const double range = FOLLOW_RANGE_MULTIPLIER * gun_range(s1.tech());

  const auto* r = em.peek_race(s2.owner());
  if (!r) return false;
  /* You can follow your own ships, your allies' ships, or nearby ships */
  return (s1.owner() == s2.owner()) || r->is_allied_with(s1.owner()) ||
         (s1.coordinates().distance_to(s2.coordinates()) <= range);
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
  if (ship.is_landed()) {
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
  ship.mounted() = 1;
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
  ship.mounted() = 0;
  ship.add_crystals(1);
  const bool discharged = ship.hyper_drive().charge > 0;
  if (discharged) {
    ship.hyper_drive().charge = 0;
  }
  const bool deactivated = ship.laser() && ship.fire_laser();
  if (deactivated) {
    ship.fire_laser() = 0;
  }
  return DismountCrystalResult{
      .hyperdrive_discharged = discharged,
      .laser_deactivated = deactivated,
  };
}

GrantShipResult grant_ship_governor(EntityManager& em, Ship& ship,
                                    governor_t new_gov,
                                    std::string_view donor_gov_name,
                                    std::string_view recipient_gov_name) {
  ship.governor() = new_gov;
  return GrantShipResult{
      .ship_display = std::format("{}", ship),
      .orbits_display = prin_ship_orbits(em, ship),
      .donor_governor_name = std::string(donor_gov_name),
      .recipient_governor_name = std::string(recipient_gov_name),
  };
}

CargoTransferLimits
compute_planet_transfer_limits(EntityManager& em, const Ship& s,
                               player_t player, ShipCargoType cargo,
                               starnum_t snum, planetnum_t pnum) {
  CargoTransferLimits lim{};
  switch (cargo) {
    case ShipCargoType::Crystal:
      em.with_planet(snum, pnum, [&](const Planet& p) {
        lim.uplim = std::min(p.colony(player).commodity(CommodType::CRYSTAL),
                             s.available_crystals_capacity());
        lim.lolim = -s.crystals();
      });
      break;
    case ShipCargoType::Crew:
      em.with_sectormap(snum, pnum, [&](const SectorMap& smap) {
        const auto& sect = smap.get(s.land_coords());
        lim.uplim = std::min(sect.get_popn(), s.available_crew_capacity());
        lim.lolim = -s.popn();
      });
      break;
    case ShipCargoType::Troops:
      em.with_sectormap(snum, pnum, [&](const SectorMap& smap) {
        const auto& sect = smap.get(s.land_coords());
        lim.uplim = std::min(sect.get_troops(), s.available_crew_capacity());
        lim.lolim = -s.troops();
      });
      break;
    case ShipCargoType::Destruct:
      em.with_planet(snum, pnum, [&](const Planet& p) {
        lim.uplim = std::min(p.colony(player).commodity(CommodType::DESTRUCT),
                             s.available_destruct_capacity());
        lim.lolim = -s.destruct();
      });
      break;
    case ShipCargoType::Fuel:
      em.with_planet(snum, pnum, [&](const Planet& p) {
        lim.uplim = std::min(p.colony(player).commodity(CommodType::FUEL),
                             s.available_fuel_capacity());
        lim.lolim = -s.fuel_units();
      });
      break;
    case ShipCargoType::Resource:
      em.with_planet(snum, pnum, [&](const Planet& p) {
        const resource_t avail =
            p.colony(player).commodity(CommodType::RESOURCE);
        lim.uplim = s.can_strap_cargo_to_hull()
                        ? avail
                        : std::min(avail, s.available_resource_capacity());
        lim.lolim = -s.resource();
      });
      break;
  }
  return lim;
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
                         governor_t attacker_gov, starnum_t snum,
                         planetnum_t pnum) {
  AlienSectorAssaultResult res{
      .attacker_type = what,
      .attacker_player = attacker_player,
      .attacker_governor = attacker_gov,
      .ship_display = std::format("{}", ship),
      .sector_coords = ship.land_coords(),
      .sector_condition_symbol = sect.condition_symbol(),
  };

  if (people <= 0) {
    res.requires_unload = true;
    return res;
  }

  const player_t defender_owner = sect.get_owner();
  res.defender_player = defender_owner;
  res.unloaded_people = people;

  em.mutate_race(attacker_player, [&](Race& race) {
    em.mutate_race(defender_owner, [&](Race& alien) {
      em.mutate_star(snum,
                     [&](Star& s) { s.record_ground_assault(race, alien); });

      alien.increase_translation(attacker_player);
      race.increase_translation(defender_owner);

      const auto& star = *em.peek_star(snum);
      const governor_t defender_gov = star.governor(defender_owner);
      res.defender_governor = defender_gov;
      res.attacker_race_name = race.name;
      res.defender_race_name = alien.name;
      res.star_name = star.get_name();
      res.planet_name = star.get_planet_name(pnum);

      if (what == PopulationType::CIV) {
        ship.remove_popn(people, race.mass);
      } else {
        ship.remove_troops(people, race.mass);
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
          .attacker_defense_bonus = ship.armor(),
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
        if (race.absorb) {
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
          race.adjust_morale(alien, alien.fighters);
        } else {
          sect.clear_owner();
        }
      } else {
        res.defender_wiped_out = false;
        if (alien.absorb) {
          res.defender_absorbed_bodies = true;
          const population_t absorbed =
              uniform_rand(0, initial_attacker_popn - surviving);
          res.absorbed_bodies = absorbed;
          sect.add_popn(absorbed);
        }
        if (what == PopulationType::CIV) {
          ship.add_popn(surviving, race.mass);
        } else {
          ship.add_troops(surviving, race.mass);
        }
        alien.adjust_morale(race, race.fighters);
      }

      res.attacker_won = (sect.get_owner() == attacker_player);
    });
  });

  planet.sync_demographics(smap);
  return res;
}

}  // namespace

PlanetCargoTransferResult
execute_planet_cargo_transfer(EntityManager& em, Ship& s, player_t player,
                              governor_t governor, starnum_t snum,
                              planetnum_t pnum, ShipCargoType cargo,
                              std::int64_t amt, double race_mass) {
  PlanetCargoTransferResult result{
      .commodity = cargo,
      .amount = amt,
      .ship_display = std::format("{}", s),
      .sector_coords = s.land_coords(),
  };

  em.mutate_planet_and_sectors(snum, pnum, [&](Planet& p, SectorMap& smap) {
    auto& sect = smap.get(s.land_coords());
    switch (cargo) {
      case ShipCargoType::Crew:
      case ShipCargoType::Troops: {
        const PopulationType what = (cargo == ShipCargoType::Crew)
                                        ? PopulationType::CIV
                                        : PopulationType::MIL;
        if (sect.get_owner() != 0 && sect.get_owner() != player) {
          result.assault = unload_onto_alien_sector(
              em, p, smap, s, sect, what, -amt, player, governor, snum, pnum);
          return;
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
            result.sector_event = (cargo == ShipCargoType::Crew)
                                      ? PlanetSectorEvent::Colonized
                                      : PlanetSectorEvent::Occupied;
          }
        } else if (is_now_empty) {
          result.sector_event = PlanetSectorEvent::Evacuated;
        }
        break;
      }
      case ShipCargoType::Destruct:
      case ShipCargoType::Crystal:
      case ShipCargoType::Fuel:
      case ShipCargoType::Resource:
        if (amt != 0) {
          p.ensure_colony(player).deposit(ship_cargo_to_commod(cargo), -amt);
        }
        break;
    }
  });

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
validate_ship_docking(EntityManager& em, Ship& s, player_t player,
                      ScopeLevel scope_level, starnum_t snum,
                      planetnum_t pnum) {
  if (!s.active()) {
    return std::unexpected(ShipDockingError{
        .reason = ShipDockingErrorReason::Inactive,
        .ship_display = std::format("{}", s),
    });
  }
  if (!s.docked()) {
    return std::unexpected(ShipDockingError{
        .reason = ShipDockingErrorReason::NotLandedOrDocked,
        .ship_display = std::format("{}", s),
    });
  }

  if (s.whatdest() == ScopeLevel::LEVEL_PLAN) {
    if (scope_level != ScopeLevel::LEVEL_PLAN || s.storbits() != snum ||
        s.pnumorbits() != pnum) {
      return std::unexpected(ShipDockingError{
          .reason = ShipDockingErrorReason::WrongPlanetScope,
          .ship_display = std::format("{}", s),
          .land_coords = s.land_coords(),
      });
    }
    return ShipDockingStatus{
        .is_docked_to_ship = false,
        .is_different_owner = false,
        .ship_display = std::format("{}", s),
        .land_coords = s.land_coords(),
    };
  }

  if (!s.destshipno()) {
    return std::unexpected(ShipDockingError{
        .reason = ShipDockingErrorReason::NotDocked,
        .ship_display = std::format("{}", s),
    });
  }

  std::optional<std::expected<ShipDockingStatus, ShipDockingError>> outcome;
  em.with_ship(*s.destshipno(), [&](const Ship& s2) {
    const bool mutually_docked = (s.whatorbits() == ScopeLevel::LEVEL_SHIP ||
                                  s2.destshipno() == s.number());
    if (!mutually_docked) {
      s.launch_to_orbit(s.whatorbits());
      outcome = std::unexpected(ShipDockingError{
          .reason = ShipDockingErrorReason::TargetNotDocked,
          .ship_display = std::format("{}", s),
          .target_ship_display = std::format("{}", s2),
      });
      return;
    }
    if (s2.is_overloaded() && s2.whatorbits() == ScopeLevel::LEVEL_SHIP) {
      outcome = std::unexpected(ShipDockingError{
          .reason = ShipDockingErrorReason::TargetOverloaded,
          .ship_display = std::format("{}", s),
          .target_ship_display = std::format("{}", s2),
      });
      return;
    }
    const bool diff = (s2.owner() != player);
    outcome = ShipDockingStatus{
        .is_docked_to_ship = true,
        .is_different_owner = diff,
        .ship_display = std::format("{}", s),
        .target_ship_display = std::format("{}", s2),
        .target_owner = s2.owner(),
    };
  });
  return *outcome;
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
  double s2_delta = 0.0;
  const shipnum_t target_no = *s.destshipno();
  em.mutate_ship(target_no, [&](Ship& s2) {
    const double old_s2_mass = s2.mass();
    if (amt > 0) {
      s2.transfer_cargo_to(s, cargo, amt, race_mass);
    } else {
      s.transfer_cargo_to(s2, cargo, -amt, race_mass);
    }
    s2_delta = s2.mass() - old_s2_mass;
    result.target_ship_display = std::format("{}", s2);
    result.target_owner = s2.owner();
    result.target_governor = s2.governor();
    result.notify_target_owner = (s2.owner() != s.owner());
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
                             starnum_t snum, planetnum_t pnum, double race_mass,
                             bool is_metamorph) {
  if (!s.is_landed()) {
    return std::unexpected(TransporterError::OriginNotLanded);
  }
  if (s.storbits() != snum || s.pnumorbits() != pnum) {
    return std::unexpected(TransporterError::WrongPlanetScope);
  }
  if (s.damage()) {
    return std::unexpected(TransporterError::OriginDamaged);
  }
  if (!s.target_ship()) {
    return std::unexpected(TransporterError::HopperBlocked);
  }

  std::optional<std::expected<TransporterTransferResult, TransporterError>>
      outcome;
  em.mutate_ship(*s.target_ship(), [&](Ship& s2) {
    if (s2.type() != ShipType::OTYPE_TRANSDEV || !s2.on()) {
      outcome = std::unexpected(TransporterError::TargetNotReceiving);
      return;
    }
    if (!s2.is_landed()) {
      outcome = std::unexpected(TransporterError::TargetNotLanded);
      return;
    }
    if (s2.damage()) {
      outcome = std::unexpected(TransporterError::TargetDamaged);
      return;
    }

    TransporterTransferResult res{
        .sender_ship_display = std::format("{}", static_cast<const Ship&>(s)),
        .receiver_ship_display = std::format("{}", s2),
        .receiver_owner = s2.owner(),
        .receiver_governor = s2.governor(),
        .notify_receiver = (s2.owner() != s.owner()),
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
    if (s2.owner() == s.owner()) {
      try_beam(ShipCargoType::Crew, s.popn(), race_mass);
      try_beam(ShipCargoType::Troops, s.troops(), race_mass);
    }
    try_beam(ShipCargoType::Crystal, s.crystals(), 0.0);

    outcome = std::move(res);
  });
  return *outcome;
}

namespace {

std::expected<LaunchShipResult, LaunchError>
launch_from_carrier(EntityManager& em, Ship& s) {
  if (s.type() == ShipType::OTYPE_FACTORY && s.on()) {
    return std::unexpected(LaunchError{
        .reason = LaunchErrorReason::OnlineFactoryCannotLaunch,
    });
  }

  const auto effect_kind = s.atmospheric_effect_kind();
  bool launched = false;
  std::optional<AtmosphericEffectKind> dispersed_effect;
  std::optional<std::expected<LaunchShipResult, LaunchError>> outcome;
  em.mutate_ship(*s.destshipno(), [&](Ship& s2) {
    if (s2.whatorbits() == ScopeLevel::LEVEL_SHIP) {
      outcome = std::unexpected(LaunchError{
          .reason = LaunchErrorReason::MothershipBerthed,
          .ship_display = std::format("{}", s),
          .target_ship_display = std::format("{}", s2),
      });
      return;
    }

    if (s2.is_landed()) {
      if (!s.can_deploy_to_planet_surface()) {
        outcome = std::unexpected(LaunchError{
            .reason = LaunchErrorReason::NotDesignedToLaunch,
        });
        return;
      }
      const auto& star = *em.peek_star(s2.storbits());
      s.land_on_planet(s2);
      s2.unload_docked_craft(s);
      launched = true;
      outcome = LaunchShipResult{
          .mode = LaunchMode::DeployedFromLandedCarrier,
          .ship_display = std::format("{}", s),
          .target_ship_display = std::format("{}", s2),
          .orbit_scope = ScopeLevel::LEVEL_PLAN,
          .star_name = star.get_name(),
          .planet_name = star.get_planet_name(s.pnumorbits()),
      };
      return;
    }

    if (!s.can_launch_into_space()) {
      outcome = std::unexpected(LaunchError{
          .reason = LaunchErrorReason::NotDesignedToLaunch,
      });
      return;
    }

    if (effect_kind && s2.whatorbits() != ScopeLevel::LEVEL_PLAN) {
      outcome = std::unexpected(LaunchError{
          .reason = LaunchErrorReason::CanisterRequiresPlanetOrbit,
      });
      return;
    }

    LaunchShipResult res{
        .mode = LaunchMode::LaunchedFromOrbitingCarrier,
        .ship_display = std::format("{}", s),
        .target_ship_display = std::format("{}", s2),
        .orbit_scope = s2.whatorbits(),
        .dispersed_effect = effect_kind,
    };
    s.launch_from_carrier_to_orbit(s2);
    s2.unload_docked_craft(s);
    launched = true;
    dispersed_effect = effect_kind;

    if (s2.whatorbits() == ScopeLevel::LEVEL_PLAN) {
      const auto& star = *em.peek_star(s2.storbits());
      res.star_name = star.get_name();
      res.planet_name = star.get_planet_name(s.pnumorbits());
    } else if (s2.whatorbits() == ScopeLevel::LEVEL_STAR) {
      const auto& star = *em.peek_star(s2.storbits());
      res.star_name = star.get_name();
    }
    outcome = std::move(res);
  });
  if (dispersed_effect) {
    em.mutate_planet(s.storbits(), s.pnumorbits(), [&](Planet& p) {
      p.add_atmospheric_effect(*dispersed_effect);
    });
    em.destroy_ship(s);
  } else if (launched) {
    em.sync_carrier_descendants(s);
  }
  return *outcome;
}

std::expected<LaunchShipResult, LaunchError>
undock_moored_ship(EntityManager& em, Ship& s, player_t player, bool god) {
  const shipnum_t partner_id = *s.destshipno();
  const auto* s2_peek = em.peek_ship(partner_id);

  const bool use_univ_ap = (s2_peek->whatorbits() == ScopeLevel::LEVEL_UNIV);
  if (use_univ_ap) {
    if (!god && em.peek_universe()->get_AP(player) < 1) {
      return std::unexpected(LaunchError{
          .reason = LaunchErrorReason::InsufficientUniverseAp,
      });
    }
  } else {
    if (!god && em.peek_star(s.storbits())->AP(player) < 1) {
      return std::unexpected(LaunchError{
          .reason = LaunchErrorReason::InsufficientStarAp,
      });
    }
  }

  const std::string s_str = std::format("{}", s);
  const std::string s2_str = std::format("{}", *s2_peek);
  s.undock_from_ship();
  em.mutate_ship(partner_id, [&](Ship& s2) {
    if (s2.destshipno() == s.number()) {
      s2.undock_from_ship();
    }
  });

  if (!god) {
    if (use_univ_ap) {
      em.mutate_universe([&](Universe& u) { u.deduct_AP(player, 1); });
    } else {
      em.mutate_star(s.storbits(), [&](Star& st) { st.AP(player) -= 1; });
    }
  }

  return LaunchShipResult{
      .mode = LaunchMode::UndockedFromShip,
      .ship_display = s_str,
      .target_ship_display = s2_str,
  };
}

std::expected<LaunchShipResult, LaunchError>
launch_from_planet(EntityManager& em, Ship& s, player_t player, bool god) {
  const auto& star = *em.peek_star(s.storbits());
  const std::string star_name = star.get_name();
  const std::string planet_name = star.get_planet_name(s.pnumorbits());

  bool destroy_canister = false;
  std::optional<std::expected<LaunchShipResult, LaunchError>> outcome;
  em.mutate_planet(s.storbits(), s.pnumorbits(), [&](Planet& p) {
    const double gravity = p.gravity();
    const double fuel = gravity * s.mass() * LAUNCH_GRAV_MASS_FACTOR;
    if (s.fuel() < fuel) {
      outcome = std::unexpected(LaunchError{
          .reason = LaunchErrorReason::InsufficientFuel,
          .ship_display = std::format("{}", s),
          .star_name = star_name,
          .planet_name = planet_name,
          .planet_gravity = gravity,
          .required_fuel = fuel,
      });
      return;
    }

    if (!god && star.AP(player) < 1) {
      outcome = std::unexpected(LaunchError{
          .reason = LaunchErrorReason::InsufficientStarAp,
          .star_name = star_name,
          .planet_name = planet_name,
          .planet_gravity = gravity,
      });
      return;
    }

    if (!god) {
      em.mutate_star(s.storbits(), [&](Star& st) { st.AP(player) -= 1; });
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
      destroy_canister = true;
    } else {
      em.sync_carrier_descendants(s);
    }
    s.notified() = 0;
    if (!p.explored()) {
      p.explored() = 1;
    }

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
      const player_t i = race.Playernum;
      if (p.colony(i).has_sectors() && i != player) {
        res.observers.push_back(LaunchObserverTarget{
            .player = i,
            .governor = star.governor(i),
        });
      }
    }

    outcome = std::move(res);
  });

  if (destroy_canister) {
    em.destroy_ship(s);
  }
  return *outcome;
}

}  // namespace

std::expected<LaunchShipResult, LaunchError>
launch_single_ship(EntityManager& em, Ship& s, player_t player, bool god) {
  if (!s.can_launch_into_space() && s.is_landed()) {
    return std::unexpected(LaunchError{
        .reason = LaunchErrorReason::NotDesignedToLaunch,
    });
  }

  if (!s.docked()) {
    return std::unexpected(LaunchError{
        .reason = LaunchErrorReason::NotLandedOrDocked,
        .ship_display = std::format("{}", s),
    });
  }
  if (s.is_landed() && s.resource() > s.max_resource_capacity()) {
    return std::unexpected(LaunchError{
        .reason = LaunchErrorReason::Overloaded,
        .ship_display = std::format("{}", s),
    });
  }

  if (s.whatorbits() == ScopeLevel::LEVEL_SHIP) {
    return launch_from_carrier(em, s);
  }
  if (s.whatdest() == ScopeLevel::LEVEL_SHIP) {
    return undock_moored_ship(em, s, player, god);
  }
  return launch_from_planet(em, s, player, god);
}

namespace {

std::expected<LandShipResult, LandError>
load_landed_onto_mothership(EntityManager& em, Ship& s,
                            const Ship& mothership) {
  if (!mothership.is_landed()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::MothershipNotLanded,
        .target_ship_display = std::format("{}", mothership),
    });
  }
  if (mothership.storbits() != s.storbits()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotInSameStarSystem,
    });
  }
  if (mothership.pnumorbits() != s.pnumorbits()) {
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
  if (s.size() > mothership.hanger_space()) {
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
  if (carrier.is_landed() || s.whatorbits() != carrier.whatorbits()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotInSameScope,
    });
  }
  if (s.whatorbits() != ScopeLevel::LEVEL_PLAN &&
      s.whatorbits() != ScopeLevel::LEVEL_STAR) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotInPlanetOrStarScope,
    });
  }
  if (s.storbits() != carrier.storbits()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotInSameStarSystem,
    });
  }
  if (s.whatorbits() == ScopeLevel::LEVEL_PLAN &&
      s.pnumorbits() != carrier.pnumorbits()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotOnSamePlanet,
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
  if (s.size() > carrier.hanger_space()) {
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
  const Ship* s2_check = nullptr;
  try {
    s2_check = em.peek_ship(ship2no);
  } catch (const EntityNotFoundError&) {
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
  if (s.is_landed()) {
    return load_landed_onto_mothership(em, s, *s2_check);
  }
  return land_spaceborne_on_carrier(em, s, *s2_check);
}

void resolve_planetary_defense_fire(
    EntityManager& em, Ship& s, const Star& star, Planet& p, player_t player,
    std::vector<PlanetaryDefenseSalvo>& salvos) {
  for (const Race& alien_race : RaceList::readonly(em)) {
    if (!s.alive()) break;
    const player_t i = alien_race.Playernum;
    if (i == player) continue;
    auto defender = p.find_colony_mut(i);
    if (!defender) continue;
    const weapon_power_t strength = std::min(
        defender->guns(),
        static_cast<weapon_power_t>(defender->commodity(CommodType::DESTRUCT)));
    if (defender->popn() <= 0 || strength <= 0) continue;
    if (!alien_race.is_at_war_with(s.owner())) continue;

    if (auto p2s_opt = shoot_planet_to_ship(em, alien_race, s, strength)) {
      salvos.push_back(PlanetaryDefenseSalvo{
          .defender_player = i,
          .defender_governor = star.governor(i),
          .shot = std::move(*p2s_opt),
      });
    }
    std::ignore = defender->try_withdraw(CommodType::DESTRUCT, strength);
  }
}

std::expected<LandShipResult, LandError>
land_on_planet_sector(EntityManager& em, Ship& s, std::string_view target_arg,
                      player_t player, starnum_t snum, planetnum_t pnum,
                      bool god) {
  if (s.docked()) {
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
  if (s.whatorbits() != ScopeLevel::LEVEL_PLAN) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotOrbitingPlanet,
        .ship_display = std::format("{}", s),
    });
  }
  if (!s.can_land()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotEquippedToLand,
    });
  }
  if (s.storbits() != snum || s.pnumorbits() != pnum) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::WrongPlanetScope,
    });
  }
  if (!s.max_speed_capacity()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::NotRatedForManeuvering,
    });
  }

  const auto& star = *em.peek_star(s.storbits());
  const std::string star_name = star.get_name();
  const std::string planet_name = star.get_planet_name(s.pnumorbits());

  std::optional<std::expected<LandShipResult, LandError>> outcome;
  em.mutate_planet(s.storbits(), s.pnumorbits(), [&](Planet& p) {
    const double gravity = p.gravity();
    const double dist =
        s.coordinates().distance_to(p.absolute_coordinates(star));

    if (dist > DIST_TO_LAND) {
      outcome = std::unexpected(LandError{
          .reason = LandErrorReason::TooFarFromPlanet,
          .ship_display = std::format("{}", s),
          .star_name = star_name,
          .planet_name = planet_name,
          .planet_gravity = gravity,
          .distance_to_planet = dist,
      });
      return;
    }

    if (!p.is_valid(target_coords)) {
      outcome = std::unexpected(LandError{
          .reason = LandErrorReason::IllegalCoordinates,
          .star_name = star_name,
          .planet_name = planet_name,
          .planet_gravity = gravity,
          .distance_to_planet = dist,
      });
      return;
    }

    if (!god && star.AP(player) < 1) {
      outcome = std::unexpected(LandError{
          .reason = LandErrorReason::InsufficientStarAp,
          .star_name = star_name,
          .planet_name = planet_name,
          .planet_gravity = gravity,
          .distance_to_planet = dist,
      });
      return;
    }

    if (!god) {
      em.mutate_star(s.storbits(), [&](Star& st) { st.AP(player) -= 1; });
    }

    const double fuel = s.mass() * gravity * LAND_GRAV_MASS_FACTOR;
    LandShipResult res{
        .mode = LandMode::LandedOnPlanet,
        .ship_display = std::format("{}", s),
        .star_id = s.storbits(),
        .star_name = star_name,
        .planet_name = planet_name,
        .planet_gravity = gravity,
        .distance_to_planet = dist,
        .fuel_used = fuel,
        .target_coords = target_coords,
    };

    resolve_planetary_defense_fire(em, s, star, p, player, res.defense_salvos);
    if (!s.alive()) {
      res.mode = LandMode::DestroyedByDefenseFire;
      outcome = std::move(res);
      return;
    }

    if (auto [did_crash, roll] = s.roll_landing_crash(fuel); did_crash) {
      sector_count_t numdest = 0;
      em.mutate_sectormap(s.storbits(), s.pnumorbits(), [&](SectorMap& smap) {
        auto result_opt = shoot_ship_to_planet(
            em, s, p, round_rand<weapon_power_t>(s.destruct(), 3),
            target_coords, smap, false, guntype_t::HEAVY);
        numdest = result_opt ? result_opt->sectors_destroyed : 0;
      });

      for (const Race& race : RaceList::readonly(em)) {
        const player_t i = race.Playernum;
        if (p.sectors_owned_by(i) || i == player) {
          res.observers.push_back(LandObserverTarget{
              .player = i,
              .governor = star.governor(i),
          });
        }
      }

      res.mode = LandMode::CrashedOnPlanet;
      res.sectors_destroyed = numdest;
      res.crash_roll = roll;
      res.ship_damage = s.damage();
      res.ship_fuel = s.fuel();
      res.required_fuel = fuel;
      kill_ship(em, s.owner(), s);
      outcome = std::move(res);
      return;
    }

    s.set_land_coords(target_coords);
    s.set_coordinates(p.absolute_coordinates(star));
    s.consume_fuel(fuel);
    s.land_on_planet();
    em.sync_carrier_descendants(s);

    em.with_sectormap(s.storbits(), s.pnumorbits(), [&](const SectorMap& smap) {
      const auto& sector = smap.get(target_coords);
      if (sector.is_wasted()) {
        res.sector_status = LandSectorStatus::Wasteland;
        return;
      }
      if (sector.get_owner() != 0 && sector.get_owner() != player) {
        const auto* alien = em.peek_race(sector.get_owner());
        const auto* caller_race = em.peek_race(player);
        res.sector_owner_name = alien->name;
        if (caller_race->is_allied_with(sector.get_owner()) &&
            alien->is_allied_with(player)) {
          res.sector_status = LandSectorStatus::AlliedSector;
        } else {
          res.sector_status = LandSectorStatus::AlienSector;
        }
      }
    });

    for (const Race& race : RaceList::readonly(em)) {
      const player_t i = race.Playernum;
      if (p.sectors_owned_by(i) && i != player) {
        res.observers.push_back(LandObserverTarget{
            .player = i,
            .governor = star.governor(i),
        });
      }
    }

    outcome = std::move(res);
  });

  return *outcome;
}

}  // namespace

std::expected<LandShipResult, LandError>
land_single_ship(EntityManager& em, Ship& s, std::string_view target_arg,
                 player_t player, governor_t governor, starnum_t snum,
                 planetnum_t pnum, bool god) {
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
  if (s.is_docked()) {
    return std::unexpected(LandError{
        .reason = LandErrorReason::DockedToAnotherShip,
    });
  }

  if (target_arg.starts_with('#')) {
    return land_friendly_ship(em, s, target_arg, player, governor, god);
  }
  return land_on_planet_sector(em, s, target_arg, player, snum, pnum, god);
}

void record_player_presence(Star& star, Planet* planet, player_t player,
                            governor_t governor) {
  if (player < 1) return;
  if (!star.is_inhabited_by(player)) {
    star.set_governor(player, governor);
  }
  star.mark_explored_by(player);
  star.mark_inhabited_by(player);
  if (planet != nullptr) {
    planet->mark_explored_by(player);
  }
}
