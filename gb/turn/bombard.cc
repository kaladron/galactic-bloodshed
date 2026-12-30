// SPDX-License-Identifier: Apache-2.0

/// \file bombard.cc
/// \brief Simulates autonomous berserker planetary bombardment.

module;

import gb.presentation.combat;
import std;

module gb.turn;

namespace {

bool has_any_active_pdn(EntityManager& entity_manager, PlanetId planet_id) {
  return std::ranges::any_of(
      ShipList::readonly_on_planet(entity_manager, planet_id),
      [](const Ship& s) noexcept {
        return s.type() == ShipType::OTYPE_PLANDEF && s.alive() && s.active() &&
               s.on() && std::holds_alternative<Landed>(s.location());
      });
}

}  // namespace

bool check_orbital_pdn_defense(EntityManager& entity_manager,
                               const Planet& planet, player_t attacker) {
  return has_planet_defense(entity_manager, planet.id(), attacker);
}

std::optional<Coordinates>
find_bombardment_target(EntityManager& entity_manager, const Ship& ship,
                        PlanetId planet_id, const Race* attacker_race) {
  return entity_manager.with_sectormap(
      planet_id, [&](const SectorMap& smap) -> std::optional<Coordinates> {
        const auto* bers = ship.as<BerserkerShip>();
        const std::optional<player_t> programmed_target =
            bers ? bers->target() : std::nullopt;

        const auto owner = ship.owner();
        const auto candidates = smap.shuffle_if([&](const Sector& s) noexcept {
          return owner ? s.is_bombardable_by(*owner)
                       : (s.is_owned() && !s.is_wasted());
        });

        // 1. Look for a programmed Berserker target first
        if (programmed_target.has_value()) {
          for (const Sector& sect : candidates) {
            if (sect.get_owner() == *programmed_target) {
              return sect.coords();
            }
          }
        }

        // 2. Look for an active enemy colony at war with the attacker
        if (attacker_race != nullptr) {
          for (const Sector& sect : candidates) {
            if (attacker_race->is_at_war_with(sect.get_owner())) {
              return sect.coords();
            }
          }
        }

        // 3. If no enemy colonies exist, fall back to any foreign colony
        if (!candidates.empty()) {
          return candidates.front().coords();
        }
        return std::nullopt;
      });
}

void dispatch_bombardment_alerts(EntityManager& entity_manager,
                                 const Ship& ship, const Star& star,
                                 PlanetId planet_id, Coordinates target,
                                 player_t old_owner, int sectors_destroyed,
                                 const BombardResult& result) {
  const GB::presentation::BerserkerBombardNotice notice{
      .ship_number = ship.number(),
      .ship_letter = ship.type_letter(),
      .ship_name = ship.name(),
      .attacker = ship.owner(),
      .star_name = star.get_name(),
      .planet_name = star.get_planet_name(planet_id.planet()),
      .target = target,
      .old_owner = old_owner,
      .sectors_destroyed = sectors_destroyed,
  };

  /* tell the bombarding player about it.. */
  if (const auto cmd = ship.commander()) {
    push_telegram(entity_manager, cmd->player, cmd->governor,
                  GB::presentation::render_berserker_bombard_owner_report(
                      notice, result));
  }

  /* notify other player. */
  const std::string telegram_alert =
      GB::presentation::render_berserker_bombard_victim_alert(notice);
  for (player_t i : result.nuked_players) {
    if (!ship.is_owned_by(i)) {
      push_telegram(entity_manager, i, star.governor(i), telegram_alert);
    }
  }

  post(entity_manager, GB::presentation::render_berserker_bombard_news(notice),
       NewsType::COMBAT);
}

/**
 * Performs a bombardment action by a berserker ship on a planet.
 *
 * This function checks if there are any Point Defense Networks (PDNs) present
 * on the planet. If PDNs are present, the bombardment is cancelled and a
 * warning message is sent to the ship's owner. Otherwise, the function searches
 * for a sector to bombard. It looks for sectors owned by other races that are
 * at war with the ship's race or are the target of the berserker ship. If no
 * suitable sector is found, a notification is sent to the ship's owner
 * indicating that there are no sectors worth bombing.
 *
 * If a suitable sector is found, the function calculates the strength of the
 * bombardment based on the ship's guns and damage. It then proceeds to destroy
 * sectors on the planet using the shoot_ship_to_planet function. The number of
 * destroyed sectors is returned. The ship's owner is notified of the
 * bombardment results, and an alert is sent to the other players. If the ship
 * has no weapons, a notification is sent to the ship's owner indicating the
 * lack of weapons.
 *
 * \param entity_manager Entity manager for spatial queries, updates, and
 * messaging.
 * \param ship The berserker ship performing the bombardment.
 * \param planet The planet being bombarded.
 * \param r The race to which the ship belongs, or nullptr for unowned
 * autonomous ships.
 * \return The number of sectors destroyed during the bombardment.
 */
int berserker_bombard(EntityManager& entity_manager, Ship& ship, Planet& planet,
                      const Race* r) {
  const auto planet_id =
      unberthed_frame(ship.location()).and_then(enclosing_planet);
  if (!ship.alive() || !ship.on() || !planet_id) {
    return 0;
  }

  // Get star for telegrams - lookup once for efficiency
  const auto& star = *entity_manager.peek_star(planet_id->star());

  /* check to see if PDNs are present */
  const auto owner = ship.owner();
  const bool blocked_by_pdn =
      owner ? check_orbital_pdn_defense(entity_manager, planet, *owner)
            : has_any_active_pdn(entity_manager, planet.id());
  if (blocked_by_pdn) {
    if (const auto cmd = ship.commander()) {
      push_telegram(entity_manager, cmd->player, cmd->governor,
                    GB::presentation::render_berserker_pdn_cancelled(
                        prin_ship_orbits(entity_manager, ship)));
    }
    return 0;
  }

  /* look for someone to bombard-check for war */
  const auto target =
      find_bombardment_target(entity_manager, ship, *planet_id, r);
  if (!target.has_value()) {
    /* there were no sectors worth bombing. */
    if (!ship.notified()) {
      ship.set_notified(true);
      if (const auto cmd = ship.commander()) {
        push_telegram(
            entity_manager, cmd->player, cmd->governor,
            GB::presentation::render_berserker_saturation_report(
                {.ship_number = ship.number(),
                 .ship_letter = ship.type_letter(),
                 .ship_name = ship.name(),
                 .star_name = star.get_name(),
                 .planet_name = star.get_planet_name(planet_id->planet())}));
      }
    }
    return 0;
  }

  const weapon_power_t str = ship.bombardment_strength();
  if (str == 0) {
    /* no weapons! */
    if (!ship.notified()) {
      ship.set_notified(true);
      if (const auto cmd = ship.commander()) {
        push_telegram(entity_manager, cmd->player, cmd->governor,
                      GB::presentation::render_berserker_no_weapons(
                          {.ship_number = ship.number(),
                           .ship_letter = ship.type_letter(),
                           .ship_name = ship.name()}));
      }
    }
    return 0;
  }

  // Enemy planet retaliates along with defending forces

  // save owner of destroyed sector
  const player_t oldown =
      entity_manager.with_sectormap(*planet_id, [&](const SectorMap& smap) {
        return smap.get(*target).get_owner();
      });

  const auto opt_result =
      entity_manager.mutate_sectormap(*planet_id, [&](SectorMap& smap) {
        return shoot_ship_to_planet(entity_manager, ship, planet, str, *target,
                                    smap, false, guntype_t::NONE);
      });
  if (!opt_result) return 0;
  ship.consume_destruct(str);
  const auto& result = *opt_result;
  /* (0=dont get smap) */
  const auto numdest = result.sectors_destroyed;

  dispatch_bombardment_alerts(entity_manager, ship, star, *planet_id, *target,
                              oldown, numdest, result);

  return numdest;
}
