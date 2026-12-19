// SPDX-License-Identifier: Apache-2.0

/// \file move_popn.cc
/// \brief Move civilian population across planetary sectors.

module;

import gb.entities;
import gb.presentation.combat;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool dispatch_planet_sector_movement(const command_t& argv, GameObj& g,
                                     PopulationType what) {
  CommandArgs args{argv};
  const std::string_view origin = args.word("from_sector");
  const std::string_view path = args.word("path");
  std::optional<population_t> requested_count;
  if (!args.exhausted()) {
    requested_count = args.integer<population_t>("amount");
  }

  const auto res = execute_planet_sector_movement(
      g.entity_manager, g.snum(), g.pnum(), g.player(), g.god(), origin, path,
      requested_count, what);
  if (!res) {
    g.out << GB::presentation::format_move_popn_error(res.error());
    return false;
  }

  for (const auto& step : res->steps) {
    for (const auto& round : step.mech_defense.rounds) {
      const auto attack_long =
          GB::presentation::render_mech_attack_people_long(round.mech_attack);
      push_telegram(g.entity_manager, g.player(), g.governor(), attack_long);
      push_telegram(g.entity_manager, round.defender_player,
                    round.defender_governor, attack_long);
      if (round.people_counterattack) {
        const auto counter_long =
            GB::presentation::render_people_attack_mech_long(
                *round.people_counterattack);
        push_telegram(g.entity_manager, g.player(), g.governor(), counter_long);
        push_telegram(g.entity_manager, round.defender_player,
                      round.defender_governor, counter_long);
      }
    }
    if (const auto& assault_opt = step.assault; assault_opt.has_value()) {
      const auto& assault = *assault_opt;
      if (auto absorb_warn =
              GB::presentation::render_sector_ground_assault_absorb_warning(
                  assault)) {
        warn_player(g.session_registry, g.entity_manager,
                    assault.defender_player, assault.defender_governor,
                    *absorb_warn);
      }
      warn_player(
          g.session_registry, g.entity_manager, assault.defender_player,
          assault.defender_governor,
          GB::presentation::render_sector_ground_assault_telegram(assault));
    }
  }

  if (res->any_moved) {
    g.present(*res);
  } else {
    g.out << GB::presentation::render_move_popn_result(*res);
  }
  return res->any_moved;
}

bool move_popn(const command_t& argv, GameObj& g) {
  return dispatch_planet_sector_movement(argv, g, PopulationType::CIV);
}

const CommandDescriptor move_cmd{
    .name = "move",
    .roles =
        {
            .star_control = true,
        },
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::dynamic(),
    .min_args = 3,
    .max_args = 4,
    .syntax = "move <from_sector> <path> [<amount>]",
    .description = "Move civilian population across planetary sectors",
    .handler = &move_popn,
};

}  // namespace GB::commands
