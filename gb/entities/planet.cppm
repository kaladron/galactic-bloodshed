// SPDX-License-Identifier: Apache-2.0

/// \file planet.cppm
/// \brief Module interface partition for Planet entity, routes, and planetary
/// exploration models.

export module gb.entities:planet;

import :race;
import :rand;
import :types;
import :tweakables;
import std;

export class Star;
export class Planet;
export class Sector;
export class SectorMap;
export struct PlanetPersistence;

/// Returns the single-character map symbol for a PlanetType.
export constexpr char planet_type_symbol(PlanetType type) noexcept {
  switch (type) {
    case PlanetType::EARTH:
      return '@';
    case PlanetType::ASTEROID:
      return 'o';
    case PlanetType::MARS:
      return 'O';
    case PlanetType::ICEBALL:
      return '#';
    case PlanetType::GASGIANT:
      return '~';
    case PlanetType::WATER:
      return '.';
    case PlanetType::FOREST:
      return ')';
    case PlanetType::DESERT:
      return '-';
  }
  std::unreachable();
}

export template <typename T>
  requires(!std::same_as<T, PlanetType>)
constexpr char
    planet_type_symbol(T) = delete ("planet_type_symbol() requires PlanetType");

/// Set of commodities selected for loading or unloading on a shipping route.
export struct CommodityManifest {
  bool fuel{false};       ///< Fuel commodity
  bool destruct{false};   ///< Destructive potential commodity
  bool resources{false};  ///< Minerals / resources commodity
  bool crystals{false};   ///< Power crystals commodity

  /// Parse commodity character flags ('f', 'd', 'r', 'x') into a manifest.
  [[nodiscard]] static constexpr CommodityManifest
  parse(std::string_view flags) noexcept {
    CommodityManifest manifest{};
    for (char c : flags) {
      if (c == 'f') manifest.fuel = true;
      if (c == 'd') manifest.destruct = true;
      if (c == 'r') manifest.resources = true;
      if (c == 'x') manifest.crystals = true;
    }
    return manifest;
  }

  /// Format as a compact string containing only active commodity flags.
  [[nodiscard]] std::string format_compact() const {
    std::string flags = fuel ? "f" : "";
    if (destruct) flags += 'd';
    if (resources) flags += 'r';
    if (crystals) flags += 'x';
    return flags;
  }

  /// Returns whether any commodity is selected.
  [[nodiscard]] constexpr bool any() const noexcept {
    return fuel || destruct || resources || crystals;
  }

  [[nodiscard]] bool
  operator==(const CommodityManifest&) const noexcept = default;
};

/// Pure aggregate storage record for an automated shipping route.
export struct route_struct {
  bool active{false};
  std::optional<planet_target_struct> destination;
  CommodityManifest load{};
  CommodityManifest unload{};
  Coordinates landing_coords{0, 0};

  [[nodiscard]] constexpr bool
  operator==(const route_struct&) const noexcept = default;
};

/// Kind of active dispersed atmospheric canister effect on a planet.
export enum class AtmosphericEffectKind {
  Dust,
  Greenhouse,
};

/// Pure aggregate storage record for an active dispersed atmospheric canister
/// effect on a planet (`0 <= age < DISSIPATE`).
export struct atmospheric_effect_struct {
  AtmosphericEffectKind kind{AtmosphericEffectKind::Dust};
  int age{0};

  [[nodiscard]] constexpr bool
  operator==(const atmospheric_effect_struct&) const noexcept = default;
};

/// Summary of active dispersed atmospheric canister effects on a planet
/// (intentionally omits per-effect remaining-update timers for fog-of-war).
export struct AtmosphericEffectsSummary {
  int dust_count{0};
  int greenhouse_count{0};
  temp_delta_t temp_modifier{0};

  [[nodiscard]] constexpr bool empty() const noexcept {
    return dust_count == 0 && greenhouse_count == 0;
  }

  [[nodiscard]] constexpr bool
  operator==(const AtmosphericEffectsSummary&) const noexcept = default;
};

/// Result of advancing a planet's active atmospheric effects by one full turn
/// update.
export struct AtmosphericTickResult {
  temp_delta_t temp_modifier{0};
  int dust_dissipated{0};
  int greenhouse_dissipated{0};

  [[nodiscard]] constexpr bool
  operator==(const AtmosphericTickResult&) const noexcept = default;
};

/// Declarative specification for configuring a planetary shipping route.
export struct ShippingRouteSpec {
  bool active{false};
  std::optional<PlanetTarget> destination;
  CommodityManifest load{};
  CommodityManifest unload{};
  Coordinates landing_coords{0, 0};

  [[nodiscard]] constexpr bool
  operator==(const ShippingRouteSpec&) const noexcept = default;
};

/// Automated merchant shipping route parameters (`1..MAX_ROUTES`).
/// Wraps pure-aggregate `route_struct` and is mutated exclusively through
/// `Planet` so sector landing coordinates and sparse-route pruning invariants
/// are always preserved.
export class ShippingRoute {
  friend class Colony;
  friend class Planet;
  friend struct PlanetPersistence;

public:
  constexpr ShippingRoute() noexcept = default;

  [[nodiscard]] constexpr bool active() const noexcept {
    return data_.active;
  }

  [[nodiscard]] constexpr std::optional<PlanetTarget> destination() const {
    if (!data_.destination) return std::nullopt;
    return PlanetTarget{*data_.destination};
  }

  [[nodiscard]] constexpr bool has_destination() const noexcept {
    return data_.destination.has_value();
  }

  [[nodiscard]] constexpr const CommodityManifest& load() const noexcept
      [[clang::lifetimebound]] {
    return data_.load;
  }

  [[nodiscard]] constexpr const CommodityManifest& unload() const noexcept
      [[clang::lifetimebound]] {
    return data_.unload;
  }

  [[nodiscard]] constexpr Coordinates landing_coords() const noexcept {
    return data_.landing_coords;
  }

  [[nodiscard]] constexpr bool is_empty() const noexcept {
    return data_ == route_struct{};
  }

  [[nodiscard]] constexpr bool
  operator==(const ShippingRoute&) const noexcept = default;

private:
  explicit constexpr ShippingRoute(const route_struct& in) : data_(in) {
    if (data_.destination) {
      (void)PlanetTarget{*data_.destination};
    }
  }

  [[nodiscard]] constexpr const route_struct& to_struct() const noexcept {
    return data_;
  }

  route_struct data_{};
};

/// \brief Cohesive bundle of planetary commodity stockpiles.
export struct Stockpile {
  resource_t resources{0};
  resource_t destruct{0};
  resource_t fuel{0};
  resource_t crystals{0};

  [[nodiscard]] constexpr bool empty() const noexcept {
    return resources == 0 && destruct == 0 && fuel == 0 && crystals == 0;
  }

  template <typename Self>
  [[nodiscard]] constexpr auto&& operator[](this Self&& self
                                            [[clang::lifetimebound]],
                                            CommodType type) noexcept {
    switch (type) {
      case CommodType::RESOURCE:
        return std::forward_like<Self>(self.resources);
      case CommodType::DESTRUCT:
        return std::forward_like<Self>(self.destruct);
      case CommodType::FUEL:
        return std::forward_like<Self>(self.fuel);
      case CommodType::CRYSTAL:
        return std::forward_like<Self>(self.crystals);
    }
    std::unreachable();
  }

  template <typename Self, typename U>
    requires(!std::same_as<U, CommodType>)
  constexpr void operator[](this Self&&,
                            U) = delete ("Stockpile requires CommodType index");

  /// \brief Withdraws `amount` (`>= 0`) of `type` if available; returns `false`
  /// without modifying the stockpile when `amount < 0` or balance is too low.
  [[nodiscard]] constexpr bool try_withdraw(CommodType type,
                                            resource_t amount) noexcept {
    if (amount < 0) {
      return false;
    }
    auto& slot = (*this)[type];
    if (slot < amount) {
      return false;
    }
    slot -= amount;
    return true;
  }

  constexpr Stockpile& operator+=(const Stockpile& other) noexcept {
    resources = std::add_sat(resources, other.resources);
    destruct = std::add_sat(destruct, other.destruct);
    fuel = std::add_sat(fuel, other.fuel);
    crystals = std::add_sat(crystals, other.crystals);
    return *this;
  }

  constexpr Stockpile& operator-=(const Stockpile& other) noexcept {
    resources =
        std::max<resource_t>(0, std::sub_sat(resources, other.resources));
    destruct = std::max<resource_t>(0, std::sub_sat(destruct, other.destruct));
    fuel = std::max<resource_t>(0, std::sub_sat(fuel, other.fuel));
    crystals = std::max<resource_t>(0, std::sub_sat(crystals, other.crystals));
    return *this;
  }

  [[nodiscard]] constexpr Stockpile
  clamp_to(const Stockpile& limit) const noexcept {
    return Stockpile{
        .resources = std::min(resources, limit.resources),
        .destruct = std::min(destruct, limit.destruct),
        .fuel = std::min(fuel, limit.fuel),
        .crystals = std::min(crystals, limit.crystals),
    };
  }

  [[nodiscard]] Stockpile split_share(std::size_t shares) const {
    return Stockpile{
        .resources = round_rand(resources, shares),
        .destruct = round_rand(destruct, shares),
        .fuel = round_rand(fuel, shares),
        .crystals = round_rand(crystals, shares),
    };
  }

  [[nodiscard]] bool operator==(const Stockpile&) const noexcept = default;
};

/// \brief Telemetry snapshot of a colony's most recent turn update output.
export struct TurnProduction {
  Stockpile commodities{};
  money_t money{0};
  double tech{0.0};
  double estimated_capacity{0.0};

  [[nodiscard]] bool operator==(const TurnProduction&) const noexcept = default;
};

/// Pure aggregate storage record for per-player planetary colony state.
export struct colony_struct {
  Stockpile stockpile{};
  population_t popn = 0;
  population_t troops = 0;
  TurnProduction last_production{};
  money_t tech_invest = 0;
  sector_count_t numsectsowned = 0;
  Percentage comread{0};
  Percentage mob_set{0};
  std::optional<Percentage> tox_thresh;
  bool explored = false;
  std::uint32_t autorep = 0;
  Percentage tax{0};
  Percentage newtax{0};
  gun_count_t guns = 0;
  std::flat_map<int, route_struct> routes;
  std::uint32_t mob_points = 0;

  [[nodiscard]] bool operator==(const colony_struct&) const noexcept = default;
};

constexpr void validate_route_channel(int route_number) {
  if (route_number < 1 || route_number > MAX_ROUTES) {
    throw std::out_of_range(
        std::format("Route number {} out of range (must be 1..{})",
                    route_number, MAX_ROUTES));
  }
}

constexpr void validate_stockpile(const Stockpile& stock) {
  if (stock.resources < 0 || stock.destruct < 0 || stock.fuel < 0 ||
      stock.crystals < 0) {
    throw std::invalid_argument(std::format(
        "Negative colony stockpile balance "
        "(resources={}, destruct={}, fuel={}, crystals={})",
        stock.resources, stock.destruct, stock.fuel, stock.crystals));
  }
}

constexpr void validate_tech_invest(money_t invest) {
  if (invest < 0) {
    throw std::invalid_argument(
        std::format("Negative colony tech investment ({})", invest));
  }
}

constexpr void validate_turn_production(const TurnProduction& prod) {
  validate_stockpile(prod.commodities);
  if (prod.money < 0 || !std::isfinite(prod.tech) || prod.tech < 0.0 ||
      !std::isfinite(prod.estimated_capacity) ||
      prod.estimated_capacity < 0.0) {
    throw std::invalid_argument(
        std::format("Invalid colony turn production (money={}, tech={}, "
                    "estimated_capacity={})",
                    prod.money, prod.tech, prod.estimated_capacity));
  }
}

[[nodiscard]] constexpr std::optional<Percentage>
normalize_tox_thresh(std::optional<Percentage> value) noexcept {
  if (!value || *value == 0) {
    return std::nullopt;
  }
  return value;
}

constexpr void validate_colony_demographics(population_t popn,
                                            population_t troops,
                                            sector_count_t sectors_owned) {
  if (popn < 0 || troops < 0 || sectors_owned < 0) {
    throw std::invalid_argument(std::format(
        "Invalid colony demographics (popn={}, troops={}, sectors_owned={})",
        popn, troops, sectors_owned));
  }
}

export class Colony {  // per-player planetary colony state
  friend class Planet;
  friend struct PlanetPersistence;

public:
  constexpr Colony() = default;

  [[nodiscard]] constexpr bool
  operator==(const Colony&) const noexcept = default;

  // Sector-coupled demographics (mutated exclusively via Planet helpers).
  [[nodiscard]] constexpr population_t popn() const noexcept {
    return popn_;
  }
  [[nodiscard]] constexpr population_t troops() const noexcept {
    return troops_;
  }
  [[nodiscard]] constexpr sector_count_t sectors_owned() const noexcept {
    return numsectsowned_;
  }
  [[nodiscard]] constexpr bool has_sectors() const noexcept {
    return numsectsowned_ > 0;
  }
  [[nodiscard]] constexpr std::uint32_t mob_points() const noexcept {
    return mob_points_;
  }
  [[nodiscard]] constexpr Percentage combat_readiness() const noexcept {
    return comread_;
  }
  [[nodiscard]] constexpr gun_count_t guns() const noexcept {
    return guns_;
  }
  /// \brief Returns maximum planetary defense strength (guns bounded by
  /// available 64-bit destruct munitions without 32-bit narrowing).
  [[nodiscard]] constexpr weapon_power_t defense_strength() const noexcept {
    const resource_t avail_destruct =
        std::max<resource_t>(0, commodity(CommodType::DESTRUCT));
    return std::min<weapon_power_t>(
        guns_.value(), std::saturate_cast<weapon_power_t>(avail_destruct));
  }

  // Exploration state, fiscal/policy settings (tax, target tax, mobilization
  // target, tech investment >= 0, toxicity auto-canister threshold, autoreport
  // counter).
  [[nodiscard]] constexpr bool explored() const noexcept {
    return explored_;
  }
  constexpr void set_explored(bool value) noexcept {
    explored_ = value;
  }
  [[nodiscard]] constexpr Percentage tax() const noexcept {
    return tax_;
  }
  constexpr void set_tax(Percentage value) noexcept {
    tax_ = value;
  }
  [[nodiscard]] constexpr Percentage newtax() const noexcept {
    return newtax_;
  }
  constexpr void set_newtax(Percentage value) noexcept {
    newtax_ = value;
  }
  [[nodiscard]] constexpr Percentage mob_set() const noexcept {
    return mob_set_;
  }
  constexpr void set_mob_set(Percentage value) noexcept {
    mob_set_ = value;
  }
  [[nodiscard]] constexpr money_t tech_invest() const noexcept {
    return tech_invest_;
  }
  constexpr void set_tech_invest(money_t value) {
    validate_tech_invest(value);
    tech_invest_ = value;
  }
  [[nodiscard]] constexpr std::optional<Percentage>
  tox_thresh() const noexcept {
    return tox_thresh_;
  }
  /// \brief Sets the auto-waste-canister toxicity threshold (1..100%);
  /// `std::nullopt` or `0%` disables automatic construction.
  constexpr void set_tox_thresh(std::optional<Percentage> value) noexcept {
    tox_thresh_ = normalize_tox_thresh(value);
  }
  [[nodiscard]] constexpr std::uint32_t autorep() const noexcept {
    return autorep_;
  }
  [[nodiscard]] constexpr bool has_autoreport() const noexcept {
    return autorep_ > 0;
  }
  constexpr void set_autorep(std::uint32_t value) noexcept {
    autorep_ = value;
  }
  /// \brief Toggles automatic turn reports between `0` and `max_reports`,
  /// returning whether autoreport is now enabled.
  constexpr bool
  toggle_autoreport(std::uint32_t max_reports =
                        static_cast<std::uint32_t>(TELEG_MAX_AUTO)) noexcept {
    autorep_ = (autorep_ == 0) ? max_reports : 0;
    return autorep_ > 0;
  }
  /// \brief Consumes one pending automatic turn report if enabled, returning
  /// `true` when a report should be sent.
  [[nodiscard]] constexpr bool consume_autoreport() noexcept {
    if (autorep_ == 0) {
      return false;
    }
    --autorep_;
    return true;
  }

  // Turn-production telemetry (commodities, tax money, tech gain, estimated
  // capacity; all non-negative and finite).
  [[nodiscard]] constexpr const TurnProduction& last_production() const noexcept
      [[clang::lifetimebound]] {
    return last_production_;
  }
  constexpr void set_last_production(const TurnProduction& value) {
    validate_turn_production(value);
    last_production_ = value;
  }
  constexpr void record_turn_commodities(const Stockpile& prod) {
    validate_stockpile(prod);
    last_production_.commodities = prod;
  }
  constexpr void add_estimated_capacity(double delta) noexcept {
    if (std::isfinite(delta) && delta > 0.0) {
      last_production_.estimated_capacity += delta;
    }
  }

  // Sparse automated shipping routes (1-based `1..MAX_ROUTES`; views borrow
  // from contiguous std::flat_map storage; mutated via `Planet`).
  [[nodiscard]] constexpr bool has_route(int route_number) const noexcept {
    return routes_.contains(route_number);
  }
  [[nodiscard]] constexpr std::optional<const ShippingRoute&>
  find_route(int route_number) const noexcept [[clang::lifetimebound]] {
    const auto it = routes_.find(route_number);
    return (it != routes_.end())
               ? std::optional<const ShippingRoute&>{it->second}
               : std::nullopt;
  }
  [[nodiscard]] constexpr const std::flat_map<int, ShippingRoute>&
  routes() const noexcept [[clang::lifetimebound]] {
    return routes_;
  }

  /// \brief Returns a read-only view of current stockpiles.
  [[nodiscard]] constexpr const Stockpile& stockpile() const noexcept
      [[clang::lifetimebound]] {
    return stockpile_;
  }

  /// \brief Returns the stored quantity of `type` in this colony's stockpile.
  [[nodiscard]] constexpr resource_t commodity(CommodType type) const noexcept {
    return stockpile_[type];
  }

  /// \brief Adjusts or deposits `amount` of `type` into this colony's stockpile
  /// (clamping at 0 on negative adjustments and saturating on overflow).
  constexpr void deposit(CommodType type, resource_t amount) noexcept {
    auto& slot = stockpile_[type];
    slot = std::max<resource_t>(0, std::add_sat(slot, amount));
  }

  /// \brief Withdraws `amount` (`>= 0`) of `type` if available; returns `false`
  /// without mutating the colony when `amount < 0` or reserves are
  /// insufficient.
  [[nodiscard]] constexpr bool try_withdraw(CommodType type,
                                            resource_t amount) noexcept {
    return stockpile_.try_withdraw(type, amount);
  }

  /// \brief Withdraws up to `max_amount` (`>= 0`) of `type`, returning the
  /// actual quantity withdrawn.
  [[nodiscard]] constexpr resource_t
  withdraw_up_to(CommodType type, resource_t max_amount) noexcept {
    if (max_amount <= 0) {
      return 0;
    }
    auto& slot = stockpile_[type];
    const resource_t taken = std::min(slot, max_amount);
    slot -= taken;
    return taken;
  }

  /// \brief Atomically extracts all stored stockpiles from this colony and
  /// resets them to zero.
  constexpr Stockpile drain_stockpile() noexcept {
    return std::exchange(stockpile_, Stockpile{});
  }

  /// \brief Atomically deposits a stockpile bundle into this colony
  /// (clamping each commodity at 0 and saturating on overflow).
  constexpr void deposit_stockpile(const Stockpile& bundle) noexcept {
    deposit(CommodType::RESOURCE, bundle.resources);
    deposit(CommodType::DESTRUCT, bundle.destruct);
    deposit(CommodType::FUEL, bundle.fuel);
    deposit(CommodType::CRYSTAL, bundle.crystals);
  }

  /// \brief Deposits a stockpile bundle into planetary stockpiles.
  constexpr void deposit_production(const Stockpile& bundle) noexcept {
    deposit_stockpile(bundle);
  }

  /// \brief Taxes the population on this planet, generating revenue for the
  /// governor. Adjusts the active tax rate towards `newtax` (capped at +5% max
  /// increase per update). If the race has no active government center, tax
  /// collection is disabled (returns 0).
  money_t collect_tax(Race::gov& gov, const Race& race);

  /// \brief Deducts technology investment from governor treasury, calculating
  /// and applying tech advancement points to the race. If the treasury has
  /// insufficient funds or no active government center exists, returns 0.0.
  double invest_tech(Race::gov& gov, Race& race) noexcept;

  /// \brief Updates combat readiness and planetary defense guns based on
  /// average mobilization.
  void update_combat_readiness(std::uint32_t total_mob_points) noexcept;

private:
  explicit constexpr Colony(const colony_struct& in)
      : popn_(in.popn), troops_(in.troops), numsectsowned_(in.numsectsowned),
        mob_points_(in.mob_points), comread_(in.comread), guns_(in.guns),
        last_production_(in.last_production), tech_invest_(in.tech_invest),
        mob_set_(in.mob_set), tox_thresh_(normalize_tox_thresh(in.tox_thresh)),
        explored_(in.explored), autorep_(in.autorep), tax_(in.tax),
        newtax_(in.newtax), stockpile_(in.stockpile) {
    validate_colony_demographics(popn_, troops_, numsectsowned_);
    validate_stockpile(stockpile_);
    validate_tech_invest(tech_invest_);
    validate_turn_production(last_production_);
    for (const auto [route_num, rt_data] : in.routes) {
      validate_route_channel(route_num);
      ShippingRoute hydrated{rt_data};
      if (!hydrated.is_empty()) {
        routes_.emplace(route_num, hydrated);
      }
    }
  }

  [[nodiscard]] constexpr colony_struct to_struct() const {
    colony_struct out{
        .stockpile = stockpile_,
        .popn = popn_,
        .troops = troops_,
        .last_production = last_production_,
        .tech_invest = tech_invest_,
        .numsectsowned = numsectsowned_,
        .comread = comread_,
        .mob_set = mob_set_,
        .tox_thresh = tox_thresh_,
        .explored = explored_,
        .autorep = autorep_,
        .tax = tax_,
        .newtax = newtax_,
        .guns = guns_,
        .mob_points = mob_points_,
    };
    for (const auto [route_num, rt] : routes_) {
      if (!rt.is_empty()) {
        out.routes.emplace(route_num, rt.to_struct());
      }
    }
    return out;
  }

  population_t popn_ = 0;
  population_t troops_ = 0;
  sector_count_t numsectsowned_ = 0;
  std::uint32_t mob_points_ = 0;
  Percentage comread_{0};  // combat readiness (mobilization)
  gun_count_t guns_;       // number of planet guns (mob/5)
  TurnProduction last_production_{};
  money_t tech_invest_ = 0;
  Percentage mob_set_{0};                                // mobilization target
  std::optional<Percentage> tox_thresh_ = std::nullopt;  // min for waste can
  bool explored_ = false;
  std::uint32_t autorep_ = 0;
  Percentage tax_{0};     // tax rate
  Percentage newtax_{0};  // new tax rate (after update)
  Stockpile stockpile_{};
  std::flat_map<int, ShippingRoute> routes_;
};

/// \brief Administrative or test-fixture overrides for per-colony demographic
/// summary fields without rebuilding a full `SectorMap`.
export struct ColonyDemographicOverride {
  std::optional<population_t> popn;
  std::optional<population_t> troops;
  std::optional<sector_count_t> numsectsowned;
  std::optional<std::uint32_t> mob_points;
  std::optional<Percentage> comread;
  std::optional<gun_count_t> guns;
};

/// \brief Administrative or test-fixture overrides for planet-level
/// sector-aggregate demographic summary fields without rebuilding a full
/// `SectorMap`.
export struct PlanetDemographicOverride {
  std::optional<population_t> popn;
  std::optional<population_t> troops;
  std::optional<population_t> maxpopn;
  std::optional<resource_t> total_resources;
};

// Internal struct holding raw planet data for serialization
export struct planet_struct {
  SystemCoordinates system_coordinates{0.0, 0.0};
  Coordinates dimensions{0, 0};

  std::flat_map<player_t, colony_struct> colonies;
  temperature_t rtemp{0};
  temperature_t temp{0};
  Percentage toxic{0};
  ConditionValues conditions{};

  population_t popn = 0;
  population_t troops = 0;
  population_t maxpopn = 0;
  resource_t total_resources = 0;

  std::optional<player_t> slaved_to{std::nullopt};
  PlanetType type = PlanetType::EARTH;
  std::uint32_t expltimer = 0;
  bool explored = false;
  std::vector<atmospheric_effect_struct> atmospheric_effects;

  starnum_t star_id{};
  planetnum_t planet_order{};

  [[nodiscard]] bool operator==(const planet_struct&) const noexcept = default;
};

namespace planet_detail {

constexpr Coordinates validate_grid_dimensions(Coordinates dims,
                                               std::string_view context) {
  static_assert(MAX_X > 0 && MAX_Y > 0 &&
                std::int64_t{MAX_X} * MAX_Y <= std::numeric_limits<int>::max());
  if (dims.x < 0 || dims.y < 0 || dims.x > MAX_X || dims.y > MAX_Y) {
    throw std::invalid_argument(
        std::format("Invalid {} ({}, {}): expected x in [0, {}], y in [0, {}]",
                    context, dims.x, dims.y, MAX_X, MAX_Y));
  }
  return dims;
}

constexpr void validate_planet_type(PlanetType type) {
  if (!std::ranges::contains(all_planet_types, type)) {
    throw std::invalid_argument(
        std::format("Invalid PlanetType ({})", std::to_underlying(type)));
  }
}

constexpr void
validate_atmospheric_effect(const atmospheric_effect_struct& effect) {
  if (effect.kind != AtmosphericEffectKind::Dust &&
      effect.kind != AtmosphericEffectKind::Greenhouse) {
    throw std::invalid_argument(std::format(
        "Invalid AtmosphericEffectKind ({})", std::to_underlying(effect.kind)));
  }
  if (effect.age < 0 || effect.age >= DISSIPATE) {
    throw std::invalid_argument(
        std::format("Atmospheric effect age {} out of range [0, {})",
                    effect.age, DISSIPATE));
  }
}

[[nodiscard]] constexpr temp_delta_t
compute_atmospheric_temp_modifier(int dust_count,
                                  int greenhouse_count) noexcept {
  return static_cast<temp_delta_t>(std::clamp<std::int64_t>(
      (std::int64_t{greenhouse_count} - dust_count) * 10, -100, 100));
}

}  // namespace planet_detail

export class Planet {
public:
  Planet() = delete ("Planet requires star_id and planet_order");

  explicit constexpr Planet(PlanetId id, PlanetType type = PlanetType::EARTH,
                            Coordinates dimensions = {10, 10})
      : Planet(planet_struct{
            .dimensions = dimensions,
            .type = type,
            .star_id = id.star(),
            .planet_order = id.planet(),
        }) {}
  Planet(const Planet&) =
      delete ("Planet is move-only; pass by reference or std::move");
  Planet& operator=(const Planet&) =
      delete ("Planet is move-only; pass by reference or std::move");
  constexpr Planet(Planet&&) = default;
  constexpr Planet& operator=(Planet&&) = default;
  constexpr ~Planet() = default;

  [[nodiscard]] bool operator==(const Planet&) const noexcept = default;

  /// \brief Returns continuous in-system coordinates relative to the host star
  /// (+/- SYSTEMSIZE = 2,000).
  [[nodiscard]] constexpr SystemCoordinates
  system_coordinates() const noexcept {
    return data_.system_coordinates;
  }

  /// \brief Sets continuous in-system coordinates relative to the host star
  /// (must be finite).
  constexpr void set_system_coordinates(SystemCoordinates coords) {
    entity_detail::require_finite_coords(coords, "Planet system coordinates");
    data_.system_coordinates = coords;
  }

  /// \brief Advances this planet one step along its counter-clockwise
  /// circular Keplerian orbit around a host star of gravity `star_gravity`,
  /// returning the orbital coordinate displacement for co-orbiting ships.
  [[nodiscard]] SystemCoordinates advance_orbit(double star_gravity);

  /// \brief Computes absolute galactic position given host star universe
  /// coordinates.
  [[nodiscard]] constexpr UniverseCoordinates
  absolute_coordinates(UniverseCoordinates star_coords) const noexcept {
    return star_coords + system_coordinates();
  }

  /// \brief Computes absolute galactic position given the host star entity.
  [[nodiscard]] UniverseCoordinates
  absolute_coordinates(const Star& star) const noexcept;

  [[nodiscard]] constexpr Coordinates dimensions() const noexcept {
    return data_.dimensions;
  }
  /// \brief Resizes the planet grid (`x` in `[0, MAX_X]`, `y` in `[0, MAX_Y]`),
  /// rejecting dimensions that would leave existing colony shipping route
  /// landing coordinates out of bounds.
  constexpr void set_dimensions(Coordinates dims) {
    (void)planet_detail::validate_grid_dimensions(dims, "planet dimensions");
    for (const auto [_, col] : colonies_) {
      for (const auto [_, rt] : col.routes()) {
        const Coordinates c = rt.landing_coords();
        if (c.x >= dims.x || c.y >= dims.y) {
          throw std::out_of_range(std::format(
              "Cannot resize planet to ({}, {}): route landing coordinates "
              "({}, {}) would fall out of bounds",
              dims.x, dims.y, c.x, c.y));
        }
      }
    }
    data_.dimensions = dims;
  }

  [[nodiscard]] constexpr bool is_valid(const Coordinates c) const noexcept {
    return c.x >= 0 && c.y >= 0 && c.x < data_.dimensions.x &&
           c.y < data_.dimensions.y;
  }

  [[nodiscard]] constexpr Coordinates wrap(const Coordinates c) const noexcept {
    if (data_.dimensions.x == 0) return c;
    int wrapped_x =
        (c.x % data_.dimensions.x + data_.dimensions.x) % data_.dimensions.x;
    return {wrapped_x, c.y};
  }

  [[nodiscard]] constexpr int num_sectors() const noexcept {
    return data_.dimensions.x * data_.dimensions.y;
  }

  [[nodiscard]] population_t popn() const noexcept {
    return data_.popn;
  }

  [[nodiscard]] population_t troops() const noexcept {
    return data_.troops;
  }

  [[nodiscard]] population_t maxpopn() const noexcept {
    return data_.maxpopn;
  }
  constexpr void set_maxpopn(population_t value) {
    entity_detail::require_non_negative(value, "Planet maxpopn");
    data_.maxpopn = value;
  }

  [[nodiscard]] resource_t total_resources() const noexcept {
    return data_.total_resources;
  }

  [[nodiscard]] std::optional<player_t> slaved_to() const noexcept {
    return data_.slaved_to;
  }

  [[nodiscard]] PlanetType type() const {
    return data_.type;
  }
  constexpr void set_type(PlanetType type) {
    planet_detail::validate_planet_type(type);
    data_.type = type;
  }

  /// \brief Returns the single-character map symbol for this planet's type.
  [[nodiscard]] constexpr char type_symbol() const noexcept {
    return planet_type_symbol(data_.type);
  }

  /// \brief Returns the human-readable classification name for this planet's
  /// type.
  [[nodiscard]] constexpr std::string_view type_name() const noexcept {
    return to_string(data_.type);
  }

  /// \brief Returns the homeworld sector compatibility cost multiplier (`1.0`
  /// for common native sectors, `1.01` for uncommon native sectors, and `>
  /// 1.01` for alien biome penalties).
  [[nodiscard]] constexpr double
  compat_cost_multiplier(SectorType sector) const {
    return compat_cost_multiplier(data_.type, sector);
  }

  /// \brief Returns the homeworld sector compatibility cost multiplier for a
  /// planet type and sector type.
  [[nodiscard]] static constexpr double
  compat_cost_multiplier(PlanetType planet, SectorType sector) {
    constexpr PlanetValues<SectorValues<double, 99.0>> multipliers = {
        .earth = {.sea = 1.00,
                  .land = 1.00,
                  .mount = 2.00,
                  .gas = 99.00,
                  .ice = 1.01,
                  .forest = 1.50,
                  .desert = 3.00,
                  .plated = 1.01},
        .mars = {.sea = 1.01,
                 .land = 1.00,
                 .mount = 1.00,
                 .gas = 99.00,
                 .ice = 1.01,
                 .forest = 1.01,
                 .desert = 1.00,
                 .plated = 1.01},
        .iceball = {.sea = 3.00,
                    .land = 1.01,
                    .mount = 1.00,
                    .gas = 99.00,
                    .ice = 1.00,
                    .forest = 1.50,
                    .desert = 2.00,
                    .plated = 1.01},
        .gasgiant = {.gas = 1.00},
        .water = {.sea = 1.00,
                  .land = 1.50,
                  .mount = 3.00,
                  .gas = 99.00,
                  .ice = 1.01,
                  .forest = 1.01,
                  .desert = 3.00,
                  .plated = 1.01},
        .forest = {.sea = 1.01,
                   .land = 1.50,
                   .mount = 2.00,
                   .gas = 99.00,
                   .ice = 1.01,
                   .forest = 1.00,
                   .desert = 3.00,
                   .plated = 1.01},
        .desert = {.sea = 3.00,
                   .land = 1.01,
                   .mount = 1.01,
                   .gas = 99.00,
                   .ice = 1.50,
                   .forest = 3.00,
                   .desert = 1.00,
                   .plated = 1.01},
    };
    return multipliers[planet][sector];
  }

  /// \brief Returns whether a sector type is common (native) on this planet.
  [[nodiscard]] constexpr bool is_common_sector(SectorType sector) const {
    return is_common_sector(data_.type, sector);
  }

  /// \brief Returns whether a sector type is common (native) on a planet type
  /// (`compat_cost_multiplier == 1.0`).
  [[nodiscard]] static constexpr bool is_common_sector(PlanetType planet,
                                                       SectorType sector) {
    return compat_cost_multiplier(planet, sector) == 1.0;
  }

  [[nodiscard]] std::uint32_t expltimer() const noexcept {
    return data_.expltimer;
  }
  constexpr void set_expltimer(std::uint32_t turns) noexcept {
    data_.expltimer = turns;
  }
  /// \brief Decrements the island exploration countdown timer by one turn
  /// (saturating at `0`) and returns the remaining turns.
  constexpr std::uint32_t decrement_expltimer() noexcept {
    if (data_.expltimer > 0) {
      --data_.expltimer;
    }
    return data_.expltimer;
  }

  [[nodiscard]] bool explored() const noexcept {
    return data_.explored;
  }
  constexpr void set_explored(bool value) noexcept {
    data_.explored = value;
  }

  [[nodiscard]] starnum_t star_id() const {
    return data_.star_id;
  }

  [[nodiscard]] planetnum_t planet_order() const {
    return data_.planet_order;
  }

  [[nodiscard]] PlanetId id() const {
    return PlanetId{data_.star_id, data_.planet_order};
  }

  // Per-player colony accessors (1-based player ID).
  // Returned references and std::optional<...&> views borrow from the
  // contiguous std::flat_map storage and are invalidated by ensure_colony() or
  // remove_colony(). When `player` has no entry, `colony()` returns a reference
  // to `default_colony_`, which also goes stale (does not reflect the newly
  // inserted `Colony`) after a subsequent `ensure_colony()`.
  [[nodiscard]] constexpr bool has_colony(player_t player) const noexcept {
    return colonies_.contains(player);
  }
  [[nodiscard]] constexpr const Colony& colony(player_t player) const noexcept
      [[clang::lifetimebound]] {
    const auto it = colonies_.find(player);
    return (it != colonies_.end()) ? it->second : default_colony_;
  }
  [[nodiscard]] constexpr const Colony& colony(const Race& race) const noexcept
      [[clang::lifetimebound]] {
    return colony(race.player_id());
  }
  [[nodiscard]] constexpr std::optional<const Colony&>
  find_colony(player_t player) const noexcept [[clang::lifetimebound]] {
    const auto it = colonies_.find(player);
    if (it == colonies_.end()) return std::nullopt;
    return it->second;
  }
  [[nodiscard]] constexpr std::optional<Colony&>
  find_colony_mut(player_t player) noexcept [[clang::lifetimebound]] {
    const auto it = colonies_.find(player);
    if (it == colonies_.end()) return std::nullopt;
    return it->second;
  }
  constexpr Colony& ensure_colony(player_t player) [[clang::lifetimebound]] {
    entity_detail::require_id_in_range(player, "Player ID");
    return colonies_[player];
  }
  constexpr Colony& ensure_colony(const Race& race) [[clang::lifetimebound]] {
    return ensure_colony(race.player_id());
  }
  constexpr bool remove_colony(player_t player) noexcept {
    return colonies_.erase(player) > 0;
  }
  [[nodiscard]] constexpr const std::flat_map<player_t, Colony>&
  colonies() const noexcept [[clang::lifetimebound]] {
    return colonies_;
  }

  // Validated per-player shipping route mutators (`1..MAX_ROUTES`, sector
  // landing coordinates checked against `dimensions()`, and empty default
  // routes automatically pruned).
  constexpr void configure_route(player_t player, int route_number,
                                 const ShippingRouteSpec& spec) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_route_channel(route_number);
    validate_landing_coords(spec.landing_coords);
    ShippingRoute candidate{route_struct{
        .active = spec.active,
        .destination =
            spec.destination
                ? std::optional<planet_target_struct>{spec.destination
                                                          ->to_struct()}
                : std::nullopt,
        .load = spec.load,
        .unload = spec.unload,
        .landing_coords = spec.landing_coords,
    }};
    if (candidate.is_empty()) {
      (void)remove_route(player, route_number);
      return;
    }
    colonies_[player].routes_[route_number] = candidate;
  }

  constexpr void activate_route(player_t player, int route_number) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_route_channel(route_number);
    colonies_[player].routes_[route_number].data_.active = true;
  }

  constexpr void deactivate_route(player_t player, int route_number) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_route_channel(route_number);
    clear_route_field_and_prune(player, route_number, [](ShippingRoute& rt) {
      rt.data_.active = false;
    });
  }

  constexpr void set_route_destination(player_t player, int route_number,
                                       PlanetTarget target) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_route_channel(route_number);
    colonies_[player].routes_[route_number].data_.destination =
        target.to_struct();
  }

  constexpr void clear_route_destination(player_t player, int route_number) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_route_channel(route_number);
    clear_route_field_and_prune(player, route_number, [](ShippingRoute& rt) {
      rt.data_.destination.reset();
    });
  }

  constexpr void set_route_landing_coords(player_t player, int route_number,
                                          Coordinates coords) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_route_channel(route_number);
    validate_landing_coords(coords);
    if (coords == Coordinates{0, 0}) {
      clear_route_field_and_prune(player, route_number, [&](ShippingRoute& rt) {
        rt.data_.landing_coords = coords;
      });
      return;
    }
    colonies_[player].routes_[route_number].data_.landing_coords = coords;
  }

  constexpr void set_route_load(player_t player, int route_number,
                                CommodityManifest manifest) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_route_channel(route_number);
    if (!manifest.any()) {
      clear_route_field_and_prune(player, route_number, [&](ShippingRoute& rt) {
        rt.data_.load = manifest;
      });
      return;
    }
    colonies_[player].routes_[route_number].data_.load = manifest;
  }

  constexpr void set_route_unload(player_t player, int route_number,
                                  CommodityManifest manifest) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_route_channel(route_number);
    if (!manifest.any()) {
      clear_route_field_and_prune(player, route_number, [&](ShippingRoute& rt) {
        rt.data_.unload = manifest;
      });
      return;
    }
    colonies_[player].routes_[route_number].data_.unload = manifest;
  }

  constexpr bool remove_route(player_t player, int route_number) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_route_channel(route_number);
    const auto col_it = colonies_.find(player);
    if (col_it == colonies_.end()) return false;
    return col_it->second.routes_.erase(route_number) > 0;
  }

  /// \brief Returns whether this planet has been explored by the given player.
  [[nodiscard]] constexpr bool is_explored_by(player_t player) const noexcept {
    return colony(player).explored();
  }

  /// \brief Marks this planet as explored by the given player.
  constexpr void mark_explored_by(player_t player) {
    ensure_colony(player).set_explored(true);
  }

  /// \brief Clears exploration status for the given player without inserting
  /// into the colony map if absent.
  constexpr void clear_explored_by(player_t player) noexcept {
    if (auto col = find_colony_mut(player)) {
      col->set_explored(false);
    }
  }

  /// \brief Returns the number of sectors owned by the given player on this
  /// planet without inserting into the colony map.
  [[nodiscard]] constexpr sector_count_t
  sectors_owned_by(player_t player) const noexcept {
    return colony(player).sectors_owned();
  }

  /// \brief Returns the number of sectors owned by the given race on this
  /// planet without inserting into the colony map.
  [[nodiscard]] constexpr sector_count_t
  sectors_owned_by(const Race& race) const noexcept {
    return sectors_owned_by(race.player_id());
  }

  [[nodiscard]] constexpr temperature_t rtemp() const noexcept {
    return data_.rtemp;
  }
  constexpr void set_rtemp(temperature_t value) noexcept {
    data_.rtemp = value;
  }

  [[nodiscard]] constexpr temperature_t temp() const noexcept {
    return data_.temp;
  }
  constexpr void set_temp(temperature_t value) noexcept {
    data_.temp = value;
  }
  /// \brief Adjusts the current surface temperature by a signed thermal delta,
  /// saturating smoothly at absolute zero (`-273` C).
  constexpr void adjust_temp(temp_delta_t delta) noexcept {
    data_.temp.adjust(delta);
  }

  [[nodiscard]] Percentage toxic() const noexcept {
    return data_.toxic;
  }
  constexpr void set_toxic(Percentage value) noexcept {
    data_.toxic = value;
  }
  /// \brief Adjusts planetary toxicity by a signed delta, clamping smoothly to
  /// `[0, 100]%`.
  constexpr void adjust_toxicity(int delta) noexcept {
    data_.toxic.adjust(delta);
  }
  /// \brief Extracts up to `max_amount` (`>= 0`, defaults to `TOXMAX`)
  /// percentage points of planetary toxicity for waste canister loading,
  /// returning the amount removed.
  [[nodiscard]] constexpr Percentage
  extract_toxic_waste(int max_amount = TOXMAX) noexcept {
    if (max_amount <= 0) {
      return Percentage{};
    }
    const int extracted = std::min(max_amount, data_.toxic.value());
    data_.toxic -= extracted;
    return Percentage::clamped(extracted);
  }

  [[nodiscard]] Percentage toxicity() const noexcept {
    return data_.toxic;
  }

  [[nodiscard]] const ConditionValues& conditions() const noexcept {
    return data_.conditions;
  }
  constexpr void set_conditions(const ConditionValues& values) noexcept {
    data_.conditions = values;
  }

  [[nodiscard]] Percentage
  conditions(AtmosphereConditions cond) const noexcept {
    return data_.conditions[cond];
  }
  constexpr void set_condition(AtmosphereConditions cond,
                               Percentage value) noexcept {
    data_.conditions[cond] = value;
  }
  /// \brief Shifts each atmospheric gas percentage toward `target` by
  /// fractional step `factor` (clamped to `(0, 1]`), using randomized rounding
  /// for fractional steps.
  void shift_atmosphere_toward(const ConditionValues& target, double factor);

  // Existing methods
  [[nodiscard]] double gravity() const;
  [[nodiscard]] double compatibility(const Race&) const;
  [[nodiscard]] ap_t get_points() const;

  /// \brief Checks whether two coordinates are topologically adjacent on this
  /// planet.
  [[nodiscard]] bool is_adjacent(const Coordinates from,
                                 const Coordinates to) const noexcept;

  /// \brief Calculates Euclidean distance between two coordinates under
  /// cylindrical projection (east-west wrapping with bounded polar latitude).
  [[nodiscard]] double cylindrical_distance(Coordinates a,
                                            Coordinates b) const noexcept;

  /// \brief Returns all valid adjacent coordinates surrounding the given
  /// position, respecting east/west toroidal wrapping and north/south polar
  /// boundaries.
  [[nodiscard]] std::vector<Coordinates>
  adjacent_coordinates(Coordinates from) const;

  /// \brief Returns a randomly chosen valid adjacent coordinate on the
  /// planetary grid.
  [[nodiscard]] Coordinates random_adjacent_coordinates(Coordinates from) const;

  /// \brief Updates planetary atmospheric temperature by adding stellar/mirror
  /// thermal variance to baseline surface temperature.
  void update_climate(int temp_variance = 0) noexcept;

  /// \brief Records a newly dispersed atmospheric canister effect on this
  /// planet (`age = 0`), lasting for `DISSIPATE` full turn updates.
  constexpr void add_atmospheric_effect(AtmosphericEffectKind kind) {
    const atmospheric_effect_struct effect{.kind = kind, .age = 0};
    planet_detail::validate_atmospheric_effect(effect);
    data_.atmospheric_effects.push_back(effect);
  }

  /// \brief Returns a read-only view of active atmospheric canister effects on
  /// this planet.
  [[nodiscard]] constexpr std::span<const atmospheric_effect_struct>
  atmospheric_effects() const noexcept [[clang::lifetimebound]] {
    return data_.atmospheric_effects;
  }

  /// \brief Summarizes active dust/greenhouse counts and their net clamped
  /// temperature modifier (`[-100, +100]`) without exposing per-effect ages.
  [[nodiscard]] constexpr AtmosphericEffectsSummary
  summarize_atmospheric_effects() const noexcept {
    AtmosphericEffectsSummary summary{};
    for (const auto& effect : data_.atmospheric_effects) {
      if (effect.kind == AtmosphericEffectKind::Greenhouse) {
        ++summary.greenhouse_count;
      } else {
        ++summary.dust_count;
      }
    }
    summary.temp_modifier = planet_detail::compute_atmospheric_temp_modifier(
        summary.dust_count, summary.greenhouse_count);
    return summary;
  }

  /// \brief Advances all active atmospheric effects by one full turn update,
  /// retiring expired effects (`age >= DISSIPATE`) and returning the net
  /// clamped temperature modifier and dissipation counts.
  constexpr AtmosphericTickResult tick_atmospheric_effects() noexcept {
    AtmosphericTickResult result{};
    int active_dust = 0;
    int active_greenhouse = 0;
    std::erase_if(data_.atmospheric_effects,
                  [&](atmospheric_effect_struct& effect) {
                    ++effect.age;
                    if (effect.age >= DISSIPATE) {
                      if (effect.kind == AtmosphericEffectKind::Greenhouse) {
                        ++result.greenhouse_dissipated;
                      } else {
                        ++result.dust_dissipated;
                      }
                      return true;
                    }
                    if (effect.kind == AtmosphericEffectKind::Greenhouse) {
                      ++active_greenhouse;
                    } else {
                      ++active_dust;
                    }
                    return false;
                  });
    result.temp_modifier = planet_detail::compute_atmospheric_temp_modifier(
        active_dust, active_greenhouse);
    return result;
  }

  /// \brief Returns whether this planet is currently enslaved to a player.
  [[nodiscard]] constexpr bool is_enslaved() const noexcept {
    return data_.slaved_to.has_value();
  }

  /// \brief Returns whether this planet is currently enslaved to a foreign
  /// player.
  [[nodiscard]] constexpr bool
  is_enslaved_to_foreign(player_t player) const noexcept {
    return data_.slaved_to.has_value() && *data_.slaved_to != player;
  }

  /// \brief Checks if a slave revolt is triggered.
  ///
  /// A slave revolt occurs on an enslaved planet when the slave master's
  /// population on the planet falls to or below 0.1% (1/1000th) of the
  /// total planet population, leaving insufficient forces to suppress the
  /// revolt.
  [[nodiscard]] constexpr bool is_slave_revolt_triggered() const noexcept {
    if (!data_.slaved_to) return false;
    return colony(*data_.slaved_to).popn() <= (data_.popn / 1000);
  }

  /// \brief Calculates the number of random sector draws during a slave
  /// revolt (1 sector draw per 1,000 planet population).
  [[nodiscard]] int calculate_revolt_devastation_count() const noexcept {
    return std::saturate_cast<int>(data_.popn / 1000);
  }

  /// \brief Enslaves the planet to a master player (`master >= 1`).
  void enslave_to(player_t master) {
    entity_detail::require_id_in_range(master, "Player ID");
    data_.slaved_to = master;
  }

  /// \brief Frees the planet from enslavement.
  void free_slaves() noexcept {
    data_.slaved_to = std::nullopt;
  }

  /// \brief Deposits purchased or delivered commodities into the player's
  /// planetary stockpile.
  /// \param type Type of commodity deposited.
  /// \param amount Quantity of commodity to deposit.
  /// \param player Recipient player owning the stockpile.
  void deposit_commodity(CommodType type, resource_t amount, player_t player) {
    ensure_colony(player).deposit(type, amount);
  }

  /// \brief Adjusts a sector's population, automatically maintaining
  /// planet-level demographic totals, player colony statistics, and
  /// state-driven sector colonization and abandonment transitions.
  void adjust_sector_population(Sector& sect, player_t player,
                                population_t civ_delta, population_t mil_delta);

  /// \brief Transfers population between sectors on this planet, handling
  /// colonization and abandonment transitions automatically.
  void move_sector_population(Sector& from, Sector& to, player_t player,
                              population_t amount, PopulationType type);

  /// \brief Infects a sector with `spores` belonging to `new_owner`, clearing
  /// any previous owner's population/garrison and keeping planet and colony
  /// census totals synchronized.
  void infect_sector(Sector& sect, player_t new_owner, population_t spores,
                     SectorType new_condition);

  /// \brief Converts up to `amount` civilians into troops on an owned sector,
  /// updating planet and colony demographic totals atomically.
  void enlist_troops(Sector& sect, population_t amount);

  /// \brief Converts up to `amount` troops back into civilians on an owned
  /// sector, updating planet and colony demographic totals atomically.
  void demobilize_troops(Sector& sect, population_t amount);

  /// \brief Reconciles and synchronizes all planet population totals, troop
  /// garrisons, mineral resource totals, owned sector counts, and mobilization
  /// points directly from the ground-truth sector grid.
  void sync_demographics(const SectorMap& smap);

  /// \brief Synchronizes demographics from `smap` and recalculates each
  /// colony's combat readiness (`mob_points / numsectsowned`) and gun count.
  void recalculate_mobilization(const SectorMap& smap);

  /// \brief Resets planet and per-colony turn demographic accumulators at the
  /// start of a planetary turn update.
  void reset_turn_state() noexcept;

  /// \brief Administrative/test-fixture override of planet-level demographic
  /// summary fields (`popn`, `troops`, `maxpopn`, `total_resources` must be
  /// `>= 0`).
  constexpr void
  admin_override_demographics(const PlanetDemographicOverride& overrides) {
    entity_detail::require_non_negative(overrides.popn.value_or(0),
                                        "Planet popn");
    entity_detail::require_non_negative(overrides.troops.value_or(0),
                                        "Planet troops");
    entity_detail::require_non_negative(overrides.maxpopn.value_or(0),
                                        "Planet maxpopn");
    entity_detail::require_non_negative(overrides.total_resources.value_or(0),
                                        "Planet total_resources");
    if (overrides.popn) data_.popn = *overrides.popn;
    if (overrides.troops) data_.troops = *overrides.troops;
    if (overrides.maxpopn) data_.maxpopn = *overrides.maxpopn;
    if (overrides.total_resources) {
      data_.total_resources = *overrides.total_resources;
    }
  }

  /// \brief Administrative/test-fixture override of per-colony demographic
  /// summary fields (`popn`, `troops`, `numsectsowned` must be `>= 0`).
  constexpr void admin_override_colony_demographics(
      player_t player, const ColonyDemographicOverride& overrides) {
    entity_detail::require_id_in_range(player, "Player ID");
    validate_colony_demographics(overrides.popn.value_or(0),
                                 overrides.troops.value_or(0),
                                 overrides.numsectsowned.value_or(0));
    auto& col = colonies_[player];
    if (overrides.popn) col.popn_ = *overrides.popn;
    if (overrides.troops) col.troops_ = *overrides.troops;
    if (overrides.numsectsowned) col.numsectsowned_ = *overrides.numsectsowned;
    if (overrides.mob_points) col.mob_points_ = *overrides.mob_points;
    if (overrides.comread) col.comread_ = *overrides.comread;
    if (overrides.guns) col.guns_ = *overrides.guns;
  }

  /// \brief Executes a planetary insurgency revolt against sectors owned by
  /// `victim_race`, transferring revolted sectors to `agent`, eliminating
  /// defending troops, and synchronizing planet demographics.
  /// \return Number of sectors that revolted.
  int revolt(SectorMap& smap, const Race& victim_race, player_t agent);

  /// \brief Updates planetary toxicity based on population overcapacity
  /// relative to maximum supportable capacity. Clamps toxicity within [0, 100].
  void update_toxicity() noexcept {
    if (data_.maxpopn > 0) {
      data_.toxic.adjust(std::saturate_cast<int>(data_.popn / data_.maxpopn));
    }
  }

  /// \brief If planetary toxicity exceeds ENVIR_DAMAGE_TOX, devastates a random
  /// sector, synchronizes planet demographics, and returns the devastated
  /// coordinates, or std::nullopt if no damage occurred.
  std::optional<Coordinates>
  process_toxic_environmental_damage(SectorMap& smap);

  /// \brief Selects an alien colony on the planet to steal resources from.
  [[nodiscard]] std::optional<player_t>
  select_victim_to_steal_from(std::span<const player_t> race_order) const;

private:
  friend struct PlanetPersistence;

  explicit constexpr Planet(const planet_struct& in) : data_(in) {
    if (data_.star_id < 1 || data_.planet_order < 1) {
      throw std::invalid_argument(std::format(
          "Planet (star_id, planet_order) must be >= (1, 1) (got ({}, {}))",
          data_.star_id, data_.planet_order));
    }
    entity_detail::require_finite_coords(data_.system_coordinates,
                                         "Planet system coordinates");
    (void)planet_detail::validate_grid_dimensions(data_.dimensions,
                                                  "planet dimensions");
    planet_detail::validate_planet_type(data_.type);
    entity_detail::require_non_negative(data_.popn, "Planet popn");
    entity_detail::require_non_negative(data_.troops, "Planet troops");
    entity_detail::require_non_negative(data_.maxpopn, "Planet maxpopn");
    entity_detail::require_non_negative(data_.total_resources,
                                        "Planet total_resources");
    entity_detail::require_positive(data_.slaved_to,
                                    "Planet slaved_to player ID");
    for (const auto& effect : data_.atmospheric_effects) {
      planet_detail::validate_atmospheric_effect(effect);
    }
    for (const auto [player, col_data] : in.colonies) {
      entity_detail::require_id_in_range(player, "Player ID");
      Colony hydrated{col_data};
      for (const auto [_, rt] : hydrated.routes()) {
        validate_landing_coords(rt.landing_coords());
      }
      colonies_.emplace(player, std::move(hydrated));
    }
    data_.colonies.clear();
  }

  [[nodiscard]] planet_struct get_struct() const {
    planet_struct out = data_;
    for (const auto [player, col] : colonies_) {
      out.colonies.emplace(player, col.to_struct());
    }
    return out;
  }

  void apply_sector_civ_delta(Sector& sect, player_t owner,
                              population_t civ_delta);
  void apply_sector_mil_delta(Sector& sect, player_t owner,
                              population_t mil_delta);
  void abandon_sector_if_empty(Sector& sect, player_t owner);

  constexpr void validate_landing_coords(Coordinates coords) const {
    if (!is_valid(coords)) {
      throw std::out_of_range(std::format(
          "Route landing coordinates ({}, {}) out of bounds for "
          "planet dimensions ({}, {})",
          coords.x, coords.y, data_.dimensions.x, data_.dimensions.y));
    }
  }

  template <typename Fn>
  constexpr void clear_route_field_and_prune(player_t player, int route_number,
                                             Fn&& fn) {
    const auto col_it = colonies_.find(player);
    if (col_it == colonies_.end()) return;
    auto& routes = col_it->second.routes_;
    const auto rt_it = routes.find(route_number);
    if (rt_it == routes.end()) return;
    fn(rt_it->second);
    if (rt_it->second.is_empty()) {
      routes.erase(rt_it);
    }
  }

  static constexpr Colony default_colony_{};
  planet_struct data_{};
  std::flat_map<player_t, Colony> colonies_;
};

/// \brief Persistence hydration boundary between aggregate storage records
/// (`planet_struct`, `colony_struct`, `route_struct` used by Glaze JSON
/// reflection) and `Planet` / `Colony` / `ShippingRoute` entities.
export struct PlanetPersistence {
  [[nodiscard]] static planet_struct to_struct(const Planet& planet) {
    return planet.get_struct();
  }
  [[nodiscard]] static Planet from_struct(const planet_struct& data) {
    return Planet{data};
  }
  [[nodiscard]] static constexpr colony_struct to_struct(const Colony& colony) {
    return colony.to_struct();
  }
  [[nodiscard]] static constexpr Colony from_struct(const colony_struct& data) {
    return Colony{data};
  }
  [[nodiscard]] static constexpr const route_struct&
  to_struct(const ShippingRoute& route) noexcept {
    return route.to_struct();
  }
  [[nodiscard]] static constexpr ShippingRoute
  from_struct(const route_struct& data) {
    return ShippingRoute{data};
  }
};

export enum class PlunderError {
  NoConquerors,
  EmptyLoot,
};

export struct PlayerLootShare {
  player_t player{0};
  Stockpile share{};

  [[nodiscard]] bool
  operator==(const PlayerLootShare&) const noexcept = default;
};

export struct PlunderDistribution {
  std::vector<PlayerLootShare> shares;
  Stockpile total_loot{};

  [[nodiscard]] bool
  operator==(const PlunderDistribution&) const noexcept = default;
};

/// \brief Divvies up a looted stockpile among conquerors.
/// The first (N - 1) conquerors receive their rounded share, while the final
/// conqueror receives all exact remaining leftovers, ensuring zero loss or
/// creation of commodities. Returns PlunderDistribution on success, or
/// PlunderError if conquerors list is empty or loot is empty.
export std::expected<PlunderDistribution, PlunderError>
calculate_plunder_distribution(Stockpile total_loot,
                               std::span<const player_t> conquerors);

/// \brief Localized exploration state grid for a planet map during turn
/// processing, replacing static TurnStats.Sectinfo arrays.
export class PlanetExplorationContext {
public:
  explicit PlanetExplorationContext(Coordinates dimensions);
  explicit PlanetExplorationContext(const Planet& planet);

  [[nodiscard]] Coordinates dimensions() const noexcept {
    return dimensions_;
  }

  [[nodiscard]] bool in_bounds(Coordinates c) const noexcept;
  [[nodiscard]] bool is_explored(Coordinates c, player_t player) const;
  [[nodiscard]] bool is_explored(Coordinates c) const;

  void set_explored(Coordinates c, player_t player);
  void clear_explored(Coordinates c, player_t player);

  [[nodiscard]] bool all_explored(player_t player) const;
  [[nodiscard]] bool all_explored() const;

  /// \brief Explores sectors surrounding sectors currently explored for player
  /// `p`. If `s.coords()` is already explored by `p`, marks adjacent neighbors
  /// as explored by `p`. If `s.coords()` is not explored by `p`, but owned by
  /// `p`, marks `s.coords()` as explored by `p`.
  void explore_sector(const Planet& planet, const Sector& s, player_t p);

private:
  [[nodiscard]] std::size_t index(Coordinates c) const noexcept {
    return static_cast<std::size_t>(c.y) *
               static_cast<std::size_t>(dimensions_.x) +
           static_cast<std::size_t>(c.x);
  }

  Coordinates dimensions_{0, 0};
  std::vector<std::flat_set<player_t>> explored_;
};

/// \brief Calculates destination coordinates on a planet grid for a single
/// compass/keypad direction step with horizontal toroidal wrapping.
export Coordinates get_move(const Planet& planet, char direction,
                            Coordinates from);

//* Return gravity for the Planet
double Planet::gravity() const {
  return static_cast<double>(num_sectors()) * GRAV_FACTOR;
}

double Planet::compatibility(const Race& race) const {
  /* make an adjustment for planetary temperature */
  const double temp_diff =
      std::abs(temp().as_double() - race.temp().as_double());
  double sum = 1.0 - 0.001 * temp_diff;
  if (sum <= 0.0) {
    return 0.0;
  }

  /* step through and report compatibility of each planetary gas */
  const double atmosphere = std::ranges::fold_left(
      all_atmosphere_conditions, 1.0,
      [&](double acc, AtmosphereConditions cond) {
        const int gas_diff =
            std::abs(conditions(cond).value() - race.conditions(cond).value());
        return acc * (1.0 - static_cast<double>(gas_diff) / 100.0);
      });
  sum *= atmosphere;
  sum *= toxic().complement().as_double();
  return sum;
}

ap_t Planet::get_points() const {
  switch (type()) {
    case PlanetType::ASTEROID:
      return ASTEROID_POINTS;
    case PlanetType::EARTH:
      return ap_t{
          uniform_rand(EARTH_POINTS_LOW.value(), EARTH_POINTS_HIGH.value())};
    case PlanetType::MARS:
      return ap_t{
          uniform_rand(MARS_POINTS_LOW.value(), MARS_POINTS_HIGH.value())};
    case PlanetType::ICEBALL:
      return ap_t{uniform_rand(ICEBALL_POINTS_LOW.value(),
                               ICEBALL_POINTS_HIGH.value())};
    case PlanetType::GASGIANT:
      return ap_t{uniform_rand(GASGIANT_POINTS_LOW.value(),
                               GASGIANT_POINTS_HIGH.value())};
    case PlanetType::WATER:
      return ap_t{
          uniform_rand(WATER_POINTS_LOW.value(), WATER_POINTS_HIGH.value())};
    case PlanetType::FOREST:
      return ap_t{
          uniform_rand(FOREST_POINTS_LOW.value(), FOREST_POINTS_HIGH.value())};
    case PlanetType::DESERT:
      return ap_t{
          uniform_rand(DESERT_POINTS_LOW.value(), DESERT_POINTS_HIGH.value())};
  }
}

export inline double tech_prod(const money_t investment,
                               const population_t popn) noexcept {
  if (investment <= 0 || popn <= 0) {
    return 0.0;
  }
  const double scale = static_cast<double>(popn) / 10000.0;
  return TECH_INVEST * std::log1p(static_cast<double>(investment) * scale) *
         std::numbers::log10e;
}

export constexpr gun_count_t planet_guns(resource_t points) noexcept {
  if (points < 0) return gun_count_t{}; /* shouldn't happen */
  return gun_count_t::clamped(std::min<resource_t>(
      PLAN_FIRE_LIM.value(), points / MOB_POINTS_PER_PLANET_GUN));
}
