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

}  // anonymous namespace

static bool attack_planet(const Ship&);
static void process_ships(TurnState& state);
static void process_stars_and_planets(TurnState& state, bool update);
static void process_races(TurnState& state, bool update);
static void process_ship_masses_and_ownership(TurnState& state);
static void process_ship_turns(TurnState& state, bool update);
static void process_abms_and_missiles(TurnState& state);
static void process_planet_updates(TurnState& state);
static void finalize_turn(TurnState& state, bool update);

/**
 * Process one game turn - either a movement segment or a full update.
 *
 * The game operates on a cycle of multiple movement segments followed by
 * a full update:
 * - Movement segments (update=0): Ships move, repairs occur, missiles/ABMs
 *   process, but planets don't produce and races don't gain tech/APs
 * - Full updates (update=1): Everything from movement segments PLUS planet
 *   production, tech advances, AP calculations, discoveries, victory checks
 *
 * Typically 2-6 movement segments occur between each full update. This allows
 * ship movement and combat to happen more frequently than economic/tech growth.
 *
 * @param entity_manager Database entity manager for persistent storage
 * @param update true for full update with production/tech, false for movement
 * only
 */
void do_turn(EntityManager& entity_manager, SessionRegistry& session_registry,
             bool update) {
  session_registry.reconcile_connected_scopes();
  {
    auto defer_scope = entity_manager.create_deferred_write_scope();
    TurnState state(entity_manager);

    process_ships(state);
    process_stars_and_planets(state, update);
    process_races(state, update);
    output_ground_attacks(state.entity_manager);
    if constexpr (MARKET) {
      if (update) {
        process_market_transactions(state.entity_manager);
      }
    }
    process_ship_masses_and_ownership(state);
    process_ship_turns(state, update);
    process_abms_and_missiles(state);
    if (update) {
      process_planet_updates(state);
      calculate_victory_scores(state.entity_manager);
    }
    finalize_turn(state, update);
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
    if (const auto report =
            domine(ship, /*detonate=*/false, state.entity_manager)) {
      const std::string notice =
          GB::presentation::render_mine_detonation_notice(*report);
      post(state.entity_manager, notice, NewsType::COMBAT);
      telegram_star(state.entity_manager, ship.storbits(), ship.owner(),
                    ship.governor(), notice);
      for (const auto& victim : report->ship_victims) {
        post(state.entity_manager,
             GB::presentation::render_ship_shot_short(victim.shot),
             NewsType::COMBAT);
        push_telegram(state.entity_manager, victim.victim_owner,
                      victim.victim_governor,
                      GB::presentation::render_ship_shot_long(victim.shot));
      }
      if (report->planet_strike) {
        const std::string planet_msg =
            GB::presentation::render_mine_planet_strike_telegram(*report);
        const auto& star = *state.entity_manager.peek_star(ship.storbits());
        for (player_t i : report->planet_strike->nuked_players) {
          push_telegram(state.entity_manager, i, star.governor(i), planet_msg);
        }
        push_telegram(state.entity_manager, ship.owner(), ship.governor(),
                      planet_msg);
      }
    }
  }
}

static void process_stars_and_planets(TurnState& state, bool update) {
  for (auto star_handle : StarList(state.entity_manager)) {
    const starnum_t star = star_handle->get_struct().star_id;

    if (update) {
      fix_stability(state.entity_manager, *star_handle); /* nova */
    }

    for (auto planet_handle :
         PlanetList(state.entity_manager, star, *star_handle)) {
      const planetnum_t pnum = planet_handle->planet_order();
      if (update) {
        moveplanet(state.entity_manager, *star_handle, *planet_handle);
      }
      if (!star_handle->planet_name_isset(pnum)) {
        star_handle->set_planet_name(pnum, std::format("NULL-{}", pnum));
      }
    }
    if (star_handle->get_name().empty()) {
      star_handle->set_name(std::format("NULL-{}", star));
    }
  }
}

static void process_races(TurnState& state, bool update) {
  if (update) {
    update_von_neumann_target(state.entity_manager, state.stats);

    for (auto race_handle : RaceList(state.entity_manager)) {
      race_handle->reset_turn_accounting();
      state.entity_manager.mutate_block(
          race_handle->Playernum, [](Block& b) { b.systems_owned() = 0; });
    }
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

      if (bidder_race.governor(bidder_gov).money >= bid->amount()) {
        auto [cost, dist] = shipping_cost(entity_manager, dest.star(),
                                          c_ro.origin().star(), bid->amount());

        entity_manager.mutate_race(bidder, [&](Race& b_race) {
          auto& b_gov = b_race.governor(bidder_gov);
          b_gov.money -= bid->amount();
          b_gov.cost_market = std::add_sat(b_gov.cost_market,
                                           std::add_sat(bid->amount(), cost));
          b_race.deduct_maintenance(bidder_gov, cost);
        });
        entity_manager.mutate_race(c_ro.owner(), [&](Race& o_race) {
          auto& o_gov = o_race.governor(c_ro.governor());
          o_gov.money = std::add_sat(o_gov.money, bid->amount());
          o_gov.profit_market =
              std::add_sat(o_gov.profit_market, bid->amount());
        });

        entity_manager.mutate_planet(
            dest.star(), dest.planet(), [&](Planet& planet) {
              planet.deposit_commodity(c_ro.type(), c_ro.amount(), bidder);
            });

        const auto& star = *entity_manager.peek_star(dest.star());
        const GB::presentation::MarketLotSettlementNotice notice{
            .lot = c_ro.id(),
            .type = c_ro.type(),
            .amount = c_ro.amount(),
            .bid = bid->amount(),
            .seller = c_ro.owner(),
            .seller_name = owner_race.name,
            .buyer = bidder,
            .buyer_name = bidder_race.name,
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

static void process_ship_turns(TurnState& state, bool update) {
  /* do all ships one turn - do slower ships first */
  for (const speed_t speed : speed_t::values()) {
    for (auto ship_handle :
         ShipList(state.entity_manager, ShipList::IterationType::AllAlive)) {
      if (ship_handle->speed() == speed) {
        doship(*ship_handle, update, state.entity_manager, state.stats);
        if ((ship_handle->type() == ShipType::STYPE_MISSILE) &&
            !attack_planet(*ship_handle)) {
          domissile(*ship_handle, state.entity_manager);
        }
      }
    }
  }

  if constexpr (MARKET) {
    /* do maintenance costs */
    if (update) {
      for (const Ship& s : ShipList::readonly(
               state.entity_manager, ShipList::IterationType::AllAlive)) {
        if (s.requires_maintenance()) {
          state.entity_manager.mutate_race(s.owner(), [&](Race& r) {
            if (s.popn()) {
              r.governor(s.governor()).maintain += s.build_cost();
            }
            if (s.troops()) {
              r.governor(s.governor()).maintain +=
                  UPDATE_TROOP_COST * s.troops();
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
    if (!s.is_exploration_capable()) continue;
    const auto orbit = state.entity_manager.effective_ship_orbit(s);
    if (orbit.level != ScopeLevel::LEVEL_UNIV) {
      ship_inhabited[orbit.snum].insert(s.owner());
    }
  }

  for (auto star_handle : StarList(state.entity_manager)) {
    const starnum_t star = star_handle->get_struct().star_id;
    std::flat_set<player_t> star_inhabited{};
    std::flat_set<player_t> post_update_colonies{};

    for (auto planet_handle :
         PlanetList(state.entity_manager, star, *star_handle)) {
      for (auto race_handle : RaceList(state.entity_manager)) {
        const player_t player = race_handle->Playernum;
        const auto owned_sectors = planet_handle->sectors_owned_by(player);

        if (owned_sectors) {
          star_inhabited.insert(player);

          if (planet_handle->type() != PlanetType::ASTEROID &&
              (owned_sectors > planet_handle->num_sectors() / 2)) {
            race_handle->controlled_planets++;
          }

          race_handle->planet_points += planet_handle->get_points();
        }
      }
      doplanet(state.entity_manager, *star_handle, *planet_handle, state.stats);
      for (const auto& [owner, info] : planet_handle->colonies()) {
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
      const player_t player = race.Playernum;

      const auto& star_stats = state.stats.star_player_stats(star, player);
      const bool has_ship_presence =
          ship_it != ship_inhabited.end() && ship_it->second.contains(player);
      if (star_stats.popn || post_update_colonies.contains(player) ||
          has_ship_presence) {
        star_handle->mark_inhabited_by(player);
      }
      if (star_stats.popn) {
        ap_t APs = star_handle->AP(player) +
                   compute_star_action_points(
                       static_cast<int>(star_stats.num_ships), star_stats.popn,
                       race, state.entity_manager);
        star_handle->AP(player) = std::min(APs, LIMIT_APs);
      }
      // Compute victory points for the block
      if (!star_inhabited.empty()) {
        const auto* block_player = state.entity_manager.peek_block(player);
        if (std::ranges::all_of(star_inhabited, [&](player_t occupant) {
              return block_player->is_member(occupant);
            })) {
          state.entity_manager.mutate_block(
              player, [](Block& b) { b.systems_owned()++; });
        }
      }
    }
  }

  /* add APs to sdata for ea. player */
  distribute_universe_action_points(state.entity_manager);
}

void calculate_victory_scores(EntityManager& entity_manager) {
  struct victstruct {
    std::int64_t numsects{0};
    std::int64_t shipcost{0};
    double shiptech{0.0};
    std::int64_t morale{0};
    resource_t res{0};
    std::int64_t des{0};
    std::int64_t fuel{0};
    money_t money{0};
  };

  std::flat_map<player_t, victstruct> victory{};

  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t player = race.Playernum;
    victory[player].morale = race.morale;
    for (auto [id, governor] : race.active_governors()) {
      victory[player].money += governor.money;
    }
  }

  for (const Star& star : StarList::readonly(entity_manager)) {
    /* do planets in the star next */
    for (const Planet& planet :
         PlanetList::readonly(entity_manager, star.star_id(), star)) {
      for (const Race& race : RaceList::readonly(entity_manager)) {
        const player_t player = race.Playernum;
        const auto& col = planet.colony(player);
        if (!col.explored()) {
          continue;
        }
        const Stockpile stock = col.stockpile();
        victory[player].numsects +=
            static_cast<std::int64_t>(col.sectors_owned());
        victory[player].res += stock.resources;
        victory[player].des += stock.destruct;
        victory[player].fuel += stock.fuel;
      }
    } /* end of planet searchings */
  } /* end of star searchings */

  for (const Ship& ship :
       ShipList::readonly(entity_manager, ShipList::IterationType::AllAlive)) {
    victory[ship.owner()].shipcost += ship.build_cost();
    victory[ship.owner()].shiptech += ship.tech();
    victory[ship.owner()].res += ship.resource();
    victory[ship.owner()].des += ship.destruct();
    victory[ship.owner()].fuel += ship.fuel();
  }
  /* now that we have the info.. calculate the raw score */

  for (auto race_handle : RaceList(entity_manager)) {
    const player_t player = race_handle->Playernum;
    const auto& v = victory[player];
    const victory_score_t raw_score =
        (static_cast<victory_score_t>(VICT_SECT) * v.numsects) +
        (VICT_SHIP *
         (v.shipcost + static_cast<victory_score_t>(VICT_TECH * v.shiptech))) +
        (VICT_RES * (v.res + v.des)) + (VICT_FUEL * v.fuel) +
        (VICT_MONEY * v.money);
    const victory_score_t scaled_score = raw_score / VICT_DIVISOR;
    race_handle->victory_score = std::lround(morale_factor(v.morale) *
                                             static_cast<double>(scaled_score));
  }
}

void advance_race_technology(Race& race, const TurnStats& stats,
                             EntityManager& entity_manager) {
  const player_t player = race.Playernum;

  race.update_collective_intelligence(stats.power_stats(player).popn);
  race.tech += static_cast<double>(race.IQ) / 100.0;
  race.morale += stats.power_stats(player).planets_owned;
  race.turn += 1;
  check_technological_discoveries(entity_manager, race);
  if constexpr (MARKET) {
    race.deduct_all_maintenance();
  }
}

void update_victory_progress(Race& race, int planet_count) {
  const int threshold = std::max(1, planet_count * VICTORY_PERCENT / 100);
  if (race.controlled_planets >= threshold) {
    race.victory_turns++;
  } else {
    race.victory_turns = 0;
  }
}

bool check_language_translation_unlock(player_t player, int controlled_planets,
                                       int planet_count,
                                       EntityManager& entity_manager) {
  if (controlled_planets <= 0) {
    return false;
  }
  const int threshold = std::max(1, planet_count * VICTORY_PERCENT / 200);
  if (controlled_planets >= threshold) {
    for (auto other_race : RaceList(entity_manager)) {
      if (other_race->Playernum != player) {
        other_race->translate[player] = 100;
      }
    }
    return true;
  }
  return false;
}

void update_alliance_block_vps(player_t player, EntityManager& entity_manager) {
  entity_manager.mutate_block(
      player, [](Block& b) { b.VPs() = 10L * b.systems_owned(); });
}

void sync_power_ratings(EntityManager& entity_manager, TurnStats& stats) {
  for (auto race_handle : RaceList(entity_manager)) {
    const player_t player = race_handle->Playernum;
    auto& pwr = stats.mutable_power_stats(player);
    pwr.money = 0;
    for (auto [id, governor] : race_handle->active_governors()) {
      pwr.money += governor.money;
    }
  }
  // Save power data via EntityManager before aggregating alliance blocks
  for (const Race& race : RaceList::readonly(entity_manager)) {
    const player_t i = race.Playernum;
    entity_manager.mutate_power(i, [&](Power& p) {
      auto ps = stats.power_stats(i);
      ps.id = i;
      p = Power{ps};
    });
  }
  compute_power_blocks(entity_manager);
}

void finalize_turn_update(EntityManager& entity_manager, TurnStats& stats) {
  const int planet_count = entity_manager.count_non_asteroid_planets();

  for (auto race_handle : RaceList(entity_manager)) {
    const player_t player = race_handle->Playernum;
    advance_race_technology(*race_handle, stats, entity_manager);
    update_victory_progress(*race_handle, planet_count);
    check_language_translation_unlock(player, race_handle->controlled_planets,
                                      planet_count, entity_manager);
    update_alliance_block_vps(player, entity_manager);
  }

  sync_power_ratings(entity_manager, stats);
}

static void finalize_turn(TurnState& state, bool update) {
  if (update) {
    finalize_turn_update(state.entity_manager, state.stats);
  }
}

bool compute_governed_status(const Race& race, EntityManager& entity_manager) {
  if (!race.Gov_ship) {
    return false;
  }

  const auto& gov_ship = *entity_manager.peek_ship(*race.Gov_ship);
  if (!gov_ship.docked()) {
    return false;
  }

  // Check if landed on a planet
  if (gov_ship.whatdest() == ScopeLevel::LEVEL_PLAN) {
    return true;
  }

  // Check if docked at a habitat that's orbiting a planet or star
  if (gov_ship.whatorbits() == ScopeLevel::LEVEL_SHIP) {
    const auto& habitat = *entity_manager.peek_ship(*gov_ship.destshipno());
    return habitat.type() == ShipType::STYPE_HABITAT &&
           (habitat.whatorbits() == ScopeLevel::LEVEL_PLAN ||
            habitat.whatorbits() == ScopeLevel::LEVEL_STAR);
  }

  return false;
}

ap_t compute_star_action_points(int num_ships, population_t popn,
                                const Race& race,
                                EntityManager& entity_manager) {
  const double popn_val = std::max(0.0, static_cast<double>(popn));
  const ap_t APs = round_rand(static_cast<double>(num_ships) / 10.0 +
                              STAR_AP_POPULATION_SCALE * std::log1p(popn_val) *
                                  std::numbers::log10e);

  if (compute_governed_status(race, entity_manager)) {
    return APs;
  }
  /* dont have an active gov center */
  return round_rand(APs, 20);
}

void distribute_universe_action_points(EntityManager& entity_manager) {
  entity_manager.mutate_universe([&](Universe& sdata) {
    for (const Race& race : RaceList::readonly(entity_manager)) {
      const player_t player = race.Playernum;
      if (compute_governed_status(race, entity_manager)) {
        ap_t APs = sdata.get_AP(player) + race.planet_points;
        sdata.set_AP(player, std::min(APs, LIMIT_APs));
      }
    }
  });
}

/* fix stability for stars */
void fix_stability(EntityManager& em, Star& s) {
  int a;

  if (s.nova_stage() > 0) {
    if (s.nova_stage() > TERMINAL_NOVA_STAGE) {
      s.stability() = 20;
      s.nova_stage() = 0;
      const std::string telegram_msg =
          GB::presentation::render_star_nova_bulletin(s.get_name(), false);
      for (const Race& race : RaceList::readonly(em))
        push_telegram_race(em, race.Playernum, telegram_msg);

      /* telegram everyone when nova over? */
    } else
      s.nova_stage()++;
  } else if (s.stability() > 20) {
    a = uniform_rand(-1, 3);
    /* nova just starting; notify everyone */
    if ((s.stability() + a) > 100) {
      s.stability() = 100;
      s.nova_stage() = 1;
      const std::string telegram_msg =
          GB::presentation::render_star_nova_bulletin(s.get_name(), true);
      for (const Race& race : RaceList::readonly(em))
        push_telegram_race(em, race.Playernum, telegram_msg);
    } else
      s.stability() += a;
  } else {
    a = uniform_rand(-1, 1);
    s.stability() = std::max(0, s.stability() + a);
  }
}

void update_von_neumann_target(EntityManager& em, TurnStats& stats) {
  stats.VN_brain.most_mad = std::nullopt;
  stats.VN_brain.total_mad = 0;

  const auto& sdata = *em.peek_universe();
  std::uint32_t max_hits = 0;

  for (const Race& race : RaceList::readonly(em)) {
    const player_t player = race.Playernum;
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
    const player_t player = race.Playernum;
    const int threshold = std::max(1, planet_count * VICTORY_PERCENT / 100);
    if (race.victory_turns >= VICTORY_UPDATES) {
      result.game_over = true;
      big_winners.insert(player);
      announcement.big_winners.push_back({.player = player, .name = race.name});
    } else if (race.controlled_planets >= threshold) {
      lesser_winners.insert(player);
      announcement.lesser_winners.push_back(
          {.player = player, .name = race.name});
    }
  }

  if (result.game_over) {
    result.big_winners = std::move(big_winners);
    result.lesser_winners = std::move(lesser_winners);
    const std::string msg =
        GB::presentation::render_victory_announcement(announcement);
    for (const Race& race : RaceList::readonly(em)) {
      push_telegram_race(em, race.Playernum, msg);
    }
  }

  return result;
}

void check_technological_discoveries(EntityManager& em, Race& r) {
  struct TechDiscoverySpec {
    bool TechDiscoveries::* flag;
    double threshold;
    std::string_view message;
  };

  constexpr std::array<TechDiscoverySpec, 10> TECH_DISCOVERY_SPECS = {{
      {&TechDiscoveries::hyperdrive, TECH_HYPER_DRIVE,
       "You have discovered HYPERDRIVE technology.\n"},
      {&TechDiscoveries::laser, TECH_LASER,
       "You have discovered LASER technology.\n"},
      {&TechDiscoveries::cew, TECH_CEW,
       "You have discovered CEW technology.\n"},
      {&TechDiscoveries::vn, TECH_VN, "You have discovered VN technology.\n"},
      {&TechDiscoveries::tractor_beam, TECH_TRACTOR_BEAM,
       "You have discovered TRACTOR BEAM technology.\n"},
      {&TechDiscoveries::transporter, TECH_TRANSPORTER,
       "You have discovered TRANSPORTER technology.\n"},
      {&TechDiscoveries::avpm, TECH_AVPM,
       "You have discovered AVPM technology.\n"},
      {&TechDiscoveries::cloak, TECH_CLOAK,
       "You have discovered CLOAK technology.\n"},
      {&TechDiscoveries::wormhole, TECH_WORMHOLE,
       "You have discovered WORMHOLE technology.\n"},
      {&TechDiscoveries::crystal, TECH_CRYSTAL,
       "You have discovered CRYSTAL technology.\n"},
  }};

  for (const auto& spec : TECH_DISCOVERY_SPECS) {
    if (!(r.discoveries.*(spec.flag)) && r.tech >= spec.threshold) {
      push_telegram_race(em, r.Playernum, spec.message);
      r.discoveries.*(spec.flag) = true;
    }
  }
}

static bool attack_planet(const Ship& ship) {
  return ship.whatdest() == ScopeLevel::LEVEL_PLAN;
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
                    .attacker_name = race_i.name,
                    .attacker = race_i.Playernum,
                    .defender_name = race_j.name,
                    .defender = race_j.Playernum,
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
      session_registry.notify_race(race.Playernum, update_msg);
    // Flush immediately so players see the message before long-running
    // do_turn()
    session_registry.flush_all();
  }

  std::time_t next_seg_time = 0;
  std::time_t next_upd_time = 0;
  segments_t next_seg_num = 1;
  turn_t updates_done = 0;

  entity_manager.mutate_server_state([&](ServerState& state) {
    auto calc = compute_update_schedule(state, clk, trigger);
    state.next_segment_time = calc.next_segment_time;
    state.next_update_time = calc.next_update_time;
    state.nsegments_done = calc.nsegments_done;
    state.record_update_completed(clk, !fakeit);

    next_seg_time = state.next_segment_time;
    next_upd_time = state.next_update_time;
    next_seg_num = state.next_segment_number();
    updates_done = state.nupdates_done;
  });

  session_registry.clear_pending_turn();

  GB::log::info("Next Update {:3d} : {}", updates_done + 1,
                format_timestamp(next_upd_time));
  GB::log::info("Next Segment {:2d} : {}", next_seg_num,
                format_timestamp(next_seg_time));

  session_registry.set_update_in_progress(true);
  if (!fakeit) do_turn(entity_manager, session_registry, true);
  session_registry.set_update_in_progress(false);
  clk = std::time(nullptr);
  std::string finish_msg = std::format("{}\nUpdate {} finished\n",
                                       format_timestamp(clk), updates_done);
  handle_victory(entity_manager);
  if (!fakeit) {
    for (const Race& race : RaceList::readonly(entity_manager))
      session_registry.notify_race(race.Playernum, finish_msg);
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
      session_registry.notify_race(race.Playernum, movement_msg);
    // Flush immediately so players see the message before long-running
    // do_turn()
    session_registry.flush_all();
  }

  std::time_t next_seg_time = 0;
  std::time_t next_upd_time = 0;
  segments_t next_seg_num = 1;
  turn_t next_upd_num = 1;
  bool update_rescheduled = false;

  entity_manager.mutate_server_state([&](ServerState& state) {
    const std::time_t prev_update_time = state.next_update_time;
    auto calc = compute_segment_schedule(state, clk, trigger, target_segment);
    state.next_segment_time = calc.next_segment_time;
    state.next_update_time = calc.next_update_time;
    state.nsegments_done = calc.nsegments_done;
    state.record_segment_completed(clk);

    update_rescheduled = (state.next_update_time != prev_update_time);
    next_seg_time = state.next_segment_time;
    next_upd_time = state.next_update_time;
    next_seg_num = state.next_segment_number();
    next_upd_num = state.nupdates_done + 1;
  });

  session_registry.clear_pending_turn();

  session_registry.set_update_in_progress(true);
  if (!fakeit) do_turn(entity_manager, session_registry, false);
  session_registry.set_update_in_progress(false);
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
      session_registry.notify_race(race.Playernum, segment_msg);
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
