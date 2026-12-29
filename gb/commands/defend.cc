// SPDX-License-Identifier: Apache-2.0

/// \file defend.cc
/// \brief Planet vs ship planetary defense command.

module;

import gb.entities;
import gb.mechanics;
import gb.presentation.combat;
import gb.services;
import std;

module commands;

namespace {

void notify_defend_result(GameObj& g, const DefendPlanetResult& res) {
  const std::string p_short =
      GB::presentation::render_ship_shot_short(res.planet_shot);
  const std::string p_long =
      GB::presentation::render_ship_shot_long(res.planet_shot);
  if (!res.planet_shot.target_alive) {
    post(g.entity_manager, p_short, NewsType::COMBAT);
  }
  notify_star(g.session_registry, g.entity_manager, g.player(), g.governor(),
              res.star_id, p_short);
  if (res.target) {
    warn_player(g.session_registry, g.entity_manager, res.target->player,
                res.target->governor, p_long);
  }

  for (const auto& ret : res.ship_retaliation) {
    if (ret.overload) {
      GB::commands::notify_reactor_overload(g.entity_manager, *ret.overload);
    }
    if (ret.bombard) {
      const std::string short_msg =
          GB::presentation::render_bombard_short(*ret.bombard);
      const std::string long_msg =
          GB::presentation::render_bombard_long(*ret.bombard);
      post(g.entity_manager, short_msg, NewsType::COMBAT);
      notify_star(g.session_registry, g.entity_manager, g.player(),
                  g.governor(), res.star_id, short_msg);
      if (ret.ship_commander) {
        warn_player(g.session_registry, g.entity_manager,
                    ret.ship_commander->player, ret.ship_commander->governor,
                    long_msg);
      }
    }
  }
}

}  // namespace

namespace GB::commands {
/*! Planet vs ship */
bool defend(CommandArgs args, GameObj& g) {
  const auto toshiptmp = string_to_shipnum(args.word("ship"));
  if (!toshiptmp) {
    g.out << "Bad ship number.\n";
    return false;
  }

  const std::string_view sector_arg = args.word("sector");
  std::optional<weapon_power_t> requested_strength;
  if (!args.exhausted()) {
    requested_strength = args.positive<weapon_power_t>("strength");
  }

  auto res = defend_planet_against_ship(
      g.entity_manager, PlanetId{g.snum(), g.pnum()}, g.player(), *toshiptmp,
      sector_arg, requested_strength);
  if (!res) {
    g.out << GB::presentation::format_defend_error(res.error());
    return false;
  }

  notify_defend_result(g, *res);
  g.present(*res);
  return true;
}

const CommandDescriptor defend_cmd{
    .name = "defend",
    .roles =
        {
            .star_control = true,
        },
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::fixed_star(1),
    .min_args = 3,
    .max_args = 4,
    .syntax = "defend <ship> <sector> [<strength>]",
    .description =
        "Defend planet against orbiting ships using planetary defense guns",
    .handler = &defend,
};

}  // namespace GB::commands
