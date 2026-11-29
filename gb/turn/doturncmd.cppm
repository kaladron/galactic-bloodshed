// SPDX-License-Identifier: Apache-2.0

/// \file doturncmd.cppm
/// \brief Module interface partition for turn orchestration and scheduling.

export module gb.turn:doturncmd;

import gb.entities;
import gb.services;
import :turnstats;
import std;

/// \brief Result structure from victory condition evaluation.
export struct VictoryResult {
  bool game_over{false};
  std::flat_set<player_t> big_winners;
  std::flat_set<player_t> lesser_winners;
};

/// \brief How a turn simulation step was triggered.
export enum class TurnTrigger {
  Scheduled,  ///< Automatic timer tick or unanimous player vote.
  Forced,     ///< Explicit deity command (@@next, @@segment, @@update).
};

/// \brief Which kind of turn simulation step was executed.
export enum class TurnStepKind {
  Segment,
  Update,
};

/// \brief Executes a turn simulation pass (movement segment or full turn
/// update).
/// \param em Entity manager for world queries and mutations.
/// \param reg Session registry for player event notifications.
/// \param update If true, executes a full update; if false, executes a movement
/// segment.
export void do_turn(EntityManager& em, SessionRegistry& reg, bool update);

/// \brief Advances game simulation by one discrete interval (movement segment
/// or full update) based on the current completed segment count.
/// \param entity_manager Database entity manager.
/// \param session_registry Session registry for player notifications.
/// \param trigger Whether this step was triggered automatically or forced by a
/// deity command.
/// \return Which turn step (segment or full update) was executed.
export TurnStepKind do_next_thing(EntityManager& entity_manager,
                                  SessionRegistry& session_registry,
                                  TurnTrigger trigger = TurnTrigger::Scheduled);

/// \brief Executes a full turn update across all systems, including planetary
/// production, AP distribution, market fulfillment, and tech progression.
/// \param entity_manager Database entity manager.
/// \param session_registry Session registry for player notifications.
/// \param trigger If Forced, ignores server pause state and re-anchors schedule
/// to current time.
export void do_update(EntityManager& entity_manager,
                      SessionRegistry& session_registry,
                      TurnTrigger trigger = TurnTrigger::Scheduled);

/// \brief Executes a movement simulation segment (ship trajectory steps,
/// repairs, ABM tracking).
/// \param entity_manager Database entity manager.
/// \param session_registry Session registry for player notifications.
/// \param trigger If Forced, overrides pause state and single-segment guard.
/// \param target_segment Optional target segment index (1..segments) to
/// re-anchor both segment and update schedules when Forced.
export void do_segment(EntityManager& entity_manager,
                       SessionRegistry& session_registry,
                       TurnTrigger trigger = TurnTrigger::Scheduled,
                       std::optional<segments_t> target_segment = std::nullopt);

/// \brief Evaluates victory condition thresholds (controlled planets, victory
/// turns) and broadcasts game-over victory bulletins.
/// \param em Database entity manager.
/// \param victory_enabled Whether victory evaluation is active (defaults to
/// VICTORY tweakable).
/// \return VictoryResult detailing whether the game ended and identifying
/// winners.
export VictoryResult handle_victory(EntityManager& em,
                                    bool victory_enabled = VICTORY);

/// \brief Evaluates open interstellar market lots, transfers purchased
/// commodities, charges freight shipping fees, and deposits goods at recipient
/// planets.
/// \param em Entity manager for market queries and mutations.
export void process_market_transactions(EntityManager& em);

/// \brief Computes whether an empire has an active, operational government
/// center.
/// \param race The race to inspect.
/// \param entity_manager Entity manager for ship state validation.
/// \return True if the race has an active, properly docked government center.
export bool compute_governed_status(const Race& race,
                                    EntityManager& entity_manager);

/// \brief Calculates Action Points awarded to an empire in a star system based
/// on planetary population and ship crew presence.
/// \param num_ships Total ship presence / crew scaling in the system.
/// \param popn Total planetary population in the system.
/// \param race Race receiving the Action Points.
/// \param entity_manager Entity manager for governance status evaluation.
/// \return Action points calculated for the star system.
export ap_t compute_star_action_points(int num_ships, population_t popn,
                                       const Race& race,
                                       EntityManager& entity_manager);

/// \brief Distributes universe-level Action Points to all governed empires
/// based on accumulated planetary points.
/// \param entity_manager Entity manager for universe and race mutations.
export void distribute_universe_action_points(EntityManager& entity_manager);

/// \brief Generates combat news bulletins for all ground assaults that occurred
/// during turn simulation segments and resets the assault counters.
/// \param em Entity manager for star/race queries and news dispatch.
export void output_ground_attacks(EntityManager& em);

/// \brief Computes victory points for all empires based on sector ownership,
/// fleet assets, stockpiled resources, treasury funds, and morale scaling.
/// \param entity_manager Database entity manager for entity queries and
/// mutations.
export void calculate_victory_scores(EntityManager& entity_manager);

/// \brief Evaluates the Von Neumann machine collective target across all
/// empires, tracking total aggression and identifying the priority target.
/// \param em Entity manager for universe hitlist queries.
/// \param stats Turn statistics struct storing VN collective memory.
export void update_von_neumann_target(EntityManager& em, TurnStats& stats);

/// \brief Checks whether an empire has attained tech thresholds to unlock
/// specialized capabilities (hyperdrive, laser, cew, vn, tractor beam,
/// transporter, avpm, cloak, wormhole, crystal) and dispatches telegram
/// notices.
/// \param em Entity manager for telegram dispatch.
/// \param r Race entity undergoing tech progression.
export void check_technological_discoveries(EntityManager& em, Race& r);

/// \brief Advances an empire's turn progression, updating IQ, tech, morale,
/// discoveries, and maintenance.
/// \param race Race entity undergoing turn progression.
/// \param stats Turn statistics containing population and planet counts.
/// \param em Entity manager for discovery telegrams.
export void advance_race_technology(Race& race, const TurnStats& stats,
                                    EntityManager& em);

/// \brief Updates consecutive victory turns based on controlled planet
/// threshold.
/// \param race Race entity whose victory turns are updated.
/// \param planet_count Total non-asteroid planets in the universe.
export void update_victory_progress(Race& race, int planet_count);

/// \brief Checks if an empire controls enough planets (50% victory threshold)
/// to unlock universal language translation for all other empires.
/// \param player Player number of the empire being evaluated.
/// \param controlled_planets Count of planets controlled by the player.
/// \param planet_count Total non-asteroid planets in the universe.
/// \param em Entity manager for updating other races' translation matrices.
/// \return true if translation was unlocked, false otherwise.
export bool check_language_translation_unlock(player_t player,
                                              int controlled_planets,
                                              int planet_count,
                                              EntityManager& em);

/// \brief Updates alliance block victory points based on systems owned.
/// \param player Player number of the block owner.
/// \param em Entity manager for mutating the block.
export void update_alliance_block_vps(player_t player, EntityManager& em);

/// \brief Synchronizes power ratings, block power, and treasury monies.
/// \param em Entity manager for reading and mutating power entities.
/// \param stats Turn statistics containing power metrics.
export void sync_power_ratings(EntityManager& em, TurnStats& stats);

/// \brief Executes full end-of-turn finalization for an update pass.
/// \param em Entity manager for loading and saving entities.
/// \param stats Turn statistics for tech, victory, and power evaluation.
export void finalize_turn_update(EntityManager& em, TurnStats& stats);

/// \brief Fluctuates star solar stability and checks for nova initiation.
/// \param em Entity manager for news notifications.
/// \param s Star entity undergoing stability check.
export void fix_stability(EntityManager& em, Star& s);

/// \brief Pure calculation result for schedule progression.
export struct ScheduleCalculation {
  std::time_t next_segment_time{0};
  std::time_t next_update_time{0};
  segments_t nsegments_done{0};

  bool operator==(const ScheduleCalculation&) const = default;
};

/// \brief Computes schedule timestamps for an update pass.
/// \param state Current server state.
/// \param current_time Current UNIX epoch timestamp.
/// \param trigger Whether the update was scheduled or forced immediately.
export ScheduleCalculation
compute_update_schedule(const ServerState& state, std::time_t current_time,
                        TurnTrigger trigger = TurnTrigger::Scheduled);

/// \brief Computes schedule timestamps for a movement segment pass.
/// \param state Current server state.
/// \param current_time Current UNIX epoch timestamp.
/// \param trigger Whether segment was scheduled or forced by a deity command.
/// \param target_segment Optional target segment index (1..segments) to
/// re-anchor both segment and update schedules when Forced.
export ScheduleCalculation compute_segment_schedule(
    const ServerState& state, std::time_t current_time,
    TurnTrigger trigger = TurnTrigger::Scheduled,
    std::optional<segments_t> target_segment = std::nullopt);
