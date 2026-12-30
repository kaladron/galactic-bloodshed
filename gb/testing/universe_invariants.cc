// SPDX-License-Identifier: Apache-2.0

/// \file universe_invariants.cc
/// \brief Implementation of cross-entity integrity invariant verification.

module test;

import commands;
import dallib;
import gb.entities;
import gb.services;
import gb.repositories;
import std;

namespace test {
namespace {

struct OwnerSectorTotals {
  population_t popn{0};
  population_t troops{0};
  sector_count_t sectors{0};
  std::uint32_t mob_points{0};
};

std::flat_set<player_t> collect_deity_races(EntityManager& em) {
  std::flat_set<player_t> deities;
  for (const Race& race : RaceList::readonly(em)) {
    if (race.is_deity_race()) {
      deities.insert(race.player_id());
    }
  }
  return deities;
}

void check_star_and_race_invariants(
    EntityManager& em, std::vector<std::string>& violations,
    const std::flat_map<shipnum_t, const Ship*>& live_ships) {
  for (const Star& star : StarList::readonly(em)) {
    for (const Race& race : RaceList::readonly(em)) {
      if (star.AP(race.player_id()) < 0) {
        violations.push_back(std::format(
            "Star '{}' has negative AP {} for race '{}'", star.get_name(),
            star.AP(race.player_id()), race.name()));
      }
      if (star.governor(race.player_id()).value < 1) {
        violations.push_back(std::format(
            "Star '{}' has invalid governor {} for race '{}'", star.get_name(),
            star.governor(race.player_id()).value, race.name()));
      }
    }
  }

  for (const Race& race : RaceList::readonly(em)) {
    if (!race.has_governor(Race::leader_id)) {
      violations.push_back(
          std::format("Race '{}' is missing leader (governor 1)", race.name()));
    }
    for (auto [gov_id, _] : race.active_governors()) {
      if (gov_id.value < 1) {
        violations.push_back(std::format("Race '{}' has invalid governor {}",
                                         race.name(), gov_id.value));
      }
    }
    try {
      (void)em.peek_block(race.player_id());
    } catch (const EntityNotFoundError&) {
      violations.push_back(
          std::format("Race '{}' is missing block record", race.name()));
    }
    try {
      (void)em.peek_power(race.player_id());
    } catch (const EntityNotFoundError&) {
      violations.push_back(
          std::format("Race '{}' is missing power record", race.name()));
    }
    if (const auto gov_ship_id = race.gov_ship()) {
      const auto it = live_ships.find(*gov_ship_id);
      if (it == live_ships.end()) {
        violations.push_back(
            std::format("Race '{}' references missing or dead Gov_ship #{}",
                        race.name(), *gov_ship_id));
      } else if (!it->second->is_owned_by(race.player_id())) {
        const auto owner = it->second->owner();
        const std::string owner_str =
            owner ? std::format("player {}", owner->value)
                  : std::string{"no one"};
        violations.push_back(std::format(
            "Race '{}' references foreign Gov_ship #{} (owned by {})",
            race.name(), *gov_ship_id, owner_str));
      }
    }
  }
}

void check_colony_totals(const Planet& planet,
                         const std::flat_map<player_t, OwnerSectorTotals>& sums,
                         std::vector<std::string>& violations) {
  auto verify_player = [&](player_t owner, const OwnerSectorTotals& totals) {
    if (!planet.has_colony(owner)) {
      violations.push_back(std::format(
          "Planet ({}, {}) owns sectors for player {} without colony record",
          planet.star_id(), planet.planet_order(), owner.value));
      return;
    }
    const auto& col = planet.colony(owner);
    auto check_eq = [&](std::string_view field, auto actual, auto expected) {
      if (actual != expected) {
        violations.push_back(std::format(
            "Planet ({}, {}) player {} colony {} mismatch (actual={}, "
            "expected={})",
            planet.star_id(), planet.planet_order(), owner.value, field, actual,
            expected));
      }
    };
    const int expected_comread =
        (totals.sectors > 0)
            ? std::min(static_cast<int>(totals.mob_points / totals.sectors),
                       100)
            : 0;
    check_eq("popn", col.popn(), totals.popn);
    check_eq("troops", col.troops(), totals.troops);
    check_eq("sectors_owned", col.sectors_owned(), totals.sectors);
    check_eq("mob_points", col.mob_points(), totals.mob_points);
    check_eq("combat_readiness", col.combat_readiness().value(),
             expected_comread);
    check_eq("guns", col.guns(), planet_guns(totals.mob_points));
  };

  for (const auto [owner, totals] : sums) {
    verify_player(owner, totals);
  }
  for (const auto [owner, _] : planet.colonies()) {
    if (!sums.contains(owner)) verify_player(owner, OwnerSectorTotals{});
  }
}

void check_planet_and_sector_invariants(EntityManager& em, InvariantMode mode,
                                        const std::flat_set<player_t>& deities,
                                        std::vector<std::string>& violations) {
  for (const Star& star : StarList::readonly(em)) {
    for (const Planet& planet :
         PlanetList::readonly(em, star.star_id(), star)) {
      for (const auto [owner, _] : planet.colonies()) {
        if (deities.contains(owner)) {
          violations.push_back(std::format(
              "Planet ({}, {}) has a colony record for Deity player {}",
              planet.star_id(), planet.planet_order(), owner.value));
        }
      }
      try {
        const auto& smap = *em.peek_sectormap(planet.id());

        population_t total_pop = 0;
        population_t total_troops = 0;
        std::flat_map<player_t, OwnerSectorTotals> owner_sums;

        for (const Sector& sect : smap) {
          const auto c = sect.coords();
          if (sect.is_wasted() &&
              (sect.get_eff() != 0 || sect.get_mobilization() != 0)) {
            violations.push_back(std::format(
                "Wasted sector ({}, {}) on planet ({}, {}) has non-zero "
                "eff={} or mobilization={}",
                c.x, c.y, planet.star_id(), planet.planet_order(),
                sect.get_eff(), sect.get_mobilization().value()));
          }
          if (!sect.is_owned() &&
              (sect.get_popn() != 0 || sect.get_troops() != 0)) {
            violations.push_back(std::format(
                "Unowned sector ({}, {}) on planet ({}, {}) has popn={} or "
                "troops={}",
                c.x, c.y, planet.star_id(), planet.planet_order(),
                sect.get_popn(), sect.get_troops()));
          }
          total_pop += sect.get_popn();
          total_troops += sect.get_troops();
          if (sect.is_owned()) {
            if (deities.contains(sect.get_owner())) {
              violations.push_back(
                  std::format("Sector ({}, {}) on planet ({}, {}) is owned by "
                              "Deity player {}",
                              c.x, c.y, planet.star_id(), planet.planet_order(),
                              sect.get_owner().value));
            }
            auto& entry = owner_sums[sect.get_owner()];
            entry.popn += sect.get_popn();
            entry.troops += sect.get_troops();
            entry.sectors += 1;
            entry.mob_points += sect.get_mobilization().value();
          }
        }
        if (planet.popn() != total_pop) {
          violations.push_back(std::format(
              "Planet ({}, {}) population {} mismatches sector sum {}",
              planet.star_id(), planet.planet_order(), planet.popn(),
              total_pop));
        }
        if (planet.troops() != total_troops) {
          violations.push_back(
              std::format("Planet ({}, {}) troops {} mismatches sector sum {}",
                          planet.star_id(), planet.planet_order(),
                          planet.troops(), total_troops));
        }
        if (mode == InvariantMode::FullPostTurn) {
          check_colony_totals(planet, owner_sums, violations);
        }
      } catch (const EntityNotFoundError&) {
        // SectorMap may not exist for uninitialized test planets
      }
    }
  }
}

void check_star_inhabitation_invariants(
    EntityManager& em, std::vector<std::string>& violations,
    const std::flat_map<shipnum_t, const Ship*>& live_ships) {
  std::flat_map<starnum_t, std::flat_set<player_t>> expected;
  for (const Star& star : StarList::readonly(em)) {
    auto& present = expected[star.star_id()];
    for (const Planet& planet :
         PlanetList::readonly(em, star.star_id(), star)) {
      for (const auto [owner, col] : planet.colonies()) {
        if (col.has_sectors()) present.insert(owner);
      }
    }
  }
  for (const auto [_, ship] : live_ships) {
    if (const auto owner = ship->owner()) {
      if (const auto star = enclosing_star(em.effective_ship_orbit(*ship))) {
        expected[*star].insert(*owner);
      }
    }
  }
  for (const Star& star : StarList::readonly(em)) {
    const auto& present = expected[star.star_id()];
    for (const Race& race : RaceList::readonly(em)) {
      const player_t pid = race.player_id();
      if (star.is_inhabited_by(pid) != present.contains(pid)) {
        violations.push_back(
            std::format("Star '{}' inhabited flag mismatch for player {} "
                        "(actual={}, expected={})",
                        star.get_name(), pid.value, star.is_inhabited_by(pid),
                        present.contains(pid)));
      }
    }
  }
}

void check_single_ship_invariants(
    EntityManager& em, const Ship& ship,
    const std::flat_map<shipnum_t, const Ship*>& live_ships,
    std::vector<std::string>& violations) {
  try {
    ship.validate_invariants();
  } catch (const std::exception& ex) {
    violations.push_back(
        std::format("Ship #{} failed polymorphic validate_invariants(): {}",
                    ship.number(), ex.what()));
  }
  if (const auto owner = ship.owner(); !owner.has_value()) {
    if (!is_autonomous_ship_type(ship.type())) {
      violations.push_back(
          std::format("Non-autonomous ship #{} has no owner", ship.number()));
    }
  } else if (owner->value < 1) {
    violations.push_back(std::format("Ship #{} has invalid owner {}",
                                     ship.number(), owner->value));
  } else {
    try {
      const auto* owner_race = em.peek_race(*owner);
      if (owner_race->is_deity_race()) {
        violations.push_back(
            std::format("Ship #{} is owned by Deity race '{}' (player {})",
                        ship.number(), owner_race->name(), owner->value));
      }
    } catch (const EntityNotFoundError&) {
      violations.push_back(std::format("Ship #{} has non-existent owner {}",
                                       ship.number(), owner->value));
    }
  }
  if (const auto* landed = std::get_if<Landed>(&ship.location())) {
    try {
      const auto& smap = *em.peek_sectormap(landed->planet);
      if (!smap.in_bounds(landed->sector)) {
        violations.push_back(std::format(
            "Landed ship #{} has out-of-bounds land_coords ({}, {}) on "
            "planet ({}, {})",
            ship.number(), landed->sector.x, landed->sector.y,
            landed->planet.star(), landed->planet.planet()));
      }
    } catch (const EntityNotFoundError&) {
    }
  }

  auto require_live = [&](std::optional<shipnum_t> target_id,
                          std::string_view relation) {
    if (target_id && !live_ships.contains(*target_id)) {
      violations.push_back(
          std::format("Ship #{} {} non-existent or dead ship #{}",
                      ship.number(), relation, *target_id));
    }
  };
  require_live(ship.carrier_id(), "is berthed in");
  require_live(ship.moored_ship_id(), "is moored to");
  require_live(destination_ship(ship.destination()), "targets");
  require_live(ship.protect().ship, "protects");
  if (const auto* mirror = ship.as<SpaceMirrorShip>();
      mirror && mirror->aimed_level() == ScopeLevel::LEVEL_SHIP) {
    require_live(mirror->aimed_ship(), "aims mirror at");
  }
  if (const auto* xport = ship.as<TransporterShip>()) {
    require_live(xport->target_ship(), "targets transporter at");
  }

  if (std::holds_alternative<Berthed>(ship.location())) {
    std::flat_set<shipnum_t> visited{ship.number()};
    const Ship* cur = &ship;
    while (const auto* berthed = std::get_if<Berthed>(&cur->location())) {
      const shipnum_t parent_id = berthed->carrier;
      if (!visited.insert(parent_id).second) {
        violations.push_back(std::format(
            "Carrier docking cycle detected starting at ship #{} via #{}",
            ship.number(), parent_id));
        break;
      }
      const auto it = live_ships.find(parent_id);
      if (it == live_ships.end()) break;
      cur = it->second;
    }
  }
}

std::flat_map<shipnum_t, const Ship*>
collect_and_check_ships(EntityManager& em,
                        std::vector<std::string>& violations) {
  std::flat_map<shipnum_t, const Ship*> live_ships;
  for (const Ship& ship :
       ShipList::readonly(em, ShipList::IterationType::All)) {
    if (!ship.alive()) {
      violations.push_back(
          std::format("Dead ship #{} returned as active ship", ship.number()));
      continue;
    }
    live_ships.emplace(ship.number(), &ship);
  }
  for (const auto [_, ship] : live_ships) {
    check_single_ship_invariants(em, *ship, live_ships, violations);
  }
  return live_ships;
}

void check_commod_invariants(EntityManager& em,
                             std::vector<std::string>& violations) {
  for (const Commod& commod : CommodList::readonly(em)) {
    try {
      (void)em.peek_race(commod.owner());
    } catch (const EntityNotFoundError&) {
      violations.push_back(
          std::format("Commodity #{} has non-existent owner {}", commod.id(),
                      commod.owner().value));
    }
    if (const auto bid = commod.active_bid()) {
      try {
        (void)em.peek_race(bid->bidder());
      } catch (const EntityNotFoundError&) {
        violations.push_back(
            std::format("Commodity #{} has non-existent bidder {}", commod.id(),
                        bid->bidder().value));
      }
    }
  }
}

}  // namespace

std::vector<std::string>
find_universe_invariant_violations(EntityManager& em, InvariantMode mode) {
  std::vector<std::string> violations;
  const auto deities = collect_deity_races(em);
  const auto live_ships = collect_and_check_ships(em, violations);
  check_star_and_race_invariants(em, violations, live_ships);
  check_planet_and_sector_invariants(em, mode, deities, violations);
  if (mode == InvariantMode::FullPostTurn) {
    check_star_inhabitation_invariants(em, violations, live_ships);
  }
  check_commod_invariants(em, violations);
  return violations;
}

void verify_universe_invariants(EntityManager& em, InvariantMode mode,
                                std::source_location loc) {
  const auto violations = find_universe_invariant_violations(em, mode);
  if (violations.empty()) return;

  std::println(std::cerr, "\n❌ [UNIVERSE INVARIANT VIOLATIONS] {}:{} ({})",
               loc.file_name(), loc.line(), loc.function_name());
  for (const auto& msg : violations) {
    std::println(std::cerr, "  - {}", msg);
  }
  std::abort();
}

void verify_universe_invariants(EntityManager& em, std::source_location loc) {
  verify_universe_invariants(em, InvariantMode::Standard, loc);
}

}  // namespace test
