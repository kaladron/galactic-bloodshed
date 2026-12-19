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
  if (sector.get_owner() != race.player_id() && !race.god()) {
    return std::unexpected("You don't own that sector.\n");
  }
  if (what == ShipType::OTYPE_QUARRY) {
    for (const Ship& s : ShipList::readonly_on_planet(
             entity_manager, planet.star_id(), planet.planet_order())) {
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
  if (!ship_template(what).can_build_on_planet() && !race.god()) {
    return std::unexpected(std::format(
        "This ship type cannot be built on a planet.\nUse 'build ? {}' to find "
        "out where it can be built.\n",
        ship_template(what).letter));
  }
  return {};
}

// Used for optional parameters.  If the element requested exists, use
// it.  If the number is negative or non-numeric, return zero instead.
int getcount(const command_t& argv, const std::size_t elem) {
  if (argv.size() <= elem) {
    return 1;
  }
  auto res = parse_int<int>(argv[elem]);
  if (!res) {
    return 0;
  }
  return std::max(*res, 0);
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
  if (tmpl.is_god_only && !race.god()) {
    return std::unexpected("Only Gods can build this type of ship.\n");
  }
  if (what == ShipType::OTYPE_VN && !race.discoveries().vn) {
    return std::unexpected("You have not discovered VN technology.\n");
  }
  if (what == ShipType::OTYPE_TRANSDEV && !race.discoveries().avpm) {
    return std::unexpected("You have not discovered AVPM technology.\n");
  }
  if (tmpl.base_tech > race.tech() && !race.god()) {
    std::string error = std::format(
        "You are not advanced enough to build this ship.\n{:.1f} engineering "
        "technology needed. You have {:.1f}.\n",
        tmpl.base_tech, race.tech());
    return std::unexpected(error);
  }
  return {};
}

std::expected<void, std::string>
can_build_on_ship(ShipType what, const Race& race, const Ship& builder) {
  if (!ship_template(what).can_be_built_by(builder.get_template()) &&
      !race.god()) {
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
  const bool berthed_factory = builder.type() == ShipType::OTYPE_FACTORY &&
                               builder.whatorbits() == ScopeLevel::LEVEL_SHIP;
  if (builder.is_docked() && !berthed_factory) {
    return std::unexpected(ShipBuildError::ShipDocked);
  }
  if (builder.damage()) {
    return std::unexpected(ShipBuildError::ShipDamaged);
  }
  if (builder.type() == ShipType::OTYPE_FACTORY) {
    if (!builder.on()) {
      return std::unexpected(ShipBuildError::FactoryNotOnline);
    }
    if (builder.whatorbits() == ScopeLevel::LEVEL_SHIP && em) {
      const auto carrier_id = builder.destshipno();
      if (!carrier_id) {
        return std::unexpected(ShipBuildError::FactoryNotLanded);
      }
      const auto& carrier = *em->peek_ship(*carrier_id);
      if (carrier.type() == ShipType::STYPE_HABITAT) {
        return ShipBuildLocation{
            .level = ScopeLevel::LEVEL_SHIP,
            .snum = carrier.storbits(),
            .pnum = carrier.pnumorbits(),
        };
      }
    }
    if (!builder.is_landed()) {
      return std::unexpected(ShipBuildError::FactoryNotLanded);
    }
  }
  return ShipBuildLocation{
      .level = builder.whatorbits(),
      .snum = builder.storbits(),
      .pnum = builder.pnumorbits(),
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
  const fuel_t fuel =
      std::min(static_cast<fuel_t>(s.max_fuel_capacity()), b.fuel());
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
                                         starnum_t snum, planetnum_t pnum,
                                         Coordinates land_coords) {
  newship.set_tech(race.tech());
  const auto& star = *entity_manager.peek_star(snum);
  newship.set_coordinates(planet.absolute_coordinates(star));
  if (newship.shipclass().empty()) {
    newship.set_shipclass(((newship.type() == ShipType::OTYPE_TERRA) ||
                           (newship.type() == ShipType::OTYPE_PLOW))
                              ? "5"
                              : "Standard");
  }
  newship.land_on_planet(snum, pnum, land_coords);
  std::ignore = planet.ensure_colony(Playernum).try_withdraw(
      CommodType::RESOURCE, newship.build_cost());

  newship.set_number(entity_manager.next_available_ship_number());
  newship.set_owner(Playernum);
  newship.set_governor(Governor);

  std::optional<Percentage> prev_tox{std::nullopt};
  std::optional<Percentage> new_tox{std::nullopt};
  if (auto* waste_ship = newship.as<ToxicWasteShip>()) {
    prev_tox = planet.toxic();
    waste_ship->set_toxic_level(planet.extract_toxic_waste());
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
  newship.set_owner(Playernum);
  newship.set_governor(Governor);
  if (outside) {
    newship.launch_from_carrier_to_orbit(builder);
  } else {
    const auto orbit = entity_manager.effective_ship_orbit(builder);
    newship.dock_into_carrier(builder);
    newship.sync_carrier_orbit(orbit.level, orbit.snum, orbit.pnum,
                               builder.coordinates(), builder.land_coords());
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
  auto ship = ShipFactory::create_from_template(i, r.player_id());
  const auto& tmpl = ship_template(i);
  if (r.god() && tmpl.can_mount) {
    ship->install_crystal_mount();
  }
  if (r.god() && tmpl.can_hyperjump) {
    ship->install_hyperdrive();
  }
  if (r.god() && tmpl.can_mount_laser) {
    ship->install_laser();
  }
  ship->recalculate_hull_stats(r.god());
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
  const double raw_cost = std::round(factor * static_cast<double>(value));
  const money_t fcost =
      raw_cost >= static_cast<double>(std::numeric_limits<money_t>::max())
          ? std::numeric_limits<money_t>::max()
          : static_cast<money_t>(raw_cost);
  return {fcost, dist};
}

std::optional<std::pair<starnum_t, planetnum_t>>
resolve_ship_planet_orbit(EntityManager& em, const Ship& ship) {
  const auto orbit = em.effective_ship_orbit(ship);
  if (orbit.level == ScopeLevel::LEVEL_PLAN) {
    return std::pair{orbit.snum, orbit.pnum};
  }
  return std::nullopt;
}

std::expected<ScrapShipResult, ScrapError>
scrap_single_ship(EntityManager& em, Ship& s, const Race& race) {
  if (s.max_crew_capacity() > 0 && s.popn() == 0) {
    return std::unexpected(ScrapError::NoCrew);
  }

  if (s.is_docked() && s.whatorbits() != ScopeLevel::LEVEL_SHIP) {
    const auto dest_id = s.destshipno();
    if (!dest_id) {
      return std::unexpected(ScrapError::OtherShipNotDocked);
    }
    const Ship& s2 = *em.peek_ship(*dest_id);
    if (!s2.docked() || s2.destshipno() != s.number()) {
      return std::unexpected(ScrapError::OtherShipNotDocked);
    }
  }

  const auto orbit = em.effective_ship_orbit(s);
  if (const auto ap_ok = try_deduct_ap(em, race.player_id(), race.god(),
                                       orbit.enclosing_star(), 1);
      !ap_ok) {
    return std::unexpected(ap_ok.error().pool == APPool::Universe
                               ? ScrapError::InsufficientUniverseAp
                               : ScrapError::InsufficientStarAp);
  }

  ScrapShipResult result{
      .ship_display = std::format("{}", s),
      .was_landed = s.is_landed(),
      .reclaimed = s.docked(),
  };

  if (const auto* tox = s.as<ToxicWasteShip>()) {
    if (resolve_ship_planet_orbit(em, s).has_value()) {
      result.toxin_released = tox->toxic_level();
    }
  }

  const bool is_landed_on_planet = s.is_landed();
  player_t sect_owner = 0;
  if (is_landed_on_planet) {
    sect_owner = em.peek_sectormap(s.storbits(), s.pnumorbits())
                     ->get(s.land_coords())
                     .get_owner();
  }
  const bool foreign_sector = (is_landed_on_planet && sect_owner != 0 &&
                               sect_owner != race.player_id());

  resource_t scrapval =
      s.effective_cost() / SCRAP_RECOVERY_DIVISOR + s.resource();
  fuel_t fuelval = s.fuel();
  resource_t destval = s.destruct();
  population_t troopval = s.troops();
  population_t crewval = s.popn();
  resource_t xtalval = s.crystals() + s.mounted();

  if (s.docked()) {
    result.original_cost = s.effective_cost();
    result.has_resource_stockpile = (s.resource() > 0);
    result.initial_scrap_value = scrapval;
    result.initial_fuel = fuelval;
    result.initial_destruct = destval;
    result.initial_popn = crewval;
    result.initial_troops = troopval;
    result.initial_crystals = xtalval;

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

    if (const auto dest_id = s.destshipno(); s.is_docked() && dest_id) {
      const Ship& s2 = *em.peek_ship(*dest_id);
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
    }
    result.recovered_crystals = xtalval;
  }

  if (const auto dest_id = s.destshipno(); s.is_docked() && dest_id) {
    const shipnum_t dest_ship = *dest_id;
    double s2_gain = 0.0;
    em.mutate_ship(dest_ship, [&](Ship& s2) {
      const double old_mass = s2.mass();
      s2.add_crystals(xtalval);
      s2.add_fuel(fuelval);
      s2.add_destruct(destval);
      s2.add_resource(scrapval);
      s2.add_troops(troopval, race.mass());
      s2.add_popn(crewval, race.mass());
      s2_gain = s2.mass() - old_mass;
    });
    em.propagate_carried_mass_delta(*em.peek_ship(dest_ship), s2_gain);
  }

  kill_ship(em, race.player_id(), s);

  if (is_landed_on_planet) {
    em.mutate_sectormap(s.storbits(), s.pnumorbits(), [&](SectorMap& smap) {
      em.mutate_planet(s.storbits(), s.pnumorbits(), [&](Planet& planet) {
        auto& sector = smap.get(s.land_coords());
        const bool was_unowned = !sector.is_owned();
        planet.adjust_sector_population(sector, race.player_id(), crewval,
                                        troopval);
        if (was_unowned && sector.is_owned()) {
          result.colonized_sector = s.land_coords();
        }
        planet.ensure_colony(race.player_id())
            .deposit_stockpile({
                .resources = scrapval,
                .destruct = destval,
                .fuel = static_cast<resource_t>(fuelval),
                .crystals = xtalval,
            });
      });
    });
  }

  return result;
}

namespace {

constexpr double MAX_FACTORY_SHIP_COST = 65535.0;
constexpr armor_t MAX_FACTORY_ARMOR = 100;
constexpr int MAX_FACTORY_CAPACITY = 10000;
constexpr speed_t MIN_FACTORY_SPEED = 1;
constexpr speed_t MAX_FACTORY_SPEED = 9;

std::optional<int> parse_non_negative_int(std::string_view arg) {
  auto res = parse_int<int>(arg);
  if (!res || *res < 0) {
    return std::nullopt;
  }
  return *res;
}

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
      bp.armor = std::min<armor_t>(change.value, MAX_FACTORY_ARMOR);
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
      if (!btmpl.max_hangar) break;
      bp.max_hangar = std::min<hangar_t>(change.value, MAX_FACTORY_CAPACITY);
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
      if (!btmpl.base_speed) break;
      bp.max_speed = std::clamp<speed_t>(change.value, MIN_FACTORY_SPEED,
                                         MAX_FACTORY_SPEED);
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
  bat.set(change.strength, bat.caliber());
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
      bp.cew = change.value;
      return {};
    case CewAttr::Range:
      bp.cew_range = change.value;
      return {};
  }
  std::unreachable();
}

enum class ShipAttr {
  Primary,
  Secondary,
  Cew,
  Mount,
  Hyperdrive,
  Laser,
  Armor,
  Crew,
  Cargo,
  Hangar,
  Fuel,
  Destruct,
  Speed,
};

std::optional<ShipAttr> parse_ship_attribute(std::string_view name) {
  static constexpr std::array<std::pair<std::string_view, ShipAttr>, 14> table{{
      {"primary", ShipAttr::Primary},
      {"secondary", ShipAttr::Secondary},
      {"cew", ShipAttr::Cew},
      {"mount", ShipAttr::Mount},
      {"hyperdrive", ShipAttr::Hyperdrive},
      {"laser", ShipAttr::Laser},
      {"armor", ShipAttr::Armor},
      {"crew", ShipAttr::Crew},
      {"cargo", ShipAttr::Cargo},
      {"resource", ShipAttr::Cargo},
      {"hangar", ShipAttr::Hangar},
      {"fuel", ShipAttr::Fuel},
      {"destruct", ShipAttr::Destruct},
      {"speed", ShipAttr::Speed},
  }};
  for (const auto& [key, val] : table) {
    if (name == key) return val;
  }
  return std::nullopt;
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
  const double cost0 = cost(*proto);
  if (cost0 > MAX_FACTORY_SHIP_COST) {
    dirship.restore_blueprint(original_bp);
    return std::nullopt;
  }
  const ship_size_t design_size =
      dirship.recalculate_blueprint_stats(race.god());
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
  if (itmpl.is_god_only && !race.god()) {
    return std::unexpected(FactoryMakeError::GodOnlyShip);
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

std::expected<void, UpgradeError> upgrade_battery(Ship& ship,
                                                  const Ship& dirship,
                                                  const command_t& argv,
                                                  bool is_primary) {
  if (argv.size() < 4) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::InvalidGunCharacteristic});
  }
  const auto current_battery =
      is_primary ? dirship.primary_battery() : dirship.secondary_battery();

  if (argv[2] == "strength") {
    if (current_battery.caliber() == guntype_t::NONE) {
      return std::unexpected(
          UpgradeError{.reason = UpgradeErrorReason::NoCaliberDefined});
    }
    auto parsed = parse_non_negative_int(argv[3]);
    if (!parsed) {
      return std::unexpected(
          UpgradeError{.reason = UpgradeErrorReason::RidiculousSetting});
    }
    const auto count = checked_upgrade_value<gun_count_t>(
        current_battery.count(), static_cast<gun_count_t>(*parsed),
        std::numeric_limits<gun_count_t>::max());
    if (!count) {
      return std::unexpected(count.error());
    }
    if (is_primary) {
      ship.set_primary_battery(*count, current_battery.caliber());
    } else {
      ship.set_secondary_battery(*count, current_battery.caliber());
    }
    return {};
  }

  if (argv[2] == "caliber") {
    auto requested = parse_caliber_name(argv[3]);
    if (!requested) {
      return std::unexpected(
          UpgradeError{.reason = UpgradeErrorReason::InvalidCaliber});
    }
    const auto max_caliber = is_primary
                                 ? shipdata_primary(dirship.build_type())
                                 : shipdata_secondary(dirship.build_type());
    const auto new_caliber = checked_upgrade_value<guntype_t>(
        current_battery.caliber(), *requested, max_caliber);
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

  return std::unexpected(
      UpgradeError{.reason = UpgradeErrorReason::InvalidGunCharacteristic});
}

std::expected<void, UpgradeError> upgrade_cew(Ship& ship, const Ship& dirship,
                                              const Race& race,
                                              const command_t& argv) {
  if (!race.discoveries().cew) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::NoCewDiscovery});
  }
  if (argv.size() < 4) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::InvalidCewOption});
  }
  auto parsed = parse_non_negative_int(argv[3]);
  if (!parsed) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::RidiculousSetting});
  }
  if (argv[2] == "strength") {
    const auto target = checked_upgrade_value<weapon_power_t>(
        dirship.cew(), *parsed, std::numeric_limits<weapon_power_t>::max());
    if (!target) {
      return std::unexpected(target.error());
    }
    ship.set_cew_strength(*target);
    return {};
  }
  if (argv[2] == "range") {
    const auto target = checked_upgrade_value<weapon_range_t>(
        dirship.cew_range(), *parsed,
        std::numeric_limits<weapon_range_t>::max());
    if (!target) {
      return std::unexpected(target.error());
    }
    ship.set_cew_range(*target);
    return {};
  }
  return std::unexpected(
      UpgradeError{.reason = UpgradeErrorReason::InvalidCewOption});
}

std::expected<void, UpgradeError>
upgrade_simple_attribute(Ship& ship, const Ship& dirship, const Race& race,
                         const ShipTemplate& btmpl, ShipAttr attr,
                         const command_t& argv) {
  const auto invalid = []() -> std::expected<void, UpgradeError> {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
  };
  switch (attr) {
    case ShipAttr::Mount:
      if (!btmpl.can_mount) return invalid();
      if (dirship.mount()) return invalid();
      if (!race.discoveries().crystal) {
        return std::unexpected(
            UpgradeError{.reason = UpgradeErrorReason::NoCrystalDiscovery});
      }
      ship.install_crystal_mount();
      return {};
    case ShipAttr::Hyperdrive:
      if (!btmpl.can_hyperjump) return invalid();
      if (dirship.hyper_drive().has) return invalid();
      if (!race.discoveries().hyperdrive) return invalid();
      ship.install_hyperdrive();
      return {};
    case ShipAttr::Laser:
      if (!btmpl.can_mount_laser) return invalid();
      if (dirship.laser()) return invalid();
      if (!race.discoveries().laser) {
        return std::unexpected(
            UpgradeError{.reason = UpgradeErrorReason::NoLaserDiscovery});
      }
      ship.install_laser();
      return {};
    default:
      break;
  }

  if (argv.size() < 3) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::RidiculousSetting});
  }
  auto parsed = parse_non_negative_int(argv[2]);
  if (!parsed) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::RidiculousSetting});
  }
  const int value = *parsed;

  switch (attr) {
    case ShipAttr::Armor:
      return apply_checked_upgrade<armor_t>(
          dirship.armor(), value, MAX_FACTORY_ARMOR,
          [&](armor_t target) { ship.set_armor(target); });
    case ShipAttr::Crew:
      if (!btmpl.max_crew) break;
      return apply_checked_upgrade<population_t>(
          dirship.max_crew(), value, MAX_FACTORY_CAPACITY,
          [&](population_t target) { ship.set_max_crew(target); });
    case ShipAttr::Cargo:
      if (!btmpl.max_resource) break;
      return apply_checked_upgrade<resource_t>(
          dirship.max_resource(), value, MAX_FACTORY_CAPACITY,
          [&](resource_t target) { ship.set_max_resource(target); });
    case ShipAttr::Hangar:
      if (!btmpl.max_hangar) break;
      return apply_checked_upgrade<hangar_t>(
          dirship.max_hangar(), value, MAX_FACTORY_CAPACITY,
          [&](hangar_t target) { ship.admin_override_max_hangar(target); });
    case ShipAttr::Fuel:
      if (btmpl.max_fuel <= 0.0) break;
      return apply_checked_upgrade<fuel_t>(
          dirship.max_fuel(), value, MAX_FACTORY_CAPACITY,
          [&](fuel_t target) { ship.set_max_fuel(target); });
    case ShipAttr::Destruct:
      if (!btmpl.max_destruct) break;
      return apply_checked_upgrade<resource_t>(
          dirship.max_destruct(), value, MAX_FACTORY_CAPACITY,
          [&](resource_t target) { ship.set_max_destruct(target); });
    case ShipAttr::Speed:
      if (!btmpl.base_speed) break;
      return apply_checked_upgrade<int>(
          dirship.max_speed().get(), value, MAX_FACTORY_SPEED,
          [&](int target) { ship.set_max_speed(speed_t{target}); });
    default:
      break;
  }

  return invalid();
}

std::expected<void, UpgradeError>
apply_upgrade_characteristic(Ship& ship, const Ship& dirship, const Race& race,
                             const ShipTemplate& btmpl, const command_t& argv) {
  const auto attr = parse_ship_attribute(argv[1]);
  if (!attr) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
  }
  switch (*attr) {
    case ShipAttr::Primary:
      if (!btmpl.has_primary()) {
        return std::unexpected(
            UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
      }
      return upgrade_battery(ship, dirship, argv, true);
    case ShipAttr::Secondary:
      if (!btmpl.has_secondary()) {
        return std::unexpected(
            UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
      }
      return upgrade_battery(ship, dirship, argv, false);
    case ShipAttr::Cew:
      if (!btmpl.has_cew) {
        return std::unexpected(
            UpgradeError{.reason = UpgradeErrorReason::InvalidCharacteristic});
      }
      return upgrade_cew(ship, dirship, race, argv);
    default:
      return upgrade_simple_attribute(ship, dirship, race, btmpl, *attr, argv);
  }
}

std::expected<void, UpgradeError>
check_carrier_hangar_capacity(EntityManager& entity_manager,
                              const Ship& dirship, const Ship& candidate) {
  if (dirship.whatorbits() != ScopeLevel::LEVEL_SHIP) {
    return {};
  }
  const auto carrier_id = dirship.destshipno();
  if (!carrier_id) {
    return {};
  }
  std::optional<UpgradeError> err;
  entity_manager.with_ship(*carrier_id, [&](const Ship& carrier) {
    const long available_space = static_cast<long>(carrier.max_hangar()) -
                                 (static_cast<long>(carrier.hangar()) -
                                  static_cast<long>(dirship.size()));
    const long needed_size = static_cast<long>(candidate.calculate_size());
    if (available_space < needed_size) {
      err = UpgradeError{
          .reason = UpgradeErrorReason::InsufficientCarrierHangar,
          .carrier_letter = carrier.type_letter(),
          .carrier_shipno = *carrier_id,
          .more_hangar_needed = needed_size - available_space,
      };
    }
  });
  if (err) {
    return std::unexpected(*err);
  }
  return {};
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

  dirship.recalculate_hull_stats(race.god());
  const resource_t from_ship = std::min(netcost, dirship.resource());
  const resource_t remaining = netcost - from_ship;
  dirship.consume_resource(from_ship);
  if (remaining > 0 && dirship.is_landed()) {
    entity_manager.mutate_planet(
        dirship.storbits(), dirship.pnumorbits(), [&](Planet& planet) {
          std::ignore = planet.ensure_colony(race.player_id())
                            .try_withdraw(CommodType::RESOURCE, remaining);
        });
  }

  if (const auto carrier_opt = dirship.destshipno();
      dirship.whatorbits() == ScopeLevel::LEVEL_SHIP && carrier_opt) {
    const shipnum_t carrier_id = *carrier_opt;
    double carrier_delta = 0.0;
    entity_manager.mutate_ship(carrier_id, [&](Ship& carrier) {
      const double old_carrier_mass = carrier.mass();
      if (remaining > 0) {
        carrier.consume_resource(remaining);
      }
      carrier.unload_docked_craft(old_size, old_mass);
      carrier.load_docked_craft(dirship);
      carrier_delta = carrier.mass() - old_carrier_mass;
    });
    entity_manager.propagate_ancestor_mass_delta(carrier_id, carrier_delta);
  }
}

}  // namespace

std::expected<UpgradeShipResult, UpgradeError>
upgrade_single_ship(EntityManager& entity_manager, Ship& dirship,
                    const Race& race, const command_t& argv) {
  if (dirship.damage()) {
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
          apply_upgrade_characteristic(candidate, dirship, race, btmpl, argv);
      !ok) {
    return std::unexpected(ok.error());
  }

  const double complex = complexity(candidate);
  if (complex > race.tech() && !race.god()) {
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

  const resource_t newcost =
      race.god() ? 0 : static_cast<resource_t>(cost(candidate));
  const resource_t oldcost = race.god() ? 0 : dirship.build_cost();
  if (newcost < oldcost) {
    return std::unexpected(
        UpgradeError{.reason = UpgradeErrorReason::CannotDowngrade});
  }

  resource_t netcost =
      race.god() ? 0 : SHIP_MODIFICATION_COST_MULTIPLIER * (newcost - oldcost);
  if (!race.god() && netcost == 0) {
    netcost = 1;
  }

  resource_t available = dirship.resource();
  if (dirship.is_landed()) {
    const auto& planet =
        *entity_manager.peek_planet(dirship.storbits(), dirship.pnumorbits());
    available +=
        planet.colony(race.player_id()).commodity(CommodType::RESOURCE);
  } else if (const auto carrier_opt = dirship.destshipno();
             dirship.whatorbits() == ScopeLevel::LEVEL_SHIP && carrier_opt) {
    const auto& carrier = *entity_manager.peek_ship(*carrier_opt);
    if (carrier.owner() == race.player_id()) {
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
