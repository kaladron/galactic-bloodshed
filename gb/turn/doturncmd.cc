// SPDX-License-Identifier: Apache-2.0

/// \file doturncmd.cc
/// \brief Execute one turn / segment update.

module;

import gb.log;
import gb.presentation.combat;
import gb.presentation.empire_views;
import std;

module gb.turn;

namespace {
// TurnState: Encapsulates turn-processing state that was previously global.
// This struct lives only for the duration of a single turn and provides
// bounds-checked access to turn-specific tracking arrays.
//
// The stats member contains arrays that are passed to doplanet() and doship()
// for accumulating per-turn statistics (Power[], starpopns[], etc.).
struct TurnState {
  // Reference to EntityManager for loading/saving entities
  EntityManager& entity_manager;

  // Turn statistics - passed to doplanet() and doship() for accumulation
  TurnStats stats;

  // Constructor requires EntityManager reference
  explicit TurnState(EntityManager& em) : entity_manager(em) {}
};

// Keeps update_in_progress enabled across do_turn(), restoring the prior state
// even when turn processing unwinds via an exception.
class UpdateInProgressGuard {
public:
  explicit UpdateInProgressGuard(SessionRegistry& registry)
      : registry_(registry), previous_(registry.update_in_progress()) {
    registry_.set_update_in_progress(true);
  }
  ~UpdateInProgressGuard() {
    registry_.set_update_in_progress(previous_);
  }
  UpdateInProgressGuard(const UpdateInProgressGuard&) = delete;
  UpdateInProgressGuard& operator=(const UpdateInProgressGuard&) = delete;
  UpdateInProgressGuard(UpdateInProgressGuard&&) = delete;
  UpdateInProgressGuard& operator=(UpdateInProgressGuard&&) = delete;

private:
  SessionRegistry& registry_;
  bool previous_;
};

}  // anonymous namespace

static bool attack_planet(const Ship&);
static void process_ships(TurnState& state);
static void process_stars_and_planets(TurnState& state);
static void process_races(TurnState& state);
static void process_ship_masses_and_ownership(TurnState& state);
static void process_ship_turns(TurnState& state, TurnStepKind step);
static void process_abms_and_missiles(TurnState& state);
static void process_planet_updates(TurnState& state);

/**
 * Process one game turn - either a movement segment or a full update.
 *
 * The game operates on a cycle of multiple movement segments followed by
 * a full update:
 * - Movement segments (TurnStepKind::Segment): Ships move, repairs occur,
 *   missiles/ABMs process, but planets don't produce and races don't gain
 *   tech/APs
 * - Full updates (TurnStepKind::Update): Everything from movement segments PLUS
 *   planet production, tech advances, AP calculations, discoveries, victory
 *   checks
 *
 * Typically 2-6 movement segments occur between each full update. This allows
 * ship movement and combat to happen more frequently than economic/tech growth.
 *
 * @param entity_manager Database entity manager for persistent storage
 * @param session_registry Session registry for player event notifications
 * @param step Whether to execute a movement segment or a full update
 */
void do_turn(EntityManager& entity_manager, SessionRegistry& session_registry,
             TurnStepKind step) {
  const bool is_update = (step == TurnStepKind::Update);
  const UpdateInProgressGuard update_guard(session_registry);
  session_registry.reconcile_connected_scopes();
  {
    auto defer_scope = entity_manager.create_deferred_write_scope();
    TurnState state(entity_manager);

    process_ships(state);
    if (is_update) {
      process_stars_and_planets(state);
      process_races(state);
    }
    output_ground_attacks(state.entity_manager);
    if constexpr (MARKET) {
      if (is_update) {
        process_market_transactions(state.entity_manager);
      }
    }
    process_ship_masses_and_ownership(state);
    process_ship_turns(state, step);
    process_abms_and_missiles(state);
    if (is_update) {
      process_planet_updates(state);
      calculate_victory_scores(state.entity_manager);
      finalize_turn_update(state.entity_manager, state.stats);
    }
    defer_scope.commit();
  }

  // Run SQLite maintenance after turn writes complete.
  entity_manager.optimize();

  // Clear cache to free memory after turn completes
  entity_manager.clear_cache();
  session_registry.reconcile_connected_scopes();
}

static void process_ships(TurnState& state) {
  // Process mine detonation for each ship
  for (auto ship_handle :
       ShipList(state.entity_manager, ShipList::IterationType::AllAlive)) {
    Ship& ship = *ship_handle;
    const auto star_opt = ship.orbited_star();
    if (const auto report =
            domine(ship, /*detonate=*/false, state.entity_manager)) {
      if (!star_opt) {
        throw std::logic_error(
            "domine reported detonation outside a star system");
      }
      const Recipient mine_cmd = ship.require_commander("process_ships");
      const std::string notice =
          GB::presentation::render_mine_detonation_notice(*report);
      post(state.entity_manager, notice, NewsType::COMBAT);
      telegram_star(state.entity_manager, *star_opt, mine_cmd.player,
                    mine_cmd.governor, notice);
      for (const auto& victim : report->ship_victims) {
        post(state.entity_manager,
             GB::presentation::render_ship_shot_short(victim.shot),
             NewsType::COMBAT);
        if (victim.victim) {
          push_telegram(state.entity_manager, victim.victim->player,
                        victim.victim->governor,
                        GB::presentation::render_ship_shot_long(victim.shot));
        }
      }
      if (report->planet_strike) {
        const std::string planet_msg =
            GB::presentation::render_mine_planet_strike_telegram(*report);
        const auto& star = *state.entity_manager.peek_star(*star_opt);
        for (player_t i : report->planet_strike->nuked_players) {
          push_telegram(state.entity_manager, i, star.governor(i), planet_msg);
        }
        push_telegram(state.entity_manager, mine_cmd.player, mine_cmd.governor,
                      planet_msg);
      }
    }
  }
}

static void process_stars_and_planets(TurnState& state) {
  for (auto star_handle : StarList(state.entity_manager)) {
    const starnum_t star = star_handle->star_id();
    fix_stability(state.entity_manager, *star_handle); /* nova */

    for (auto planet_handle :
         PlanetList(state.entity_manager, star, *star_handle)) {
      moveplanet(state.entity_manager, *star_handle, *planet_handle);
    }
  }
}

static void process_races(TurnState& state) {
  update_von_neumann_target(state.entity_manager, state.stats);

  for (auto race_handle : RaceList(state.entity_manager)) {
    race_handle->reset_turn_accounting();
    state.entity_manager.mutate_block(race_handle->player_id(),
                                      [](Block& b) { b.set_systems_owned(0); });
  }
}

/**
 * Process commodity market transactions.
 *
 * For each commodity on the market:
 * - Delivers commodities that weren't yet delivered
 * - Processes bids: transfers money and goods if bidder can afford it
 * - Charges shipping costs based on distance
 * - Sends telegrams to buyers and sellers
 * - Removes sold/expired commodities
 *
 * \param entity_manager Database entity manager for persistent storage
 */
void process_market_transactions(EntityManager& entity_manager) {
  auto barrier = entity_manager.create_deletion_barrier();

  /* reset market - note: CommodList filters out null/invalid entries */
  for (auto commod_handle : CommodList(entity_manager)) {
    const auto& c_ro = commod_handle.read();

    if (!c_ro.deliver()) {
      commod_handle->mark_ready_for_delivery();
      continue;
    }

    if (const auto bid = c_ro.active_bid()) {
      const player_t bidder = bid->bidder();
      const governor_t bidder_gov = bid->governor();
      const PlanetTarget dest = bid->destination();
      const auto& bidder_race = *entity_manager.peek_race(bidder);
      const auto& owner_race = *entity_manager.peek_race(c_ro.owner());

      if (bidder_race.governor(bidder_gov).money() >= bid->amount()) {
        auto [cost, dist] = shipping_cost(entity_manager, dest.star(),
                                          c_ro.origin().star(), bid->amount());

        entity_manager.mutate_race(bidder, [&](Race& b_race) {
          auto& b_gov = b_race.governor(bidder_gov);
          std::ignore = b_gov.try_spend_money(bid->amount());
          b_gov.record_market_cost(std::add_sat(bid->amount(), cost));
          b_race.deduct_maintenance(bidder_gov, cost);
        });
        entity_manager.mutate_race(c_ro.owner(), [&](Race& o_race) {
          auto& o_gov = o_race.governor(c_ro.governor());
          o_gov.credit_money(bid->amount());
          o_gov.record_market_profit(bid->amount());
        });

        entity_manager.mutate_planet(dest, [&](Planet& planet) {
          planet.deposit_commodity(c_ro.type(), c_ro.amount(), bidder);
        });

        const auto& star = *entity_manager.peek_star(dest.star());
        const GB::presentation::MarketLotSettlementNotice notice{
            .lot = c_ro.id(),
            .type = c_ro.type(),
            .amount = c_ro.amount(),
            .bid = bid->amount(),
            .seller = c_ro.owner(),
            .seller_name = owner_race.name(),
            .buyer = bidder,
            .buyer_name = bidder_race.name(),
            .star_name = star.get_name(),
            .planet_name = star.get_planet_name(dest.planet()),
        };
        push_telegram(
            entity_manager, bidder, bidder_gov,
            GB::presentation::render_market_purchase_telegram(notice));
        push_telegram(entity_manager, c_ro.owner(), c_ro.governor(),
                      GB::presentation::render_market_sale_telegram(notice));
        entity_manager.delete_commod(c_ro.id());
      } else {
        commod_handle->clear_bid();
      }
    }
  }
}

static void process_ship_masses_and_ownership(TurnState& state) {
  /* check ship masses - ownership */
  for (auto ship_handle :
       ShipList(state.entity_manager, ShipList::IterationType::AllAlive)) {
    domass(*ship_handle, state.entity_manager);
    doown(*ship_handle, state.entity_manager);
  }
}

static void process_ship_turns(TurnState& state, TurnStepKind step) {
  /* do all ships one turn - do slower ships first */
  for (const speed_t speed : speed_t::values()) {
    for (auto ship_handle :
         ShipList(state.entity_manager, ShipList::IterationType::AllAlive)) {
      if (ship_handle->speed() == speed) {
        doship(*ship_handle, step, state.entity_manager, state.stats);
        if ((ship_handle->type() == ShipType::STYPE_MISSILE) &&
            !attack_planet(*ship_handle)) {
          domissile(*ship_handle, state.entity_manager);
        }
      }
    }
  }

  if constexpr (MARKET) {
    /* do maintenance costs */
    if (step == TurnStepKind::Update) {
      for (const Ship& s : ShipList::readonly(
               state.entity_manager, ShipList::IterationType::AllAlive)) {
        if (const auto owner = s.owner(); owner && s.requires_maintenance()) {
          state.entity_manager.mutate_race(*owner, [&](Race& r) {
            if (s.popn()) {
              r.governor(s.governor()).record_maintenance(s.build_cost());
            }
            if (s.troops()) {
              r.governor(s.governor())
                  .record_maintenance(UPDATE_TROOP_COST * s.troops());
            }
          });
        }
      }
    }
  }
}

static void process_abms_and_missiles(TurnState& state) {
  /* put ABMs and surviving missiles here because ABMs need to have the missile
     in the shiplist of the target planet  Maarten */
  for (auto ship_handle :
       ShipList(state.entity_manager, ShipList::IterationType::AllAlive)) {
    if (ship_handle->type() == ShipType::OTYPE_ABM) {
      doabm(*ship_handle, state.entity_manager);
    }
  }

  for (auto ship_handle :
       ShipList(state.entity_manager, ShipList::IterationType::AllAlive)) {
    if (ship_handle->type() == ShipType::STYPE_MISSILE &&
        attack_planet(*ship_handle)) {
      domissile(*ship_handle, state.entity_manager);
    }
  }
}

static void process_planet_updates(TurnState& state) {
  std::flat_map<starnum_t, std::flat_set<player_t>> ship_inhabited{};
  for (const Ship& s : ShipList::readonly(state.entity_manager,
                                          ShipList::IterationType::AllAlive)) {
    const auto owner = s.owner();
    if (!owner || !s.is_exploration_capable()) continue;
    if (const auto star =
            enclosing_star(state.entity_manager.effective_ship_orbit(s))) {
      ship_inhabited[*star].insert(*owner);
    }
  }

  for (auto star_handle : StarList(state.entity_manager)) {
    const starnum_t star = star_handle->star_id();
    std::flat_set<player_t> star_inhabited{};
    std::flat_set<player_t> post_update_colonies{};

    for (auto planet_handle :
         PlanetList(state.entity_manager, star, *star_handle)) {
      for (auto race_handle : RaceList(state.entity_manager)) {
        const player_t player = race_handle->player_id();
        const auto owned_sectors = planet_handle->sectors_owned_by(player);

        if (owned_sectors) {
          star_inhabited.insert(player);

          if (planet_handle->type() != PlanetType::ASTEROID &&
              (owned_sectors > planet_handle->num_sectors() / 2)) {
            race_handle->record_controlled_planet();
          }

          race_handle->add_planet_points(planet_handle->get_points());
        }
      }
      doplanet(state.entity_manager, *star_handle, *planet_handle, state.stats);
      for (const auto [owner, info] : planet_handle->colonies()) {
        if (info.has_sectors()) {
          post_update_colonies.insert(owner);
        }
      }
    }

    // Build inhabited bitmap from colonies + exploration-capable ships and
    // calculate APs
    star_handle->clear_all_inhabitants();
    const auto ship_it = ship_inhabited.find(star);
    for (const Race& race : RaceList::readonly(state.entity_manager)) {
      const player_t player = race.player_id();

      const auto& star_stats = state.stats.star_player_stats(star, player);
      const bool has_ship_presence =
          ship_it != ship_inhabited.end() && ship_it->second.contains(player);
      if (star_stats.popn || post_update_colonies.contains(player) ||
          has_ship_presence) {
        star_handle->mark_inhabited_by(player);
      }
      if (star_stats.popn) {
        star_handle->add_AP_capped(
            player,
            compute_star_action_points(static_cast<int>(star_stats.num_ships),
                                       star_stats.popn, race,
                                       state.entity_manager)
                .value(),
            LIMIT_APs);
      }
      // Compute victory points for the block
      if (!star_inhabited.empty()) {
        const auto* block_player = state.entity_manager.peek_block(player);
        if (std::ranges::all_of(star_inhabited, [&](player_t occupant) {
              return block_player->is_member(occupant);
            })) {
          state.entity_manager.mutate_block(
              player, [](Block& b) { b.increment_systems_owned(); });
        }
      }
    }
  }

  /* add APs to sdata for ea. player */
  distribute_universe_action_points(state.entity_manager);
}

void calculate_victory_scores(EntityManager& entity_manager) {
  // Accumulate weighted score inputs in double so summing across colonies and
  // ships or scaling by VICT_* cannot overflow int64_t, then round once into
  // victory_score_t at the storage boundary.
  struct victstruct {
    double numsects{0.0};
    double shipcost{0.0};
    double shiptech{0.0};
    std::int64_t morale{0};
    double res{0.0};
    double des{0.0};
    fuel_t fuel{0.0};
    double money{0.0};
  };

  std::flat_map<player_t, victstruct> victory{};

  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t player = race.player_id();
    victory[player].morale = race.morale();
    victory[player].money = static_cast<double>(race.total_treasury());
  }

  for (const Star& star : StarList::readonly(entity_manager)) {
    /* do planets in the star next */
    for (const Planet& planet :
         PlanetList::readonly(entity_manager, star.star_id(), star)) {
      for (const Race& race : RaceList::readonly(entity_manager)) {
        const player_t player = race.player_id();
        const auto& col = planet.colony(player);
        if (!col.explored()) {
          continue;
        }
        const Stockpile stock = col.stockpile();
        victory[player].numsects += col.sectors_owned();
        victory[player].res += static_cast<double>(stock.resources);
        victory[player].des += static_cast<double>(stock.destruct);
        victory[player].fuel += static_cast<double>(stock.fuel);
      }
    } /* end of planet searchings */
  } /* end of star searchings */

  for (const Ship& ship :
       ShipList::readonly(entity_manager, ShipList::IterationType::AllAlive)) {
    const auto owner = ship.owner();
    if (!owner) continue;
    victory[*owner].shipcost += static_cast<double>(ship.build_cost());
    victory[*owner].shiptech += ship.tech();
    victory[*owner].res += static_cast<double>(ship.resource());
    victory[*owner].des += static_cast<double>(ship.destruct());
    victory[*owner].fuel += ship.fuel();
  }
  /* now that we have the info.. calculate the raw score */

  for (auto race_handle : RaceList(entity_manager)) {
    const player_t player = race_handle->player_id();
    const auto& v = victory[player];
    const double raw_score =
        (VICT_SECT * v.numsects) +
        (VICT_SHIP * (v.shipcost + std::trunc(VICT_TECH * v.shiptech))) +
        (VICT_RES * (v.res + v.des)) + (VICT_FUEL * std::trunc(v.fuel)) +
        (VICT_MONEY * v.money);
    const double scaled_score = std::trunc(raw_score / VICT_DIVISOR);
    race_handle->set_victory_score(saturate_round<victory_score_t>(
        morale_factor(v.morale) * scaled_score));
  }
}

void advance_race_technology(Race& race, const TurnStats& stats,
                             EntityManager& entity_manager) {
  const player_t player = race.player_id();
  const Power pstats = stats.power_stats(player);
  for (const auto msg :
       race.advance_turn(pstats.popn(), pstats.planets_owned())) {
    push_telegram_race(entity_manager, player, msg);
  }
}

void update_victory_progress(Race& race, int planet_count) {
  const int threshold =
      std::max(1, planet_count * VICTORY_PERCENT.value() / 100);
  race.update_victory_progress(threshold);
}

bool check_language_translation_unlock(player_t player, int controlled_planets,
                                       int planet_count,
                                       EntityManager& entity_manager) {
  if (controlled_planets <= 0) {
    return false;
  }
  const int threshold =
      std::max(1, planet_count * VICTORY_PERCENT.value() / 200);
  if (controlled_planets >= threshold) {
    for (auto other_race : RaceList(entity_manager)) {
      if (other_race->player_id() != player) {
        other_race->set_translation(player, 100);
      }
    }
    return true;
  }
  return false;
}

void sync_power_ratings(EntityManager& entity_manager, TurnStats& stats) {
  for (auto race_handle : RaceList(entity_manager)) {
    const player_t player = race_handle->player_id();
    stats.mutable_power_stats(player).set_money(race_handle->total_treasury());
  }
  // Save power data via EntityManager before aggregating alliance blocks
  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t i = race.player_id();
    entity_manager.mutate_power(i, [&](Power& p) { p = stats.power_stats(i); });
  }
  compute_power_blocks(entity_manager);
}

void finalize_turn_update(EntityManager& entity_manager, TurnStats& stats) {
  const int planet_count = entity_manager.count_non_asteroid_planets();

  for (auto race_handle : RaceList(entity_manager)) {
    const player_t player = race_handle->player_id();
    advance_race_technology(*race_handle, stats, entity_manager);
    update_victory_progress(*race_handle, planet_count);
    check_language_translation_unlock(player, race_handle->controlled_planets(),
                                      planet_count, entity_manager);
  }

  sync_power_ratings(entity_manager, stats);
}

bool compute_governed_status(const Race& race, EntityManager& entity_manager) {
  const auto gov_ship_id = race.gov_ship();
  if (!gov_ship_id) {
    return false;
  }

  const auto& gov_ship = *entity_manager.peek_ship(*gov_ship_id);
  return std::visit(overloaded{
                        [](const Landed&) { return true; },
                        [&](const Berthed& berthed) {
                          // Check if berthed in a habitat orbiting a planet or
                          // star
                          const auto& habitat =
                              *entity_manager.peek_ship(berthed.carrier);
                          return habitat.type() == ShipType::STYPE_HABITAT &&
                                 unberthed_frame(habitat.location())
                                     .and_then(enclosing_star)
                                     .has_value();
                        },
                        [](const Spaceborne&) { return false; },
                        [](const Moored&) { return false; },
                    },
                    gov_ship.location());
}

ap_t compute_star_action_points(int num_ships, population_t popn,
                                const Race& race,
                                EntityManager& entity_manager) {
  const double popn_val = std::max(0.0, static_cast<double>(popn));
  const int raw_aps = round_rand(
      static_cast<double>(num_ships) / 10.0 +
      STAR_AP_POPULATION_SCALE * std::log1p(popn_val) * std::numbers::log10e);

  if (compute_governed_status(race, entity_manager)) {
    return ap_t::clamped(raw_aps);
  }
  /* dont have an active gov center */
  return ap_t::clamped(round_rand(raw_aps, 20));
}

void distribute_universe_action_points(EntityManager& entity_manager) {
  entity_manager.mutate_universe([&](Universe& sdata) {
    for (const Race& race : RaceList::readonly(entity_manager)) {
      const player_t player = race.player_id();
      if (compute_governed_status(race, entity_manager)) {
        sdata.add_AP_capped(player, race.planet_points().value(), LIMIT_APs);
      }
    }
  });
}

/* fix stability for stars */
void fix_stability(EntityManager& em, Star& s) {
  const NovaEvent event = s.update_stability();
  if (event == NovaEvent::None) {
    return;
  }
  const std::string telegram_msg = GB::presentation::render_star_nova_bulletin(
      s.get_name(), event == NovaEvent::Started);
  for (const Race& race : RaceList::readonly(em)) {
    push_telegram_race(em, race.player_id(), telegram_msg);
  }
}

void update_von_neumann_target(EntityManager& em, TurnStats& stats) {
  stats.VN_brain.most_mad = std::nullopt;
  stats.VN_brain.total_mad = 0;

  const auto& sdata = *em.peek_universe();
  std::uint32_t max_hits = 0;

  for (const Race& race : RaceList::readonly(em)) {
    const player_t player = race.player_id();
    const std::uint32_t hits = sdata.vn_hits(player);
    stats.VN_brain.total_mad += hits;
    if (hits > 0 && hits >= max_hits) {
      max_hits = hits;
      stats.VN_brain.most_mad = player;
    }
  }
}

VictoryResult handle_victory(EntityManager& em, bool victory_enabled) {
  if (!victory_enabled) {
    return {};
  }

  const int planet_count = em.count_non_asteroid_planets();
  VictoryResult result{};
  std::flat_set<player_t> big_winners;
  std::flat_set<player_t> lesser_winners;
  GB::presentation::VictoryAnnouncementViewModel announcement{};

  for (const Race& race : RaceList::readonly(em)) {
    const player_t player = race.player_id();
    const int threshold =
        std::max(1, planet_count * VICTORY_PERCENT.value() / 100);
    if (race.victory_turns() >= VICTORY_UPDATES) {
      result.game_over = true;
      big_winners.insert(player);
      announcement.big_winners.push_back(
          {.player = player, .name = race.name()});
    } else if (race.controlled_planets() >= threshold) {
      lesser_winners.insert(player);
      announcement.lesser_winners.push_back(
          {.player = player, .name = race.name()});
    }
  }

  if (result.game_over) {
    result.big_winners = std::move(big_winners);
    result.lesser_winners = std::move(lesser_winners);
    const std::string msg =
        GB::presentation::render_victory_announcement(announcement);
    for (const Race& race : RaceList::readonly(em)) {
      push_telegram_race(em, race.player_id(), msg);
    }
  }

  return result;
}

void check_technological_discoveries(EntityManager& em, Race& r) {
  for (const auto msg : r.unlock_eligible_discoveries()) {
    push_telegram_race(em, r.player_id(), msg);
  }
}

static bool attack_planet(const Ship& ship) {
  return std::holds_alternative<PlanetDestination>(ship.destination());
}

void output_ground_attacks(EntityManager& em) {
  for (auto star_handle : StarList(em)) {
    for (const Race& race_i : RaceList::readonly(em)) {
      for (const Race& race_j : RaceList::readonly(em)) {
        if (const auto assaults =
                star_handle->ground_assault_count(race_i, race_j);
            assaults > 0) {
          post(em,
               GB::presentation::render_star_ground_assault_news(
                   {.star_name = star_handle->get_name(),
                    .attacker_name = race_i.name(),
                    .attacker = race_i.player_id(),
                    .defender_name = race_j.name(),
                    .defender = race_j.player_id(),
                    .assaults = assaults}),
               NewsType::COMBAT);
          star_handle->clear_ground_assaults(race_i, race_j);
        }
      }
    }
  }
}

ScheduleCalculation compute_update_schedule(const ServerState& state,
                                            std::time_t current_time,
                                            TurnTrigger trigger) {
  constexpr auto no_segments_offset = std::chrono::hours{144};
  const segments_t segs = std::max<segments_t>(1, state.segments);
  const auto update_span = std::chrono::duration_cast<std::chrono::seconds>(
      std::chrono::minutes{state.update_time_minutes});
  const auto segment_span = update_span / segs;
  const std::time_t base_time =
      (trigger == TurnTrigger::Forced) ? current_time : state.next_update_time;
  ScheduleCalculation result{};

  if (segs <= 1) {
    result.next_segment_time =
        current_time + std::chrono::seconds{no_segments_offset}.count();
    result.nsegments_done = segs;
  } else {
    result.next_segment_time = base_time + segment_span.count();
    result.nsegments_done = 1;
  }

  result.next_update_time = base_time + update_span.count();
  return result;
}

ScheduleCalculation
compute_segment_schedule(const ServerState& state, std::time_t current_time,
                         TurnTrigger trigger,
                         std::optional<segments_t> target_segment) {
  constexpr auto no_segments_offset = std::chrono::hours{144};
  const segments_t segs = std::max<segments_t>(1, state.segments);
  const auto update_span = std::chrono::duration_cast<std::chrono::seconds>(
      std::chrono::minutes{state.update_time_minutes});
  const auto segment_span = update_span / segs;
  const bool forced = (trigger == TurnTrigger::Forced);
  const bool reanchor_to_target =
      forced && target_segment.has_value() && *target_segment > 0;
  ScheduleCalculation result{};

  if (segs <= 1) {
    result.next_segment_time =
        current_time + std::chrono::seconds{no_segments_offset}.count();
    result.nsegments_done = segs;
    result.next_update_time = reanchor_to_target
                                  ? current_time + update_span.count()
                                  : state.next_update_time;
    return result;
  }

  if (reanchor_to_target) {
    const segments_t clamped = std::min<segments_t>(segs, *target_segment);
    result.nsegments_done = clamped;
    result.next_segment_time = current_time + segment_span.count();
    result.next_update_time =
        current_time + ((segs - clamped + 1) * update_span / segs).count();
    return result;
  }

  result.nsegments_done = std::min<segments_t>(segs, state.nsegments_done + 1);
  result.next_update_time = state.next_update_time;
  const std::time_t candidate_segment_time =
      (forced ? current_time : state.next_segment_time) + segment_span.count();
  if (state.next_update_time > 0) {
    result.next_segment_time =
        result.nsegments_done >= segs
            ? state.next_update_time
            : std::min(candidate_segment_time, state.next_update_time);
  } else {
    result.next_segment_time = candidate_segment_time;
  }

  return result;
}

namespace {
bool is_turn_suppressed(TurnTrigger trigger) {
  return trigger == TurnTrigger::Scheduled &&
         std::filesystem::exists(pkg_state_path("nogo"));
}
}  // namespace

void do_update(EntityManager& entity_manager, SessionRegistry& session_registry,
               TurnTrigger trigger) {
  std::time_t clk = std::time(nullptr);

  bool fakeit = is_turn_suppressed(trigger);

  std::string update_msg =
      std::format("{}\nDOING UPDATE...\n", format_timestamp(clk));
  if (!fakeit) {
    for (const Race& race : RaceList::readonly(entity_manager))
      session_registry.notify_race(race.player_id(), update_msg);
    // Flush immediately so players see the message before long-running
    // do_turn()
    session_registry.flush_all();
  }

  struct UpdateScheduleResult {
    std::time_t next_seg_time{0};
    std::time_t next_upd_time{0};
    segments_t next_seg_num{1};
    turn_t updates_done{0};
  };
  const auto [next_seg_time, next_upd_time, next_seg_num, updates_done] =
      entity_manager.mutate_server_state([&](ServerState& state) {
        auto calc = compute_update_schedule(state, clk, trigger);
        state.next_segment_time = calc.next_segment_time;
        state.next_update_time = calc.next_update_time;
        state.nsegments_done = calc.nsegments_done;
        state.record_update_completed(clk, !fakeit);
        return UpdateScheduleResult{
            .next_seg_time = state.next_segment_time,
            .next_upd_time = state.next_update_time,
            .next_seg_num = state.next_segment_number(),
            .updates_done = state.nupdates_done,
        };
      });

  session_registry.clear_pending_turn();

  GB::log::info("Next Update {:3d} : {}", updates_done + 1,
                format_timestamp(next_upd_time));
  GB::log::info("Next Segment {:2d} : {}", next_seg_num,
                format_timestamp(next_seg_time));

  if (!fakeit) {
    do_turn(entity_manager, session_registry, TurnStepKind::Update);
  }
  clk = std::time(nullptr);
  std::string finish_msg = std::format("{}\nUpdate {} finished\n",
                                       format_timestamp(clk), updates_done);
  handle_victory(entity_manager);
  if (!fakeit) {
    for (const Race& race : RaceList::readonly(entity_manager))
      session_registry.notify_race(race.player_id(), finish_msg);
  }
}

void do_segment(EntityManager& entity_manager,
                SessionRegistry& session_registry, TurnTrigger trigger,
                std::optional<segments_t> target_segment) {
  std::time_t clk = std::time(nullptr);
  const bool forced = (trigger == TurnTrigger::Forced);

  const auto& server_state = *entity_manager.peek_server_state();
  if (!forced && server_state.segments <= 1) return;

  bool fakeit = is_turn_suppressed(trigger);

  std::string movement_msg =
      std::format("{}\nDOING MOVEMENT...\n", format_timestamp(clk));
  if (!fakeit) {
    for (const Race& race : RaceList::readonly(entity_manager))
      session_registry.notify_race(race.player_id(), movement_msg);
    // Flush immediately so players see the message before long-running
    // do_turn()
    session_registry.flush_all();
  }

  struct SegmentScheduleResult {
    std::time_t next_seg_time{0};
    std::time_t next_upd_time{0};
    segments_t next_seg_num{1};
    turn_t next_upd_num{1};
    bool update_rescheduled{false};
  };
  const auto [next_seg_time, next_upd_time, next_seg_num, next_upd_num,
              update_rescheduled] =
      entity_manager.mutate_server_state([&](ServerState& state) {
        const std::time_t prev_update_time = state.next_update_time;
        auto calc =
            compute_segment_schedule(state, clk, trigger, target_segment);
        state.next_segment_time = calc.next_segment_time;
        state.next_update_time = calc.next_update_time;
        state.nsegments_done = calc.nsegments_done;
        state.record_segment_completed(clk);
        return SegmentScheduleResult{
            .next_seg_time = state.next_segment_time,
            .next_upd_time = state.next_update_time,
            .next_seg_num = state.next_segment_number(),
            .next_upd_num = state.nupdates_done + 1,
            .update_rescheduled = (state.next_update_time != prev_update_time),
        };
      });

  session_registry.clear_pending_turn();

  if (!fakeit) {
    do_turn(entity_manager, session_registry, TurnStepKind::Segment);
  }
  if (update_rescheduled) {
    GB::log::info("Next Update {:3d} : {}", next_upd_num,
                  format_timestamp(next_upd_time));
  }
  GB::log::info("Next Segment {:2d} : {}", next_seg_num,
                format_timestamp(next_seg_time));
  clk = std::time(nullptr);
  std::string segment_msg =
      std::format("{}\nSegment finished\n", format_timestamp(clk));
  if (!fakeit) {
    for (const Race& race : RaceList::readonly(entity_manager))
      session_registry.notify_race(race.player_id(), segment_msg);
  }
}

TurnStepKind do_next_thing(EntityManager& entity_manager,
                           SessionRegistry& session_registry,
                           TurnTrigger trigger) {
  const auto& state = *entity_manager.peek_server_state();

  if (state.has_remaining_segments()) {
    if (trigger == TurnTrigger::Forced) {
      do_segment(entity_manager, session_registry, TurnTrigger::Forced,
                 state.next_segment_number());
    } else {
      do_segment(entity_manager, session_registry, TurnTrigger::Scheduled,
                 std::nullopt);
    }
    return TurnStepKind::Segment;
  }

  do_update(entity_manager, session_registry, trigger);
  return TurnStepKind::Update;
}
