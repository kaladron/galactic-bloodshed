// SPDX-License-Identifier: Apache-2.0

/// \file construction.cppm
/// \brief Ship construction validation, factory spawning, and shipping cost
/// mechanics.

export module gb.mechanics:construction;

import gb.entities;
import gb.services;
import std;

export enum class PlanetBuildErrorReason {
  EnslavedByForeignPlayer,
  NotAuthorizedInSystem,
};

export struct PlanetBuildError {
  PlanetBuildErrorReason reason{PlanetBuildErrorReason::NotAuthorizedInSystem};
  player_t enslaving_player{0};
};

export enum class ShipBuildError {
  ShipDead,
  ShipIrradiated,
  NotOwner,
  NotAuthorizedGovernor,
  CannotConstructShips,
  NoCrew,
  ShipDocked,
  ShipDamaged,
  FactoryNotOnline,
  FactoryNotLanded,
};

export struct ShipBuildLocation {
  ScopeLevel level{ScopeLevel::LEVEL_UNIV};
  starnum_t snum{0};
  planetnum_t pnum{0};
};

export struct CreatedShipSummary {
  std::string ship_display;
  resource_t build_cost{0};
  double tech{0.0};
  std::optional<Coordinates> landed_sector{std::nullopt};
  std::optional<Percentage> previous_toxicity{std::nullopt};
  std::optional<Percentage> updated_toxicity{std::nullopt};
};

export struct InitializedShipReport {
  ShipType ship_type{ShipType::STYPE_POD};
  double tele_range{0.0};
  Percentage damage{0};
  bool can_repair{false};
  bool has_crew_capacity{false};
  population_t loaded_crew{0};
  fuel_t loaded_fuel{0.0};
};

export resource_t Shipcost(ShipType, const Race&);
export std::tuple<money_t, double>
shipping_cost(EntityManager& em, starnum_t to, starnum_t from, money_t value);
export std::expected<void, std::string> can_build_on_ship(ShipType, const Race&,
                                                          const Ship&);
export std::optional<ShipType> get_build_type(char);
export [[nodiscard]] inline std::optional<ShipType>
get_build_type(std::string_view token) {
  return get_build_type(first_char(token));
}
export std::unique_ptr<Ship> getship(ShipType, const Race&);
export std::expected<ShipBuildLocation, ShipBuildError>
build_at_ship(player_t playernum, governor_t governor, bool god,
              const Ship& builder, EntityManager* em = nullptr);
export CreatedShipSummary create_ship_by_planet(EntityManager& entity_manager,
                                                player_t, governor_t,
                                                const Race&, Ship&, Planet&,
                                                starnum_t, planetnum_t,
                                                Coordinates land_coords);
export std::expected<void, PlanetBuildError>
can_build_at_planet(player_t playernum, governor_t governor, const Star& star,
                    const Planet& planet);
export std::expected<void, std::string> can_build_this(ShipType what,
                                                       const Race& race);
export std::expected<void, std::string>
validate_sector_build_site(EntityManager& entity_manager, ShipType what,
                           const Race& race, const Planet& planet,
                           const Sector& sector, const Coordinates& c);
export std::expected<void, std::string>
can_build_on_sector(EntityManager& entity_manager, ShipType what,
                    const Race& race, const Planet& planet,
                    const Sector& sector, const Coordinates& c);
export int getcount(const command_t& argv, std::size_t elem);
export std::pair<population_t, fuel_t> autoload_at_planet(player_t Playernum,
                                                          const Ship& s,
                                                          Planet& planet,
                                                          Sector& sector);
export std::pair<population_t, fuel_t> autoload_at_ship(const Ship& s, Ship& b,
                                                        double race_mass = 1.0);
export InitializedShipReport
initialize_new_ship(const Race& race, governor_t governor, Ship& newship,
                    fuel_t load_fuel, population_t load_crew);
export std::unique_ptr<Ship> getfactship(const FactoryShip& b);

export CreatedShipSummary create_ship_by_ship(EntityManager& entity_manager,
                                              player_t Playernum,
                                              governor_t Governor,
                                              const Race& race, bool outside,
                                              Ship& newship, Ship& builder);

export std::optional<std::pair<starnum_t, planetnum_t>>
resolve_ship_planet_orbit(EntityManager& em, const Ship& ship);

export enum class ScrapError {
  NoCrew,
  InsufficientUniverseAp,
  InsufficientStarAp,
  OtherShipNotDocked,
};

export struct ScrapShipResult {
  std::string ship_display;
  bool was_landed{false};
  bool reclaimed{false};
  std::optional<int> toxin_released{std::nullopt};
  resource_t original_cost{0};
  bool has_resource_stockpile{false};
  resource_t initial_scrap_value{0};
  std::optional<resource_t> resource_room_limit{std::nullopt};
  fuel_t initial_fuel{0.0};
  std::optional<fuel_t> fuel_room_limit{std::nullopt};
  resource_t initial_destruct{0};
  std::optional<resource_t> destruct_room_limit{std::nullopt};
  population_t initial_popn{0};
  population_t initial_troops{0};
  bool foreign_sector_blocks_crew{false};
  std::optional<population_t> troops_room_limit{std::nullopt};
  std::optional<population_t> crew_room_limit{std::nullopt};
  resource_t initial_crystals{0};
  bool foreign_sector_blocks_crystals{false};
  std::optional<resource_t> crystals_room_limit{std::nullopt};
  resource_t recovered_crystals{0};
  std::optional<Coordinates> colonized_sector{std::nullopt};
};

export std::expected<ScrapShipResult, ScrapError>
scrap_single_ship(EntityManager& entity_manager, Ship& s, const Race& race);

export struct FactoryDesignStats {
  resource_t build_cost{0};
  double base_mass{0.0};
  ship_size_t design_size{0};
  double complexity{0.0};
  double race_tech{0.0};
};

export struct FactorySpecsViewModel {
  bool is_online{false};
  std::string ship_name;
  std::string ship_class;
  resource_t build_cost{0};
  double base_mass{0.0};
  ship_size_t design_size{0};
  double complexity{0.0};
  double race_tech{0.0};
  armor_t armor{0};
  population_t max_crew{0};
  fuel_t max_fuel{0.0};
  resource_t max_resource{0};
  hangar_t max_hangar{0};
  resource_t max_destruct{0};
  speed_t max_speed{0};
  bool has_primary{false};
  GunBattery primary_battery;
  bool has_secondary{false};
  GunBattery secondary_battery;
  bool can_mount{false};
  bool mount{false};
  bool can_hyperjump{false};
  bool hyperdrive{false};
  bool can_mount_laser{false};
  bool laser{false};
  bool has_cew{false};
  weapon_power_t cew{0};
  weapon_range_t cew_range{0};
};

export enum class FactoryMakeError {
  IllegalShipLetter,
  GodOnlyShip,
  DoesNotRequireFactory,
  GroundUnitRequiresSurfaceFactory,
  MaxCostExceeded,
};

export struct FactoryMakeResult {
  std::string ship_name;
  FactoryDesignStats stats{};
};

export enum class ShipToggleAttr {
  Mount,
  Hyperdrive,
  Laser,
};

export enum class ShipScalarAttr {
  Armor,
  Crew,
  Cargo,
  Hangar,
  Fuel,
  Destruct,
  Speed,
};

export enum class BatterySlot {
  Primary,
  Secondary,
};

export enum class CewAttr {
  Strength,
  Range,
};

export struct ToggleAttributeChange {
  ShipToggleAttr attr{ShipToggleAttr::Mount};
};

/// Invariant: `value` is non-negative (`>= 0`).
export struct ScalarAttributeChange {
  ShipScalarAttr attr{ShipScalarAttr::Armor};
  int value{0};
};

/// Invariant: `strength` is non-negative (`>= 0`).
export struct BatteryStrengthChange {
  BatterySlot slot{BatterySlot::Primary};
  gun_count_t strength{0};
};

export struct BatteryCaliberChange {
  BatterySlot slot{BatterySlot::Primary};
  guntype_t caliber{guntype_t::LIGHT};
};

/// Invariant: `value` is non-negative (`>= 0`).
export struct CewAttributeChange {
  CewAttr attr{CewAttr::Strength};
  int value{0};
};

export using ShipSpecChange =
    std::variant<ToggleAttributeChange, ScalarAttributeChange,
                 BatteryStrengthChange, BatteryCaliberChange,
                 CewAttributeChange>;

export enum class FactoryModifyError {
  NoShipDesignSpecified,
  OnlyHyperdriveModifiable,
  CannotModifyShip,
  NoCewDiscovery,
  NoLaserDiscovery,
  InvalidCharacteristic,
  MaxCostExceeded,
};

export struct FactoryModifyResult {
  FactoryDesignStats stats{};
};

export [[nodiscard]] std::optional<FactorySpecsViewModel>
inspect_factory_specs(const FactoryShip& dirship, const Race& race);

export [[nodiscard]] std::expected<FactoryMakeResult, FactoryMakeError>
configure_factory_blueprint(FactoryShip& dirship, const Race& race,
                            shipnum_t factory_shipno, char shipc,
                            const Ship* carrier = nullptr);

export [[nodiscard]] std::expected<FactoryModifyResult, FactoryModifyError>
modify_factory_attribute(FactoryShip& dirship, const Race& race,
                         const ShipSpecChange& change);

export enum class UpgradeErrorReason {
  ShipDamaged,
  CannotUpgradeFactory,
  CannotUpgradeShip,
  InvalidGunCharacteristic,
  NoCaliberDefined,
  RidiculousSetting,
  InvalidCaliber,
  NoCewDiscovery,
  InvalidCewOption,
  NoCrystalDiscovery,
  NoLaserDiscovery,
  InvalidCharacteristic,
  InsufficientTech,
  InsufficientCarrierHangar,
  CannotDowngrade,
  NoChange,
  InsufficientResources,
};

export struct UpgradeError {
  UpgradeErrorReason reason{UpgradeErrorReason::InvalidCharacteristic};
  double required_tech{0.0};
  char carrier_letter{' '};
  shipnum_t carrier_shipno{0};
  long more_hangar_needed{0};
  resource_t old_cost{0};
  resource_t new_cost{0};
  resource_t net_cost{0};
};

export struct UpgradeShipResult {
  resource_t old_cost{0};
  resource_t new_cost{0};
  resource_t net_cost{0};
};

export [[nodiscard]] std::expected<UpgradeShipResult, UpgradeError>
upgrade_single_ship(EntityManager& entity_manager, Ship& dirship,
                    const Race& race, const command_t& argv);
