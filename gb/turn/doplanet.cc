// SPDX-License-Identifier: Apache-2.0

/// \file doplanet.cc
/// \brief Planetary lifecycle, ground vehicle movement, and turn simulation
/// processing.

module;

import gb.presentation.combat;
import gb.presentation.planet_views;
import std;

module gb.turn;

std::expected<Coordinates, GroundMovementError>
advance_ground_vehicle(Ship& ship, const Planet& planet,
                       EntityManager& entity_manager) {
  auto* terraform = ship.as<TerraformerShip>();
  if (!terraform) {
    ship.on() = 0;
    return std::unexpected(GroundMovementError::NotTerraformVehicle);
  }

  if (ship.shipclass().empty()) {
    ship.on() = 0;
    return std::unexpected(GroundMovementError::EmptyOrders);
  }
  if (terraform->index() >= ship.shipclass().size()) {
    ship.on() = 0;
    return std::unexpected(GroundMovementError::InvalidIndex);
  }
  if (ship.shipclass()[terraform->index()] == 's') {
    ship.on() = 0;
    return std::unexpected(GroundMovementError::Stopped);
  }
  if (ship.shipclass()[terraform->index()] == 'c') {
    terraform->set_index(0); /* reset the orders */
    if (ship.shipclass().starts_with('c')) {
      ship.on() = 0;
      return std::unexpected(GroundMovementError::EmptyOrders);
    }
    if (ship.shipclass().starts_with('s')) {
      ship.on() = 0;
      return std::unexpected(GroundMovementError::Stopped);
    }
  }

  const char order = ship.shipclass()[terraform->index()];
  const auto [destination, bounced] =
      calculate_ground_step(planet, order, ship.land_coords());

  const std::size_t next_idx = terraform->index() + 1;
  if (next_idx < ship.shipclass().size()) {
    terraform->set_index(next_idx);
    const bool is_exhausted = (next_idx + 1 >= ship.shipclass().size());
    if (is_exhausted && !ship.notified()) {
      ship.notified() = 1;
      const std::string teleg_buf =
          std::format("{0} is out of orders at {1}.", ship,
                      prin_ship_orbits(entity_manager, ship));
      push_telegram(entity_manager, ship.owner(), ship.governor(), teleg_buf);
    }
  } else if (bounced) {
    ship.shipclass()[terraform->index()] =
        reflect_polar_order(ship.shipclass()[terraform->index()]);
  }
  ship.set_land_coords(destination);
  return destination;
}

bool moveship_onplanet(Ship& ship, const Planet& planet,
                       EntityManager& entity_manager) {
  return advance_ground_vehicle(ship, planet, entity_manager).has_value();
}

namespace {

void maybe_increase_planet_toxicity(Planet& planet) {
  if (planet.toxic() < 100 && success(50)) {
    planet.toxic() += 1;
  }
}

}  // namespace

std::expected<bool, GroundActionError>
execute_terraforming(Ship& ship, Planet& planet, SectorMap& smap,
                     EntityManager& entity_manager) {
  if (!ship.on()) return std::unexpected(GroundActionError::NotSwitchedOn);
  if (!ship.is_landed()) return std::unexpected(GroundActionError::NotLanded);
  if (!ship.popn()) return std::unexpected(GroundActionError::NoCrew);
  if (ship.fuel() < static_cast<double>(FUEL_COST_TERRA)) {
    if (!ship.notified()) {
      ship.notified() = 1;
      msg_OOF(entity_manager, ship);
    }
    return std::unexpected(GroundActionError::InsufficientFuel);
  }

  if (!moveship_onplanet(ship, planet, entity_manager)) {
    return std::unexpected(GroundActionError::MovementFailed);
  }

  auto& s = smap.get(ship.land_coords());
  const auto& race = *entity_manager.peek_race(ship.owner());

  if (s.get_condition() == race.likesbest) {
    push_telegram(entity_manager, ship.owner(), ship.governor(),
                  std::format(" T{} is full of zealots!!!", ship.number()));
    return std::unexpected(GroundActionError::SectorAlreadyOptimal);
  }

  if (s.get_condition() == SectorType::SEC_GAS) {
    push_telegram(
        entity_manager, ship.owner(), ship.governor(),
        std::format(" T{} is trying to terraform gas.", ship.number()));
    return std::unexpected(GroundActionError::IncompatibleSector);
  }

  const int chance =
      ship.damage().complement() * ship.popn() / ship.max_crew_capacity();
  if (success(chance)) {
    /* only condition can be terraformed, type doesn't change */
    s.terraform(race.likesbest);
    ship.consume_fuel(FUEL_COST_TERRA);
    maybe_increase_planet_toxicity(planet);
    if ((ship.fuel() < static_cast<double>(FUEL_COST_TERRA)) &&
        (!ship.notified())) {
      ship.notified() = 1;
      msg_OOF(entity_manager, ship);
    }
    return true;
  }
  return false;
}

std::expected<int, GroundActionError>
execute_plowing(Ship& ship, Planet& planet, SectorMap& smap,
                EntityManager& entity_manager) {
  if (!ship.on()) return std::unexpected(GroundActionError::NotSwitchedOn);
  if (!ship.is_landed()) return std::unexpected(GroundActionError::NotLanded);
  if (!ship.popn()) return std::unexpected(GroundActionError::NoCrew);
  if (ship.fuel() < FUEL_COST_PLOW) {
    if (!ship.notified()) {
      ship.notified() = 1;
      msg_OOF(entity_manager, ship);
    }
    return std::unexpected(GroundActionError::InsufficientFuel);
  }

  if (!moveship_onplanet(ship, planet, entity_manager)) {
    return std::unexpected(GroundActionError::MovementFailed);
  }

  auto& s = smap.get(ship.land_coords());
  const auto& race = *entity_manager.peek_race(ship.owner());
  if (!race.tolerates_sector(s)) {
    return std::unexpected(GroundActionError::IncompatibleSector);
  }
  if (s.get_fert() >= 100) {
    push_telegram(entity_manager, ship.owner(), ship.governor(),
                  std::format(" K{} is full of zealots!!!", ship.number()));
    return std::unexpected(GroundActionError::SectorAlreadyOptimal);
  }

  const int adjust =
      round_rand(10.0 * ship.hull_efficiency() * ship.crew_ratio());
  s.set_fert(std::min(100, s.get_fert() + adjust));
  if (s.get_fert() >= 100) {
    push_telegram(entity_manager, ship.owner(), ship.governor(),
                  std::format(" K{} is full of zealots!!!", ship.number()));
  }
  ship.consume_fuel(FUEL_COST_PLOW);
  maybe_increase_planet_toxicity(planet);
  return adjust;
}

void process_plow_turn(EntityManager& entity_manager, Ship& ship,
                       Planet& planet, SectorMap& smap) {
  auto plow_res = execute_plowing(ship, planet, smap, entity_manager);
  if (!plow_res) {
    if (plow_res.error() == GroundActionError::NotLanded) {
      push_telegram(entity_manager, ship.owner(), ship.governor(),
                    std::format("K{} is not landed.", ship.number()));
    } else if (plow_res.error() == GroundActionError::NotSwitchedOn) {
      push_telegram(entity_manager, ship.owner(), ship.governor(),
                    std::format("K{} is not switched on.", ship.number()));
    } else if (plow_res.error() == GroundActionError::NoCrew) {
      push_telegram(
          entity_manager, ship.owner(), ship.governor(),
          std::format("K{} does not have workers aboard.", ship.number()));
    }
  }
}

std::expected<int, GroundActionError>
upgrade_sector_dome(EntityManager& entity_manager, Ship& ship,
                    SectorMap& smap) {
  if (!ship.on()) return std::unexpected(GroundActionError::NotSwitchedOn);
  if (!ship.is_landed()) return std::unexpected(GroundActionError::NotLanded);
  if (!ship.popn()) return std::unexpected(GroundActionError::NoCrew);
  if (ship.resource() < RES_COST_DOME) {
    return std::unexpected(GroundActionError::InsufficientResources);
  }

  auto& s = smap.get(ship.land_coords());
  if (s.get_eff() >= 100) {
    push_telegram(entity_manager, ship.owner(), ship.governor(),
                  std::format(" Y{} is full of zealots!!!", ship.number()));
    return std::unexpected(GroundActionError::SectorAlreadyOptimal);
  }
  const int adjust =
      round_rand(5.0 * ship.hull_efficiency() * ship.crew_ratio());
  s.improve_efficiency(adjust);
  ship.consume_resource(RES_COST_DOME);
  return adjust;
}

void process_dome_turn(EntityManager& entity_manager, Ship& ship,
                       SectorMap& smap) {
  auto dome_res = upgrade_sector_dome(entity_manager, ship, smap);
  if (!dome_res) {
    if (dome_res.error() == GroundActionError::InsufficientResources) {
      push_telegram(
          entity_manager, ship.owner(), ship.governor(),
          std::format("Y{} does not have enough resources.", ship.number()));
    } else if (dome_res.error() == GroundActionError::NotLanded) {
      push_telegram(entity_manager, ship.owner(), ship.governor(),
                    std::format("Y{} is not landed.", ship.number()));
    } else if (dome_res.error() == GroundActionError::NotSwitchedOn) {
      push_telegram(entity_manager, ship.owner(), ship.governor(),
                    std::format("Y{} is not switched on.", ship.number()));
    } else if (dome_res.error() == GroundActionError::NoCrew) {
      push_telegram(
          entity_manager, ship.owner(), ship.governor(),
          std::format("Y{} does not have workers aboard.", ship.number()));
    }
  }
}

std::expected<int, GroundActionError>
strip_mine_quarry(Ship& ship, Planet& planet, SectorMap& smap,
                  EntityManager& entity_manager, TurnStats& stats) {
  if (!ship.on()) return std::unexpected(GroundActionError::NotSwitchedOn);
  if (!ship.is_landed()) return std::unexpected(GroundActionError::NotLanded);
  if (!ship.popn()) return std::unexpected(GroundActionError::NoCrew);
  if (!ship.try_consume_fuel(FUEL_COST_QUARRY)) {
    if (!ship.notified()) {
      msg_OOF(entity_manager, ship);
      ship.notified() = 1;
    }
    ship.on() = 0;
    return std::unexpected(GroundActionError::InsufficientFuel);
  }

  auto& s = smap.get(ship.land_coords());
  /* nuke the sector */
  s.devastate();
  const auto& race = *entity_manager.peek_race(ship.owner());

  const int prod = round_rand(race.metabolism * ship.crew_ratio());
  stats.record_production(ship.owner(), {.resources = prod});
  const int tox = uniform_rand(0, uniform_rand(0, prod));
  planet.toxic() += tox;
  if (s.get_fert() >= prod) {
    s.set_fert(s.get_fert() - prod);
  } else {
    s.set_fert(0);
  }
  return prod;
}

void process_quarry_turn(EntityManager& entity_manager, Ship& ship,
                         Planet& planet, SectorMap& smap, TurnStats& stats) {
  auto quarry_res =
      strip_mine_quarry(ship, planet, smap, entity_manager, stats);
  if (!quarry_res) {
    std::string buf;
    if (quarry_res.error() == GroundActionError::NotSwitchedOn) {
      buf = std::format("q{} is not switched on.", ship.number());
    } else if (quarry_res.error() == GroundActionError::NotLanded) {
      buf = std::format("q{} is not landed.", ship.number());
    } else if (quarry_res.error() == GroundActionError::NoCrew) {
      buf = std::format("q{} does not have workers aboard.", ship.number());
    }
    if (!buf.empty()) {
      push_telegram(entity_manager, ship.owner(), ship.governor(), buf);
    }
  }
}

void process_weapon_plant_turn(EntityManager& entity_manager, Ship& ship,
                               TurnStats& stats) {
  if (!ship.is_landed()) {
    push_telegram(entity_manager, ship.owner(), ship.governor(),
                  std::format("W{} is not landed.", ship.number()));
    return;
  }
  if (ship.resource() < RES_COST_WPLANT) {
    push_telegram(
        entity_manager, ship.owner(), ship.governor(),
        std::format("W{} does not have enough resources.", ship.number()));
    return;
  }
  if (ship.fuel() < FUEL_COST_WPLANT) {
    push_telegram(entity_manager, ship.owner(), ship.governor(),
                  std::format("W{} does not have enough fuel.", ship.number()));
    return;
  }

  stats.record_production(ship.owner(),
                          {.destruct = do_weapon_plant(ship, entity_manager)});
}

bool execute_berserker_bombardment(EntityManager& entity_manager, Ship& ship,
                                   Planet& planet) {
  if (!is_targeting_orbited_planet(ship) || ship.is_landed()) {
    return false;
  }

  const auto& race = *entity_manager.peek_race(ship.owner());

  int destroyed = berserker_bombard(entity_manager, ship, planet, race);
  if (destroyed == 0) {
    const auto& dest_star = *entity_manager.peek_star(ship.storbits());
    ship.set_planet_destination(ship.storbits(),
                                dest_star.get_random_planet_index());
    return false;
  }

  if (const auto* mind_ship = ship.as<AutonomousShip>()) {
    if (const auto who = mind_ship->who_killed()) {
      entity_manager.mutate_universe(
          [&](Universe& u) { u.decrement_vn_hits(*who); });
    }
  }
  return true;
}

bool check_mutual_alliances(EntityManager& entity_manager,
                            std::span<const player_t> players) {
  if (players.size() <= 1) {
    return true;
  }

  return std::ranges::all_of(players, [&](player_t p) {
    const auto& race = *entity_manager.peek_race(p);
    return std::ranges::all_of(players, [&](player_t peer) {
      return peer == p || race.is_allied_with(peer);
    });
  });
}

std::optional<RecoveryReport>
recover_conquered_stockpiles(EntityManager& entity_manager, const Star& star,
                             Planet& planet) {
  std::vector<player_t> owners;
  std::vector<player_t> defeated;
  Stockpile total_stolen;

  for (const Race& race : RaceList::readonly(entity_manager)) {
    const auto cinfo = planet.find_colony(race.Playernum);
    if (!cinfo) continue;
    if (cinfo->has_sectors()) {
      owners.push_back(race.Playernum);
    } else if (!race.God) { /* Can't steal from God */
      defeated.push_back(race.Playernum);
      total_stolen += cinfo->stockpile();
    }
  }

  if (!check_mutual_alliances(entity_manager, owners)) {
    return std::nullopt;
  }

  auto distribution = calculate_plunder_distribution(total_stolen, owners);
  if (!distribution.has_value()) {
    return std::nullopt;
  }

  // 1. Deposit plunder into conqueror colonies
  for (const auto& item : distribution->shares) {
    planet.ensure_colony(item.player).deposit_stockpile(item.share);
  }

  // 2. Drain stockpiles from defeated non-god races
  for (const player_t victim : defeated) {
    planet.ensure_colony(victim).drain_stockpile();
  }

  const planetnum_t planetnum = planet.planet_order();
  return RecoveryReport{
      .star_id = star.star_id(),
      .star_name = star.get_name(),
      .planet_name = star.get_planet_name(planetnum),
      .planet_num = planetnum,
      .recipients = std::move(owners),
      .allocated_shares = std::move(distribution->shares),
      .total_stolen = total_stolen,
  };
}

std::string format_recovery_report(const RecoveryReport& report,
                                   EntityManager& entity_manager) {
  if (report.empty()) {
    return {};
  }

  std::vector<GB::presentation::RecoveryShareRow> shares;
  shares.reserve(report.allocated_shares.size());
  for (const auto& item : report.allocated_shares) {
    const auto& race = *entity_manager.peek_race(item.player);
    shares.push_back(GB::presentation::RecoveryShareRow{
        .player = item.player,
        .race_name = race.name,
        .share = item.share,
    });
  }

  return GB::presentation::render_recovery_report(
      GB::presentation::RecoveryReportViewModel{
          .star_id = report.star_id,
          .star_name = report.star_name,
          .planet_name = report.planet_name,
          .planet_num = report.planet_num,
          .shares = std::move(shares),
          .total_stolen = report.total_stolen,
      });
}

void dispatch_recovery_telegrams(EntityManager& entity_manager,
                                 const Star& star,
                                 const RecoveryReport& report) {
  const auto msg = format_recovery_report(report, entity_manager);
  if (msg.empty()) {
    return;
  }

  for (const player_t recipient : report.recipients) {
    const governor_t gov = star.governor(recipient);
    push_telegram(entity_manager, recipient, gov, msg);
  }
}

void do_recover(EntityManager& entity_manager, const Star& star,
                Planet& planet) {
  const auto report =
      recover_conquered_stockpiles(entity_manager, star, planet);
  if (report.has_value()) {
    dispatch_recovery_telegrams(entity_manager, star, *report);
  }
}

void process_planetary_ships(EntityManager& entity_manager, Planet& planet,
                             SectorMap& smap, TurnStats& stats) {
  for (auto ship_handle : ShipList::on_planet(entity_manager, planet.star_id(),
                                              planet.planet_order())) {
    auto& ship = *ship_handle;
    if (!ship.rad()) {
      /* planet level functions - do these here because they use the sector map
              or affect planet production */
      switch (ship.type()) {
        case ShipType::OTYPE_VN:
          planet_doVN(ship, planet, smap, entity_manager, stats);
          break;
        case ShipType::OTYPE_BERS:
          if (ship.is_landed() || !ship.destruct() || !ship.bombard())
            planet_doVN(ship, planet, smap, entity_manager, stats);
          else
            execute_berserker_bombardment(entity_manager, ship, planet);
          break;
        case ShipType::OTYPE_TERRA:
          execute_terraforming(ship, planet, smap, entity_manager);
          break;
        case ShipType::OTYPE_PLOW:
          process_plow_turn(entity_manager, ship, planet, smap);
          break;
        case ShipType::OTYPE_DOME:
          process_dome_turn(entity_manager, ship, smap);
          break;
        case ShipType::OTYPE_WPLANT:
          process_weapon_plant_turn(entity_manager, ship, stats);
          break;
        case ShipType::OTYPE_QUARRY:
          process_quarry_turn(entity_manager, ship, planet, smap, stats);
          break;
        default:
          break;
      }
      /* add fuel for ships orbiting a gas giant */
      ship.refuel_from_gas_giant(planet);
    }
  }
}

namespace {

void notify_atmosphere_dissipated(EntityManager& entity_manager,
                                  const Star& star, const Planet& planet,
                                  AtmosphericEffectKind kind, int count) {
  if (count <= 0) return;
  const std::string planet_path = std::format(
      "/{}/{}", star.get_name(), star.get_planet_name(planet.planet_order()));
  const std::string telegram =
      GB::presentation::render_atmosphere_device_dissipated(
          planet_path, kind == AtmosphericEffectKind::Greenhouse);
  for (int i = 0; i < count; ++i) {
    for (const Race& race : RaceList::readonly(entity_manager)) {
      if (planet.colony(race.Playernum).has_sectors()) {
        push_telegram(entity_manager, race.Playernum,
                      star.governor(race.Playernum), telegram);
      }
    }
  }
}

}  // namespace

void process_planet_climate(EntityManager& entity_manager, Planet& planet,
                            const Star& star, TurnStats& stats) {
  const starnum_t starnum = star.star_id();
  const planetnum_t planetnum = planet.planet_order();
  const AtmosphericTickResult atm = planet.tick_atmospheric_effects();
  if (atm.temp_modifier != 0) {
    stats.add_temp(starnum, planetnum, atm.temp_modifier);
  }
  notify_atmosphere_dissipated(entity_manager, star, planet,
                               AtmosphericEffectKind::Dust,
                               atm.dust_dissipated);
  notify_atmosphere_dissipated(entity_manager, star, planet,
                               AtmosphericEffectKind::Greenhouse,
                               atm.greenhouse_dissipated);
  planet.update_climate(stats.temp_add(starnum, planetnum));
}

std::optional<shipnum_t>
build_automated_waste_can(EntityManager& entity_manager, const Star& star,
                          Planet& planet, SectorMap& smap, const Race& race) {
  const auto& col_peek = planet.colony(race.Playernum);
  const resource_t build_cost = Shipcost(ShipType::OTYPE_TOXWC, race);
  const auto thresh = col_peek.tox_thresh();
  if (!thresh.has_value() || planet.toxic() < *thresh ||
      col_peek.commodity(CommodType::RESOURCE) < build_cost) {
    return std::nullopt;
  }

  std::ignore = planet.ensure_colony(race.Playernum)
                    .try_withdraw(CommodType::RESOURCE, build_cost);
  const int t = std::min(TOXMAX, static_cast<int>(planet.toxic()));
  planet.toxic() -= t;

  const starnum_t starnum = star.star_id();
  const planetnum_t planetnum = planet.planet_order();
  const player_t player = race.Playernum;

  const auto coords = planet.absolute_coordinates(star);
  auto ship_handle = entity_manager.create_ship(ShipType::OTYPE_TOXWC, player);
  Ship& ship = *ship_handle;
  ship.governor() = star.governor(player);
  ship.tech() = race.tech;
  ship.shipclass() = "Standard";
  ship.set_coordinates(coords);
  ship.build_cost() = build_cost;
  if (auto* waste = ship.as<ToxicWasteShip>()) {
    waste->set_toxic_level(t);
  }
  ship.land_on_planet(starnum, planetnum, smap.get_random().coords());
  ship.name() = std::format("Scum{:04d}", ship.number());
  return ship.number();
}

double est_production(const Sector& s, EntityManager& entity_manager) {
  const auto& race = *entity_manager.peek_race(s.get_owner());
  const double eff = static_cast<double>(s.get_eff());
  return race.metabolism * eff * eff / 200.0;
}

std::optional<IslandDiscovery>
process_island_exploration(EntityManager& entity_manager, const Star& star,
                           Planet& planet, SectorMap& smap, TurnStats& stats) {
  if (planet.expltimer() >= 1) {
    planet.expltimer() -= 1;
  }
  if (star.nova_stage() || planet.expltimer() > 0) {
    return std::nullopt;
  }

  planet.expltimer() = 5;
  PlanetExplorationContext exploration{planet};
  bool allexp = false;
  int timer = 20;
  std::optional<IslandDiscovery> discovery;

  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t p = race.Playernum;
    if (stats.Claims || allexp) {
      break;
    }
    if (planet.sectors_owned_by(p) == 0) {
      continue;
    }

    while (!stats.Claims && !allexp && timer > 0) {
      timer -= 1;
      bool all_sectors_explored_for_player = true;
      for (Sector& s : smap.shuffle()) {
        all_sectors_explored_for_player &=
            exploration.is_explored(s.coords(), p);
        if (exploration.is_explored(s.coords(), p) && bool_rand() &&
            s.is_colonizable_by(race)) {
          stats.Claims = true;
          s.colonize(p, race.number_sexes);
          stats.tot_captured = 1;
          discovery = IslandDiscovery{.coords = s.coords(), .player = p};
          break;
        }
        exploration.explore_sector(planet, s, p);
      }
      allexp = all_sectors_explored_for_player;
    }
  }

  if (allexp) {
    planet.expltimer() = 5;
  }

  return discovery;
}

void divert_slave_tribute(EntityManager& entity_manager, Planet& planet,
                          TurnStats& stats, player_t master) {
  Stockpile tribute{};
  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t p = race.Playernum;
    if (planet.sectors_owned_by(p) > 0) {
      tribute += stats.extract_slave_tribute(p);
    }
  }
  if (!tribute.empty()) {
    planet.ensure_colony(master).deposit_production(tribute);
  }
}

void notify_slave_revolt(EntityManager& entity_manager, const Star& star,
                         const Planet& planet, player_t former_master) {
  const std::string message = GB::presentation::render_slave_revolt_bulletin(
      GB::presentation::SlaveRevoltBulletinViewModel{
          .star_name = star.get_name(),
          .planet_name = star.get_planet_name(planet.planet_order()),
          .former_master = former_master,
      });

  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t r_id = race.Playernum;
    if (planet.colony(r_id).has_sectors()) {
      push_telegram(entity_manager, r_id, star.governor(r_id), message);
    }
  }
}

EnslavementResult execute_slave_revolt(EntityManager& entity_manager,
                                       const Star& star, Planet& planet,
                                       SectorMap& smap, bool intimidated) {
  const player_t former_master = planet.slaved_to().value_or(0);
  int collateral_devastated = 0;
  const int revolt_sectors = planet.calculate_revolt_devastation_count();
  for (int i = 0; i < revolt_sectors; ++i) {
    auto& p = smap.get_random();
    if (p.get_popn() + p.get_troops() > 0) {
      p.devastate();
      collateral_devastated++;
    }
  }

  int master_devastated = 0;
  for (Sector& p : smap) {
    if (!p.is_owned_by(former_master)) {
      continue;
    }
    if (!intimidated || bool_rand()) {
      p.devastate();
      master_devastated++;
    }
  }

  notify_slave_revolt(entity_manager, star, planet, former_master);
  planet.free_slaves();
  planet.sync_demographics(smap);

  return EnslavementResult{
      .outcome = EnslavementOutcome::SlaveRevolt,
      .master = former_master,
      .collateral_devastated_count = collateral_devastated,
      .master_devastated_count = master_devastated,
  };
}

EnslavementResult process_enslavement_and_revolts(EntityManager& entity_manager,
                                                  const Star& star,
                                                  Planet& planet,
                                                  SectorMap& smap,
                                                  TurnStats& stats) {
  if (!planet.is_enslaved()) {
    return EnslavementResult{.outcome = EnslavementOutcome::None};
  }

  const player_t master = *planet.slaved_to();
  const bool intimidated =
      stats.is_intimidated(star.star_id(), planet.planet_order());
  if (!planet.is_slave_revolt_triggered() || (intimidated && bool_rand())) {
    divert_slave_tribute(entity_manager, planet, stats, master);
    return EnslavementResult{
        .outcome = EnslavementOutcome::ProductionDiverted,
        .master = master,
    };
  }

  return execute_slave_revolt(entity_manager, star, planet, smap, intimidated);
}

void recalculate_census(EntityManager& entity_manager, const Star& star,
                        Planet& planet, const SectorMap& smap,
                        TurnStats& stats) {
  planet.sync_demographics(smap);
  planet.maxpopn() = 0;
  planet.total_resources() = 0;

  const auto toxic = planet.toxic();
  const auto star_id = star.star_id();

  for (const Sector& s : smap) {
    planet.total_resources() += s.get_resource();
    if (!s.is_owned()) {
      continue;
    }

    const player_t owner = s.get_owner();
    const auto& owner_race = *entity_manager.peek_race(owner);
    planet.maxpopn() += maxsupport(owner_race, s, stats.compat(owner), toxic);

    auto& power = stats.mutable_power_stats(owner);
    power.troops += s.get_troops();
    power.popn += s.get_popn();
    stats.add_star_popn(star_id, owner, s.get_popn());
  }
}

void process_planet_economy(EntityManager& entity_manager, const Star& star,
                            Planet& planet, SectorMap& smap, TurnStats& stats) {
  for (auto race_handle : RaceList(entity_manager)) {
    auto& race = *race_handle;
    const player_t player = race.Playernum;
    if (planet.sectors_owned_by(race) == 0) {
      continue;
    }
    auto& info = planet.ensure_colony(race);

    info.deposit_production(stats.production(player));

    auto& gov = race.governor(star.governor(player));

    // Tax the population - set new tax rate when done
    info.collect_tax(gov, race);

    // Tech investments
    info.invest_tech(gov, race);

    // Build automated waste canisters if ordered
    build_automated_waste_can(entity_manager, star, planet, smap, race);
  }

  planet.update_toxicity();

  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t p = race.Playernum;
    const std::uint32_t mob = stats.mob_points(p);
    if (!planet.has_colony(p) && mob == 0) {
      continue;
    }
    auto& col = planet.ensure_colony(p);
    const Stockpile stock = col.stockpile();
    auto& pwr = stats.mutable_power_stats(p);
    pwr.resource += stock.resources;
    pwr.destruct += stock.destruct;
    pwr.fuel += stock.fuel;
    if (col.has_sectors()) {
      ++pwr.planets_owned;
    }
    col.update_combat_readiness(mob);
  }
}

void reset_planet_turn_state(EntityManager& entity_manager, Planet& planet,
                             TurnStats& stats) {
  stats.reset_planet_accumulators();
  planet.reset_turn_state();

  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t p = race.Playernum;
    stats.set_compat(p, planet.compatibility(race));
  }
}

void process_planet_production(EntityManager& entity_manager, const Star& star,
                               Planet& planet, SectorMap& smap,
                               TurnStats& stats) {
  if (star.nova_stage()) {
    smap.process_supernova_devastation(star);
    return;
  }

  for (Sector& p : smap.shuffle_if(&Sector::is_occupied)) {
    produce(entity_manager, star, planet, p, stats);
    if (p.is_owned()) {
      planet.ensure_colony(p.get_owner())
          .add_estimated_capacity(est_production(p, entity_manager));
    }
    spread(entity_manager, planet, p, smap, stats);
    p.clear_owner_if_empty();
  }
}

namespace {

[[nodiscard]] constexpr bool has_surface_water(PlanetType type) noexcept {
  return type == PlanetType::EARTH || type == PlanetType::WATER ||
         type == PlanetType::FOREST;
}

}  // namespace

void send_planet_turn_telegrams(EntityManager& entity_manager, const Star& star,
                                Planet& planet,
                                const std::optional<Coordinates>& envir_damage,
                                const TurnStats& stats) {
  const planetnum_t planetnum = planet.planet_order();
  const starnum_t starnum = star.star_id();

  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t p = race.Playernum;
    const auto& prod = stats.production(p);
    if (!planet.has_colony(p) && prod.empty()) {
      continue;
    }
    auto& col = planet.ensure_colony(race);
    col.record_turn_commodities(prod);
    if (col.consume_autoreport()) {
      const std::string telegram_msg =
          GB::presentation::render_planet_turn_autoreport(
              GB::presentation::PlanetTurnAutoreportViewModel{
                  .star_name = star.get_name(),
                  .planet_name = star.get_planet_name(planetnum),
                  .temp_changed = stats.temp_add(starnum, planetnum) != 0,
                  .rest_temp = planet.rtemp(),
                  .current_temp = planet.temp(),
                  .production = prod,
                  .sectors_captured = stats.tot_captured,
                  .nova_stage = star.nova_stage(),
                  .envir_damage = envir_damage,
                  .slaved_to = planet.slaved_to(),
              });
      push_telegram(entity_manager, p, star.governor(p), telegram_msg);
    }
  }

  // Find out who is on this planet, for nova notification
  if (star.nova_stage() == 1) {
    const std::string bulletin = GB::presentation::render_planet_nova_bulletin(
        GB::presentation::PlanetNovaBulletinViewModel{
            .star_name = star.get_name(),
            .planet_name = star.get_planet_name(planetnum),
            .seas_boiling = has_surface_water(planet.type()),
        });
    for (const Race& race : RaceList::readonly(entity_manager)) {
      const player_t p = race.Playernum;
      if (planet.sectors_owned_by(p)) {
        push_telegram(entity_manager, p, star.governor(p), bulletin);
      }
    }
  }
}

void doplanet(EntityManager& entity_manager, const Star& star, Planet& planet,
              TurnStats& stats) {
  reset_planet_turn_state(entity_manager, planet, stats);

  entity_manager.mutate_sectormap(
      star.star_id(), planet.planet_order(), [&](SectorMap& smap) {
        process_planetary_ships(entity_manager, planet, smap, stats);
        process_planet_climate(entity_manager, planet, star, stats);

        process_planet_production(entity_manager, star, planet, smap, stats);

        planet.sync_demographics(smap);

        process_island_exploration(entity_manager, star, planet, smap, stats);

        const auto envir_damage =
            planet.process_toxic_environmental_damage(smap);

        send_planet_turn_telegrams(entity_manager, star, planet, envir_damage,
                                   stats);

        do_recover(entity_manager, star, planet);

        recalculate_census(entity_manager, star, planet, smap, stats);

        process_enslavement_and_revolts(entity_manager, star, planet, smap,
                                        stats);

        process_planet_economy(entity_manager, star, planet, smap, stats);
      });
}

/**
 * @brief Updates the orbital position of a planet and its orbiting ships.
 *
 * This function calculates the new orbital position of a planet based on
 * Kepler's Third Law for circular orbits ($T^2 \propto r^3$).
 *
 * The orbit is counter-clockwise. While subtracting from the angular phase
 * usually results in clockwise rotation in standard Cartesian systems, Galactic
 * Bloodshed uses a left-handed coordinate system where Y increases downwards.
 * In this system, decreasing the angle results in counter-clockwise motion.
 *
 * It also moves all ships currently in orbit around the planet by the same
 * displacement.
 *
 * @param entity_manager The entity manager for accessing ship data.
 * @param star The star that the planet orbits.
 * @param planet The planet object to be moved.
 */
void moveplanet(EntityManager& entity_manager, const Star& star,
                Planet& planet) {
  const auto sys_coords = planet.system_coordinates();
  const double dist = sys_coords.distance_to({0.0, 0.0});
  if (dist <= 0.0 || star.gravity() <= 0.0) {
    throw std::domain_error(
        "Invalid orbital radius or stellar gravity in moveplanet");
  }
  const double phase = std::atan2(sys_coords.y, sys_coords.x);
  const double period =
      dist * std::sqrt((dist / (SYSTEMGRAVCONST * star.gravity())));

  const SystemCoordinates new_coords{
      dist * std::cos((-1. / period) + phase),
      dist * std::sin((-1. / period) + phase),
  };
  const SystemCoordinates delta = new_coords - sys_coords;

  /* adjust ships in orbit around the planet */
  for (auto ship_handle : ShipList::on_planet(entity_manager, planet.star_id(),
                                              planet.planet_order())) {
    ship_handle->set_coordinates(ship_handle->coordinates() + delta);
    entity_manager.sync_carrier_descendants(*ship_handle);
  }

  planet.set_system_coordinates(new_coords);
}
