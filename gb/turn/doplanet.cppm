// SPDX-License-Identifier: Apache-2.0

/// \file doplanet.cppm
/// \brief Module interface partition for planetary lifecycle and turn
/// processing.

export module gb.turn:doplanet;

import std;
import gb.entities;
import gb.services;
import :turnstats;

export void doplanet(EntityManager&, const Star& star, Planet& planet,
                     TurnStats& stats);

export void moveplanet(EntityManager& entity_manager, const Star& star,
                       Planet& planet);

export std::expected<Coordinates, GroundMovementError>
advance_ground_vehicle(Ship& ship, const Planet& planet,
                       EntityManager& entity_manager);

export enum class GroundActionError {
  NotSwitchedOn,
  NotLanded,
  NoCrew,
  InsufficientFuel,
  InsufficientResources,
  MovementFailed,
  SectorAlreadyOptimal,
  IncompatibleSector,
};

export bool moveship_onplanet(Ship& ship, const Planet& planet,
                              EntityManager& entity_manager);

/// \brief Moves terraformer vehicle and attempts to convert target sector
/// condition. Returns whether terraforming succeeded, or GroundActionError.
export std::expected<bool, GroundActionError>
execute_terraforming(Ship& ship, Planet& planet, SectorMap& smap,
                     EntityManager& entity_manager);

/// \brief Moves space plow and improves target sector fertility.
/// Returns fertility increase amount, or GroundActionError.
export std::expected<int, GroundActionError>
execute_plowing(Ship& ship, Planet& planet, SectorMap& smap,
                EntityManager& entity_manager);

/// \brief Processes one turn for a space plow vehicle, executing plowing or
/// sending status telegrams on failure.
export void process_plow_turn(EntityManager& entity_manager, Ship& ship,
                              Planet& planet, SectorMap& smap);

/// \brief Upgrades constructor dome efficiency using ship resources.
/// Returns efficiency increase amount, or GroundActionError.
export std::expected<int, GroundActionError>
upgrade_sector_dome(EntityManager& entity_manager, Ship& ship, SectorMap& smap);

/// \brief Processes one turn for a constructor dome (Y), improving sector
/// efficiency using carried resources or sending status telegrams on failure.
export void process_dome_turn(EntityManager& entity_manager, Ship& ship,
                              SectorMap& smap);

/// \brief Strip mines quarry sector, producing resources and generating
/// pollution. Returns resources produced, or GroundActionError.
export std::expected<int, GroundActionError>
strip_mine_quarry(Ship& ship, Planet& planet, SectorMap& smap,
                  EntityManager& entity_manager, TurnStats& stats);

/// \brief Processes one turn for a quarry strip mining vehicle, executing
/// quarry operations or sending status telegrams on failure.
export void process_quarry_turn(EntityManager& entity_manager, Ship& ship,
                                Planet& planet, SectorMap& smap,
                                TurnStats& stats);

/// \brief Processes one turn for a planetary weapon plant (W), producing
/// destructive charges from fuel and resources or sending status telegrams on
/// failure.
export void process_weapon_plant_turn(EntityManager& entity_manager, Ship& ship,
                                      TurnStats& stats);

/// \brief Executes berserker bombardment on target planet if in orbit.
/// Decrements VN hitlist on kill or selects next destination planet if no
/// targets found. Returns true if bombardment caused destruction, false
/// otherwise.
export bool execute_berserker_bombardment(EntityManager& entity_manager,
                                          Ship& ship, Planet& planet);

/// \brief Processes all planetary ships (VN replication, berserker bombardment,
/// terraforming, plowing, dome construction, weapon plants, quarrying, and gas
/// refueling).
export void process_planetary_ships(EntityManager& entity_manager,
                                    Planet& planet, SectorMap& smap,
                                    TurnStats& stats);

/// \brief Advances active planetary atmospheric canister timers, sends
/// dissipation telegrams to colonies, composes their net temperature delta with
/// space mirror variance, and updates planetary temperature.
export void process_planet_climate(EntityManager& entity_manager,
                                   Planet& planet, const Star& star,
                                   TurnStats& stats);

/// \brief If automated waste canister threshold is set and conditions met,
/// builds a toxic waste canister ship, reduces planetary toxicity, and places
/// the ship on the planet. Returns the new ship number if constructed.
export std::optional<shipnum_t>
build_automated_waste_can(EntityManager& entity_manager, const Star& star,
                          Planet& planet, SectorMap& smap, const Race& race);

/// \brief Verifies that all players in the provided list are mutually allied.
/// Returns true if the list contains 0 or 1 player, or if every distinct pair
/// of players has mutual alliance bits set. Returns false if any race cannot be
/// loaded or if any pair is not mutually allied.
export bool check_mutual_alliances(EntityManager& entity_manager,
                                   std::span<const player_t> players);

export struct RecoveryReport {
  starnum_t star_id{0};
  std::string star_name;
  std::string planet_name;
  planetnum_t planet_num{0};
  std::vector<player_t> recipients;
  std::vector<PlayerLootShare> allocated_shares;
  Stockpile total_stolen{};

  [[nodiscard]] bool empty() const noexcept {
    return allocated_shares.empty();
  }

  [[nodiscard]] bool operator==(const RecoveryReport&) const noexcept = default;
};

/// \brief Scans planet colonies for conqueror and defeated races. If conquerors
/// are mutually allied and defeated races have stockpiles, distributes the
/// plunder to conquerors, drains defeated races' stockpiles, and returns a
/// RecoveryReport. Returns std::nullopt if no conquerors, no loot, or
/// conquerors are unallied.
export std::optional<RecoveryReport>
recover_conquered_stockpiles(EntityManager& entity_manager, const Star& star,
                             Planet& planet);

/// \brief Formats an ASCII recovery report from a RecoveryReport via
/// gb.presentation.planet_views.
export std::string format_recovery_report(const RecoveryReport& report,
                                          EntityManager& entity_manager);

/// \brief Formats and sends recovery report telegrams to all recipient
/// conquerors.
export void dispatch_recovery_telegrams(EntityManager& entity_manager,
                                        const Star& star,
                                        const RecoveryReport& report);

export void do_recover(EntityManager& entity_manager, const Star& star,
                       Planet& planet);

/// \brief Represents an island sector discovered and colonized during
/// exploration.
export struct IslandDiscovery {
  Coordinates coords{0, 0};
  player_t player{0};

  [[nodiscard]] bool
  operator==(const IslandDiscovery&) const noexcept = default;
};

/// \brief Executes planetary sea/island exploration for inhabited races on the
/// planet. If the exploration timer reaches 0, explores adjacent sectors for
/// each race. If a candidate island sector matching race preferences is
/// discovered, colonizes it and returns the discovery details.
export std::optional<IslandDiscovery>
process_island_exploration(EntityManager& entity_manager, const Star& star,
                           Planet& planet, SectorMap& smap, TurnStats& stats);

/// \brief Outcome of turn-based enslavement processing.
export enum class EnslavementOutcome {
  None,
  ProductionDiverted,
  SlaveRevolt,
};

/// \brief Summary of enslavement and revolt processing for a planet.
export struct EnslavementResult {
  EnslavementOutcome outcome{EnslavementOutcome::None};
  player_t master{0};
  int collateral_devastated_count{0};
  int master_devastated_count{0};

  [[nodiscard]] bool
  operator==(const EnslavementResult&) const noexcept = default;
};

/// \brief Diverts planetary production yields (resources, fuel, destruct) from
/// enslaved colonies to the master race's stockpile.
export void divert_slave_tribute(EntityManager& entity_manager, Planet& planet,
                                 TurnStats& stats, player_t master);

/// \brief Sends telegram notifications to all colonies on a planet informing
/// them of a successful slave revolt.
export void notify_slave_revolt(EntityManager& entity_manager, const Star& star,
                                const Planet& planet, player_t former_master);

/// \brief Executes a violent slave revolt on a planet, devastating collateral
/// sectors and former master holdings (100% without orbital OAP intimidation,
/// 50% per sector with OAP intimidation), sending notifications, freeing
/// slaves, and synchronizing post-revolt planetary demographics.
export EnslavementResult execute_slave_revolt(EntityManager& entity_manager,
                                              const Star& star, Planet& planet,
                                              SectorMap& smap,
                                              bool intimidated);

/// \brief Resolves planetary enslavement, production tribute diversion, and
/// slave revolts. Diverts production to the master when the garrison exceeds
/// 0.1% of planet population or when an orbiting OAP suppresses the uprising
/// (50% chance); otherwise executes a slave revolt.
export EnslavementResult
process_enslavement_and_revolts(EntityManager& entity_manager, const Star& star,
                                Planet& planet, SectorMap& smap,
                                TurnStats& stats);

/// \brief Recalculates planetary population, troop counts, maximum supportable
/// population, and total mineral resources across all sectors. Updates
/// per-player colony info and empire-wide power statistics in TurnStats.
export void recalculate_census(EntityManager& entity_manager, const Star& star,
                               Planet& planet, const SectorMap& smap,
                               TurnStats& stats);

/// \brief Executes the post-production planetary economy pass: deposits
/// production into stockpiles, collects taxes, invests in technology,
/// constructs automated waste canisters, updates environmental toxicity, and
/// updates empire-wide power metrics and combat readiness.
export void process_planet_economy(EntityManager& entity_manager,
                                   const Star& star, Planet& planet,
                                   SectorMap& smap, TurnStats& stats);

/// \brief Resets transient planetary turn statistics and colony info for all
/// races before turn production starts.
export void reset_planet_turn_state(EntityManager& entity_manager,
                                    Planet& planet, TurnStats& stats);

/// \brief Executes sector production and population spread across all sectors
/// on a planet, or processes supernova devastation if the star is in nova.
export void process_planet_production(EntityManager& entity_manager,
                                      const Star& star, Planet& planet,
                                      SectorMap& smap, TurnStats& stats);

/// \brief Sends autoreport and emergency nova bulletin telegrams to planetary
/// colonies.
export void send_planet_turn_telegrams(
    EntityManager& entity_manager, const Star& star, Planet& planet,
    const std::optional<Coordinates>& envir_damage, const TurnStats& stats);
