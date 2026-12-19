// SPDX-License-Identifier: Apache-2.0

/// \file give.cc
/// \brief Transfer ship ownership to a mutual ally.

module;

import gb.entities;
import gb.presentation;
import gb.presentation.navigation;
import gb.services;
import std;

module commands;

namespace GB::commands {
bool give(const command_t& argv, GameObj& g) {
  CommandArgs args(argv);
  const player_t who = require_active_player(g, args.word("race"));
  const std::string_view ship_arg = args.word("ship");
  const player_t Playernum = g.player();

  try {
    bool ok = false;
    g.entity_manager.with_race(who, [&](const Race& alien) {
      const auto& race = *g.race;
      if (alien.guest() && !race.god()) {
        g.out << "You can't give this player anything.\n";
        return;
      }
      /* check to see if both players are mutually allied */
      if (!race.god() &&
          !(race.is_allied_with(who) && alien.is_allied_with(Playernum))) {
        g.out << "You two are not mutually allied.\n";
        return;
      }
      auto shipno = string_to_shipnum(ship_arg);
      if (!shipno) {
        g.out << "Illegal ship number.\n";
        return;
      }

      try {
        g.entity_manager.mutate_ship(*shipno, [&](Ship& ship) {
          if (ship.owner() != Playernum) {
            g.out << std::format("You don't own ship #{}.\n", *shipno);
            return;
          }
          if (ship.type() == ShipType::STYPE_POD) {
            g.out << "You cannot change the ownership of spore pods.\n";
            return;
          }

          if ((ship.popn() + ship.troops()) && !race.god()) {
            g.out << "You can't give this ship away while it has crew/mil on "
                     "board.\n";
            return;
          }
          if (!ShipList::readonly_in_carrier(g.entity_manager, ship.number())
                   .empty() &&
              !race.god()) {
            g.out << "You can't give away this ship, it has other ships "
                     "loaded on it.\n";
            return;
          }

          if (ship.whatorbits() == ScopeLevel::LEVEL_SHIP) {
            g.out << "Something wrong with this ship's scope.\n";
            return;
          }
          const auto orbit = g.entity_manager.effective_ship_orbit(ship);
          if (const auto ap_ok = g.try_deduct_ap(orbit.enclosing_star(), 5);
              !ap_ok) {
            g.out << GB::presentation::format_ap_shortfall(ap_ok.error());
            return;
          }

          /* give to the leader */
          g.entity_manager.transfer_ship_ownership(ship, who, Race::leader_id);
          g.present(capture_stuff(g.entity_manager, ship));

          /* set inhabited/explored bits when recipient gains exploration sight
           */
          if (ship.is_exploration_capable() &&
              (ship.whatorbits() == ScopeLevel::LEVEL_STAR ||
               ship.whatorbits() == ScopeLevel::LEVEL_PLAN)) {
            g.entity_manager.mutate_star(ship.storbits(), [&](Star& star) {
              if (ship.whatorbits() == ScopeLevel::LEVEL_PLAN) {
                g.entity_manager.mutate_planet(
                    ship.storbits(), ship.pnumorbits(), [&](Planet& planet) {
                      record_player_presence(star, &planet, who);
                    });
              } else {
                record_player_presence(star, nullptr, who);
              }
            });
          }

          const auto result = presentation::make_give_result(
              ship, who, alien.name(),
              prin_ship_orbits(g.entity_manager, ship));
          g.present(result);
          warn_player(
              g.session_registry, g.entity_manager, who, Race::leader_id,
              presentation::render_give_recipient_telegram(
                  race.name(), Playernum, result.ship_desc, result.orbit_path));

          if (!race.god()) {
            post(g.entity_manager,
                 presentation::render_give_news(race.name(), Playernum,
                                                alien.name(), who),
                 NewsType::TRANSFER);
          }
          ok = true;
        });
      } catch (const EntityNotFoundError&) {
        g.out << "No such ship.\n";
      }
    });
    return ok;
  } catch (const EntityNotFoundError&) {
    g.out << "Race not found.\n";
    return false;
  }
}

const CommandDescriptor give_cmd{
    .name = "give",
    .roles = {.no_guests = true, .leader_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::dynamic(),
    .min_args = 3,
    .max_args = 3,
    .syntax = "give <race> <#ship>",
    .description = "Transfer ownership of an uncrewed ship to a mutual ally",
    .handler = &give,
};

}  // namespace GB::commands
