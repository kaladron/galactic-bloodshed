// SPDX-License-Identifier: Apache-2.0

/// \file vn.cc
/// \brief Assorted Von Neumann machine code.

module;

import gb.presentation.combat;
import std;

module gb.turn;

namespace {

bool star_has_autonomous_ship(EntityManager& em, starnum_t star_id,
                              shipnum_t exclude_ship) {
  return std::ranges::any_of(
      ShipList::readonly(em, em.ships_in_star_system(star_id)),
      [exclude_ship](const Ship& s) noexcept {
        return s.number() != exclude_ship && s.alive() &&
               is_autonomous_ship_type(s.type());
      });
}

}  // namespace

/// \brief Finds the closest and second-closest star systems to the specified
/// coordinates, excluding the current star system.
///
/// \param em Entity manager for accessing star and universe entities.
/// \param current_star Star system currently orbited (which will be excluded
/// from results).
/// \param origin Position in universe space.
/// \return StarTargetResult containing the closest and second-closest
/// starnum_t.
StarTargetResult find_closest_stars(EntityManager& em, starnum_t current_star,
                                    UniverseCoordinates origin) {
  if (em.num_stars() <= 1) {
    return StarTargetResult{.closest = current_star,
                            .second_closest = current_star};
  }

  std::optional<starnum_t> min1;
  std::optional<starnum_t> min2;
  double dist1 = std::numeric_limits<double>::max();
  double dist2 = std::numeric_limits<double>::max();

  // Scan all stars using readonly StarList iteration to track the top two
  // closest candidate systems excluding the ship's current star.
  for (const Star& star : StarList::readonly(em)) {
    if (star.star_id() == current_star) {
      continue;
    }

    const double d = star.coordinates().distance_to(origin);

    // If closer than the closest star, push the previous closest down to
    // second-closest.
    if (d < dist1) {
      dist2 = dist1;
      min2 = min1;
      dist1 = d;
      min1 = star.star_id();
    } else if (d < dist2) {
      // Otherwise check if closer than the current second-closest.
      dist2 = d;
      min2 = star.star_id();
    }
  }

  const starnum_t closest = min1.value_or(current_star);
  const starnum_t second_closest = min2.value_or(closest);
  return StarTargetResult{.closest = closest, .second_closest = second_closest};
}

/// \brief Selects and assigns a destination target for an autonomous berserker
/// ship.
///
/// If an offending player target is set in TurnStats, the berserker routes
/// toward one of the target player's known star systems; otherwise, it selects
/// a random star.
///
/// \param em Entity manager for entity queries and mutations.
/// \param ship Autonomous berserker ship to assign orders to.
/// \param stats Turn statistics containing aggression tracking (most_mad).
void select_berserker_destination(EntityManager& em, AutonomousShip& ship,
                                  const TurnStats& stats) {
  ship.set_bombard(true);

  ship.set_target(stats.VN_brain.most_mad);
  const auto target = ship.target();

  const auto& universe = *em.peek_universe();
  const auto numstars = em.num_stars().value;

  // Route toward the offending player if valid, flipping a coin between
  // primary and secondary target stars recorded in the universe index.
  starnum_t dest_star_id = 1;
  if (target) {
    const auto chosen =
        universe.select_vn_retaliation_star(*target, bool_rand());
    dest_star_id = chosen.value_or(uniform_rand(1, numstars));
  } else {
    dest_star_id = uniform_rand(1, numstars);
  }

  const auto& star = *em.peek_star(dest_star_id);
  if (const auto pnum = star.get_random_planet_index(); pnum > 0) {
    ship.set_planet_destination(PlanetId{dest_star_id, pnum});
  } else {
    ship.set_star_destination(dest_star_id);
  }

  if (ship.mounted() && ship.engage_hyperdrive()) {
    ship.set_busy(true);
  }
}

/// \brief Selects and assigns a destination target for an autonomous Von
/// Neumann machine.
///
/// Identifies nearest star systems and routes away from stars that already
/// contain a live autonomous machine (Von Neumann probe or Berserker).
///
/// \param em Entity manager for entity queries and mutations.
/// \param ship Autonomous Von Neumann machine to assign orders to.
void select_vn_destination(EntityManager& em, AutonomousShip& ship) {
  auto [closest, second_closest] = find_closest_stars(
      em, ship.orbited_star().value_or(starnum_t{0}), ship.coordinates());

  // Avoid stars already containing a live autonomous machine; if both nearest
  // are occupied, pick a random star.
  starnum_t dest_star_id = closest;
  if (star_has_autonomous_ship(em, closest, ship.number())) {
    if (star_has_autonomous_ship(em, second_closest, ship.number())) {
      dest_star_id = uniform_rand(1, em.num_stars().value);
    } else {
      dest_star_id = second_closest;
    }
  }

  const auto& dest_star = *em.peek_star(dest_star_id);
  if (const auto pnum = dest_star.get_random_planet_index(); pnum > 0) {
    ship.set_planet_destination(PlanetId{dest_star_id, pnum});
  } else {
    ship.set_star_destination(dest_star_id);
  }
  ship.set_busy(true);
  ship.set_speed(ship_template(ShipType::OTYPE_VN).base_speed);
}

void order_berserker(EntityManager& em, Ship& ship, TurnStats& stats) {
  if (auto* auto_ship = ship.as<AutonomousShip>()) {
    select_berserker_destination(em, *auto_ship, stats);
  }
}

void order_VN(EntityManager& em, Ship& ship) {
  if (auto* auto_ship = ship.as<AutonomousShip>()) {
    select_vn_destination(em, *auto_ship);
  }
}

/// \brief Steals resources from landed non-Player-1 colony stockpiles.
///
/// \param em Entity manager for entity queries, mutations, and messaging.
/// \param ship Autonomous ship performing the theft.
/// \return StealResult containing victim ID and quantity stolen.
StealResult steal_planetary_resources(EntityManager& em, AutonomousShip& ship) {
  const auto planet_id = ship.orbited_planet_id();
  if (!planet_id) return StealResult{};
  const resource_t vn_cost = ship_template(ShipType::OTYPE_VN).build_cost;
  const resource_t max_take =
      (ship.type() == ShipType::OTYPE_BERS)
          ? std::min(ship.available_destruct_capacity(), vn_cost)
          : vn_cost;
  if (max_take <= 0) return StealResult{};

  auto candidate_ids = shuffled_indices(2, em.max_race_player().value + 1);
  if (candidate_ids.empty()) return StealResult{};
  std::vector<player_t> race_order;
  race_order.reserve(candidate_ids.size());
  for (int id : candidate_ids) {
    race_order.push_back(player_t{id});
  }

  const auto stolen = em.mutate_planet(
      *planet_id, [&](Planet& planet_mut) -> std::optional<StealResult> {
        const auto victim = planet_mut.select_victim_to_steal_from(race_order);
        if (!victim) return std::nullopt;
        const resource_t amount =
            planet_mut.ensure_colony(*victim).withdraw_up_to(
                CommodType::RESOURCE, max_take);
        return StealResult{.victim = *victim, .amount = amount};
      });

  if (!stolen) return StealResult{};

  if (ship.type() == ShipType::OTYPE_VN) {
    ship.accumulate_replication_resources(stolen->amount);
  } else if (ship.type() == ShipType::OTYPE_BERS) {
    ship.add_destruct(stolen->amount);
  }

  const std::string buf = GB::presentation::render_vn_theft_telegram(
      {.amount = stolen->amount,
       .victim = stolen->victim,
       .ship_letter = ship.type_letter(),
       .ship_number = ship.number(),
       .orbit_path = prin_ship_orbits(em, ship)});
  push_telegram_race(em, stolen->victim, buf);
  if (const auto cmd = ship.commander(); cmd && cmd->player != stolen->victim) {
    push_telegram(em, cmd->player, cmd->governor, buf);
  }
  return *stolen;
}

/// \brief Attempts to launch an unassigned, fully fueled Von Neumann machine
/// into deep space.
///
/// \param em Entity manager for star and planet queries.
/// \param ship Autonomous machine attempting launch.
/// \return True if the machine launched into space, false otherwise.
bool try_launch_unassigned_vn(EntityManager& em, AutonomousShip& ship) {
  const auto* landed = std::get_if<Landed>(&ship.location());
  if (landed == nullptr || ship.is_busy() || !ship.is_fully_fueled()) {
    return false;
  }

  const auto& star = *em.peek_star(landed->planet.star());
  const auto& planet = *em.peek_planet(landed->planet);
  // Disperse newly launched probes within a +/-10.0 unit orbital departure box
  // so multiple machines do not stack identically at the planet's center.
  const SystemCoordinates launch_offset{uniform_rand(-10.0, 10.0),
                                        uniform_rand(-10.0, 10.0)};
  ship.set_coordinates(planet.absolute_coordinates(star) + launch_offset);
  ship.launch_to_orbit(ScopeLevel::LEVEL_PLAN);
  return true;
}

/*  do_VN() -- called by doship() */
void do_VN(EntityManager& em, AutonomousShip& ship, TurnStats& stats) {
  std::visit(overloaded{
                 [](const Berthed&) {},
                 [](const Moored&) {},
                 [&](const Spaceborne&) {
                   if (ship.is_busy()) {
                     return;
                   }

                   // we were just built & launched
                   if (ship.type() == ShipType::OTYPE_BERS) {
                     order_berserker(em, ship, stats);
                   } else {
                     order_VN(em, ship);
                   }
                 },
                 [&](const Landed&) {
                   if (!try_launch_unassigned_vn(em, ship)) {
                     steal_planetary_resources(em, ship);
                   }
                 },
             },
             ship.location());
}

/// \brief Constructs and deploys a newly replicated Von Neumann machine on a
/// planet.
///
/// \param em Entity manager for entity persistence.
/// \param parent Autonomous parent machine providing resources, lineage, and
/// fuel.
/// \param planet Planet where replication is occurring.
/// \return Ship number of the newly constructed machine.
shipnum_t construct_replicated_vn(EntityManager& em, AutonomousShip& parent,
                                  Planet& planet) {
  const auto& tmpl = ship_template(ShipType::OTYPE_VN);
  parent.consume_resource(tmpl.build_cost);

  auto ship_handle = em.create_autonomous_ship(ShipType::OTYPE_VN);
  Ship& s2 = *ship_handle;
  s2.as<VonNeumannShip>()->initialize_replicated_from(parent, planet.id());

  parent.consume_fuel(parent.fuel() * VN_REPLICATION_FUEL_SHARE);

  return s2.number();
}

/// \brief Constructs and deploys a newly constructed Berserker warship on a
/// planet.
///
/// \param em Entity manager for entity persistence and notifications.
/// \param parent Autonomous parent machine providing resources, lineage, and
/// fuel.
/// \param planet Planet where replication is occurring.
/// \param stats Turn statistics containing retaliation target data.
/// \return Ship number of the newly constructed Berserker.
shipnum_t construct_replicated_berserker(EntityManager& em,
                                         AutonomousShip& parent, Planet& planet,
                                         const TurnStats& stats) {
  const auto& tmpl = ship_template(ShipType::OTYPE_BERS);
  parent.consume_resource(tmpl.build_cost);

  auto ship_handle = em.create_autonomous_ship(ShipType::OTYPE_BERS);
  Ship& s2 = *ship_handle;
  s2.as<BerserkerShip>()->initialize_replicated_from(parent, planet.id(),
                                                     stats.VN_brain.most_mad);
  parent.consume_fuel(parent.fuel() * VN_REPLICATION_FUEL_SHARE);

  if (const auto cmd = parent.commander()) {
    push_telegram(em, cmd->player, cmd->governor,
                  GB::presentation::render_berserker_constructed_telegram(
                      std::format("{}", parent), std::format("{}", s2)));
  }
  return s2.number();
}

/// \brief Replicates as many autonomous machines as parent resources allow.
///
/// \param em Entity manager for entity persistence and notifications.
/// \param parent Autonomous machine attempting replication.
/// \param planet Planet where replication is occurring.
/// \param stats Turn statistics for aggression tracking.
/// \return Total number of new machines constructed.
int replicate_machines(EntityManager& em, AutonomousShip& parent,
                       Planet& planet, const TurnStats& stats) {
  const ShipType shipbuild =
      (stats.VN_brain.total_mad > VN_BERSERKER_ANGER_THRESHOLD && bool_rand())
          ? ShipType::OTYPE_BERS
          : ShipType::OTYPE_VN;
  const auto& tmpl = ship_template(shipbuild);
  const resource_t cost = tmpl.build_cost;
  if (parent.resource() < cost) {
    return 0;
  }

  const auto count = parent.resource() / cost;
  for (int i = 0; i < count; ++i) {
    if (shipbuild == ShipType::OTYPE_BERS) {
      construct_replicated_berserker(em, parent, planet, stats);
    } else {
      construct_replicated_vn(em, parent, planet);
    }
    parent.set_busy(bool_rand());
  }
  return static_cast<int>(count);
}

/// \brief Attempts to land an orbiting autonomous machine onto a
/// resource-bearing planetary sector.
///
/// \param em Entity manager for star queries.
/// \param ship Autonomous machine attempting landing.
/// \param planet Target planet orbited.
/// \param smap Sector map of the planet.
/// \return True if the machine successfully landed on a sector, false
/// otherwise.
bool attempt_planet_landing(EntityManager& em, AutonomousShip& ship,
                            const Planet& planet, SectorMap& smap) {
  if (!ship.is_busy() || !is_targeting_orbited_planet(ship)) {
    return false;
  }

  if (planet.type() == PlanetType::GASGIANT) {
    ship.set_busy(false);
    return false;
  }

  const auto candidates = smap.shuffle_if(&Sector::has_resource);
  if (!candidates.empty()) {
    const Sector& sect = candidates.front();
    const auto& star = *em.peek_star(planet.star_id());
    ship.set_coordinates(planet.absolute_coordinates(star));
    ship.land_on_planet(sect.coords());
    ship.set_busy(true);
    return true;
  }

  // No resource-bearing sector found; clear assignment
  ship.set_busy(false);
  return false;
}

/*  planet_doVN() -- called by doplanet() */
void planet_doVN(Ship& ship, Planet& planet, SectorMap& smap,
                 EntityManager& entity_manager, TurnStats& stats) {
  auto* auto_ship = ship.as<AutonomousShip>();
  if (!auto_ship) {
    return;
  }

  if (const auto* landed = std::get_if<Landed>(&auto_ship->location())) {
    if (auto_ship->is_busy() || !auto_ship->is_fully_fueled()) {
      /* first try and make some resources(VNs) by ourselves.
         more might be stolen in doship */
      auto& s = smap.get(landed->sector);
      if (!s.has_resource()) {
        /* move to another sector */
        auto_ship->roam_to_adjacent_sector(planet);
      } else {
        /* mine the sector */
        auto_ship->mine_sector(s);
      }
    }
    if (auto_ship->type() == ShipType::OTYPE_VN && auto_ship->is_busy()) {
      replicate_machines(entity_manager, *auto_ship, planet, stats);
    } else if (auto_ship->type() == ShipType::OTYPE_BERS &&
               auto_ship->is_busy() && auto_ship->is_fully_fueled() &&
               auto_ship->destruct() >= auto_ship->max_destruct_capacity()) {
      auto_ship->set_busy(false);
    }
  } else {
    attempt_planet_landing(entity_manager, *auto_ship, planet, smap);
  }
}
