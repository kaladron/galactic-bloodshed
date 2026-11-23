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
export class Sector;
export class SectorMap;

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
constexpr char planet_type_symbol(T) = delete;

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

/// Merchant shipping route parameters.
export struct plroute {
  bool set{false};  ///< Whether this merchant route is active
  std::optional<starnum_t> dest_star{
      std::nullopt};  ///< Destination star system ID
  std::optional<planetnum_t> dest_planet{
      std::nullopt};              ///< Destination planet number
  CommodityManifest load{};       ///< Commodities to load at destination
  CommodityManifest unload{};     ///< Commodities to unload at destination
  Coordinates dest_coords{0, 0};  ///< Landing coordinates on destination planet

  /// Returns whether both destination star and planet are configured.
  [[nodiscard]] constexpr bool has_destination() const noexcept {
    return dest_star.has_value();
  }

  /// Atomically configures the destination planet for this shipping route.
  constexpr void set_destination(starnum_t star, planetnum_t planet) noexcept {
    dest_star = star;
    dest_planet = planet;
  }

  /// Clears the destination planet for this shipping route.
  constexpr void clear_destination() noexcept {
    dest_star = std::nullopt;
    dest_planet = std::nullopt;
  }

  [[nodiscard]] bool operator==(const plroute&) const noexcept = default;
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

  [[nodiscard]] Stockpile split_share(std::size_t shares) const noexcept {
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

export struct Colony {      // per-player planetary colony state
  resource_t fuel = 0;      // fuel for powering things
  resource_t destruct = 0;  // destructive potential
  resource_t resource = 0;  // resources in storage
  population_t popn = 0;
  population_t troops = 0;
  resource_t crystals = 0;

  TurnProduction last_production{};

  money_t tech_invest = 0;
  sector_count_t numsectsowned = 0;

  Percentage comread{0};  // combat readiness (mobilization)
  Percentage mob_set{0};  // mobilization target
  std::optional<Percentage> tox_thresh =
      std::nullopt;  // min to build a waste can

  bool explored = false;
  std::uint32_t autorep = 0;
  Percentage tax{0};     // tax rate
  Percentage newtax{0};  // new tax rate (after update)
  gun_count_t guns = 0;  // number of planet guns (mob/5)

  /* merchant shipping parameters */
  std::array<plroute, MAX_ROUTES> route{};

  /// \brief Access a merchant route slot by its 1-based route number
  /// (`1..MAX_ROUTES`). Throws `std::out_of_range` if out of bounds.
  [[nodiscard]] const plroute& route_at(int route_number) const {
    return route.at(static_cast<std::size_t>(route_number - 1));
  }
  [[nodiscard]] plroute& route_at(int route_number) {
    return route.at(static_cast<std::size_t>(route_number - 1));
  }

  std::uint32_t mob_points = 0;

  /// \brief Returns a snapshot of current stockpiles.
  [[nodiscard]] Stockpile stockpile() const noexcept {
    return Stockpile{
        .resources = resource,
        .destruct = destruct,
        .fuel = fuel,
        .crystals = crystals,
    };
  }

  /// \brief Atomically extracts all stored stockpiles from this colony and
  /// resets them to zero.
  Stockpile drain_stockpile() noexcept {
    const Stockpile looted = stockpile();
    resource = 0;
    destruct = 0;
    fuel = 0;
    crystals = 0;
    return looted;
  }

  /// \brief Atomically deposits a stockpile bundle into this colony.
  void deposit_stockpile(const Stockpile& bundle) noexcept {
    resource += bundle.resources;
    destruct += bundle.destruct;
    fuel += bundle.fuel;
    crystals += bundle.crystals;
  }

  /// \brief Deposits turn production outputs into planetary stockpiles.
  void deposit_production(resource_t fuel_in, resource_t res_in,
                          resource_t dest_in, resource_t crystals_in) noexcept {
    deposit_stockpile(Stockpile{
        .resources = res_in,
        .destruct = dest_in,
        .fuel = fuel_in,
        .crystals = crystals_in,
    });
  }

  /// \brief Deposits a stockpile bundle into planetary stockpiles.
  void deposit_production(const Stockpile& bundle) noexcept {
    deposit_stockpile(bundle);
  }

  /// \brief Taxes the population on this planet, generating revenue for the
  /// governor. Adjusts the active tax rate towards `newtax` (capped at +5% max
  /// increase per update). If the race has no active government center, tax
  /// collection is disabled (returns 0).
  money_t collect_tax(Race::gov& gov, const Race& race) noexcept;

  /// \brief Deducts technology investment from governor treasury, calculating
  /// and applying tech advancement points to the race. If the treasury has
  /// insufficient funds or no active government center exists, returns 0.0.
  double invest_tech(Race::gov& gov, Race& race) noexcept;

  /// \brief Updates combat readiness and planetary defense guns based on
  /// average mobilization.
  void update_combat_readiness(std::uint32_t total_mob_points) noexcept;
};

/// Transitional alias retained while migrating `.info()` callers onto `Colony`.
export using plinfo = Colony;

// Internal struct holding raw planet data for serialization
export struct planet_struct {
  SystemCoordinates system_coordinates{0.0, 0.0};
  Coordinates dimensions{0, 0};

  std::flat_map<player_t, Colony> info;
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

  starnum_t star_id{};
  planetnum_t planet_order{};
};

export class Planet {
public:
  // Constructors
  constexpr Planet(const planet_struct& in) : data_(in) {
    if (data_.star_id < 1 || data_.planet_order < 1) {
      throw std::invalid_argument(std::format(
          "Planet (star_id, planet_order) must be >= (1, 1) (got ({}, {}))",
          data_.star_id, data_.planet_order));
    }
  }
  constexpr Planet(starnum_t star_id, planetnum_t planet_order,
                   PlanetType type = PlanetType::EARTH,
                   Coordinates dimensions = {10, 10})
      : Planet(planet_struct{
            .dimensions = dimensions,
            .type = type,
            .star_id = star_id,
            .planet_order = planet_order,
        }) {}
  Planet(Planet&) = delete;
  Planet& operator=(const Planet&) = delete;
  constexpr Planet(Planet&&) = default;
  constexpr Planet& operator=(Planet&&) = default;
  constexpr ~Planet() = default;

  /// \brief Returns continuous in-system coordinates relative to the host star
  /// (+/- SYSTEMSIZE = 2,000).
  [[nodiscard]] constexpr SystemCoordinates
  system_coordinates() const noexcept {
    return data_.system_coordinates;
  }
  constexpr SystemCoordinates& system_coordinates() noexcept {
    return data_.system_coordinates;
  }

  /// \brief Sets continuous in-system coordinates relative to the host star.
  constexpr void set_system_coordinates(SystemCoordinates coords) noexcept {
    data_.system_coordinates = coords;
  }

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
  constexpr Coordinates& dimensions() noexcept {
    return data_.dimensions;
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

  [[nodiscard]] population_t popn() const {
    return data_.popn;
  }
  population_t& popn() {
    return data_.popn;
  }

  [[nodiscard]] population_t troops() const {
    return data_.troops;
  }
  population_t& troops() {
    return data_.troops;
  }

  [[nodiscard]] population_t maxpopn() const {
    return data_.maxpopn;
  }
  population_t& maxpopn() {
    return data_.maxpopn;
  }

  [[nodiscard]] resource_t total_resources() const {
    return data_.total_resources;
  }
  resource_t& total_resources() {
    return data_.total_resources;
  }

  [[nodiscard]] std::optional<player_t> slaved_to() const noexcept {
    return data_.slaved_to;
  }
  std::optional<player_t>& slaved_to() noexcept {
    return data_.slaved_to;
  }

  [[nodiscard]] PlanetType type() const {
    return data_.type;
  }
  PlanetType& type() {
    return data_.type;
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
  compat_cost_multiplier(SectorType sector) const noexcept {
    return compat_cost_multiplier(data_.type, sector);
  }

  /// \brief Returns the homeworld sector compatibility cost multiplier for a
  /// planet type and sector type.
  [[nodiscard]] static constexpr double
  compat_cost_multiplier(PlanetType planet, SectorType sector) noexcept {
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
  [[nodiscard]] constexpr bool
  is_common_sector(SectorType sector) const noexcept {
    return is_common_sector(data_.type, sector);
  }

  /// \brief Returns whether a sector type is common (native) on a planet type
  /// (`compat_cost_multiplier == 1.0`).
  [[nodiscard]] static constexpr bool
  is_common_sector(PlanetType planet, SectorType sector) noexcept {
    return compat_cost_multiplier(planet, sector) == 1.0;
  }

  [[nodiscard]] std::uint32_t expltimer() const noexcept {
    return data_.expltimer;
  }
  std::uint32_t& expltimer() noexcept {
    return data_.expltimer;
  }

  [[nodiscard]] bool explored() const noexcept {
    return data_.explored;
  }
  bool& explored() noexcept {
    return data_.explored;
  }

  [[nodiscard]] starnum_t star_id() const {
    return data_.star_id;
  }

  [[nodiscard]] planetnum_t planet_order() const {
    return data_.planet_order;
  }

  // Per-player colony accessors (1-based player ID).
  // Returned references and std::optional<...&> views borrow from the
  // contiguous std::flat_map storage and are invalidated by ensure_colony() or
  // remove_colony().
  [[nodiscard]] constexpr bool has_colony(player_t player) const noexcept {
    return data_.info.contains(player);
  }
  [[nodiscard]] constexpr const Colony& colony(player_t player) const noexcept
      [[clang::lifetimebound]] {
    const auto it = data_.info.find(player);
    return (it != data_.info.end()) ? it->second : default_colony_;
  }
  [[nodiscard]] constexpr const Colony& colony(const Race& race) const noexcept
      [[clang::lifetimebound]] {
    return colony(race.Playernum);
  }
  [[nodiscard]] constexpr std::optional<const Colony&>
  find_colony(player_t player) const noexcept [[clang::lifetimebound]] {
    const auto it = data_.info.find(player);
    if (it == data_.info.end()) return std::nullopt;
    return it->second;
  }
  [[nodiscard]] constexpr std::optional<Colony&>
  find_colony_mut(player_t player) noexcept [[clang::lifetimebound]] {
    const auto it = data_.info.find(player);
    if (it == data_.info.end()) return std::nullopt;
    return it->second;
  }
  constexpr Colony& ensure_colony(player_t player) [[clang::lifetimebound]] {
    if (player < 1) {
      throw std::out_of_range(std::format(
          "Player ID {} out of range (must be >= 1)", player.value));
    }
    return data_.info[player];
  }
  constexpr Colony& ensure_colony(const Race& race) [[clang::lifetimebound]] {
    return ensure_colony(race.Playernum);
  }
  constexpr bool remove_colony(player_t player) noexcept {
    return data_.info.erase(player) > 0;
  }
  [[nodiscard]] constexpr const std::flat_map<player_t, Colony>&
  colonies() const noexcept [[clang::lifetimebound]] {
    return data_.info;
  }

  // Legacy per-player colony accessors (retained until Commit 67)
  [[nodiscard]] bool has_info(player_t player) const noexcept {
    return has_colony(player);
  }
  [[nodiscard]] const std::flat_map<player_t, Colony>&
  info_map() const noexcept {
    return data_.info;
  }
  [[nodiscard]] std::flat_map<player_t, Colony>& info_map() noexcept {
    return data_.info;
  }
  [[nodiscard]] const Colony& info(player_t player) const {
    if (player < 1) {
      throw std::out_of_range(std::format(
          "Player ID {} out of range (must be >= 1)", player.value));
    }
    return colony(player);
  }
  Colony& info(player_t player) {
    return ensure_colony(player);
  }
  [[nodiscard]] const Colony& info(const Race& race) const {
    return info(race.Playernum);
  }
  Colony& info(const Race& race) {
    return info(race.Playernum);
  }

  /// \brief Returns whether this planet has been explored by the given player.
  [[nodiscard]] constexpr bool is_explored_by(player_t player) const noexcept {
    return colony(player).explored;
  }

  /// \brief Marks this planet as explored by the given player.
  constexpr void mark_explored_by(player_t player) {
    ensure_colony(player).explored = true;
  }

  /// \brief Returns the number of sectors owned by the given player on this
  /// planet without inserting into the colony map.
  [[nodiscard]] constexpr sector_count_t
  sectors_owned_by(player_t player) const noexcept {
    return colony(player).numsectsowned;
  }

  /// \brief Returns the number of sectors owned by the given race on this
  /// planet without inserting into the colony map.
  [[nodiscard]] constexpr sector_count_t
  sectors_owned_by(const Race& race) const noexcept {
    return sectors_owned_by(race.Playernum);
  }

  [[nodiscard]] constexpr temperature_t rtemp() const noexcept {
    return data_.rtemp;
  }
  constexpr temperature_t& rtemp() noexcept {
    return data_.rtemp;
  }

  [[nodiscard]] constexpr temperature_t temp() const noexcept {
    return data_.temp;
  }
  constexpr temperature_t& temp() noexcept {
    return data_.temp;
  }

  [[nodiscard]] Percentage toxic() const noexcept {
    return data_.toxic;
  }
  Percentage& toxic() noexcept {
    return data_.toxic;
  }

  [[nodiscard]] Percentage toxicity() const noexcept {
    return data_.toxic;
  }

  [[nodiscard]] const ConditionValues& conditions() const noexcept {
    return data_.conditions;
  }
  [[nodiscard]] ConditionValues& conditions() noexcept {
    return data_.conditions;
  }

  [[nodiscard]] Percentage
  conditions(AtmosphereConditions cond) const noexcept {
    return data_.conditions[cond];
  }

  [[nodiscard]] Percentage& conditions(AtmosphereConditions cond) noexcept {
    return data_.conditions[cond];
  }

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
    return colony(*data_.slaved_to).popn <= (data_.popn / 1000);
  }

  /// \brief Calculates the number of random sector draws during a slave
  /// revolt (1 sector draw per 1,000 planet population).
  [[nodiscard]] int calculate_revolt_devastation_count() const noexcept {
    return std::saturate_cast<int>(std::max<population_t>(0, data_.popn) /
                                   1000);
  }

  /// \brief Enslaves the planet to a master player.
  void enslave_to(player_t master) noexcept {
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
    auto& col = ensure_colony(player);
    switch (type) {
      case CommodType::RESOURCE:
        col.resource += amount;
        break;
      case CommodType::FUEL:
        col.fuel += amount;
        break;
      case CommodType::DESTRUCT:
        col.destruct += amount;
        break;
      case CommodType::CRYSTAL:
        col.crystals += amount;
        break;
    }
  }

  /// \brief Adjusts a sector's population, automatically maintaining
  /// planet-level demographic totals, player colony statistics, and
  /// state-driven sector colonization and abandonment transitions.
  void adjust_sector_population(Sector& sect, player_t player,
                                population_t civ_delta,
                                population_t mil_delta) noexcept;

  /// \brief Transfers population between sectors on this planet, handling
  /// colonization and abandonment transitions automatically.
  void move_sector_population(Sector& from, Sector& to, player_t player,
                              population_t amount,
                              PopulationType type) noexcept;

  /// \brief Reconciles and synchronizes all planet population totals, troop
  /// garrisons, owned sector counts, and mobilization points directly from the
  /// ground-truth sector grid.
  void sync_demographics(const SectorMap& smap) noexcept;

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
  /// sector and returns the devastated coordinates, or std::nullopt if no
  /// damage occurred.
  std::optional<Coordinates>
  process_toxic_environmental_damage(SectorMap& smap) const;

  /// \brief Selects an alien colony on the planet to steal resources from.
  [[nodiscard]] std::optional<player_t>
  select_victim_to_steal_from(std::span<const player_t> race_order) const;

  // For repository serialization
  [[nodiscard]] planet_struct get_struct() const {
    return data_;
  }

private:
  static constexpr Colony default_colony_{};
  planet_struct data_{};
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
  const double temp_diff = std::abs(static_cast<double>(temp().value()) -
                                    static_cast<double>(race.temp.value()));
  double sum = 1.0 - 0.001 * temp_diff;
  if (sum <= 0.0) {
    return 0.0;
  }

  /* step through and report compatibility of each planetary gas */
  double atmosphere = 1.0;
  for (AtmosphereConditions cond : all_atmosphere_conditions) {
    const int gas_diff =
        std::abs(conditions(cond).value() - race.conditions[cond].value());
    atmosphere *= 1.0 - static_cast<double>(gas_diff) / 100.0;
  }
  sum *= atmosphere;
  sum *= static_cast<double>(toxic().complement().value());
  return sum;
}

ap_t Planet::get_points() const {
  switch (type()) {
    case PlanetType::ASTEROID:
      return ASTEROID_POINTS;
    case PlanetType::EARTH:
      return uniform_rand(EARTH_POINTS_LOW, EARTH_POINTS_HIGH);
    case PlanetType::MARS:
      return uniform_rand(MARS_POINTS_LOW, MARS_POINTS_HIGH);
    case PlanetType::ICEBALL:
      return uniform_rand(ICEBALL_POINTS_LOW, ICEBALL_POINTS_HIGH);
    case PlanetType::GASGIANT:
      return uniform_rand(GASGIANT_POINTS_LOW, GASGIANT_POINTS_HIGH);
    case PlanetType::WATER:
      return uniform_rand(WATER_POINTS_LOW, WATER_POINTS_HIGH);
    case PlanetType::FOREST:
      return uniform_rand(FOREST_POINTS_LOW, FOREST_POINTS_HIGH);
    case PlanetType::DESERT:
      return uniform_rand(DESERT_POINTS_LOW, DESERT_POINTS_HIGH);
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
  if (points < 0) return 0; /* shouldn't happen */
  return static_cast<gun_count_t>(
      std::min<resource_t>(PLAN_FIRE_LIM, points / MOB_POINTS_PER_PLANET_GUN));
}
