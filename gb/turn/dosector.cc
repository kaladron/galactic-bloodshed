// SPDX-License-Identifier: Apache-2.0

/// \file dosector.cc
/// \brief Planetary surface sector turn simulation processing.

module;

import std;

module gb.turn;

/// \brief Attempts to migrate colonists from a source sector to an adjacent
/// target coordinate.
/// \param entity_manager Reference to the game entity manager.
/// \param planet Planet hosting the sectors.
/// \param source Populated source sector.
/// \param target_coords Grid coordinates of the target sector.
/// \param available_migrants Available pool of potential migrating colonists.
/// \param smap Planetary sector grid.
/// \param stats Turn statistics to update upon successful colonization.
/// \return Number of colonists successfully transferred.
population_t attempt_colonist_migration(EntityManager& entity_manager,
                                        const Planet& planet, Sector& source,
                                        Coordinates target_coords,
                                        population_t available_migrants,
                                        SectorMap& smap, TurnStats& stats) {
  if (available_migrants <= 0 || !planet.is_valid(target_coords)) {
    return 0;
  }
  auto& target_sector = smap.get(target_coords);
  if (target_sector.is_owned()) {
    return 0;
  }
  return entity_manager.with_race(
      source.get_owner(), [&](const Race& race) -> population_t {
        const population_t move = calculate_migrating_colonists(
            race, stats.compat(source.get_owner()), target_sector,
            available_migrants);
        if (move <= 0) {
          return 0;
        }
        source.transfer_popn_to(target_sector, move);
        stats.tot_captured++;
        stats.Claims = true;
        return move;
      });
}

/// \brief Adjusts sector mobilization level towards the governor's planetary
/// target setting.
void update_mobilization(Sector& s, const Colony& colony, TurnStats& stats) {
  player_t owner = s.get_owner();

  if (s.get_mobilization() < colony.mob_set()) {
    if (colony.commodity(CommodType::RESOURCE) +
            stats.production(owner).resources >
        0) {
      s.adjust_mobilization(1);
      stats.spend_produced_resources(owner, round_rand(MOB_COST));
    }
  } else if (s.get_mobilization() > colony.mob_set()) {
    s.adjust_mobilization(-1);
  }
}

namespace {

/// \brief Handles population change, troop upkeep accounting, and unpopulated
/// sector abandonment.
void update_population_and_owner(EntityManager& entity_manager, Sector& s,
                                 const Race& race, const Star& star,
                                 const Planet& planet, TurnStats& stats) {
  auto maxsup =
      maxsupport(race, s, stats.compat(s.get_owner()), planet.toxic());
  s.add_popn(calculate_population_change(race, s, maxsup));

  if constexpr (MARKET) {
    // Handle troops maintenance costs - mutate race for governor update
    if (s.get_troops()) {
      entity_manager.mutate_race(s.get_owner(), [&](Race& r) {
        r.governor(star.governor(s.get_owner()))
            .record_maintenance(UPDATE_TROOP_COST * s.get_troops());
      });
    }
  }

  // Update ownership if no population remains
  s.clear_owner_if_empty();
}
}  // anonymous namespace

/// \brief Runs industrial production, resource extraction, and sector growth on
/// a sector.
/// \param entity_manager Reference to the game entity manager.
/// \param star Star hosting the planetary system.
/// \param planet Planet hosting the sector.
/// \param s Planetary sector to simulate.
/// \param stats Empire-wide simulation turn statistics.
void produce(EntityManager& entity_manager, const Star& star,
             const Planet& planet, Sector& s, TurnStats& stats) {
  if (!s.is_owned()) return;

  entity_manager.with_race(s.get_owner(), [&](const Race& race) {
    // Process production and resources
    Stockpile produced = s.produce_resources(race);
    if (s.mine_crystals(race)) {
      produced.crystals += 1;
    }
    stats.record_production(s.get_owner(), produced);

    // Handle mobilization
    update_mobilization(s, planet.colony(s.get_owner()), stats);

    // Update efficiency, fertility and sector condition
    s.update_efficiency(race, planet);
    s.recover_fertility(race);

    // Handle population changes and ownership
    update_population_and_owner(entity_manager, s, race, star, planet, stats);
  });
}

/// \brief Spreads sector population across adjacent unowned planetary sectors
/// during turn updates.
/// \param entity_manager Reference to the game entity manager.
/// \param pl Planet hosting the sectors.
/// \param s Source sector with population.
/// \param smap Planetary sector grid.
/// \param stats Simulation turn statistics.
void spread(EntityManager& entity_manager, const Planet& pl, Sector& s,
            SectorMap& smap, TurnStats& stats) {
  if (!s.is_owned()) return;
  if (pl.is_enslaved_to_foreign(s.get_owner())) {
    return; /* no one wants to go anywhere */
  }

  entity_manager.with_race(s.get_owner(), [&](const Race& race) {
    /* the higher the fertility, the less people like to leave */
    const double base_migrants = race.adventurism() *
                                 static_cast<double>(s.get_popn()) *
                                 s.get_fert().complement().as_fraction();
    const auto raw_migrants = round_rand<population_t>(base_migrants);
    if (raw_migrants <= race.number_sexes()) {
      return;
    }
    population_t people =
        raw_migrants -
        race.number_sexes().value(); /* one family stays behind */

    const auto neighbors = pl.adjacent_coordinates(s.coords());
    if (neighbors.empty()) {
      return;
    }

    int check =
        round_rand(6.0 * race.adventurism()); /* more rounds for high advent */
    while (people > 0 && check > 0) {
      const auto target_coords =
          neighbors[uniform_rand(0, neighbors.size() - 1)];
      const population_t moved = attempt_colonist_migration(
          entity_manager, pl, s, target_coords, people, smap, stats);
      people -= moved;
      --check;
    }
  });
}
