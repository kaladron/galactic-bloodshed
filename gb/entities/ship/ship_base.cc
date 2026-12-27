// SPDX-License-Identifier: Apache-2.0

/// \file ship_base.cc
/// \brief Base Ship domain methods, mass/cost/complexity calculations, and
/// cargo transfers.

module;

import std;

module gb.entities;

double Ship::base_mass() const noexcept {
  return 1.0 + MASS_ARMOR * armor() + MASS_SIZE * shipbody() +
         MASS_HANGAR * max_hangar() +
         MASS_GUNS * primary_battery().mass_contribution() +
         MASS_GUNS * secondary_battery().mass_contribution();
}

double Ship::local_mass() const noexcept {
  return base_mass() + cargo_mass() + data_.crew_mass;
}

namespace ship_detail {

void require_finite_non_negative(double value, std::string_view field) {
  entity_detail::require_finite_non_negative(value,
                                             std::format("Ship {}", field));
}

void require_non_negative(std::int64_t value, std::string_view field) {
  entity_detail::require_non_negative(value, std::format("Ship {}", field));
}

void validate_gun_battery(const GunBattery& battery, std::string_view field) {
  const auto cal = battery.caliber();
  if (cal != guntype_t::NONE && cal != guntype_t::LIGHT &&
      cal != guntype_t::MEDIUM && cal != guntype_t::HEAVY) {
    throw std::invalid_argument(
        std::format("Ship {} has invalid GunBattery caliber", field));
  }
}

void validate_scope_target(ScopeLevel level, std::optional<starnum_t> star,
                           std::optional<planetnum_t> planet,
                           std::optional<shipnum_t> ship,
                           std::string_view context) {
  switch (level) {
    case ScopeLevel::LEVEL_UNIV:
      return;
    case ScopeLevel::LEVEL_STAR:
      if (!star || *star == 0) {
        throw std::invalid_argument(
            std::format("{} LEVEL_STAR requires star >= 1", context));
      }
      return;
    case ScopeLevel::LEVEL_PLAN:
      if (!star || *star == 0 || !planet || *planet == 0) {
        throw std::invalid_argument(std::format(
            "{} LEVEL_PLAN requires star >= 1 and planet >= 1", context));
      }
      return;
    case ScopeLevel::LEVEL_SHIP:
      if (!ship || *ship == 0) {
        throw std::invalid_argument(
            std::format("{} LEVEL_SHIP requires ship >= 1", context));
      }
      return;
  }
  throw std::invalid_argument(
      std::format("{} has invalid ScopeLevel", context));
}

namespace {

void require_valid_frame(const OrbitalFrame& frame) {
  if (const auto* in_star = std::get_if<InStar>(&frame);
      in_star != nullptr && in_star->star < 1) {
    throw std::invalid_argument("Ship InStar orbit requires star >= 1");
  }
}

[[nodiscard]] OrbitalFrame frame_from_struct(const ship_struct& data) {
  switch (data.whatorbits) {
    case ScopeLevel::LEVEL_UNIV:
      if (data.storbits || data.pnumorbits) {
        throw std::invalid_argument(
            "Ship LEVEL_UNIV orbit state is incoherent");
      }
      return DeepSpace{};
    case ScopeLevel::LEVEL_STAR:
      if (!data.storbits || *data.storbits == 0 || data.pnumorbits) {
        throw std::invalid_argument(
            "Ship LEVEL_STAR orbit state is incoherent");
      }
      return InStar{*data.storbits};
    case ScopeLevel::LEVEL_PLAN:
      if (!data.storbits || *data.storbits == 0 || !data.pnumorbits ||
          *data.pnumorbits == 0) {
        throw std::invalid_argument(
            "Ship LEVEL_PLAN orbit state is incoherent");
      }
      return OrbitingPlanet{PlanetId{*data.storbits, *data.pnumorbits}};
    case ScopeLevel::LEVEL_SHIP:
      throw std::invalid_argument(
          "Ship LEVEL_SHIP requires DockState::Berthed");
  }
  throw std::invalid_argument("Ship has invalid whatorbits scope");
}

void write_frame_to_struct(const OrbitalFrame& frame,
                           ship_struct& out) noexcept {
  visit_nothrow(overloaded{
                    [&](const DeepSpace&) {
                      out.whatorbits = ScopeLevel::LEVEL_UNIV;
                      out.storbits = std::nullopt;
                      out.pnumorbits = std::nullopt;
                    },
                    [&](const InStar& s) {
                      out.whatorbits = ScopeLevel::LEVEL_STAR;
                      out.storbits = s.star;
                      out.pnumorbits = std::nullopt;
                    },
                    [&](const OrbitingPlanet& p) {
                      out.whatorbits = ScopeLevel::LEVEL_PLAN;
                      out.storbits = p.planet.star();
                      out.pnumorbits = p.planet.planet();
                    },
                },
                frame);
}

}  // namespace

ShipLocation location_from_struct(const ship_struct& data) {
  switch (data.dock_state) {
    case DockState::Spaceborne:
      return Spaceborne{frame_from_struct(data)};
    case DockState::Moored: {
      const OrbitalFrame frame = frame_from_struct(data);
      if (!data.destshipno || *data.destshipno == 0) {
        throw std::invalid_argument("Moored ship requires destshipno >= 1");
      }
      return Moored{.frame = frame, .partner = *data.destshipno};
    }
    case DockState::Landed:
      if (data.whatorbits != ScopeLevel::LEVEL_PLAN || !data.storbits ||
          *data.storbits == 0 || !data.pnumorbits || *data.pnumorbits == 0) {
        throw std::invalid_argument("Landed ship orbit state is incoherent");
      }
      return Landed{.planet = PlanetId{*data.storbits, *data.pnumorbits},
                    .sector = data.land_coords};
    case DockState::Berthed:
      if (data.whatorbits != ScopeLevel::LEVEL_SHIP) {
        throw std::invalid_argument(
            "Berthed ship requires ScopeLevel::LEVEL_SHIP");
      }
      if (!data.destshipno || *data.destshipno == 0) {
        throw std::invalid_argument("Berthed ship requires destshipno >= 1");
      }
      return Berthed{.carrier = *data.destshipno};
  }
  throw std::invalid_argument("Ship has invalid dock_state");
}

void write_location_to_struct(const ShipLocation& location,
                              ship_struct& out) noexcept {
  visit_nothrow(overloaded{
                    [&](const Spaceborne& s) {
                      out.dock_state = DockState::Spaceborne;
                      write_frame_to_struct(s.frame, out);
                    },
                    [&](const Moored& m) {
                      out.dock_state = DockState::Moored;
                      write_frame_to_struct(m.frame, out);
                      out.destshipno = m.partner;
                    },
                    [&](const Landed& l) {
                      out.dock_state = DockState::Landed;
                      out.whatorbits = ScopeLevel::LEVEL_PLAN;
                      out.storbits = l.planet.star();
                      out.pnumorbits = l.planet.planet();
                      out.land_coords = l.sector;
                    },
                    [&](const Berthed& b) {
                      out.dock_state = DockState::Berthed;
                      out.whatorbits = ScopeLevel::LEVEL_SHIP;
                      out.destshipno = b.carrier;
                    },
                },
                location);
}

void require_valid_destination(const ShipDestination& destination) {
  std::visit(overloaded{
                 [](const NoDestination&) {},
                 [](const StarDestination& s) {
                   if (s.star < 1) {
                     throw std::invalid_argument(
                         "Ship StarDestination requires star >= 1");
                   }
                 },
                 [](const PlanetDestination&) {},
                 [](const ShipTarget& t) {
                   if (t.ship < 1) {
                     throw std::invalid_argument(
                         "Ship ShipTarget requires ship >= 1");
                   }
                 },
             },
             destination);
}

ShipDestination destination_from_struct(const ShipLocation& location,
                                        const ship_struct& data) {
  return std::visit(
      overloaded{
          [&](const Spaceborne&) -> ShipDestination {
            switch (data.whatdest) {
              case ScopeLevel::LEVEL_UNIV:
                if (data.deststar || data.destpnum || data.destshipno) {
                  throw std::invalid_argument(
                      "Ship LEVEL_UNIV destination state is incoherent");
                }
                return NoDestination{};
              case ScopeLevel::LEVEL_STAR:
                if (!data.deststar || *data.deststar == 0 || data.destpnum ||
                    data.destshipno) {
                  throw std::invalid_argument(
                      "Ship LEVEL_STAR destination state is incoherent");
                }
                return StarDestination{*data.deststar};
              case ScopeLevel::LEVEL_PLAN:
                if (!data.deststar || *data.deststar == 0 || !data.destpnum ||
                    *data.destpnum == 0 || data.destshipno) {
                  throw std::invalid_argument(
                      "Ship LEVEL_PLAN destination state is incoherent");
                }
                return PlanetDestination{
                    PlanetId{*data.deststar, *data.destpnum}};
              case ScopeLevel::LEVEL_SHIP:
                if (!data.destshipno || *data.destshipno == 0 ||
                    data.deststar || data.destpnum) {
                  throw std::invalid_argument(
                      "Ship LEVEL_SHIP destination state is incoherent");
                }
                return ShipTarget{*data.destshipno};
            }
            throw std::invalid_argument("Ship has invalid whatdest scope");
          },
          [&](const Landed& landed) -> ShipDestination {
            if (data.whatdest == ScopeLevel::LEVEL_UNIV && !data.deststar &&
                !data.destpnum && !data.destshipno) {
              return NoDestination{};
            }
            if (data.whatdest == ScopeLevel::LEVEL_PLAN &&
                data.deststar == landed.planet.star() &&
                data.destpnum == landed.planet.planet() && !data.destshipno) {
              return NoDestination{};
            }
            throw std::invalid_argument(
                "Landed ship destination state is incoherent");
          },
          [&](const Moored&) -> ShipDestination {
            if ((data.whatdest != ScopeLevel::LEVEL_UNIV &&
                 data.whatdest != ScopeLevel::LEVEL_SHIP) ||
                data.deststar || data.destpnum) {
              throw std::invalid_argument(
                  "Moored ship destination state is incoherent");
            }
            return NoDestination{};
          },
          [&](const Berthed&) -> ShipDestination {
            if ((data.whatdest != ScopeLevel::LEVEL_UNIV &&
                 data.whatdest != ScopeLevel::LEVEL_SHIP) ||
                data.deststar || data.destpnum) {
              throw std::invalid_argument(
                  "Berthed ship destination state is incoherent");
            }
            return NoDestination{};
          },
      },
      location);
}

void write_destination_to_struct(const ShipLocation& location,
                                 const ShipDestination& destination,
                                 ship_struct& out) noexcept {
  visit_nothrow(overloaded{
                    [&](const Spaceborne&) {
                      visit_nothrow(overloaded{
                                        [&](const NoDestination&) {
                                          out.whatdest = ScopeLevel::LEVEL_UNIV;
                                          out.deststar = std::nullopt;
                                          out.destpnum = std::nullopt;
                                          out.destshipno = std::nullopt;
                                        },
                                        [&](const StarDestination& s) {
                                          out.whatdest = ScopeLevel::LEVEL_STAR;
                                          out.deststar = s.star;
                                          out.destpnum = std::nullopt;
                                          out.destshipno = std::nullopt;
                                        },
                                        [&](const PlanetDestination& p) {
                                          out.whatdest = ScopeLevel::LEVEL_PLAN;
                                          out.deststar = p.planet.star();
                                          out.destpnum = p.planet.planet();
                                          out.destshipno = std::nullopt;
                                        },
                                        [&](const ShipTarget& t) {
                                          out.whatdest = ScopeLevel::LEVEL_SHIP;
                                          out.deststar = std::nullopt;
                                          out.destpnum = std::nullopt;
                                          out.destshipno = t.ship;
                                        },
                                    },
                                    destination);
                    },
                    [&](const Landed& landed) {
                      out.whatdest = ScopeLevel::LEVEL_PLAN;
                      out.deststar = landed.planet.star();
                      out.destpnum = landed.planet.planet();
                      out.destshipno = std::nullopt;
                    },
                    [&](const Moored&) {
                      out.whatdest = ScopeLevel::LEVEL_SHIP;
                      out.deststar = std::nullopt;
                      out.destpnum = std::nullopt;
                    },
                    [&](const Berthed&) {
                      out.whatdest = ScopeLevel::LEVEL_SHIP;
                      out.deststar = std::nullopt;
                      out.destpnum = std::nullopt;
                    },
                },
                location);
}

ship_size_t calculate_hull_size(const HullSpec& spec) noexcept {
  const double calculated =
      1.0 + SIZE_GUNS * static_cast<double>(spec.primary_guns) +
      SIZE_GUNS * static_cast<double>(spec.secondary_guns) +
      SIZE_CREW * spec.max_crew + SIZE_RESOURCE * spec.max_resource +
      SIZE_FUEL * spec.max_fuel + SIZE_DESTRUCT * spec.max_destruct +
      spec.max_hangar;
  return static_cast<ship_size_t>(std::floor(calculated));
}

}  // namespace ship_detail

void Ship::validate_numeric_invariants() const {
  ship_detail::require_non_negative(data_.owner.value, "owner");
  entity_detail::require_positive(data_.governor, "Ship governor");
  for (const auto& [value, name] :
       std::array<std::pair<double, std::string_view>, 7>{
           {{data_.fuel, "fuel"},
            {data_.max_fuel, "max_fuel"},
            {data_.crew_mass, "crew_mass"},
            {data_.carried_mass, "carried_mass"},
            {data_.base_mass, "base_mass"},
            {data_.tech, "tech"},
            {data_.complexity, "complexity"}}}) {
    ship_detail::require_finite_non_negative(value, name);
  }
  for (const auto& [value, name] :
       std::array<std::pair<std::int64_t, std::string_view>, 17>{
           {{data_.armor, "armor"},
            {data_.size, "size"},
            {data_.build_cost, "build_cost"},
            {data_.max_crew, "max_crew"},
            {data_.max_resource, "max_resource"},
            {data_.max_destruct, "max_destruct"},
            {data_.max_hangar, "max_hangar"},
            {data_.destruct, "destruct"},
            {data_.resource, "resource"},
            {data_.popn, "popn"},
            {data_.troops, "troops"},
            {data_.crystals, "crystals"},
            {data_.hangar, "hangar"},
            {data_.cew, "cew"},
            {data_.cew_range, "cew_range"},
            {data_.fire_laser, "fire_laser"},
            {data_.retaliate, "retaliate"}}}) {
    ship_detail::require_non_negative(value, name);
  }
}

void Ship::validate_equipment_invariants() const {
  ship_detail::validate_gun_battery(data_.primary_battery, "primary_battery");
  ship_detail::validate_gun_battery(data_.secondary_battery,
                                    "secondary_battery");
  if (data_.mounted && !data_.mount) {
    throw std::invalid_argument(
        "Ship cannot have warp crystal mounted without a crystal mount");
  }
  if (data_.protect.on != data_.protect.ship.has_value()) {
    throw std::invalid_argument(
        "Ship protect.on must match protect.ship presence");
  }
  if (data_.protect.ship && *data_.protect.ship == 0) {
    throw std::invalid_argument("Ship protect.ship must be >= 1");
  }
}

void Ship::validate_spatial_invariants() const {
  std::visit(
      overloaded{
          [](const Spaceborne& s) {
            ship_detail::require_valid_frame(s.frame);
          },
          [](const Moored& m) {
            ship_detail::require_valid_frame(m.frame);
            if (m.partner < 1) {
              throw std::invalid_argument("Moored ship requires partner >= 1");
            }
          },
          [](const Landed&) {},
          [](const Berthed& b) {
            if (b.carrier < 1) {
              throw std::invalid_argument("Berthed ship requires carrier >= 1");
            }
          },
      },
      location_);
  ship_detail::require_valid_destination(destination_);
  if (!std::holds_alternative<Spaceborne>(location_) &&
      !std::holds_alternative<NoDestination>(destination_)) {
    throw std::invalid_argument(
        "Non-spaceborne ship must not carry a navigation destination");
  }
}

void Ship::validate_subclass_invariants() const {
  if (!std::holds_alternative<std::monostate>(data_.special)) {
    throw std::invalid_argument("Standard Ship payload must be std::monostate");
  }
}

void Ship::validate_invariants() const {
  validate_ship_type(data_.type);
  validate_ship_type(data_.build_type, "Ship build_type");
  validate_numeric_invariants();
  validate_equipment_invariants();
  validate_spatial_invariants();
  validate_subclass_invariants();
}

void Ship::adjust_crew_mass(population_t signed_delta,
                            double race_mass) noexcept {
  if (data_.popn == 0 && data_.troops == 0) {
    data_.crew_mass = 0.0;
    return;
  }
  const double unit = ship_detail::sanitize_non_negative_double(race_mass);
  data_.crew_mass =
      std::max(0.0, data_.crew_mass + static_cast<double>(signed_delta) * unit);
}

ship_size_t Ship::calculate_size() const noexcept {
  return ship_detail::calculate_hull_size({
      .primary_guns = primary_battery().count(),
      .secondary_guns = secondary_battery().count(),
      .max_crew = max_crew(),
      .max_resource = max_resource(),
      .max_fuel = max_fuel(),
      .max_destruct = max_destruct(),
      .max_hangar = max_hangar(),
  });
}

void Ship::recalculate_hull_stats(bool free_build) {
  data_.size = calculate_size();
  data_.base_mass = base_mass();
  data_.build_cost = free_build ? 0 : ::cost(*this);
  data_.complexity = ::complexity(*this);
}

namespace {

// Widens each factor to double before multiplying so integer operands (such as
// cew * cew_range) cannot overflow in a narrower type regardless of ordering.
template <typename... Factors>
[[nodiscard]] constexpr double scale_cost(double weight,
                                          Factors... factors) noexcept {
  return weight * (static_cast<double>(factors) * ...);
}

}  // namespace

double raw_cost(const Ship& s) {
  /* compute how much it costs to build this ship */
  auto factor = static_cast<double>(ship_template(s.build_type()).build_cost);
  factor += scale_cost(GUN_COST, s.primary_battery().count());
  factor += scale_cost(GUN_COST, s.secondary_battery().count());
  factor += scale_cost(CREW_COST, s.max_crew());
  factor += scale_cost(CARGO_COST, s.max_resource());
  factor += scale_cost(FUEL_COST, s.max_fuel());
  factor += scale_cost(AMMO_COST, s.max_destruct());
  const double max_speed = s.max_speed().as_double();
  factor += SPEED_COST * max_speed * std::sqrt(max_speed);
  factor += scale_cost(HANGAR_COST, s.max_hangar());
  const double armor = s.armor();
  factor += ARMOR_COST * armor * std::sqrt(armor);
  factor += scale_cost(CEW_COST, s.cew(), s.cew_range());
  /* additional advantages/disadvantages */

  double advantage = 0.0;
  advantage += 0.5 * !!s.hyper_drive().has;
  advantage += 0.5 * !!s.laser();
  advantage += 0.5 * !!s.cloak();
  advantage += 0.5 * !!s.mount();

  return factor * std::sqrt(1.0 + advantage);
}

resource_t cost(const Ship& s) {
  return saturate_trunc<resource_t>(raw_cost(s));
}

namespace {

/**
 * Accumulates advantage and disadvantage scores for ship customization.
 *
 * For each ship stat, compares the actual value against the baseline template.
 * Stats above baseline contribute to advantage; stats below contribute to
 * disadvantage.
 */
class SystemCost {
public:
  /**
   * Add a stat comparison to the running totals.
   *
   * @param value The ship's actual stat value.
   * @param base The baseline value from ShipTemplate.
   */
  void add(double value, double base) {
    const double ratio = ((value + 1.0) / (base + 1.0)) - 1.0;
    if (ratio >= 0.0) {
      advantage_ += ratio;
    } else {
      disadvantage_ -= ratio;
    }
  }

  [[nodiscard]] std::pair<double, double> get() const {
    return {advantage_, disadvantage_};
  }

private:
  double advantage_ = 0.0;
  double disadvantage_ = 0.0;
};

template <typename StockT, typename CapT>
[[nodiscard]] constexpr std::int64_t
clamp_cargo_transfer(std::int64_t requested, StockT available_stock,
                     StockT current_dest, CapT max_dest,
                     bool unlimited_dest = false) noexcept {
  const auto avail = static_cast<std::int64_t>(available_stock);
  if (requested <= 0 || avail <= 0) return 0;
  const auto cur = static_cast<std::int64_t>(current_dest);
  const auto max_cap = static_cast<std::int64_t>(max_dest);
  const std::int64_t capacity =
      unlimited_dest ? avail : std::max<std::int64_t>(0, max_cap - cur);
  return std::max<std::int64_t>(0, std::min({requested, avail, capacity}));
}

[[nodiscard]] std::int64_t
compute_cargo_transfer_amount(const Ship& src, const Ship& dst,
                              ShipCargoType cargo,
                              std::int64_t amount) noexcept {
  switch (cargo) {
    case ShipCargoType::Resource:
      return clamp_cargo_transfer(amount, src.resource(), dst.resource(),
                                  dst.max_resource_capacity(),
                                  dst.can_strap_cargo_to_hull());
    case ShipCargoType::Destruct:
      return clamp_cargo_transfer(amount, src.destruct(), dst.destruct(),
                                  dst.max_destruct_capacity());
    case ShipCargoType::Fuel:
      return (amount <= 0) ? 0
                           : std::min({amount, src.fuel_units(),
                                       dst.available_fuel_capacity()});
    case ShipCargoType::Crystal:
      return clamp_cargo_transfer(amount, src.crystals(), dst.crystals(),
                                  dst.max_crystals_capacity());
    case ShipCargoType::Crew:
      return clamp_cargo_transfer(amount, src.popn(), dst.popn(),
                                  dst.available_crew());
    case ShipCargoType::Troops:
      return clamp_cargo_transfer(amount, src.troops(), dst.troops(),
                                  dst.available_mil());
  }
  return 0;
}

}  // namespace

/**
 * Calculates the complexity of a ship design.
 *
 * Complexity determines whether a race can build a customized ship design.
 * If complexity(ship) > race.tech, the ship cannot be built. It's also used
 * for sorting ships in display order.
 *
 * The algorithm compares the ship's stats against the base ShipTemplate:
 * - Stats above baseline accumulate as "advantage" (linear growth)
 * - Stats below baseline accumulate as "disadvantage" (exponential decay
 * penalty)
 *
 * These are combined into a deviation score, normalized by the ship's base tech
 * requirement (higher tech ships tolerate more customization), then squared to
 * make large deviations exponentially more expensive.
 *
 * A ship with no modifications returns exactly its base tech requirement.
 * Upgrades increase complexity; downgrades slightly decrease it.
 *
 * @param s The Ship object for which the complexity is calculated.
 * @return The complexity value of the ship.
 */
double complexity(const Ship& s) {
  const auto& tmpl = ship_template(s.build_type());
  SystemCost cost;

  cost.add(s.primary_battery().count(), tmpl.has_primary() ? tmpl.max_guns : 0);
  cost.add(s.secondary_battery().count(),
           tmpl.has_secondary() ? tmpl.max_guns : 0);
  cost.add(s.max_crew(), tmpl.max_crew);
  cost.add(s.max_resource(), tmpl.max_resource);
  cost.add(s.max_fuel(), tmpl.max_fuel);
  cost.add(s.max_destruct(), tmpl.max_destruct);
  cost.add(s.max_speed().as_double(), tmpl.base_speed.as_double());
  cost.add(s.max_hangar(), tmpl.max_hangar);
  cost.add(s.armor(), tmpl.base_armor);

  const double base_tech = tmpl.base_tech;
  const auto [advantage, disadvantage] = cost.get();

  // Combine advantage and disadvantage into a single deviation score.
  // Result is 1.0 for unmodified ships, >1.0 for upgrades, <1.0 for downgrades.
  const double combined_deviation =
      std::sqrt((1.0 + advantage) * std::exp(-disadvantage / 10.0));

  // Normalize by base tech (higher tech ships tolerate more customization).
  const double normalized_deviation =
      (COMPLEXITY_FACTOR * (combined_deviation - 1.0) /
       std::sqrt(base_tech + 1.0)) +
      1.0;

  // Square to make large deviations exponentially more expensive.
  const double complexity_multiplier =
      normalized_deviation * normalized_deviation;

  return complexity_multiplier * base_tech;
}

void Ship::initialize_constructed_state(const Race& race, governor_t gov,
                                        double load_fuel,
                                        population_t load_crew) {
  data_.speed = max_speed_capacity();
  data_.owner = race.player_id();
  data_.governor = gov;
  admin_override_fuel(race.god() ? max_fuel_capacity() : load_fuel);
  data_.popn = race.god() ? max_crew_capacity() : load_crew;
  if (race.god()) {
    data_.resource = max_resource_capacity();
    data_.destruct = max_destruct_capacity();
    data_.mounted = data_.mount;
  }
  data_.alive = true;
  data_.active = true;
  data_.protect.retaliate = active_guns() > 0;
  admin_override_damage(race.god() ? 0 : get_template().base_damage.value());
  data_.retaliate = active_guns();
  sync_crew_mass(race.mass());
  data_.carried_mass = 0.0;
  if (data_.type != ShipType::OTYPE_TOXWC) {
    data_.special = default_special_data(data_.type, race.player_id());
  }
}

/// Determine whether the ship crashed or not.
std::tuple<bool, int>
Ship::roll_landing_crash(const double required_fuel) const noexcept {
  // Crash from insufficient fuel.
  if (fuel() < required_fuel) return {true, 0};

  // Damaged ships stand of chance of crash landing.
  if (auto roll = uniform_rand(1, 100); roll <= damage()) return {true, roll};

  // No crash.
  return {false, 0};
}

std::int64_t Ship::transfer_cargo_to(Ship& destination, ShipCargoType cargo,
                                     std::int64_t amount,
                                     double race_mass) noexcept {
  const auto to_transfer =
      compute_cargo_transfer_amount(*this, destination, cargo, amount);
  if (to_transfer <= 0) return 0;

  switch (cargo) {
    case ShipCargoType::Resource:
      consume_resource(to_transfer);
      destination.add_resource(to_transfer);
      break;
    case ShipCargoType::Destruct:
      consume_destruct(to_transfer);
      destination.add_destruct(to_transfer);
      break;
    case ShipCargoType::Fuel:
      consume_fuel(static_cast<double>(to_transfer));
      destination.add_fuel(static_cast<double>(to_transfer));
      break;
    case ShipCargoType::Crystal:
      consume_crystals(to_transfer);
      destination.add_crystals(to_transfer);
      break;
    case ShipCargoType::Crew:
      remove_popn(to_transfer, race_mass);
      destination.add_popn(to_transfer, race_mass);
      break;
    case ShipCargoType::Troops:
      remove_troops(to_transfer, race_mass);
      destination.add_troops(to_transfer, race_mass);
      break;
  }
  return to_transfer;
}

/*
 * range of telescopes, ground or space, given race and ship
 */
double tele_range(ShipType type, double tech) {
  if (type == ShipType::OTYPE_GTELE)
    return std::log1p(tech) * 400 + SYSTEMSIZE / 8;

  return std::log1p(tech) * 1500 + SYSTEMSIZE / 3;
}

double Ship::tele_range() const noexcept {
  return ::tele_range(type(), tech());
}

double Ship::refuel_from_gas_giant(const Planet& planet) {
  if (std::holds_alternative<Landed>(location()) ||
      planet.type() != PlanetType::GASGIANT) {
    return 0.0;
  }

  double fadd = FUEL_GAS_ADD;
  if (type() == ShipType::STYPE_TANKER) {
    fadd = FUEL_GAS_ADD_TANKER;
  } else if (type() == ShipType::STYPE_HABITAT) {
    fadd = FUEL_GAS_ADD_HABITAT;
  }
  const double capacity = static_cast<double>(max_fuel_capacity()) - fuel();
  const double added = std::clamp(fadd, 0.0, std::max(0.0, capacity));
  if (added > 0.0) {
    add_fuel(added);
  }
  return added;
}

bool Ship::process_radiation(bool update, double race_mass) {
  if (rad() == 0) {
    return true;
  }
  bool is_mobile = true;
  /* irradiated ships are immobile if radiation check fails */
  if (success(rad())) {
    is_mobile = false;
  }
  if (update) {
    auto new_popn = round_rand(popn(), 0.80);
    auto new_troops = round_rand(troops(), 0.80);
    apply_casualties(popn() - new_popn, troops() - new_troops, race_mass);
    const int repair_amt = (rad() >= REPAIR_RATE)
                               ? uniform_rand<int>(0, REPAIR_RATE)
                               : uniform_rand(0, rad().value());
    repair_radiation(repair_amt);
  }
  return is_mobile;
}

bool Ship::prepare_for_flight(bool update, double race_mass) {
  /* ship is active */
  set_active(true);

  if (owner() == 0) {
    mark_destroyed();
  }

  if (!alive()) {
    return false;
  }

  /* repair radiation & check mobility */
  set_active(process_radiation(update, race_mass));

  if (!popn() && max_crew_capacity() &&
      std::holds_alternative<Spaceborne>(location())) {
    clear_destination();
  }

  return true;
}

int Ship::repair_hull(segments_t segments, bool docked_at_station) noexcept {
  if (damage() == 0 || segments <= 0) {
    return 0;
  }
  double maxrep = REPAIR_RATE / static_cast<double>(segments);
  const bool free_repair = can_repair() || docked_at_station;
  resource_t cost = 0;
  if (!free_repair) {
    if (max_crew_capacity() == 0) {
      return 0;
    }
    maxrep *= crew_ratio();
    cost = static_cast<resource_t>(0.005 * maxrep *
                                   static_cast<double>(effective_cost()));
  }

  resource_t used = cost;
  int drep = static_cast<int>(maxrep);
  if (cost > resource()) {
    drep = static_cast<int>(
        maxrep * (static_cast<double>(resource()) / static_cast<double>(cost)));
    used = resource();
  }
  if (drep <= 0) {
    return 0;
  }
  consume_resource(used);
  const damage_t prev_damage = damage();
  repair_damage(drep);
  return prev_damage.value() - damage().value();
}

resource_t Ship::produce_ordnance(double owner_tech, resource_t max_output) {
  if (max_output <= 0 || crew_ratio() <= 0.0 || hull_efficiency() <= 0.0) {
    return 0;
  }
  const auto clamp_batches = [](double x) -> resource_t {
    return x > 0.0 ? saturate_trunc<resource_t>(x) : 0;
  };
  const resource_t max_by_tech = clamp_batches(owner_tech / 2.0);
  const resource_t max_by_res = resource() / RES_COST_WPLANT;
  const resource_t max_by_fuel =
      clamp_batches((fuel() + FUEL_EPSILON) / FUEL_COST_WPLANT);
  const resource_t cap =
      std::min({max_output, max_by_tech, max_by_res, max_by_fuel});
  if (cap <= 0) {
    return 0;
  }

  const double available_batches = std::min(
      static_cast<double>(resource()) / static_cast<double>(RES_COST_WPLANT),
      (fuel() + FUEL_EPSILON) / FUEL_COST_WPLANT);
  auto rate = round_rand<resource_t>(available_batches * hull_efficiency() *
                                     crew_ratio());
  rate = std::min(rate, cap);
  if (rate <= 0) {
    return 0;
  }

  consume_resource(rate * RES_COST_WPLANT);
  consume_fuel(static_cast<double>(rate) * FUEL_COST_WPLANT);
  return rate;
}

resource_t Ship::synthesize_habitat_resources() noexcept {
  if (!on() || max_crew_capacity() == 0) {
    return 0;
  }
  constexpr double fuel_per_resource = 1.0 / HABITAT_PROD_RATE;
  const double max_fuel_usable = fuel() * crew_ratio() * hull_efficiency();
  const auto added =
      std::min(static_cast<resource_t>(max_fuel_usable / fuel_per_resource),
               available_resource_capacity());
  if (added <= 0) {
    return 0;
  }
  consume_fuel(fuel_per_resource * static_cast<double>(added));
  add_resource(added);
  return added;
}

population_t Ship::breed_crew(double birthrate, double race_mass) {
  if (max_crew_capacity() == 0 || popn() <= 0 || !(birthrate > 0.0)) {
    return 0;
  }
  const population_t before = popn();
  add_popn(round_rand(before, birthrate), race_mass);
  return popn() - before;
}

void Ship::recharge_divine_supplies() noexcept {
  data_.fuel = static_cast<double>(max_fuel_capacity());
  data_.destruct = max_destruct_capacity();
  data_.resource = max_resource_capacity();
}

DamageResult Ship::apply_supernova_damage(int nova_stage,
                                          segments_t segments) noexcept {
  if (nova_stage <= 0 || segments <= 0) {
    return {
        .damage_applied = Percentage{},
        .new_damage = data_.damage,
        .destroyed = (data_.damage >= 100),
    };
  }
  const unsigned long denom =
      (static_cast<unsigned long>(effective_armor()) + 1UL) *
      static_cast<unsigned long>(segments);
  const int dmg = static_cast<int>(std::min<unsigned long>(
      100UL, (5UL * static_cast<unsigned long>(nova_stage)) / denom));
  return apply_damage(dmg);
}
