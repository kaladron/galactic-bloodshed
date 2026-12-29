// SPDX-License-Identifier: Apache-2.0

/// \file navigation.cppm
/// \brief Ship navigation, sublight/hyperdrive movement, trip simulation, and
/// ship order mechanics.

module;

export module gb.mechanics:navigation;

import gb.entities;
import gb.services;
import std;

export struct CapturedShipEvent {
  shipnum_t ship_number{0};
  std::string ship_display;
  player_t new_owner{0};
  governor_t new_governor{0};
};

export struct CapturedShipsReport {
  std::vector<CapturedShipEvent> captured_ships;
};

/// \brief Collateral casualties and system damage inflicted on a target ship.
export struct CollateralDamage {
  population_t civilian_casualties{0};
  population_t military_casualties{0};
  gun_count_t primary_guns_lost{0};
  gun_count_t secondary_guns_lost{0};
};

export struct CriticalHitSystemsDamage {
  bool cew_destroyed{false};
  bool laser_destroyed{false};
  bool cloak_destroyed{false};
  bool hyper_drive_destroyed{false};
  std::optional<speed_t> reduced_max_speed{std::nullopt};
  std::optional<armor_t> reduced_armor{std::nullopt};
};

export struct CriticalHitResult {
  hit_count_t count{0};
  damage_t damage{0};
  CriticalHitSystemsDamage systems{};
};

export enum class ShipShotAttackerKind {
  Ship,
  Planet,
};

export enum class ShipShotWeaponKind {
  Radiation,
  Cew,
  FocusedLaser,
  Laser,
  LightGuns,
  MediumGuns,
  HeavyGuns,
};

export struct ShipShotResult {
  ShipShotAttackerKind attacker_kind{ShipShotAttackerKind::Ship};
  player_t attacker_player{0};
  std::string attacker_display;
  std::string target_location_display;
  std::string target_display;
  bool target_alive{true};
  ShipShotWeaponKind weapon{ShipShotWeaponKind::LightGuns};
  weapon_power_t strength{0};
  double range{0.0};
  hit_count_t hits{0};
  hit_odds_t hit_probability{0};
  damage_t damage{0};
  damage_t total_damage{0};
  radiation_t radiation_dosage{0};
  radiation_t total_radiation{0};
  std::optional<armor_t> armor_reduced_to{std::nullopt};
  hit_count_t penetrations{0};
  armor_t effective_armor{0};
  armor_t defense{0};
  double penetration_probability{0.0};
  CriticalHitResult critical{};
  CollateralDamage collateral{};
};

export armor_t getdefense(EntityManager&, const Ship&);
export CapturedShipsReport capture_stuff(EntityManager&, const Ship&);
export void domass(Ship&, EntityManager&);
export void doown(Ship&, EntityManager&);
export std::string prin_ship_orbits(EntityManager&, const Ship&);
export std::string format_ship_dest(EntityManager&, const Ship&);
export [[nodiscard]] double compute_hyperjump_fuel(const Ship& ship,
                                                   double dist) noexcept;
export void moveship(EntityManager&, Ship& ship, bool is_update,
                     bool send_messages, bool checking_fuel);
export void msg_OOF(EntityManager&, const Ship& ship);
export bool followable(EntityManager&, const Ship& ship, const Ship& target);
export std::string dispshiploc_brief(EntityManager&, const Ship&);
export std::string dispshiploc(EntityManager&, const Ship&);

export std::tuple<bool, segments_t> do_trip(const Place&, SimulatedShip&,
                                            double fuel, double gravity_factor,
                                            UniverseCoordinates dest_coords,
                                            EntityManager&);

export enum class ArrivalTimeStatus {
  Available,
  ServerStateUnavailable,
  SegmentDiscrepancy,
};

export struct TripEstimate {
  double distance = 0.0;
  segments_t segments = 0;
  double fuel_used = 0.0;
  double launch_gravity_fuel = 0.0;
  std::string launch_planet_name;
  ArrivalTimeStatus arrival_status = ArrivalTimeStatus::Available;
  std::time_t estimated_arrival_time = 0;
};

export TripEstimate compute_trip_estimate(EntityManager& em, double dist,
                                          double fuel, double grav, double mass,
                                          segments_t segs,
                                          std::string_view plan_buf);

export struct ShipOrdersHeader {};

export struct ShipOrderStatus {
  shipnum_t ship_number{0};
  char type_letter{' '};
  std::string name;
  char hyper_indicator{' '};
  speed_t speed{0};
  std::string orbits_display;
  std::string destination_display;
  std::string combat_options;
  std::string navigation_options;
  std::string specialty_options;
  bool has_hyperdrive_jump{false};
  double jump_distance{0.0};
  double jump_fuel_cost{0.0};
  bool insufficient_fuel_capacity{false};
};

export enum class OrderErrorReason {
  ShipIrradiated,
  ShipHasNoCrew,
  CannotBeAssignedOrders,
  ShipDockedUseLaunchOrUndock,
  NoHyperDriveCapability,
  DestinationMustBeStarOrPlanet,
  CannotProtectSelf,
  CannotProtect,
  TargetShipNotFound,
  CannotBeLaunched,
  ShipDockedUndockOrLaunchFirst,
  InvalidPlace,
  TargetShipOutOfRange,
  SystemUnexplored,
  ShipTypeCannotRetaliate,
  ShipCannotRetaliate,
  NoLaser,
  NotEquippedWithCombatLasers,
  NoCrystalMounted,
  NotEquippedToLand,
  NoSpeedRating,
  NoPrimaryGuns,
  NoSecondaryGuns,
  OnlyMissilesCanScatter,
  OnlyMissilesCanBeDesignated,
  UseOnForFactory,
  NoSwitchSetting,
  ShipBeingTransported,
  NotTerraformerOrPlow,
  EmptyCyclingMoveOrders,
  InvalidMoveDirection,
  CannotAssignTriggerRadius,
  NotATransporter,
  CannotTransportToSelf,
  CannotAimShip,
  NotASpaceMirror,
  NotEnoughManeuveringFuel,
  MirrorDocked,
  AimPlaceError,
  ThisShipHasNoSwitch,
  DamagedShipsCannotBeActivated,
  ShipAlreadyActivated,
  FactoryNoDesign,
  FactoryBeingTransported,
  GroundUnitInHabitatFactory,
  InsufficientHabitatResourcesForFactory,
  InsufficientHabitatHangarForFactory,
  CannotActivateFactoryHere,
  PlanetEnslaved,
  InsufficientPlanetResourcesForFactory,
  CannotDeactivateFactory,
};

export struct OrderError {
  OrderErrorReason reason{OrderErrorReason::CannotBeAssignedOrders};
  std::string ship_display;
  radiation_t radiation{0};
  std::optional<PlaceError> place_error{std::nullopt};
  char invalid_move_char{'\0'};
  double required_fuel{0.0};
  resource_t required_resources{0};
  shipnum_t habitat_ship{0};
  int hangar_needed{0};
  player_t enslaving_player{0};
};

export enum class OrderUpdateNotice {
  None,
  SpeedClamped,
  SalvoClamped,
  MineArmed,
  MineDisarmed,
  TransporterReady,
  TransporterStopped,
  MoveTruncatedLength,
  MoveTruncatedAfterModeChar,
  TransportTargetSet,
  Aimed,
  FactoryActivated,
};

export enum class TelescopeSurveyOutcome {
  None,
  NothingAtUniv,
  NothingOfUseAtShip,
  StarSurveyed,
  StarTooFar,
  PlanetSurveyed,
  PlanetTooFar,
};

export struct OrderUpdate {
  bool modified{true};
  OrderUpdateNotice notice{OrderUpdateNotice::None};
  std::string ship_display;
  speed_t requested_speed{0};
  speed_t effective_speed{0};
  gun_count_t requested_salvo{0};
  gun_count_t effective_salvo{0};
  std::size_t max_moves{0};
  char truncated_after_char{'\0'};
  shipnum_t target_ship{0};
  std::string aim_target;
  TelescopeSurveyOutcome survey_outcome{TelescopeSurveyOutcome::None};
  double survey_distance{0.0};
  double tele_range{0.0};
  resource_t factory_activation_cost{0};
};

export enum class SimpleShipOrder {
  Scatter,
  Switch,
  Explosive,
  Radiative,
  PowerOn,
  PowerOff,
};

export enum class ShipToggleOrderKind {
  Defense,
  Jump,
  Evade,
  Bombard,
  Retaliate,
  Focus,
};

export struct ShipToggleOrder {
  ShipToggleOrderKind kind{ShipToggleOrderKind::Defense};
  bool enabled{false};
};

export struct MaxSpeed {};
export using SpeedOrderTarget = std::variant<speed_t, MaxSpeed>;
export struct SpeedOrder {
  SpeedOrderTarget target{MaxSpeed{}};
};

export struct MaxGuns {};
export using GunOrderTarget = std::variant<gun_count_t, MaxGuns>;

export struct SalvoOrder {
  GunOrderTarget target{MaxGuns{}};
};

export struct BatteryOrder {
  ActiveBattery mode{PRIMARY};
  std::optional<GunOrderTarget> salvo;
};

export struct IntensityOrder {
  Percentage intensity{0};
};

export struct LaserOrder {
  weapon_power_t strength{0};
};

export struct TriggerOrder {
  weapon_range_t radius{0};
};

export struct ImpactOrder {
  Coordinates coords;
};

export struct ProtectOrder {
  std::optional<shipnum_t> target;
};

export struct NavigateOrder {
  std::optional<NavigateCourse> course;
};

export struct DestinationOrder {
  std::string target;
};

export struct MerchantOrder {
  std::optional<int> route;
};

export struct MoveOrder {
  std::string sequence;
};

export struct TransportOrder {
  std::optional<shipnum_t> target;
};

export struct AimOrder {
  std::string target;
};

export using ShipOrder =
    std::variant<SimpleShipOrder, ShipToggleOrder, SpeedOrder, SalvoOrder,
                 BatteryOrder, IntensityOrder, LaserOrder, TriggerOrder,
                 ImpactOrder, ProtectOrder, NavigateOrder, DestinationOrder,
                 MerchantOrder, MoveOrder, TransportOrder, AimOrder>;

export ShipOrderStatus query_ship_order(EntityManager& em, const Ship& ship);
export std::expected<OrderUpdate, OrderError>
give_orders(EntityManager& em, const ScopeContext& scope_ctx,
            const ShipOrder& order, Ship& ship);

export enum class JettisonErrorReason {
  ShipLanded,
  ShipIrradiated,
  InvalidCommodity,
  NegativeAmount,
  ExceedsAvailable,
  NothingToJettison,
};

export struct JettisonError {
  JettisonErrorReason reason{JettisonErrorReason::InvalidCommodity};
  std::string ship_display;
  std::int64_t max_available{0};
};

export enum class BoobytrapStatus {
  Unchanged,
  Armed,
  StillArmed,
  Disarmed,
};

export struct JettisonResult {
  ShipCargoType commodity{ShipCargoType::Resource};
  std::int64_t amount{0};
  std::string ship_display;
  shipnum_t ship_number{0};
  population_t remaining_complement{0};
  BoobytrapStatus boobytrap{BoobytrapStatus::Unchanged};
};

export std::expected<JettisonResult, JettisonError>
jettison_ship_cargo(Ship& ship, char commod, std::int64_t requested_amount,
                    double race_mass);

export enum class MountCrystalError {
  NoCrystalMount,
  AlreadyMounted,
  NoCrystalsOnBoard,
};

export struct MountCrystalResult {};

export std::expected<MountCrystalResult, MountCrystalError>
mount_ship_crystal(Ship& ship);

export enum class DismountCrystalError {
  NoCrystalMount,
  NotMounted,
  MaxCrystalsOnBoard,
};

export struct DismountCrystalResult {
  bool hyperdrive_discharged{false};
  bool laser_deactivated{false};
};

export std::expected<DismountCrystalResult, DismountCrystalError>
dismount_ship_crystal(Ship& ship);

export struct GrantShipResult {
  std::string ship_display;
  std::string orbits_display;
  std::string donor_governor_name;
  std::string recipient_governor_name;
};

export GrantShipResult grant_ship_governor(EntityManager& em, Ship& ship,
                                           governor_t new_gov,
                                           std::string_view donor_gov_name,
                                           std::string_view recipient_gov_name);

export struct CargoTransferLimits {
  std::int64_t lolim{0};
  std::int64_t uplim{0};
};

export CargoTransferLimits compute_planet_transfer_limits(EntityManager& em,
                                                          const Ship& s,
                                                          player_t player,
                                                          ShipCargoType cargo,
                                                          PlanetId planet);

export enum class PlanetSectorEvent {
  None,
  Colonized,
  Occupied,
  Evacuated,
};

export inline constexpr std::array all_planet_sector_events = {
    PlanetSectorEvent::None,
    PlanetSectorEvent::Colonized,
    PlanetSectorEvent::Occupied,
    PlanetSectorEvent::Evacuated,
};

export struct AlienSectorAssaultResult {
  bool requires_unload{false};
  PopulationType attacker_type{PopulationType::CIV};
  player_t attacker_player{0};
  governor_t attacker_governor{0};
  std::string attacker_race_name;
  player_t defender_player{0};
  governor_t defender_governor{0};
  std::string defender_race_name;
  std::string star_name;
  std::string planet_name;
  std::string ship_display;
  Coordinates sector_coords;
  char sector_condition_symbol{' '};
  population_t unloaded_people{0};
  population_t ship_civ_after_unload{0};
  population_t ship_mil_after_unload{0};
  population_t initial_defender_civ{0};
  population_t initial_defender_mil{0};
  double attack_strength{0.0};
  double defense_strength{0.0};
  bool defender_wiped_out{false};
  bool attacker_won{false};
  bool attacker_absorbed_bodies{false};
  bool defender_absorbed_bodies{false};
  population_t absorbed_bodies{0};
  population_t surviving_attackers{0};
  population_t attacker_casualties{0};
  population_t defender_civ_casualties{0};
  population_t defender_mil_casualties{0};
};

export struct PlanetCargoTransferResult {
  ShipCargoType commodity{ShipCargoType::Resource};
  std::int64_t amount{0};
  std::string ship_display;
  Coordinates sector_coords;
  PlanetSectorEvent sector_event{PlanetSectorEvent::None};
  population_t resulting_popn{0};
  population_t resulting_troops{0};
  BoobytrapStatus boobytrap{BoobytrapStatus::Unchanged};
  std::optional<AlienSectorAssaultResult> assault{std::nullopt};
};

export PlanetCargoTransferResult execute_planet_cargo_transfer(
    EntityManager& em, Ship& s, player_t player, governor_t governor,
    PlanetId planet, ShipCargoType cargo, std::int64_t amt, double race_mass);

export enum class ShipDockingErrorReason {
  Inactive,
  NotLandedOrDocked,
  WrongPlanetScope,
  TargetNotDocked,
  TargetOverloaded,
};

export inline constexpr std::array all_ship_docking_error_reasons = {
    ShipDockingErrorReason::Inactive,
    ShipDockingErrorReason::NotLandedOrDocked,
    ShipDockingErrorReason::WrongPlanetScope,
    ShipDockingErrorReason::TargetNotDocked,
    ShipDockingErrorReason::TargetOverloaded,
};

export struct ShipDockingError {
  ShipDockingErrorReason reason{ShipDockingErrorReason::Inactive};
  std::string ship_display;
  std::string target_ship_display;
  Coordinates land_coords;
};

export struct LandedDockingTarget {
  Coordinates land_coords;
};

export struct ShipDockingTarget {
  shipnum_t host_id{0};
  std::string target_ship_display;
  std::optional<player_t> foreign_owner{std::nullopt};
};

export using DockingTarget =
    std::variant<LandedDockingTarget, ShipDockingTarget>;

export struct ShipDockingStatus {
  std::string ship_display;
  DockingTarget target{LandedDockingTarget{}};
};

export std::expected<ShipDockingStatus, ShipDockingError>
validate_ship_docking(EntityManager& em, const Ship& s, player_t player,
                      std::optional<PlanetId> scope_planet);

export CargoTransferLimits compute_ship_transfer_limits(const Ship& s,
                                                        const Ship& s2,
                                                        ShipCargoType cargo,
                                                        bool diff);

export struct ShipCargoTransferResult {
  ShipCargoType commodity{ShipCargoType::Resource};
  std::int64_t amount{0};
  std::string ship_display;
  std::string target_ship_display;
  player_t target_owner{0};
  governor_t target_governor{0};
  bool notify_target_owner{false};
  bool is_metamorph{false};
  population_t resulting_popn{0};
  population_t resulting_troops{0};
  BoobytrapStatus boobytrap{BoobytrapStatus::Unchanged};
};

export ShipCargoTransferResult
execute_ship_to_ship_cargo_transfer(EntityManager& em, Ship& s,
                                    ShipCargoType cargo, std::int64_t amt,
                                    double race_mass, bool is_metamorph);

export enum class TransporterError {
  OriginNotLanded,
  WrongPlanetScope,
  OriginDamaged,
  HopperBlocked,
  TargetNotReceiving,
  TargetNotLanded,
  TargetDamaged,
};

export inline constexpr std::array all_transporter_errors = {
    TransporterError::OriginNotLanded,    TransporterError::WrongPlanetScope,
    TransporterError::OriginDamaged,      TransporterError::HopperBlocked,
    TransporterError::TargetNotReceiving, TransporterError::TargetNotLanded,
    TransporterError::TargetDamaged,
};

export struct TransporterCommodityTransfer {
  ShipCargoType commodity{ShipCargoType::Resource};
  std::int64_t amount{0};
};

export struct TransporterTransferResult {
  std::string sender_ship_display;
  std::string receiver_ship_display;
  player_t receiver_owner{0};
  governor_t receiver_governor{0};
  bool notify_receiver{false};
  bool is_metamorph{false};
  std::vector<TransporterCommodityTransfer> transfers;
};

export std::expected<TransporterTransferResult, TransporterError>
execute_transporter_transfer(EntityManager& em, TransporterShip& s,
                             std::optional<PlanetId> scope_planet,
                             double race_mass, bool is_metamorph);

export enum class LaunchErrorReason {
  NotDesignedToLaunch,
  NotLandedOrDocked,
  Overloaded,
  OnlineFactoryCannotLaunch,
  MothershipBerthed,
  InsufficientUniverseAp,
  InsufficientStarAp,
  InsufficientFuel,
  CanisterRequiresPlanetOrbit,
};

export inline constexpr std::array all_launch_error_reasons = {
    LaunchErrorReason::NotDesignedToLaunch,
    LaunchErrorReason::NotLandedOrDocked,
    LaunchErrorReason::Overloaded,
    LaunchErrorReason::OnlineFactoryCannotLaunch,
    LaunchErrorReason::MothershipBerthed,
    LaunchErrorReason::InsufficientUniverseAp,
    LaunchErrorReason::InsufficientStarAp,
    LaunchErrorReason::InsufficientFuel,
    LaunchErrorReason::CanisterRequiresPlanetOrbit,
};

export struct LaunchError {
  LaunchErrorReason reason{LaunchErrorReason::NotDesignedToLaunch};
  std::string ship_display;
  std::string target_ship_display;
  std::string star_name;
  std::string planet_name;
  std::optional<double> planet_gravity{std::nullopt};
  double required_fuel{0.0};
};

export enum class LaunchMode {
  DeployedFromLandedCarrier,
  LaunchedFromOrbitingCarrier,
  UndockedFromShip,
  LaunchedFromPlanet,
};

export struct LaunchObserverTarget {
  player_t player{0};
  governor_t governor{0};
};

export struct LaunchShipResult {
  LaunchMode mode{LaunchMode::LaunchedFromPlanet};
  std::string ship_display;
  std::string target_ship_display;
  ScopeLevel orbit_scope{ScopeLevel::LEVEL_PLAN};
  std::string star_name;
  std::string planet_name;
  double planet_gravity{0.0};
  double fuel_used{0.0};
  std::optional<AtmosphericEffectKind> dispersed_effect;
  std::vector<LaunchObserverTarget> observers;
};

export std::expected<LaunchShipResult, LaunchError>
launch_single_ship(EntityManager& em, Ship& s, player_t player, bool god);

export enum class LandErrorReason {
  Overloaded,
  CannotLoadQuarry,
  DockedToAnotherShip,
  InvalidTargetShipFormat,
  TargetShipNotFound,
  TargetNotCommandable,
  CannotLandOnFactory,
  MothershipNotLanded,
  NotInSameStarSystem,
  NotOnSamePlanet,
  NotInSameSector,
  MustTurnOffBeforeLoading,
  InsufficientHangarSpace,
  CannotDockIntoParasite,
  NotInSameScope,
  TooFarFromCarrier,
  InsufficientFuel,
  AlreadyLanded,
  InvalidCoordinatesFormat,
  NotOrbitingPlanet,
  NotEquippedToLand,
  WrongPlanetScope,
  NotRatedForManeuvering,
  TooFarFromPlanet,
  IllegalCoordinates,
  InsufficientStarAp,
};

export inline constexpr std::array all_land_error_reasons = {
    LandErrorReason::Overloaded,
    LandErrorReason::CannotLoadQuarry,
    LandErrorReason::DockedToAnotherShip,
    LandErrorReason::InvalidTargetShipFormat,
    LandErrorReason::TargetShipNotFound,
    LandErrorReason::TargetNotCommandable,
    LandErrorReason::CannotLandOnFactory,
    LandErrorReason::MothershipNotLanded,
    LandErrorReason::NotInSameStarSystem,
    LandErrorReason::NotOnSamePlanet,
    LandErrorReason::NotInSameSector,
    LandErrorReason::MustTurnOffBeforeLoading,
    LandErrorReason::InsufficientHangarSpace,
    LandErrorReason::CannotDockIntoParasite,
    LandErrorReason::NotInSameScope,
    LandErrorReason::TooFarFromCarrier,
    LandErrorReason::InsufficientFuel,
    LandErrorReason::AlreadyLanded,
    LandErrorReason::InvalidCoordinatesFormat,
    LandErrorReason::NotOrbitingPlanet,
    LandErrorReason::NotEquippedToLand,
    LandErrorReason::WrongPlanetScope,
    LandErrorReason::NotRatedForManeuvering,
    LandErrorReason::TooFarFromPlanet,
    LandErrorReason::IllegalCoordinates,
    LandErrorReason::InsufficientStarAp,
};

export struct LandError {
  LandErrorReason reason{LandErrorReason::Overloaded};
  std::string ship_display;
  std::string target_ship_input;
  std::string target_ship_display;
  shipnum_t target_ship_number{0};
  CommandableError commandable_error{CommandableError::NotOwner};
  radiation_t target_radiation{0};
  ship_size_t ship_size{0};
  std::string star_name;
  std::string planet_name;
  std::optional<double> planet_gravity{std::nullopt};
  std::optional<double> distance_to_planet{std::nullopt};
};

export enum class LandMode {
  LoadedOntoMothership,
  LandedOnCarrier,
  DestroyedByDefenseFire,
  CrashedOnPlanet,
  LandedOnPlanet,
};

export enum class LandSectorStatus {
  Normal,
  Wasteland,
  AlliedSector,
  AlienSector,
};

export struct PlanetaryDefenseSalvo {
  player_t defender_player{0};
  governor_t defender_governor{0};
  ShipShotResult shot{};
};

export struct LandObserverTarget {
  player_t player{0};
  governor_t governor{0};
};

export struct LandShipResult {
  LandMode mode{LandMode::LandedOnPlanet};
  std::string ship_display;
  std::string target_ship_display;
  starnum_t star_id{0};
  std::string star_name;
  std::string planet_name;
  double planet_gravity{0.0};
  double distance_to_planet{0.0};
  double fuel_used{0.0};
  double ship_fuel{0.0};
  double required_fuel{0.0};
  Coordinates target_coords{0, 0};
  sector_count_t sectors_destroyed{0};
  int crash_roll{0};
  damage_t ship_damage{0};
  LandSectorStatus sector_status{LandSectorStatus::Normal};
  std::string sector_owner_name;
  std::vector<PlanetaryDefenseSalvo> defense_salvos;
  std::vector<LandObserverTarget> observers;
};

export std::expected<LandShipResult, LandError>
land_single_ship(EntityManager& em, Ship& s, std::string_view target_arg,
                 player_t player, governor_t governor,
                 std::optional<PlanetId> scope_planet, bool god);

/// \brief Records an empire's presence in a star system (and optional planet),
/// assigning initial star governor control if not yet inhabited and marking
/// star/planet exploration and inhabitation bits.
export void record_player_presence(Star& star, Planet* planet, player_t player,
                                   governor_t governor = Race::leader_id);
