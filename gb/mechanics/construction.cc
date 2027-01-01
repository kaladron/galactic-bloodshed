// SPDX-License-Identifier: Apache-2.0

/// \file construction.cc
/// \brief Ship construction validation, factory spawning, and shipping cost
/// mechanics implementation.

module;

import std;

module gb.mechanics;

/**
 * @brief Determines if a ship can be built on a specific sector of a planet.
 *
 * This function checks various conditions to determine whether a ship of the
 * specified type can be built on the given sector of a planet. If the sector
 * is not suitable for building, it returns an error message explaining the
 * reason. Otherwise, it returns success.
 *
 * @param what The type of ship to be built, represented as an integer.
 * @param race The race attempting to build the ship.
 * @param planet The planet on which the sector is located.
 * @param sector The sector where the ship is to be built.
 * @param c The x and y coordinates of the sector.
 * @return std::expected<void, std::string> Success or an error message string.
 */
std::expected<void, std::string>
validate_sector_build_site(EntityManager& entity_manager, const ShipType what,
                           const Race& race, const Planet& planet,
                           const Sector& sector, const Coordinates& c) {
  if (!sector.get_popn()) {
    return std::unexpected("You have no more civs in the sector!\n");
  }
  if (sector.is_wasted()) {
    return std::unexpected("You can't build on wasted sectors.\n");
  }
  if (sector.get_owner() != race.player_id()) {
    return std::unexpected("You don't own that sector.\n");
  }
  if (what == ShipType::OTYPE_QUARRY) {
    for (const Ship& s :
         ShipList::readonly_on_planet(entity_manager, planet.id())) {
      if (s.type() == ShipType::OTYPE_QUARRY && s.land_coords() == c) {
        return std::unexpected("There already is a quarry here.\n");
      }
    }
  }
  return {};
}

std::expected<void, std::string>
can_build_on_sector(EntityManager& entity_manager, const ShipType what,
                    const Race& race, const Planet& planet,
                    const Sector& sector, const Coordinates& c) {
  if (const auto site_ok = validate_sector_build_site(entity_manager, what,
                                                      race, planet, sector, c);
      !site_ok) {
    return site_ok;
  }
  if (!ship_template(what).can_build_on_planet()) {
    return std::unexpected(std::format(
        "This ship type cannot be built on a planet.\nUse 'build ? {}' to find "
        "out where it can be built.\n",
        ship_template(what).letter));
  }
  return {};
}

std::expected<void, PlanetBuildError>
can_build_at_planet(const player_t playernum, const governor_t governor,
                    const Star& star, const Planet& planet) {
  if (const auto enslaver = planet.slaved_to();
      enslaver && *enslaver != playernum) {
    return std::unexpected(PlanetBuildError{
        .reason = PlanetBuildErrorReason::EnslavedByForeignPlayer,
        .enslaving_player = *enslaver,
    });
  }
  if (!star.control(playernum, governor)) {
    return std::unexpected(PlanetBuildError{
        .reason = PlanetBuildErrorReason::NotAuthorizedInSystem,
    });
  }
  return {};
}

std::optional<ShipType> get_build_type(const char shipc) {
  for (const auto& tmpl : ship_templates) {
    if (tmpl.letter == shipc) return tmpl.type;
  }
  return std::nullopt;
}

std::expected<void, std::string> can_build_this(const ShipType what,
                                                const Race& race) {
  if (what == ShipType::STYPE_POD && !race.pods()) {
    return std::unexpected("Only Metamorphic races can build Spore Pods.\n");
  }
  const auto& tmpl = ship_template(what);
  if (!tmpl.is_programmed) {
    return std::unexpected("This ship type has not been programmed.\n");
  }
  if (!tmpl.is_player_buildable) {
    return std::unexpected("This ship type cannot be built by players.\n");
  }
  if (what == ShipType::OTYPE_VN && !race.discoveries().vn) {
    return std::unexpected("You have not discovered VN technology.\n");
  }
  if (what == ShipType::OTYPE_TRANSDEV && !race.discoveries().avpm) {
    return std::unexpected("You have not discovered AVPM technology.\n");
  }
  if (tmpl.base_tech > race.tech()) {
    std::string error = std::format(
        "You are not advanced enough to build this ship.\n{:.1f} engineering "
        "technology needed. You have {:.1f}.\n",
        tmpl.base_tech, race.tech());
    return std::unexpected(error);
  }
  return {};
}

std::expected<void, std::string> can_build_on_ship(ShipType what,
                                                   const Ship& builder) {
  if (!ship_template(what).can_be_built_by(builder.get_template())) {
    std::string error = std::format(
        "This ship type cannot be built by a {}.\nUse 'build ? {}' to find out "
        "where it can be built.\n",
        builder.get_template().name, ship_template(what).letter);
    return std::unexpected(error);
  }
  return {};
}

std::expected<ShipBuildLocation, ShipBuildError>
build_at_ship(const player_t playernum, const governor_t governor,
              const bool god, const Ship& builder, EntityManager* em) {
  if (const auto cmd_ok =
          validate_commandable(builder, playernum, governor, god);
      !cmd_ok) {
    switch (cmd_ok.error()) {
      case CommandableError::ShipDead:
        return std::unexpected(ShipBuildError::ShipDead);
      case CommandableError::ShipIrradiated:
        return std::unexpected(ShipBuildError::ShipIrradiated);
      case CommandableError::NotOwner:
        return std::unexpected(ShipBuildError::NotOwner);
      case CommandableError::NotAuthorizedGovernor:
        return std::unexpected(ShipBuildError::NotAuthorizedGovernor);
    }
  }
  if (!builder.can_construct_ships()) {
    return std::unexpected(ShipBuildError::CannotConstructShips);
  }
  if (!builder.popn()) {
    return std::unexpected(ShipBuildError::NoCrew);
  }
  const bool blocked_by_dock =
      std::visit(overloaded{
                     [](const Moored&) { return true; },
                     [&](const Berthed&) {
                       return builder.type() != ShipType::OTYPE_FACTORY;
                     },
                     [](const Spaceborne&) { return false; },
                     [](const Landed&) { return false; },
                 },
                 builder.location());
  if (blocked_by_dock) {
    return std::unexpected(ShipBuildError::ShipDocked);
  }
  if (builder.damage() > 0) {
    return std::unexpected(ShipBuildError::ShipDamaged);
  }
  if (builder.type() == ShipType::OTYPE_FACTORY) {
    if (!builder.on()) {
      return std::unexpected(ShipBuildError::FactoryNotOnline);
    }
    if (const auto* berthed = std::get_if<Berthed>(&builder.location());
        berthed != nullptr && em) {
      const auto& carrier = *em->peek_ship(berthed->carrier);
      if (carrier.type() == ShipType::STYPE_HABITAT) {
        const auto orbit = em->effective_ship_orbit(carrier);
        const auto planet = enclosing_planet(orbit);
        return ShipBuildLocation{
            .level = ScopeLevel::LEVEL_SHIP,
            .snum = enclosing_star(orbit).value_or(starnum_t{0}),
            .pnum = planet ? planet->planet() : planetnum_t{0},
        };
      }
    }
    if (!std::holds_alternative<Landed>(builder.location())) {
      return std::unexpected(ShipBuildError::FactoryNotLanded);
    }
  }
  const auto frame = unberthed_frame(builder.location());
  const auto planet = frame ? enclosing_planet(*frame) : std::nullopt;
  return ShipBuildLocation{
      .level = frame ? frame_scope(*frame) : ScopeLevel::LEVEL_SHIP,
      .snum = (frame ? enclosing_star(*frame) : std::nullopt)
                  .value_or(starnum_t{0}),
      .pnum = planet ? planet->planet() : planetnum_t{0},
  };
}

std::pair<population_t, fuel_t> autoload_at_planet(player_t Playernum,
                                                   const Ship& s,
                                                   Planet& planet,
                                                   Sector& sector) {
  const population_t crew = std::min(s.max_crew_capacity(), sector.get_popn());
  planet.adjust_sector_population(sector, Playernum, -crew, 0);
  const auto fuel =
      static_cast<fuel_t>(planet.ensure_colony(Playernum).withdraw_up_to(
          CommodType::FUEL, static_cast<resource_t>(s.max_fuel_capacity())));
  return {crew, fuel};
}

std::pair<population_t, fuel_t> autoload_at_ship(const Ship& s, Ship& b,
                                                 double race_mass) {
  const population_t crew = std::min(s.max_crew_capacity(), b.popn());
  const fuel_t fuel = std::min(s.max_fuel_capacity(), b.fuel());
  b.remove_popn(crew, race_mass);
  b.consume_fuel(fuel);
  return {crew, fuel};
}

InitializedShipReport initialize_new_ship(const Race& race,
                                          const governor_t governor,
                                          Ship& newship, const fuel_t load_fuel,
                                          const population_t load_crew) {
  newship.initialize_constructed_state(race, governor, load_fuel, load_crew);
  return InitializedShipReport{
      .ship_type = newship.type(),
      .tele_range = newship.tele_range(),
      .damage = newship.damage(),
      .can_repair = newship.can_repair(),
      .has_crew_capacity = newship.max_crew_capacity() > 0,
      .loaded_crew = load_crew,
      .loaded_fuel = load_fuel,
  };
}

CreatedShipSummary create_ship_by_planet(EntityManager& entity_manager,
                                         player_t Playernum,
                                         governor_t Governor, const Race& race,
                                         Ship& newship, Planet& planet,
                                         Coordinates land_coords) {
  newship.set_tech(race.tech());
  const auto& star = *entity_manager.peek_star(planet.star_id());
  newship.set_coordinates(planet.absolute_coordinates(star));
  if (newship.shipclass().empty()) {
    newship.set_shipclass(((newship.type() == ShipType::OTYPE_TERRA) ||
                           (newship.type() == ShipType::OTYPE_PLOW))
                              ? "5"
                              : "Standard");
  }
  newship.place_on_planet(planet.id(), land_coords);
  std::ignore = planet.ensure_colony(Playernum).try_withdraw(
      CommodType::RESOURCE, newship.build_cost());

  newship.set_number(entity_manager.next_available_ship_number());
  newship.set_commander(Recipient{Playernum, Governor});

  std::optional<Percentage> prev_tox{std::nullopt};
  std::optional<Percentage> new_tox{std::nullopt};
  if (auto* waste_ship = newship.as<ToxicWasteShip>()) {
    prev_tox = planet.toxic();
    waste_ship->set_toxic_level(planet.extract_toxic_waste().value());
    new_tox = planet.toxic();
  }

  return CreatedShipSummary{
      .ship_display = std::format("{}", newship),
      .build_cost = newship.build_cost(),
      .tech = newship.tech(),
      .landed_sector = newship.land_coords(),
      .previous_toxicity = prev_tox,
      .updated_toxicity = new_tox,
  };
}

CreatedShipSummary create_ship_by_ship(EntityManager& entity_manager,
                                       player_t Playernum, governor_t Governor,
                                       const Race& race, bool outside,
                                       Ship& newship, Ship& builder) {
  newship.set_number(entity_manager.next_available_ship_number());
  newship.set_commander(Recipient{Playernum, Governor});
  if (outside) {
    newship.undock_into_frame(entity_manager.effective_ship_orbit(builder));
  } else {
    newship.dock_into_carrier(builder);
    newship.sync_carrier_position(builder.coordinates(), builder.land_coords());
  }
  newship.set_tech(race.tech());
  newship.set_coordinates(builder.coordinates());
  newship.set_land_coords(builder.land_coords());
  if (newship.shipclass().empty()) {
    newship.set_shipclass(((newship.type() == ShipType::OTYPE_TERRA) ||
                           (newship.type() == ShipType::OTYPE_PLOW))
                              ? "5"
                              : "Standard");
  }
  builder.consume_resource(newship.build_cost());

  return CreatedShipSummary{
      .ship_display = std::format("{}", newship),
      .build_cost = newship.build_cost(),
      .tech = newship.tech(),
      .landed_sector = std::nullopt,
      .previous_toxicity = std::nullopt,
      .updated_toxicity = std::nullopt,
  };
}

std::unique_ptr<Ship> getship(ShipType i, const Race& r) {
  auto ship = ShipFactory::create_from_template(
      i, Recipient{r.player_id(), Race::leader_id});
  ship->recalculate_hull_stats();
  return ship;
}

std::unique_ptr<Ship> getfactship(const FactoryShip& b) {
  return b.instantiate_blueprint();
}

resource_t Shipcost(ShipType i, const Race& r) {
  auto s = getship(i, r);
  return cost(*s);
}

std::tuple<money_t, double> shipping_cost(EntityManager& em, const starnum_t to,
                                          const starnum_t from,
                                          const money_t value) {
  const auto* star_to = em.peek_star(to);
  const auto* star_from = em.peek_star(from);

  const double dist =
      star_to->coordinates().distance_to(star_from->coordinates());
  if (value <= 0 || dist <= 0.0) {
    return {0, dist};
  }

  const double quantized_dist = std::floor(dist / 10000.0) * 10000.0;
  const double factor = -std::expm1(-quantized_dist / MERCHANT_LENGTH);
  const auto fcost =
      saturate_round<money_t>(factor * static_cast<double>(value));
  return {fcost, dist};
}

std::optional<PlanetId> resolve_ship_planet_orbit(EntityManager& em,
                                                  const Ship& ship) {
  return enclosing_planet(em.effective_ship_orbit(ship));
}

std::expected<ScrapShipResult, ScrapError> scrap_single_ship(EntityManager& em,
                                                             Ship& s,
                                                             const Race& race,
                                                             const bool god) {
  if (s.max_crew_capacity() > 0 && s.popn() == 0) {
    return std::unexpected(ScrapError::NoCrew);
  }

  if (const auto* moored = std::get_if<Moored>(&s.location())) {
    const Ship& s2 = *em.peek_ship(moored->partner);
    const auto* s2_moored = std::get_if<Moored>(&s2.location());
    if (s2_moored == nullptr || s2_moored->partner != s.number()) {
      return std::unexpected(ScrapError::OtherShipNotDocked);
    }
  }

  const auto orbit = em.effective_ship_orbit(s);
  if (const auto ap_ok =
          try_deduct_ap(em, race.player_id(), god, enclosing_star(orbit), 1);
      !ap_ok) {
    return std::unexpected(ap_ok.error().pool == APPool::Universe
                               ? ScrapError::InsufficientUniverseAp
                               : ScrapError::InsufficientStarAp);
  }

  const auto reclaim_host_id = s.docked_host_id();
  ScrapShipResult result{
      .ship_display = std::format("{}", s),
      .was_landed = std::holds_alternative<Landed>(s.location()),
      .reclaimed = !std::holds_alternative<Spaceborne>(s.location()),
  };

  if (const auto* tox = s.as<ToxicWasteShip>()) {
    if (resolve_ship_planet_orbit(em, s).has_value()) {
      result.toxin_released = tox->toxic_level().value();
    }
  }

  const std::optional<Landed> landed = [&]() -> std::optional<Landed> {
    if (const auto* loc = std::get_if<Landed>(&s.location())) {
      return *loc;
    }
    return std::nullopt;
  }();
  player_t sect_owner = 0;
  if (landed) {
    sect_owner =
        em.peek_sectormap(landed->planet)->get(landed->sector).get_owner();
  }
  const bool foreign_sector =
      (landed.has_value() && sect_owner != 0 && sect_owner != race.player_id());

  resource_t scrapval =
      s.effective_cost() / SCRAP_RECOVERY_DIVISOR + s.resource();
  fuel_t fuelval = s.fuel();
  resource_t destval = s.destruct();
  population_t troopval = s.troops();
  population_t crewval = s.popn();
  resource_t xtalval = s.crystals() + s.mounted();

  if (!std::holds_alternative<Spaceborne>(s.location())) {
    result.original_cost = s.effective_cost();
    result.has_resource_stockpile = (s.resource() > 0);
    result.initial_scrap_value = scrapval;
    result.initial_fuel = fuelval;
    result.initial_destruct = destval;
    result.initial_popn = crewval;
    result.initial_troops = troopval;
    result.initial_crystals = xtalval;

    const auto clamp_to_host = [&](const shipnum_t host_id) {
      const Ship& s2 = *em.peek_ship(host_id);
      if (!s2.can_strap_cargo_to_hull() &&
          s2.resource() + scrapval > s2.max_resource_capacity()) {
        scrapval =
            std::max<resource_t>(0, s2.max_resource_capacity() - s2.resource());
        result.resource_room_limit = scrapval;
      }
      if (s2.fuel() + fuelval > s2.max_fuel_capacity()) {
        fuelval = std::max(0.0, s2.max_fuel_capacity() - s2.fuel());
        result.fuel_room_limit = fuelval;
      }
      if (s2.destruct() + destval > s2.max_destruct_capacity()) {
        destval =
            std::max<resource_t>(0, s2.max_destruct_capacity() - s2.destruct());
        result.destruct_room_limit = destval;
      }
      if (crewval + troopval > 0) {
        const population_t avail_berths = s2.available_crew_capacity();
        if (troopval > avail_berths) {
          troopval = avail_berths;
          result.troops_room_limit = troopval;
        }
        const population_t remaining_berths = avail_berths - troopval;
        if (crewval > remaining_berths) {
          crewval = remaining_berths;
          result.crew_room_limit = crewval;
        }
      }
      if (s2.crystals() + xtalval > s2.max_crystals_capacity()) {
        xtalval = s2.max_crystals_capacity() > s2.crystals()
                      ? s2.max_crystals_capacity() - s2.crystals()
                      : resource_t{0};
        result.crystals_room_limit = xtalval;
      }
    };

    std::visit(overloaded{
                   [&](const Landed&) {
                     if (foreign_sector) {
                       if (crewval + troopval > 0) {
                         result.foreign_sector_blocks_crew = true;
                         crewval = 0;
                         troopval = 0;
                       }
                       if (xtalval > 0) {
                         result.foreign_sector_blocks_crystals = true;
                         xtalval = 0;
                       }
                     }
                   },
                   [&](const Berthed& b) { clamp_to_host(b.carrier); },
                   [&](const Moored& m) { clamp_to_host(m.partner); },
                   [](const Spaceborne&) {},
               },
               s.location());
    result.recovered_crystals = xtalval;
  }

  if (reclaim_host_id) {
    const shipnum_t dest_ship = *reclaim_host_id;
    const double s2_gain = em.mutate_ship(dest_ship, [&](Ship& s2) {
      const double old_mass = s2.mass();
      s2.add_crystals(xtalval);
      s2.add_fuel(fuelval);
      s2.add_destruct(destval);
      s2.add_resource(scrapval);
      s2.add_troops(troopval, race.mass());
      s2.add_popn(crewval, race.mass());
      return s2.mass() - old_mass;
    });
    em.propagate_carried_mass_delta(*em.peek_ship(dest_ship), s2_gain);
  }

  kill_ship(em, race.player_id(), s);

  if (landed) {
    result.colonized_sector =
        em.mutate_sectormap(landed->planet, [&](SectorMap& smap) {
          return em.mutate_planet(
              landed->planet,
              [&](Planet& planet) -> std::optional<Coordinates> {
                auto& sector = smap.get(landed->sector);
                const bool was_unowned = !sector.is_owned();
                planet.adjust_sector_population(sector, race.player_id(),
                                                crewval, troopval);
                const bool colonized = was_unowned && sector.is_owned();
                planet.ensure_colony(race.player_id())
                    .deposit_stockpile({
                        .resources = scrapval,
                        .destruct = destval,
                        .fuel = static_cast<resource_t>(fuelval),
                        .crystals = xtalval,
                    });
                return colonized ? std::optional{landed->sector} : std::nullopt;
              });
        });
  }

  return result;
}

namespace {

constexpr double MAX_FACTORY_SHIP_COST = 65535.0;
constexpr armor_t MAX_FACTORY_ARMOR = armor_t::max();
constexpr int MAX_FACTORY_CAPACITY = 10000;
constexpr CewStrength MAX_FACTORY_CEW_STRENGTH = CewStrength::max();
constexpr CewRange MAX_FACTORY_CEW_RANGE = CewRange::max();
static_assert(hangar_t::max() == MAX_FACTORY_CAPACITY);
static_assert(CewStrength::max() == MAX_FACTORY_CAPACITY);
static_assert(CewRange::max() == MAX_FACTORY_CAPACITY);
static_assert(gun_count_t::max() == MAX_FACTORY_CAPACITY);
constexpr gun_count_t MAX_FACTORY_GUNS = gun_count_t::max();
constexpr speed_t MIN_FACTORY_SPEED = 1;
constexpr speed_t MAX_FACTORY_SPEED = 9;

bool template_has_battery(const ShipTemplate& btmpl, BatterySlot slot) {
  return slot == BatterySlot::Primary ? btmpl.has_primary()
                                      : btmpl.has_secondary();
}

std::expected<void, FactoryModifyError> modify_toggle(FactoryBlueprint& bp,
                                                      const Race& race,
                                                      const ShipTemplate& btmpl,
                                                      ShipToggleAttr attr) {
  switch (attr) {
    case ShipToggleAttr::Mount:
      if (!btmpl.can_mount || !race.discoveries().crystal) {
        return std::unexpected(FactoryModifyError::InvalidCharacteristic);
      }
      bp.mount = !bp.mount;
      return {};
    case ShipToggleAttr::Hyperdrive:
      if (!btmpl.can_hyperjump || !race.discoveries().hyperdrive) {
        return std::unexpected(FactoryModifyError::InvalidCharacteristic);
      }
      bp.has_hyperdrive = !bp.has_hyperdrive;
      return {};
    case ShipToggleAttr::Laser:
      if (!btmpl.can_mount_laser) {
        return std::unexpected(FactoryModifyError::InvalidCharacteristic);
      }
      if (!race.discoveries().laser) {
        return std::unexpected(FactoryModifyError::NoLaserDiscovery);
      }
      bp.laser = !bp.laser;
      return {};
  }
  std::unreachable();
}

std::expected<void, FactoryModifyError>
modify_scalar(FactoryBlueprint& bp, const ShipTemplate& btmpl,
              const ScalarAttributeChange& change) {
  switch (change.attr) {
    case ShipScalarAttr::Armor:
      bp.armor = armor_t::clamped(change.value);
      return {};
    case ShipScalarAttr::Crew:
      if (!btmpl.max_crew) break;
      bp.max_crew = std::min<population_t>(change.value, MAX_FACTORY_CAPACITY);
      return {};
    case ShipScalarAttr::Cargo:
      if (!btmpl.max_resource) break;
      bp.max_resource =
          std::min<resource_t>(change.value, MAX_FACTORY_CAPACITY);
      return {};
    case ShipScalarAttr::Hangar:
      if (btmpl.max_hangar == 0) break;
      bp.max_hangar = hangar_t::clamped(change.value);
      return {};
    case ShipScalarAttr::Fuel:
      if (btmpl.max_fuel <= 0.0) break;
      bp.max_fuel = std::min<fuel_t>(change.value, MAX_FACTORY_CAPACITY);
      return {};
    case ShipScalarAttr::Destruct:
      if (!btmpl.max_destruct) break;
      bp.max_destruct =
          std::min<resource_t>(change.value, MAX_FACTORY_CAPACITY);
      return {};
    case ShipScalarAttr::Speed:
      if (btmpl.base_speed == 0) break;
      bp.max_speed = std::clamp(speed_t::clamped(change.value),
                                MIN_FACTORY_SPEED, MAX_FACTORY_SPEED);
      return {};
  }
  return std::unexpected(FactoryModifyError::InvalidCharacteristic);
}

std::expected<void, FactoryModifyError>
modify_battery_strength(FactoryBlueprint& bp, const ShipTemplate& btmpl,
                        const BatteryStrengthChange& change) {
  if (!template_has_battery(btmpl, change.slot)) {
    return std::unexpected(FactoryModifyError::InvalidCharacteristic);
  }
  auto& bat = change.slot == BatterySlot::Primary ? bp.primary_battery
                                                  : bp.secondary_battery;
  bat.set(gun_count_t::clamped(change.strength), bat.caliber());
  return {};
}

std::expected<void, FactoryModifyError>
modify_battery_caliber(FactoryBlueprint& bp, const ShipTemplate& btmpl,
                       const BatteryCaliberChange& change) {
  if (!template_has_battery(btmpl, change.slot)) {
    return std::unexpected(FactoryModifyError::InvalidCharacteristic);
  }
  const bool is_primary = (change.slot == BatterySlot::Primary);
  auto& bat = is_primary ? bp.primary_battery : bp.secondary_battery;
  const auto max_cal = is_primary ? shipdata_primary(bp.build_type)
                                  : shipdata_secondary(bp.build_type);
  bat.set(bat.count(), std::min(max_cal, change.caliber));
  return {};
}

std::expected<void, FactoryModifyError>
modify_cew(FactoryBlueprint& bp, const Race& race, const ShipTemplate& btmpl,
           const CewAttributeChange& change) {
  if (!btmpl.has_cew) {
    return std::unexpected(FactoryModifyError::InvalidCharacteristic);
  }
  if (!race.discoveries().cew) {
    return std::unexpected(FactoryModifyError::NoCewDiscovery);
  }
  switch (change.attr) {
    case CewAttr::Strength:
      bp.cew = CewStrength::clamped(change.value);
      return {};
    case CewAttr::Range:
      bp.cew_range = CewRange::clamped(change.value);
      return {};
  }
  std::unreachable();
}

std::expected<void, FactoryModifyError>
apply_factory_modification(FactoryBlueprint& bp, bool has_design,
                           const Race& race, const ShipSpecChange& change) {
  if (!has_design) {
    return std::unexpected(FactoryModifyError::NoShipDesignSpecified);
  }

  const auto& btmpl = ship_template(bp.build_type);
  if (!btmpl.can_modify) {
    if (race.discoveries().hyperdrive) {
      if (const auto* toggle = std::get_if<ToggleAttributeChange>(&change);
          toggle && toggle->attr == ShipToggleAttr::Hyperdrive) {
        bp.has_hyperdrive = !bp.has_hyperdrive;
        return {};
      }
      return std::unexpected(FactoryModifyError::OnlyHyperdriveModifiable);
    }
    return std::unexpected(FactoryModifyError::CannotModifyShip);
  }

  return std::visit(
      [&](const auto& item) -> std::expected<void, FactoryModifyError> {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::same_as<T, ToggleAttributeChange>) {
          return modify_toggle(bp, race, btmpl, item.attr);
        } else if constexpr (std::same_as<T, ScalarAttributeChange>) {
          return modify_scalar(bp, btmpl, item);
        } else if constexpr (std::same_as<T, BatteryStrengthChange>) {
          return modify_battery_strength(bp, btmpl, item);
        } else if constexpr (std::same_as<T, BatteryCaliberChange>) {
          return modify_battery_caliber(bp, btmpl, item);
        } else {
          static_assert(std::same_as<T, CewAttributeChange>);
          return modify_cew(bp, race, btmpl, item);
        }
      },
      change);
}

std::optional<FactoryDesignStats>
finalize_factory_design_stats(FactoryShip& dirship, const Race& race,
                              const FactoryBlueprint& original_bp) {
  auto proto = dirship.instantiate_blueprint();
  // Compare raw_cost directly (avoiding double -> int -> double truncation);
  // the negated range check also rejects NaN and infinities.
  const double cost0 = raw_cost(*proto);
  if (!(cost0 >= 0.0 && cost0 <= MAX_FACTORY_SHIP_COST)) {
    dirship.restore_blueprint(original_bp);
    return std::nullopt;
  }
  const ship_size_t design_size = dirship.recalculate_blueprint_stats();
  const auto& bp = dirship.blueprint();
  return FactoryDesignStats{
      .build_cost = bp.build_cost,
      .base_mass = bp.base_mass,
      .design_size = design_size,
      .complexity = bp.complexity,
      .race_tech = race.tech(),
  };
}

}  // namespace

std::optional<FactorySpecsViewModel>
inspect_factory_specs(const FactoryShip& dirship, const Race& race) {
  if (!dirship.has_design()) {
    return std::nullopt;
  }

  const auto& bp = dirship.blueprint();
  const auto& btmpl = ship_template(bp.build_type);
  return FactorySpecsViewModel{
      .is_online = dirship.on(),
      .ship_name = std::string(btmpl.name),
      .ship_class = bp.shipclass,
      .build_cost = bp.build_cost,
      .base_mass = bp.base_mass,
      .design_size = dirship.blueprint_size(),
      .complexity = bp.complexity,
      .race_tech = race.tech(),
      .armor = bp.armor,
      .max_crew = bp.max_crew,
      .max_fuel = bp.max_fuel,
      .max_resource = bp.max_resource,
      .max_hangar = bp.max_hangar,
      .max_destruct = bp.max_destruct,
      .max_speed = bp.max_speed,
      .has_primary = btmpl.has_primary(),
      .primary_battery = bp.primary_battery,
      .has_secondary = btmpl.has_secondary(),
      .secondary_battery = bp.secondary_battery,
      .can_mount = btmpl.can_mount,
      .mount = bp.mount,
      .can_hyperjump = btmpl.can_hyperjump,
      .hyperdrive = bp.has_hyperdrive,
      .can_mount_laser = btmpl.can_mount_laser,
      .laser = bp.laser,
      .has_cew = btmpl.has_cew,
      .cew = bp.cew,
      .cew_range = bp.cew_range,
  };
}

std::expected<FactoryMakeResult, FactoryMakeError>
configure_factory_blueprint(FactoryShip& dirship, const Race& race,
                            shipnum_t factory_shipno, char shipc,
                            const Ship* carrier) {
  auto i = get_build_type(shipc);
  if ((!i) || ((*i == ShipType::STYPE_POD) && (!race.pods()))) {
    return std::unexpected(FactoryMakeError::IllegalShipLetter);
  }
  const auto& itmpl = ship_template(*i);
  if (!itmpl.is_player_buildable) {
    return std::unexpected(FactoryMakeError::NotPlayerBuildable);
  }
  if (!itmpl.can_be_built_by(ship_template(ShipType::OTYPE_FACTORY))) {
    return std::unexpected(FactoryMakeError::DoesNotRequireFactory);
  }
  if (carrier != nullptr && !carrier->can_land() && !itmpl.has_engines()) {
    return std::unexpected(FactoryMakeError::GroundUnitRequiresSurfaceFactory);
  }

  const FactoryBlueprint original_bp = dirship.blueprint();
  dirship.configure_blueprint(*i, &race, std::format("mod {}", factory_shipno));

  auto stats = finalize_factory_design_stats(dirship, race, original_bp);
  if (!stats) {
    return std::unexpected(FactoryMakeError::MaxCostExceeded);
  }

  return FactoryMakeResult{
      .ship_name = std::string(itmpl.name),
      .stats = *stats,
  };
}

std::expected<FactoryModifyResult, FactoryModifyError>
modify_factory_attribute(FactoryShip& dirship, const Race& race,
                         const ShipSpecChange& change) {
  const FactoryBlueprint original_bp = dirship.blueprint();
  FactoryBlueprint draft_bp = original_bp;

  if (auto mod_ok = apply_factory_modification(draft_bp, dirship.has_design(),
                                               race, change);
      !mod_ok) {
    return std::unexpected(mod_ok.error());
  }
  dirship.restore_blueprint(draft_bp);

  auto stats = finalize_factory_design_stats(dirship, race, original_bp);
  if (!stats) {
    return std::unexpected(FactoryModifyError::MaxCostExceeded);
  }

  return FactoryModifyResult{.stats = *stats};
}

namespace {

template <typename T>
std::expected<T, UpgradeError> checked_upgrade_value(T current, T requested,
                                                     T max_allowed) {
  if (requested < current) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::CannotDowngrade});
  }
  const T target = std::min(requested, max_allowed);
  if (target <= current) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::NoChange});
  }
  return target;
}

template <typename T, typename ApplyFn>
std::expected<void, UpgradeError>
apply_checked_upgrade(T current, T requested, T max_allowed, ApplyFn&& apply) {
  const auto target = checked_upgrade_value(current, requested, max_allowed);
  if (!target) {
    return std::unexpected(target.error());
  }
  std::forward<ApplyFn>(apply)(*target);
  return {};
}

std::expected<void, UpgradeError>
upgrade_battery_strength(Ship& ship, const Ship& dirship,
                         const ShipTemplate& btmpl,
                         const BatteryStrengthChange& change) {
  if (!template_has_battery(btmpl, change.slot)) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
  }
  const bool is_primary = (change.slot == BatterySlot::Primary);
  const auto current_battery =
      is_primary ? dirship.primary_battery() : dirship.secondary_battery();
  if (current_battery.caliber() == guntype_t::NONE) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::NoCaliberDefined});
  }
  const auto count =
      checked_upgrade_value<int>(current_battery.count().value(),
                                 change.strength, MAX_FACTORY_GUNS.value());
  if (!count) {
    return std::unexpected(count.error());
  }
  if (is_primary) {
    ship.set_primary_battery(gun_count_t{*count}, current_battery.caliber());
  } else {
    ship.set_secondary_battery(gun_count_t{*count}, current_battery.caliber());
  }
  return {};
}

std::expected<void, UpgradeError>
upgrade_battery_caliber(Ship& ship, const Ship& dirship,
                        const ShipTemplate& btmpl,
                        const BatteryCaliberChange& change) {
  if (!template_has_battery(btmpl, change.slot)) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
  }
  const bool is_primary = (change.slot == BatterySlot::Primary);
  const auto current_battery =
      is_primary ? dirship.primary_battery() : dirship.secondary_battery();
  const auto max_caliber = is_primary
                               ? shipdata_primary(dirship.build_type())
                               : shipdata_secondary(dirship.build_type());
  const auto new_caliber = checked_upgrade_value<guntype_t>(
      current_battery.caliber(), change.caliber, max_caliber);
  if (!new_caliber) {
    return std::unexpected(new_caliber.error());
  }
  if (is_primary) {
    ship.set_primary_battery(current_battery.count(), *new_caliber);
  } else {
    ship.set_secondary_battery(current_battery.count(), *new_caliber);
  }
  return {};
}

std::expected<void, UpgradeError>
upgrade_cew(Ship& ship, const Ship& dirship, const Race& race,
            const ShipTemplate& btmpl, const CewAttributeChange& change) {
  if (!btmpl.has_cew) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
  }
  if (!race.discoveries().cew) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::NoCewDiscovery});
  }
  switch (change.attr) {
    case CewAttr::Strength:
      return apply_checked_upgrade<int>(
          dirship.cew().value(), change.value, MAX_FACTORY_CEW_STRENGTH.value(),
          [&](int target) { ship.set_cew_strength(CewStrength{target}); });
    case CewAttr::Range:
      return apply_checked_upgrade<int>(
          dirship.cew_range().value(), change.value,
          MAX_FACTORY_CEW_RANGE.value(),
          [&](int target) { ship.set_cew_range(CewRange{target}); });
  }
  std::unreachable();
}

std::expected<void, UpgradeError>
upgrade_toggle(Ship& ship, const Ship& dirship, const Race& race,
               const ShipTemplate& btmpl, ShipToggleAttr attr) {
  const auto invalid = []() -> std::expected<void, UpgradeError> {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
  };
  switch (attr) {
    case ShipToggleAttr::Mount:
      if (!btmpl.can_mount) return invalid();
      if (dirship.mount()) return invalid();
      if (!race.discoveries().crystal) {
        return std::unexpected(
            UpgradeError{.reason = UpgradeErrorReason::NoCrystalDiscovery});
      }
      ship.install_crystal_mount();
      return {};
    case ShipToggleAttr::Hyperdrive:
      if (!btmpl.can_hyperjump) return invalid();
      if (dirship.hyper_drive().has) return invalid();
      if (!race.discoveries().hyperdrive) return invalid();
      ship.install_hyperdrive();
      return {};
    case ShipToggleAttr::Laser:
      if (!btmpl.can_mount_laser) return invalid();
      if (dirship.laser()) return invalid();
      if (!race.discoveries().laser) {
        return std::unexpected(
            UpgradeError{.reason = UpgradeErrorReason::NoLaserDiscovery});
      }
      ship.install_laser();
      return {};
  }
  std::unreachable();
}

std::expected<void, UpgradeError>
upgrade_scalar(Ship& ship, const Ship& dirship, const ShipTemplate& btmpl,
               const ScalarAttributeChange& change) {
  switch (change.attr) {
    case ShipScalarAttr::Armor:
      return apply_checked_upgrade<int>(
          dirship.armor().value(), change.value, MAX_FACTORY_ARMOR.value(),
          [&](int target) { ship.set_armor(armor_t{target}); });
    case ShipScalarAttr::Crew:
      if (!btmpl.max_crew) break;
      return apply_checked_upgrade<population_t>(
          dirship.max_crew(), change.value, MAX_FACTORY_CAPACITY,
          [&](population_t target) { ship.set_max_crew(target); });
    case ShipScalarAttr::Cargo:
      if (!btmpl.max_resource) break;
      return apply_checked_upgrade<resource_t>(
          dirship.max_resource(), change.value, MAX_FACTORY_CAPACITY,
          [&](resource_t target) { ship.set_max_resource(target); });
    case ShipScalarAttr::Hangar:
      if (btmpl.max_hangar == 0) break;
      return apply_checked_upgrade<int>(
          dirship.max_hangar().value(), change.value, MAX_FACTORY_CAPACITY,
          [&](int target) {
            ship.admin_override_max_hangar(hangar_t{target});
          });
    case ShipScalarAttr::Fuel:
      if (btmpl.max_fuel <= 0.0) break;
      return apply_checked_upgrade<fuel_t>(
          dirship.max_fuel(), change.value, MAX_FACTORY_CAPACITY,
          [&](fuel_t target) { ship.set_max_fuel(target); });
    case ShipScalarAttr::Destruct:
      if (!btmpl.max_destruct) break;
      return apply_checked_upgrade<resource_t>(
          dirship.max_destruct(), change.value, MAX_FACTORY_CAPACITY,
          [&](resource_t target) { ship.set_max_destruct(target); });
    case ShipScalarAttr::Speed:
      if (btmpl.base_speed == 0) break;
      return apply_checked_upgrade<int>(
          dirship.max_speed().value(), change.value, MAX_FACTORY_SPEED.value(),
          [&](int target) { ship.set_max_speed(speed_t{target}); });
  }

  return std::unexpected(
      UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
}

std::expected<void, UpgradeError>
apply_upgrade_characteristic(Ship& ship, const Ship& dirship, const Race& race,
                             const ShipTemplate& btmpl,
                             const ShipSpecChange& change) {
  return std::visit(
      [&](const auto& item) -> std::expected<void, UpgradeError> {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::same_as<T, ToggleAttributeChange>) {
          return upgrade_toggle(ship, dirship, race, btmpl, item.attr);
        } else if constexpr (std::same_as<T, ScalarAttributeChange>) {
          return upgrade_scalar(ship, dirship, btmpl, item);
        } else if constexpr (std::same_as<T, BatteryStrengthChange>) {
          return upgrade_battery_strength(ship, dirship, btmpl, item);
        } else if constexpr (std::same_as<T, BatteryCaliberChange>) {
          return upgrade_battery_caliber(ship, dirship, btmpl, item);
        } else {
          static_assert(std::same_as<T, CewAttributeChange>);
          return upgrade_cew(ship, dirship, race, btmpl, item);
        }
      },
      change);
}

std::expected<void, UpgradeError>
check_carrier_hangar_capacity(EntityManager& entity_manager,
                              const Ship& dirship, const Ship& candidate) {
  const auto* berthed = std::get_if<Berthed>(&dirship.location());
  if (berthed == nullptr) {
    return {};
  }
  return entity_manager.with_ship(
      berthed->carrier,
      [&](const Ship& carrier) -> std::expected<void, UpgradeError> {
        const long available_space =
            static_cast<long>(carrier.max_hangar().value()) -
            (static_cast<long>(carrier.hangar().value()) -
             static_cast<long>(dirship.size()));
        const long needed_size = static_cast<long>(candidate.calculate_size());
        if (available_space < needed_size) {
          return std::unexpected(UpgradeError{
              .reason = UpgradeErrorReason::InsufficientCarrierHangar,
              .carrier_letter = carrier.type_letter(),
              .carrier_shipno = berthed->carrier,
              .more_hangar_needed = needed_size - available_space,
          });
        }
        return {};
      });
}

void commit_ship_upgrade(EntityManager& entity_manager, Ship& dirship,
                         const Ship& candidate, const Race& race,
                         resource_t netcost) {
  const ship_size_t old_size = dirship.size();
  const double old_mass = dirship.mass();
  dirship.sync_base_mass();

  dirship.set_armor(candidate.armor());
  dirship.set_max_crew(candidate.max_crew());
  dirship.set_max_resource(candidate.max_resource());
  dirship.admin_override_max_hangar(candidate.max_hangar());
  dirship.set_max_fuel(candidate.max_fuel());
  if (candidate.mount()) {
    dirship.install_crystal_mount();
  }
  dirship.set_max_destruct(candidate.max_destruct());
  dirship.set_max_speed(candidate.max_speed());
  if (candidate.hyper_drive().has) {
    dirship.install_hyperdrive();
  }
  dirship.set_primary_battery(candidate.primary_battery());
  dirship.set_secondary_battery(candidate.secondary_battery());
  if (dirship.active_battery() == ActiveBattery::NONE) {
    if (dirship.primary_battery().has_guns()) {
      dirship.set_active_battery(ActiveBattery::PRIMARY);
    } else if (dirship.secondary_battery().has_guns()) {
      dirship.set_active_battery(ActiveBattery::SECONDARY);
    }
    dirship.set_retaliate(dirship.active_guns());
    dirship.set_auto_retaliate(dirship.active_guns() > 0);
  }
  dirship.set_cew_strength(candidate.cew());
  dirship.set_cew_range(candidate.cew_range());
  if (candidate.laser()) {
    dirship.install_laser();
  }

  dirship.recalculate_hull_stats();
  const resource_t from_ship = std::min(netcost, dirship.resource());
  const resource_t remaining = netcost - from_ship;
  dirship.consume_resource(from_ship);
  if (const auto* landed = std::get_if<Landed>(&dirship.location());
      remaining > 0 && landed != nullptr) {
    entity_manager.mutate_planet(landed->planet, [&](Planet& planet) {
      std::ignore = planet.ensure_colony(race.player_id())
                        .try_withdraw(CommodType::RESOURCE, remaining);
    });
  }

  if (const auto* berthed = std::get_if<Berthed>(&dirship.location())) {
    const shipnum_t carrier_id = berthed->carrier;
    const double carrier_delta =
        entity_manager.mutate_ship(carrier_id, [&](Ship& carrier) {
          const double old_carrier_mass = carrier.mass();
          if (remaining > 0) {
            carrier.consume_resource(remaining);
          }
          carrier.unload_docked_craft(old_size, old_mass);
          carrier.load_docked_craft(dirship);
          return carrier.mass() - old_carrier_mass;
        });
    entity_manager.propagate_ancestor_mass_delta(carrier_id, carrier_delta);
  }
}

}  // namespace

std::expected<UpgradeShipResult, UpgradeError>
upgrade_single_ship(EntityManager& entity_manager, Ship& dirship,
                    const Race& race, const ShipSpecChange& change) {
  if (dirship.damage() > 0) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::ShipDamaged});
  }
  if (dirship.type() == ShipType::OTYPE_FACTORY) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::CannotUpgradeFactory});
  }

  const auto& btmpl = ship_template(dirship.build_type());
  if (!btmpl.can_modify) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::CannotUpgradeShip});
  }

  SimulatedShip candidate(dirship);
  if (const auto ok =
          apply_upgrade_characteristic(candidate, dirship, race, btmpl, change);
      !ok) {
    return std::unexpected(ok.error());
  }

  const double complex = complexity(candidate);
  if (complex > race.tech()) {
    return std::unexpected(UpgradeError{
        .reason = UpgradeErrorReason::InsufficientTech,
        .required_tech = complex,
    });
  }

  if (const auto hangar_ok =
          check_carrier_hangar_capacity(entity_manager, dirship, candidate);
      !hangar_ok) {
    return std::unexpected(hangar_ok.error());
  }

  const resource_t newcost = cost(candidate);
  const resource_t oldcost = dirship.build_cost();
  if (newcost < oldcost) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::CannotDowngrade});
  }

  auto netcost = std::mul_sat<resource_t>(SHIP_MODIFICATION_COST_MULTIPLIER,
                                          newcost - oldcost);
  if (netcost == 0) {
    netcost = 1;
  }

  resource_t available = dirship.resource();
  if (const auto* landed = std::get_if<Landed>(&dirship.location())) {
    const auto& planet = *entity_manager.peek_planet(landed->planet);
    available +=
        planet.colony(race.player_id()).commodity(CommodType::RESOURCE);
  } else if (const auto* berthed = std::get_if<Berthed>(&dirship.location())) {
    const auto& carrier = *entity_manager.peek_ship(berthed->carrier);
    if (carrier.is_owned_by(race.player_id())) {
      available += carrier.resource();
    }
  }

  if (netcost > available) {
    return std::unexpected(UpgradeError{
        .reason = UpgradeErrorReason::InsufficientResources,
        .old_cost = oldcost,
        .new_cost = newcost,
        .net_cost = netcost,
    });
  }

  commit_ship_upgrade(entity_manager, dirship, candidate, race, netcost);
  return UpgradeShipResult{
      .old_cost = oldcost,
      .new_cost = newcost,
      .net_cost = netcost,
  };
}
