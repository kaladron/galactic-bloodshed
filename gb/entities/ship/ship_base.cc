// SPDX-License-Identifier: Apache-2.0

/// \file ship_base.cc
/// \brief Base Ship domain methods, mass/cost/complexity calculations, and
/// cargo transfers.

module;

import std;

module gb.entities;

double Ship::base_mass() const noexcept {
  return 1.0 + MASS_ARMOR * armor() + MASS_SIZE * shipbody() +
         MASS_HANGER * max_hanger() +
         MASS_GUNS * primary_battery().mass_contribution() +
         MASS_GUNS * secondary_battery().mass_contribution();
}

double Ship::local_mass() const noexcept {
  return base_mass() + cargo_mass() + data_.crew_mass;
}

namespace ship_detail {

void require_finite_non_negative(double value, std::string_view field) {
  if (!std::isfinite(value) || value < 0.0) {
    throw std::invalid_argument(std::format(
        "Ship {} must be finite and >= 0.0 (got {})", field, value));
  }
}

void require_non_negative(std::int64_t value, std::string_view field) {
  if (value < 0) {
    throw std::invalid_argument(
        std::format("Ship {} must be >= 0 (got {})", field, value));
  }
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

}  // namespace ship_detail

void Ship::validate_numeric_invariants() const {
  if (data_.owner < 0) {
    throw std::invalid_argument(
        std::format("Ship owner must be >= 0 (got {})", data_.owner));
  }
  if (data_.governor < 1) {
    throw std::invalid_argument(
        std::format("Ship governor must be >= 1 (got {})", data_.governor));
  }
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
            {data_.max_hanger, "max_hanger"},
            {data_.destruct, "destruct"},
            {data_.resource, "resource"},
            {data_.popn, "popn"},
            {data_.troops, "troops"},
            {data_.crystals, "crystals"},
            {data_.hanger, "hanger"},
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
  switch (data_.whatorbits) {
    case ScopeLevel::LEVEL_UNIV:
      if (data_.storbits || data_.pnumorbits ||
          data_.dock_state == DockState::Landed) {
        throw std::invalid_argument(
            "Ship LEVEL_UNIV orbit state is incoherent");
      }
      break;
    case ScopeLevel::LEVEL_STAR:
      if (!data_.storbits || *data_.storbits == 0 || data_.pnumorbits ||
          data_.dock_state == DockState::Landed) {
        throw std::invalid_argument(
            "Ship LEVEL_STAR orbit state is incoherent");
      }
      break;
    case ScopeLevel::LEVEL_PLAN:
      if (!data_.storbits || *data_.storbits == 0 || !data_.pnumorbits ||
          *data_.pnumorbits == 0) {
        throw std::invalid_argument(
            "Ship LEVEL_PLAN orbit state is incoherent");
      }
      break;
    case ScopeLevel::LEVEL_SHIP:
      if (data_.dock_state != DockState::Docked) {
        throw std::invalid_argument(
            "Ship LEVEL_SHIP requires DockState::Docked");
      }
      break;
    default:
      throw std::invalid_argument("Ship has invalid whatorbits scope");
  }
  if (data_.dock_state == DockState::Docked &&
      (!data_.destshipno || *data_.destshipno == 0)) {
    throw std::invalid_argument("Docked ship requires destshipno >= 1");
  }
  ship_detail::validate_scope_target(data_.whatdest, data_.deststar,
                                     data_.destpnum, data_.destshipno,
                                     "Ship whatdest");
}

void Ship::validate_subclass_invariants() const {
  if (!std::holds_alternative<std::monostate>(data_.special)) {
    throw std::invalid_argument("Standard Ship payload must be std::monostate");
  }
}

void Ship::validate_invariants() const {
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
  const double unit = sanitize_non_negative_double(race_mass);
  data_.crew_mass =
      std::max(0.0, data_.crew_mass + static_cast<double>(signed_delta) * unit);
}

ship_size_t Ship::calculate_hull_size(gun_count_t primary_guns,
                                      gun_count_t secondary_guns,
                                      population_t max_crew,
                                      resource_t max_resource, fuel_t max_fuel,
                                      resource_t max_destruct,
                                      hangar_t max_hanger) noexcept {
  const double calculated =
      1.0 + SIZE_GUNS * static_cast<double>(primary_guns) +
      SIZE_GUNS * static_cast<double>(secondary_guns) + SIZE_CREW * max_crew +
      SIZE_RESOURCE * max_resource + SIZE_FUEL * max_fuel +
      SIZE_DESTRUCT * max_destruct + max_hanger;
  return static_cast<ship_size_t>(std::floor(calculated));
}

ship_size_t Ship::calculate_size() const noexcept {
  return calculate_hull_size(
      primary_battery().count(), secondary_battery().count(), max_crew(),
      max_resource(), max_fuel(), max_destruct(), max_hanger());
}

void Ship::recalculate_hull_stats(bool free_build) noexcept {
  data_.size = calculate_size();
  data_.base_mass = base_mass();
  data_.build_cost = free_build ? 0 : ::cost(*this);
  data_.complexity = ::complexity(*this);
}

resource_t cost(const Ship& s) {
  /* compute how much it costs to build this ship */
  double factor = 0.0;
  factor += static_cast<double>(ship_template(s.build_type()).build_cost);
  factor += GUN_COST * static_cast<double>(s.primary_battery().count());
  factor += GUN_COST * static_cast<double>(s.secondary_battery().count());
  factor += CREW_COST * static_cast<double>(s.max_crew());
  factor += CARGO_COST * static_cast<double>(s.max_resource());
  factor += FUEL_COST * static_cast<double>(s.max_fuel());
  factor += AMMO_COST * static_cast<double>(s.max_destruct());
  factor += SPEED_COST * static_cast<double>(s.max_speed()) *
            std::sqrt(static_cast<double>(s.max_speed()));
  factor += HANGER_COST * static_cast<double>(s.max_hanger());
  factor += ARMOR_COST * static_cast<double>(s.armor()) *
            std::sqrt(static_cast<double>(s.armor()));
  factor += CEW_COST * static_cast<double>(s.cew() * s.cew_range());
  /* additional advantages/disadvantages */

  double advantage = 0.0;
  advantage += 0.5 * !!s.hyper_drive().has;
  advantage += 0.5 * !!s.laser();
  advantage += 0.5 * !!s.cloak();
  advantage += 0.5 * !!s.mount();

  factor *= std::sqrt(1.0 + advantage);
  return static_cast<resource_t>(factor);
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
  void add(int value, int base) {
    const double ratio = ((static_cast<double>(value) + 1.0) /
                          (static_cast<double>(base) + 1.0)) -
                         1.0;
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
  cost.add(s.max_speed(), tmpl.base_speed);
  cost.add(s.max_hanger(), tmpl.max_hangar);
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
  admin_override_damage(race.god() ? damage_t{0} : get_template().base_damage);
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
  if (is_landed() || planet.type() != PlanetType::GASGIANT) {
    return 0.0;
  }

  double fadd = 0.0;
  switch (type()) {
    case ShipType::STYPE_TANKER:
      fadd = FUEL_GAS_ADD_TANKER;
      break;
    case ShipType::STYPE_HABITAT:
      fadd = FUEL_GAS_ADD_HABITAT;
      break;
    default:
      fadd = FUEL_GAS_ADD;
      break;
  }
  const double capacity = static_cast<double>(max_fuel_capacity()) - fuel();
  const double added = std::clamp(fadd, 0.0, std::max(0.0, capacity));
  if (added > 0.0) {
    add_fuel(added);
  }
  return added;
}

bool Ship::process_radiation(bool update, double race_mass) {
  if (!rad()) {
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

  if (!popn() && max_crew_capacity() && !docked()) {
    clear_destination();
  }

  return true;
}

int Ship::repair_hull(segments_t segments, bool docked_at_station) noexcept {
  if (!damage() || segments <= 0) {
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
  const auto clamp_batches = [](double x) noexcept -> resource_t {
    if (!(x > 0.0)) {
      return 0;
    }
    constexpr auto max_d =
        static_cast<double>(std::numeric_limits<resource_t>::max());
    return (x >= max_d) ? std::numeric_limits<resource_t>::max()
                        : static_cast<resource_t>(std::floor(x));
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
        .damage_applied = 0,
        .new_damage = data_.damage,
        .destroyed = (data_.damage >= 100),
    };
  }
  const unsigned long denom =
      static_cast<unsigned long>(effective_armor() + 1) *
      static_cast<unsigned long>(segments);
  const int dmg = static_cast<int>(std::min<unsigned long>(
      100UL, (5UL * static_cast<unsigned long>(nova_stage)) / denom));
  return apply_damage(dmg);
}
