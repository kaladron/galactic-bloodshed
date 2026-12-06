// SPDX-License-Identifier: Apache-2.0

/// \file enrollment_service.cc
/// \brief Domain service implementation for player empire enrollment.

module;

import dallib;
import gb.entities;
import gb.services;
import gb.repositories;
import std;

module gb.creator;

namespace {

SectorType
resolve_preferred_sector(const GB::creator::RaceEnrollmentSpec& spec) {
  const auto [default_pref, default_compat] =
      GB::creator::default_sector_compatibilities_for_planet(
          spec.home_planet_type);
  const SectorCompatibilities& likes =
      (spec.sector_compatibilities == SectorCompatibilities{})
          ? default_compat
          : spec.sector_compatibilities;

  if (spec.preferred_sector.has_value()) {
    return *spec.preferred_sector;
  }

  for (SectorType st : settleable_sector_types) {
    if (st == SectorType::SEC_PLATED) continue;
    if (Planet::is_common_sector(spec.home_planet_type, st) &&
        likes[st] == 1.0) {
      return st;
    }
  }
  for (SectorType st : settleable_sector_types) {
    if (st == SectorType::SEC_PLATED) continue;
    if (likes[st] == 1.0) {
      return st;
    }
  }
  return default_pref;
}

}  // namespace

namespace GB::creator {

EnrollmentService::EnrollmentService(EntityManager& em) : entity_manager_(em) {}

void EnrollmentService::seed_deity(std::string_view password,
                                   std::string_view gov_password) {
  if (!Race::is_valid_password(password)) {
    throw std::invalid_argument("seed_deity: deity race password must be "
                                "non-empty and contain no spaces");
  }
  if (!Race::is_valid_password(gov_password)) {
    throw std::invalid_argument("seed_deity: deity governor password must be "
                                "non-empty and contain no spaces");
  }

  auto [default_pref, default_compat] =
      default_sector_compatibilities_for_planet(PlanetType::EARTH);

  Race deity{};
  deity.set_player_id(1);
  deity.set_role(RaceRole::God);
  deity.set_name("Deity");
  deity.set_password(password);
  deity.set_turn(0);
  deity.init_deity_leader(std::string(gov_password));
  deity.set_mass(1.0);
  deity.set_birthrate(0.5);
  deity.set_fighters(1);
  deity.set_iq(200);
  deity.set_number_sexes(1);
  deity.set_metabolism(1.0);
  deity.set_likes(default_compat);
  deity.set_likesbest(default_pref);
  deity.clear_gov_ship();

  entity_manager_.create_race(deity);
}

std::optional<std::pair<starnum_t, planetnum_t>>
EnrollmentService::find_suitable_planet(PlanetType ppref,
                                        std::span<const starnum_t> star_order) {
  auto check_star = [&](starnum_t star, const Star& star_data)
      -> std::optional<std::pair<starnum_t, planetnum_t>> {
    /* skip over inhabited stars - or stars with just one planet! */
    if (star_data.is_inhabited() || star_data.numplanets() < 2) {
      return std::nullopt;
    }

    for (const Planet& planet :
         PlanetList::readonly(entity_manager_, star, star_data)) {
      if (planet.type() == ppref) {
        bool vacant = true;
        for (const auto& [_, info] : planet.colonies()) {
          if (info.has_sectors()) {
            vacant = false;
            break;
          }
        }
        if (vacant) {
          return std::make_pair(star, planet.planet_order());
        }
      }
    }
    return std::nullopt;
  };

  if (star_order.empty()) {
    for (const Star& star_data : StarList::shuffle(entity_manager_)) {
      auto res = check_star(star_data.star_id(), star_data);
      if (res) return res;
    }
    return std::nullopt;
  }

  for (auto star : star_order) {
    const auto* star_ptr = entity_manager_.peek_star(star);
    auto res = check_star(star, *star_ptr);
    if (res) return res;
  }
  return std::nullopt;
}

Race EnrollmentService::build_race(player_t playernum,
                                   const RaceEnrollmentSpec& spec,
                                   starnum_t home_star,
                                   planetnum_t home_planet) {
  auto [default_pref, default_compat] =
      default_sector_compatibilities_for_planet(spec.home_planet_type);
  const SectorType pref = resolve_preferred_sector(spec);

  Race race{};
  race.set_player_id(playernum);
  race.set_role(spec.is_guest ? RaceRole::Guest : RaceRole::Mortal);
  race.set_name(spec.name);
  race.set_password(spec.password);
  race.set_info(spec.address);

  // Self-translation always returns 100%; foreign translation entries are
  // populated sparsely upon contact or language discovery.
  race.set_turn(0);
  race.init_leader(home_star, home_planet, spec.governor_password);

  // Racial characteristics
  race.set_mass(spec.mass);
  race.set_birthrate(spec.birthrate);
  race.set_fighters(spec.fighters);
  const iq_t configured_iq = std::max(spec.iq, spec.iq_limit);
  if (spec.collective_iq) {
    race.set_iq(0);
    race.set_iq_limit(configured_iq);
  } else {
    race.set_iq(configured_iq);
    race.set_iq_limit(0);
  }
  race.set_metamorph(spec.metamorph);
  race.set_absorb(spec.absorb);
  race.set_collective_iq(spec.collective_iq);
  race.set_pods(spec.pods);
  race.set_adventurism(spec.adventurism);
  race.set_number_sexes(spec.number_sexes);
  race.set_metabolism(spec.metabolism);
  race.set_fertilize(spec.fertilize);

  // Sector preferences
  race.set_likes((spec.sector_compatibilities == SectorCompatibilities{})
                     ? default_compat
                     : spec.sector_compatibilities);
  race.set_likesbest(pref);

  race.set_discoveries({});
  race.set_tech(0.0);
  race.set_morale(0);
  race.clear_diplomacy();
  race.clear_gov_ship();
  return race;
}

EnrollmentResult
EnrollmentService::enroll_player(const RaceEnrollmentSpec& spec) {
  // 1. Assign next player ID
  player_t playernum{entity_manager_.max_race_player().value + 1};

  // 2. Validate racial specification and point budget
  RacegenEngine engine;
  auto errors = engine.validate(spec, /*is_player=*/!spec.is_guest,
                                /*rigorous=*/true);
  if (!errors.empty()) {
    std::string msg = "Cannot enroll: validation errors:";
    for (const auto& err : errors) {
      msg += "\n  - " + err;
    }
    return EnrollmentResult{
        .success = false,
        .message = std::move(msg),
    };
  }

  // 3. Find candidate planet
  starnum_t star{0};
  planetnum_t pnum{0};
  if (spec.target_planet.has_value()) {
    star = spec.target_planet->first;
    pnum = spec.target_planet->second;
  } else {
    auto found_loc =
        find_suitable_planet(spec.home_planet_type, spec.candidate_stars);
    if (!found_loc) {
      return EnrollmentResult{
          .success = false,
          .message = std::format(
              "Didn't find any free {}; choose another home planet type.",
              spec.home_planet_type),
      };
    }
    star = found_loc->first;
    pnum = found_loc->second;
  }

  // 4. Determine preferred sector and capital coordinates
  const SectorType pref = resolve_preferred_sector(spec);
  Coordinates capital_coords{0, 0};
  if (spec.capital_coords.has_value()) {
    capital_coords = *spec.capital_coords;
  } else {
    entity_manager_.with_sectormap(star, pnum, [&](const SectorMap& smap) {
      for (const Sector& sector : smap.shuffle()) {
        if (sector.is_colonizable_by(pref)) {
          capital_coords = sector.coords();
          return;
        }
      }
      for (const Sector& sector : smap.shuffle()) {
        if (sector.get_condition() == pref) {
          capital_coords = sector.coords();
          return;
        }
      }
      for (const Sector& sector : smap.shuffle()) {
        if (sector.get_condition() != SectorType::SEC_WASTED) {
          capital_coords = sector.coords();
          return;
        }
      }
      capital_coords = Coordinates{0, 0};
    });
  }

  // 5. Build and persist race first (with Gov_ship = std::nullopt) so parent
  // tbl_race(id) exists before child ship and sector foreign keys are inserted.
  Race race = build_race(playernum, spec, star, pnum);
  entity_manager_.with_planet(star, pnum, [&](const Planet& p) {
    race.set_temp(p.rtemp());
    for (AtmosphereConditions c : all_atmosphere_conditions) {
      race.set_condition(c, p.conditions(c));
    }
  });
  entity_manager_.create_race(race);

  // 6. Commission and land starting capital Government Center via shared Ship
  // construction lifecycle, overriding initial damage to 0 and tech to 100.
  shipnum_t shipno{0};
  {
    auto ship_handle =
        entity_manager_.create_ship(ShipType::OTYPE_GOV, playernum);
    Ship& ss = *ship_handle;
    ss.initialize_constructed_state(race, Race::leader_id, 0.0,
                                    ss.max_crew_capacity());
    ss.admin_override_damage(0);
    ss.set_tech(100.0);
    ss.set_shipclass("Standard");
    entity_manager_.with_star(star, [&](const Star& s) {
      entity_manager_.with_planet(star, pnum, [&](const Planet& p) {
        ss.set_coordinates(p.absolute_coordinates(s));
      });
    });
    ss.land_on_planet(star, pnum, capital_coords);
    ss.power_on();

    shipno = ss.number();
  }

  race.set_gov_ship(shipno);
  entity_manager_.mutate_race(playernum,
                              [&](Race& r) { r.set_gov_ship(shipno); });

  // 8. Mutate Sector and Planet
  entity_manager_.mutate_sectormap(star, pnum, [&](SectorMap& smap) {
    entity_manager_.mutate_planet(star, pnum, [&](Planet& planet) {
      auto& sect = smap.get(capital_coords);
      if (!spec.capital_coords.has_value()) {
        sect.set_condition(race.likesbest());
      }
      sect.colonize(playernum, race.number_sexes());
      sect.set_fert(100);
      sect.set_efficiency_bounded(10);
      sect.set_troops(0);

      planet.sync_demographics(smap);
      planet.set_explored(false);
      planet.mark_explored_by(playernum);
      planet.set_maxpopn(maxsupport(race, sect, 100.0, 0) *
                         planet.num_sectors() / 2);
    });
  });

  // 9. Mutate star
  entity_manager_.mutate_star(star, [&](Star& s) {
    s.mark_explored_by(playernum);
    s.mark_inhabited_by(playernum);
    s.set_AP(playernum, 5);
  });

  return EnrollmentResult{
      .success = true,
      .player_num = playernum,
      .star = star,
      .pnum = pnum,
      .capital_coords = capital_coords,
      .gov_ship = shipno,
      .message = "Success",
  };
}

}  // namespace GB::creator
