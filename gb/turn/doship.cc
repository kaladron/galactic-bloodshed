// SPDX-License-Identifier: Apache-2.0

/// \file doship.cc
/// \brief Execute single ship turn processing.

module;

import gb.presentation.combat;
import std;

module gb.turn;

void do_repair(Ship& ship, EntityManager& entity_manager) {
  if (ship.damage() == 0) {
    return;
  }
  const auto& state = *entity_manager.peek_server_state();
  const auto host_id = ship.docked_host_id();
  const bool docked_at_station =
      host_id &&
      entity_manager.peek_ship(*host_id)->type() == ShipType::STYPE_STATION;
  const double old_mass = ship.mass();
  if (ship.repair_hull(state.segments, docked_at_station) > 0) {
    entity_manager.propagate_carried_mass_delta(ship, ship.mass() - old_mass);
  }
}

void do_habitat(Ship& ship, EntityManager& entity_manager) {
  const auto& race =
      *entity_manager.peek_race(ship.require_owner("do_habitat"));
  const double old_hab_mass = ship.mass();

  /* In v5.0+ Habitats make resources out of fuel */
  ship.synthesize_habitat_resources();
  if (ship.on() && ship.max_crew_capacity() > 0) {
    for (auto nested_ship :
         ShipList::in_carrier(entity_manager, ship.number())) {
      const resource_t room = ship.available_destruct_capacity();
      if (room <= 0) {
        break;
      }
      if (nested_ship->type() == ShipType::OTYPE_WPLANT &&
          nested_ship->active()) {
        const double old_nested_mass = nested_ship->mass();
        ship.add_destruct(nested_ship->produce_ordnance(race.tech(), room));
        ship.adjust_carried_mass(nested_ship->mass() - old_nested_mass);
      }
    }
  }

  ship.breed_crew(race.birthrate(), race.mass());
  entity_manager.propagate_carried_mass_delta(ship, ship.mass() - old_hab_mass);
}

void do_meta_infect(player_t who, Planet& p, EntityManager& entity_manager,
                    bool pod_terraform) {
  entity_manager.mutate_sectormap(p.id(), [&](SectorMap& smap) {
    auto& s = smap.get_random();

    if (s.is_owned()) {
      if (s.get_owner() == who) {
        return;  // Already owned by us
      }
      // Sector owned by someone else - check if we can take it
      const auto& owner_race = *entity_manager.peek_race(s.get_owner());
      double fighters = owner_race.fighters();
      double troops = s.get_troops() * fighters / 50.0;
      if (uniform_rand(1, 100) <= -100.0 * std::expm1(-troops)) {
        return;  // Failed to infect - defenders won
      }
    }

    const auto& who_race = *entity_manager.peek_race(who);

    // Infection succeeds
    entity_manager.mutate_star(p.star_id(), [&](Star& st) {
      record_player_presence(st, &p, st.recipient_for(who));
    });
    p.infect_sector(s, who, who_race.number_sexes(),
                    pod_terraform ? who_race.likesbest() : s.get_type());
  });
}

int infect_planet(player_t who, PlanetId planet_id,
                  EntityManager& entity_manager) {
  if (success(SPORE_SUCCESS_RATE)) {
    entity_manager.mutate_planet(planet_id, [&](Planet& planet) {
      do_meta_infect(who, planet, entity_manager);
    });
    return 1;
  }
  return 0;
}

void do_pod(SporePodShip& ship, EntityManager& entity_manager) {
  const auto frame = unberthed_frame(ship.location());
  if (!frame) {
    return;
  }
  std::visit(
      overloaded{
          [&](const InStar& in_star) {
            const auto& star = *entity_manager.peek_star(in_star.star);
            const auto& state = *entity_manager.peek_server_state();
            if (ship.warm(star.temperature(), state.segments)) {
              return;
            }

            const Recipient cmd = ship.require_commander("do_pod");
            auto i = star.get_random_planet_index();
            const std::optional<std::string> colonized =
                (i > 0 && infect_planet(cmd.player, PlanetId{in_star.star, i},
                                        entity_manager))
                    ? std::optional{star.get_planet_name(i)}
                    : std::nullopt;
            push_telegram(
                entity_manager, cmd.player, cmd.governor,
                GB::presentation::render_spore_pod_explosion(
                    {.pod_display = std::format("{}", ship),
                     .orbit_path = prin_ship_orbits(entity_manager, ship),
                     .colonized_planet_name = colonized}));
            kill_ship(entity_manager, cmd.player, ship);
          },
          [&](const OrbitingPlanet&) {
            const auto& state = *entity_manager.peek_server_state();
            if (ship.tick_decay(state.segments)) {
              return;
            }

            const Recipient cmd = ship.require_commander("do_pod");
            push_telegram(entity_manager, cmd.player, cmd.governor,
                          GB::presentation::render_spore_pod_decay(
                              std::format("{}", ship),
                              prin_ship_orbits(entity_manager, ship)));
            kill_ship(entity_manager, cmd.player, ship);
          },
          [](const DeepSpace&) {
            // Doesn't apply in deep space
          },
      },
      *frame);
}

bool is_targeting_orbited_planet(const Ship& ship) noexcept {
  const auto frame = unberthed_frame(ship.location());
  const auto planet = frame ? enclosing_planet(*frame) : std::nullopt;
  return planet && destination_planet(ship.destination()) == planet;
}

void do_mirror(SpaceMirrorShip& ship, EntityManager& entity_manager,
               TurnStats& stats) {
  const auto ship_star_opt = ship.orbited_star();
  if (!ship_star_opt) {
    return;
  }
  const starnum_t ship_star = *ship_star_opt;

  switch (ship.aimed_level()) {
    case ScopeLevel::LEVEL_SHIP: { /* ship aimed at is a legal ship now */
      const auto target_ship_opt = ship.aimed_ship();
      if (!target_ship_opt) {
        break;
      }
      /* if in the same system */
      entity_manager.mutate_ship(*target_ship_opt, [&](Ship& target) {
        if (target.orbited_star() != ship_star_opt) {
          return;
        }
        const auto dmg_res = ship.strike_ship(target);
        const std::string telegram =
            GB::presentation::render_mirror_ship_strike(
                {.mirror_display = std::format("{}", ship),
                 .target_display = std::format("{}", target),
                 .damage_applied = dmg_res.damage_applied,
                 .destroyed = dmg_res.destroyed});
        const Recipient mirror_cmd = ship.require_commander("do_mirror");
        if (dmg_res.destroyed) {
          kill_ship(entity_manager, mirror_cmd.player, target);
        }
        const auto target_cmd = target.commander();
        if (target_cmd) {
          push_telegram(entity_manager, target_cmd->player,
                        target_cmd->governor, telegram);
        }
        if (target_cmd != mirror_cmd) {
          push_telegram(entity_manager, mirror_cmd.player, mirror_cmd.governor,
                        telegram);
        }
      });
      break;
    }
    case ScopeLevel::LEVEL_PLAN: {
      const auto target_planet_opt = ship.aimed_planet();
      if (ship.aimed_star() != ship_star_opt || !target_planet_opt) {
        break;
      }
      const PlanetId target_planet{ship_star, *target_planet_opt};
      const auto& star = *entity_manager.peek_star(ship_star);
      const auto& planet = *entity_manager.peek_planet(target_planet);
      stats.add_temp(target_planet,
                     ship.heat_planet_delta(planet.absolute_coordinates(star)));
      break;
    }
    case ScopeLevel::LEVEL_STAR:
      /* have to be in the same system as the star; otherwise
         it's not too fair.. */
      if (ship.aimed_star() == ship_star_opt &&
          entity_manager.peek_star(ship_star)->nova_stage() == 0) {
        if (const int delta = uniform_rand(0, 1); delta > 0) {
          entity_manager.mutate_star(
              ship_star, [delta](Star& star) { star.destabilize(delta); });
        }
      }
      break;
    case ScopeLevel::LEVEL_UNIV:
      break;
  }
}

void do_god(Ship& ship, EntityManager& entity_manager) {
  /* gods have infinite power.... heh heh heh */
  const auto& race = *entity_manager.peek_race(ship.require_owner("do_god"));
  if (race.god()) {
    const double old_mass = ship.mass();
    ship.recharge_divine_supplies();
    entity_manager.propagate_carried_mass_delta(ship, ship.mass() - old_mass);
  }
}

constexpr double ap_planet_factor(const Planet& p) {
  double x = p.num_sectors();
  return (AP_FACTOR / (AP_FACTOR + x));
}

void do_ap(Ship& ship, EntityManager& entity_manager) {
  /* if landed on planet, change conditions to be like race */
  const auto* landed = std::get_if<Landed>(&ship.location());
  if (landed == nullptr || !ship.on() || !ship.popn()) {
    return;
  }
  if (!ship.try_consume_fuel(ATMOSPHERE_PROCESSOR_FUEL_USE)) {
    if (!ship.notified()) {
      ship.set_notified(true);
      msg_OOF(entity_manager, ship);
    }
    ship.power_off();
    return;
  }
  const auto& race = *entity_manager.peek_race(ship.require_owner("do_ap"));
  entity_manager.mutate_planet(landed->planet, [&](Planet& p) {
    p.shift_atmosphere_toward(race.conditions(),
                              ap_planet_factor(p) * ship.crew_ratio());
  });
}

void do_oap(Ship& ship, TurnStats& stats) {
  /* "intimidate" the planet below, for enslavement purposes. */
  const auto orbit_planet = std::visit(
      overloaded{
          [](const Spaceborne& s) { return enclosing_planet(s.frame); },
          [](const Moored& m) { return enclosing_planet(m.frame); },
          [](const Landed&) -> std::optional<PlanetId> { return std::nullopt; },
          [](const Berthed&) -> std::optional<PlanetId> {
            return std::nullopt;
          },
      },
      ship.location());
  if (!orbit_planet || !ship.active()) {
    return;
  }
  if (ship.has_switch() && !ship.on()) {
    return;
  }
  stats.set_intimidated(*orbit_planet, true);
}

bool process_ship_supernova(Ship& ship, const Star& star,
                            const ServerState& state, EntityManager& em) {
  if (star.nova_stage() == 0) {
    return true;
  }
  if (ship.apply_supernova_damage(star.nova_stage(), state.segments)
          .destroyed) {
    kill_ship(em, ship.owner(), ship);
    return false;
  }
  return true;
}

void synchronize_docked_carrier_ownership(Ship& ship, EntityManager& em) {
  if (auto carrier_num = ship.carrier_id()) {
    const auto& carrier = *em.peek_ship(*carrier_num);
    if (const auto carrier_cmd = carrier.commander();
        carrier_cmd && !same_owner(ship, carrier)) {
      em.transfer_ship_ownership(ship, *carrier_cmd);
    }
  }
}

void update_ship_inhabited_and_exploration(const Ship& ship,
                                           EntityManager& em) {
  const auto cmd = ship.commander();
  if (!ship.is_exploration_capable() || !cmd) {
    return;
  }

  std::visit(overloaded{
                 [](const DeepSpace&) {},
                 [&](const InStar& in_star) {
                   em.mutate_star(in_star.star, [&](Star& star) {
                     record_player_presence(star, nullptr, *cmd);
                   });
                 },
                 [&](const OrbitingPlanet& orbiting) {
                   em.mutate_star(orbiting.planet.star(), [&](Star& star) {
                     em.mutate_planet(orbiting.planet, [&](Planet& planet) {
                       record_player_presence(star, &planet, *cmd);
                     });
                   });
                 },
             },
             em.effective_ship_orbit(ship));
}

void accumulate_ship_power_stats(const Ship& ship, EntityManager& em,
                                 TurnStats& stats, bool update) {
  const auto owner = ship.owner();
  if (!owner) {
    return;
  }
  if (update) {
    auto& pwr = stats.mutable_power_stats(*owner);
    pwr.increment_ships_owned();
    pwr.add_resource(ship.resource());
    pwr.add_fuel(ship.fuel_units());
    pwr.add_destruct(ship.destruct());
    pwr.add_popn(ship.popn());
    pwr.add_troops(ship.troops());
  }

  if (const auto star = enclosing_star(em.effective_ship_orbit(ship))) {
    stats.add_star_ships(*star, *owner, 1);
    stats.add_star_popn(*star, *owner, ship.popn());
  }
}

bool evaluate_ship_hazards(Ship& ship, EntityManager& entity_manager) {
  if (const auto star_id =
          enclosing_star(entity_manager.effective_ship_orbit(ship))) {
    const auto& star = *entity_manager.peek_star(*star_id);
    const auto& state = *entity_manager.peek_server_state();
    if (!process_ship_supernova(ship, star, state, entity_manager)) {
      return false;
    }
  }
  return true;
}

void dispatch_ship_subsystems(Ship& ship, bool update,
                              EntityManager& entity_manager, TurnStats& stats) {
  /* repair ship by the amount of crew it has */
  /* industrial complexes can repair (robot ships
     and offline factories can't repair) */
  if (ship.damage() > 0 && ship.repair_capacity()) {
    do_repair(ship, entity_manager);
  }

  if (update) {
    // Only a subset of ship types run per-update hooks; others do nothing.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wswitch-enum"
    switch (ship.type()) { /* do this stuff during updates only*/
      case ShipType::STYPE_MIRROR:
        if (auto* mirror = ship.as<SpaceMirrorShip>()) {
          do_mirror(*mirror, entity_manager, stats);
        }
        break;
      case ShipType::STYPE_GOD:
        do_god(ship, entity_manager);
        break;
      case ShipType::OTYPE_AP:
        do_ap(ship, entity_manager);
        break;
      case ShipType::OTYPE_VN: /* Von Neumann machine */
      case ShipType::OTYPE_BERS:
        if (auto* auto_ship = ship.as<AutonomousShip>()) {
          do_VN(entity_manager, *auto_ship, stats);
        }
        break;
      case ShipType::STYPE_OAP:
        do_oap(ship, stats);
        break;
      case ShipType::STYPE_HABITAT:
        do_habitat(ship, entity_manager);
        break;
      default:
        break;
    }
#pragma clang diagnostic pop
  }
  if (ship.type() == ShipType::STYPE_POD) {
    if (auto* pod = ship.as<SporePodShip>()) {
      do_pod(*pod, entity_manager);
    }
  }
}

void doship(Ship& ship, bool update, EntityManager& entity_manager,
            TurnStats& stats) {
  const auto owner = ship.owner();
  const Race* owner_race = owner ? entity_manager.peek_race(*owner) : nullptr;
  const double old_mass = ship.mass();
  if (!ship.prepare_for_flight(update, owner_race ? owner_race->mass() : 1.0)) {
    if (!ship.alive()) {
      kill_ship(entity_manager, owner, ship);
    }
    return;
  }
  entity_manager.propagate_carried_mass_delta(ship, ship.mass() - old_mass);

  if (!evaluate_ship_hazards(ship, entity_manager)) {
    return;
  }

  if (owner_race != nullptr) {
    ship.sync_factory_technology(*owner_race);
  }

  if (ship.active()) {
    moveship(entity_manager, ship, update, true, false);
    if (!ship.alive()) {
      return;
    }
  }

  synchronize_docked_carrier_ownership(ship, entity_manager);
  update_ship_inhabited_and_exploration(ship, entity_manager);
  accumulate_ship_power_stats(ship, entity_manager, stats, update);

  if (ship.active()) {
    dispatch_ship_subsystems(ship, update, entity_manager, stats);
  }
}

bool intercept_missile_by_pdn(Ship& missile, EntityManager& entity_manager) {
  const auto planet_id =
      unberthed_frame(missile.location()).and_then(enclosing_planet);
  if (!planet_id) {
    return false;
  }

  const ShipList scoped_ships =
      ShipList::readonly_on_planet(entity_manager, *planet_id);

  for (const Ship& s : scoped_ships) {
    if (is_hostile_planet_defense(
            entity_manager, s,
            missile.require_owner("intercept_missile_by_pdn"))) {
      /* attack the PDN instead */
      missile.set_coordinates(s.coordinates());
      missile.set_ship_destination(s.number());
      return true;
    }
  }
  return false;
}

void execute_missile_planet_strike(Ship& missile,
                                   EntityManager& entity_manager) {
  const auto planet_id =
      unberthed_frame(missile.location()).and_then(enclosing_planet);
  if (!planet_id) {
    return;
  }

  entity_manager.mutate_planet(*planet_id, [&](Planet& p) {
    entity_manager.mutate_sectormap(*planet_id, [&](SectorMap& smap) {
      std::optional<Coordinates> targeted;
      if (const auto* m = missile.as<MissileShip>()) {
        targeted = m->resolve_impact_coords(p);
      }
      const Coordinates bomb_coords =
          targeted ? *targeted : smap.get_random().coords();

      if (auto result_opt = shoot_ship_to_planet(
              entity_manager, missile, p, missile.destruct_power(), bomb_coords,
              smap, false, guntype_t::HEAVY)) {
        const Recipient missile_cmd =
            missile.require_commander("execute_missile_planet_strike");
        push_telegram(entity_manager, missile_cmd.player, missile_cmd.governor,
                      GB::presentation::render_bombard_long(*result_opt));
        kill_ship(entity_manager, missile_cmd.player, missile);
        const std::string orbit_path =
            prin_ship_orbits(entity_manager, missile);
        const std::string sectors_destroyed_msg =
            GB::presentation::render_missile_planet_drop_telegram(*result_opt,
                                                                  orbit_path);
        const auto& star = *entity_manager.peek_star(planet_id->star());
        for (const Race& race : RaceList::readonly(entity_manager)) {
          if (p.sectors_owned_by(race.player_id()) &&
              race.player_id() != missile_cmd.player) {
            push_telegram(entity_manager, race.player_id(),
                          star.governor(race.player_id()),
                          sectors_destroyed_msg);
          }
        }
        if (result_opt->sectors_destroyed) {
          post(entity_manager,
               GB::presentation::render_missile_planet_drop_news(*result_opt,
                                                                 orbit_path),
               NewsType::COMBAT);
        }
      }
    });
  });
}

void execute_missile_ship_strike(Ship& missile, EntityManager& entity_manager) {
  const auto target_num = destination_ship(missile.destination());
  if (!target_num) {
    return;
  }
  entity_manager.mutate_ship(*target_num, [&](Ship& target) {
    if (!target.alive()) return;
    double dist = missile.coordinates().distance_to(target.coordinates());
    double strike_range = missile.speed().as_double() * STRIKE_DISTANCE_FACTOR *
                          missile.hull_efficiency();
    if (dist <= strike_range) {
      /* do the attack */
      auto s2sresult = shoot_ship_to_ship(entity_manager, missile, target,
                                          missile.destruct_power(), 0);
      if (s2sresult) {
        const std::string short_buf =
            GB::presentation::render_ship_shot_short(*s2sresult);
        const std::string long_buf =
            GB::presentation::render_ship_shot_long(*s2sresult);
        const Recipient missile_cmd =
            missile.require_commander("execute_missile_ship_strike");
        push_telegram(entity_manager, missile_cmd.player, missile_cmd.governor,
                      long_buf);
        if (const auto target_cmd = target.commander()) {
          push_telegram(entity_manager, target_cmd->player,
                        target_cmd->governor, long_buf);
        }
        post(entity_manager, short_buf, NewsType::COMBAT);
      }
      kill_ship(entity_manager, missile.owner(), missile);
    }
  });
}

void domissile(Ship& ship, EntityManager& entity_manager) {
  if (!ship.alive()) return;
  if (!ship.on() || !std::holds_alternative<Spaceborne>(ship.location())) {
    return;
  }

  /* check to see if it has arrived at its destination */
  if (is_targeting_orbited_planet(ship)) {
    if (intercept_missile_by_pdn(ship, entity_manager)) {
      return;
    }
    execute_missile_planet_strike(ship, entity_manager);
  } else if (std::holds_alternative<ShipTarget>(ship.destination())) {
    execute_missile_ship_strike(ship, entity_manager);
  }
}

void doabm(Ship& ship, EntityManager& entity_manager) {
  if (!ship.alive()) return;
  if (!ship.on() || !ship.retaliate() || !ship.destruct()) return;

  if (const auto* landed = std::get_if<Landed>(&ship.location())) {
    const auto& planet = *entity_manager.peek_planet(landed->planet);
    const Recipient abm_cmd = ship.require_commander("doabm");
    const auto& owner_race = *entity_manager.peek_race(abm_cmd.player);

    // 1. Identify threat missiles and mines in orbit
    std::vector<shipnum_t> threats;
    for (const auto& target :
         ShipList::readonly_on_planet(entity_manager, planet.id())) {
      if (target.type() != ShipType::STYPE_MISSILE &&
          target.type() != ShipType::STYPE_MINE) {
        continue;
      }
      if (same_owner(target, ship)) continue;

      // Check alliance status
      const player_t target_owner = target.require_owner("doabm");
      const auto& target_race = *entity_manager.peek_race(target_owner);
      if (owner_race.is_allied_with(target_owner) &&
          target_race.is_allied_with(abm_cmd.player)) {
        /* mutually allied missiles don't get shot up */
        continue;
      }

      threats.push_back(target.number());
    }

    // 2. Intercept threats
    for (shipnum_t threat_num : threats) {
      if (!ship.destruct()) break;  // Exit if out of destruct

      entity_manager.mutate_ship(threat_num, [&](Ship& target) {
        if (!target.alive()) return;

        /* attack the missile/mine */
        const weapon_power_t numdest = std::min(
            {ship.retal_strength(), ship.destruct_power(), ship.retaliate()});
        if (numdest <= 0) return;
        auto const& s2sresult =
            shoot_ship_to_ship(entity_manager, ship, target, numdest, 0);
        if (s2sresult) {
          ship.consume_destruct(numdest);
          const std::string short_buf =
              GB::presentation::render_ship_shot_short(*s2sresult);
          const std::string long_buf =
              GB::presentation::render_ship_shot_long(*s2sresult);
          push_telegram(entity_manager, abm_cmd.player, abm_cmd.governor,
                        long_buf);
          const Recipient target_cmd = target.require_commander("doabm");
          push_telegram(entity_manager, target_cmd.player, target_cmd.governor,
                        long_buf);
          post(entity_manager, short_buf, NewsType::COMBAT);
        }
      });
    }
  }
}

resource_t do_weapon_plant(Ship& ship, EntityManager& entity_manager,
                           resource_t max_output) {
  if (max_output <= 0) {
    return 0;
  }
  const auto& race =
      *entity_manager.peek_race(ship.require_owner("do_weapon_plant"));
  return ship.produce_ordnance(race.tech(), max_output);
}
