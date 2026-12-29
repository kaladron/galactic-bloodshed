// SPDX-License-Identifier: Apache-2.0

/// \file load.cc
/// \brief Functions for loading and unloading commodities to/from ships.

module;

import gb.entities;
import gb.mechanics;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace {

void dispatch_transporter(const Race& race, GameObj& g, TransporterShip& s) {
  const auto res = execute_transporter_transfer(
      g.entity_manager, s, g.planet_id(), race.mass(), race.metamorph());
  if (!res) {
    g.out << GB::presentation::format_transporter_error(res.error());
    return;
  }
  g.present(*res);
  if (auto tele = GB::presentation::render_transporter_telegram(*res)) {
    warn_player(g.session_registry, g.entity_manager, res->receiver.player,
                res->receiver.governor, *tele);
  }
}

void dispatch_ship_to_ship_transfer(Ship& s, ShipCargoType cargo,
                                    std::int64_t amt, const Race& race,
                                    GameObj& g) {
  const auto result = execute_ship_to_ship_cargo_transfer(
      g.entity_manager, s, cargo, amt, race.mass(), race.metamorph());
  if (auto tele =
          GB::presentation::render_ship_cargo_transfer_telegram(result)) {
    warn_player(g.session_registry, g.entity_manager, result.target.player,
                result.target.governor, *tele);
  }
  g.present(result);
}

bool dispatch_planet_transfer(Ship& s, PlanetId planet, ShipCargoType cargo,
                              std::int64_t amt, const Race& race, GameObj& g) {
  const auto result = execute_planet_cargo_transfer(
      g.entity_manager, s, g.player(), g.governor(), planet, cargo, amt,
      race.mass());
  g.present(result);

  if (result.assault.has_value()) {
    const auto& assault = *result.assault;
    if (!assault.requires_unload) {
      if (auto absorb_tele =
              GB::presentation::render_alien_assault_absorption_telegram(
                  assault)) {
        warn_player(g.session_registry, g.entity_manager,
                    assault.defender.player, assault.defender.governor,
                    *absorb_tele);
      }
      warn_player(
          g.session_registry, g.entity_manager, assault.defender.player,
          assault.defender.governor,
          GB::presentation::render_alien_assault_defender_telegram(assault));
      const auto news = GB::presentation::render_alien_assault_news(assault);
      post(g.entity_manager, news, NewsType::COMBAT);
      notify_star(g.session_registry, g.entity_manager, assault.attacker.player,
                  assault.attacker.governor, g.snum(), news);
    }
    return true;
  }
  return false;
}

}  // namespace

namespace GB::commands {

bool dispatch_cargo_transfer(Ship& s, char commod, std::int64_t amt,
                             bool default_to_lower_limit, GameObj& g,
                             bool& should_return_early) {
  const player_t Playernum = g.player();

  const std::optional<PlanetId> scope_planet =
      (g.level() == ScopeLevel::LEVEL_PLAN) ? g.planet_id() : std::nullopt;
  const auto dock_ctx =
      validate_ship_docking(g.entity_manager, s, Playernum, scope_planet);
  if (!dock_ctx) {
    g.out << GB::presentation::format_ship_docking_error(dock_ctx.error());
    return false;
  }
  g.present(*dock_ctx);

  if ((amt < 0 || (amt == 0 && default_to_lower_limit)) &&
      s.type() == ShipType::OTYPE_VN) {
    g.out << "You can't unload VNs.\n";
    return false;
  }

  const auto cargo_opt = char_to_ship_cargo(commod);
  if (!cargo_opt) {
    g.out << "No such commodity valid.\n";
    return false;
  }
  const ShipCargoType cargo = *cargo_opt;

  const auto* ship_target = std::get_if<ShipDockingTarget>(&dock_ctx->target);
  CargoTransferLimits lim{};
  if (ship_target != nullptr) {
    g.entity_manager.with_ship(ship_target->host_id, [&](const Ship& s2) {
      lim = compute_ship_transfer_limits(
          s, s2, cargo, ship_target->foreign_owner.has_value());
    });
  } else {
    const PlanetId planet{g.snum(), g.pnum()};
    if (amt > 0 || (amt == 0 && !default_to_lower_limit)) {
      const auto& planet_ref = *g.entity_manager.peek_planet(planet);
      require_not_foreign_enslaved(g, planet_ref);
    }
    lim = compute_planet_transfer_limits(g.entity_manager, s, Playernum, cargo,
                                         planet);
  }

  if (amt < lim.lolim || amt > lim.uplim) {
    g.out << std::format("you can only transfer between {} and {}.\n",
                         lim.lolim, lim.uplim);
    return false;
  }

  if (amt == 0) {
    amt = default_to_lower_limit ? lim.lolim : lim.uplim;
  }

  if (const auto* landed_target =
          std::get_if<LandedDockingTarget>(&dock_ctx->target);
      landed_target != nullptr && amt < 0 &&
      (cargo == ShipCargoType::Crew || cargo == ShipCargoType::Troops)) {
    const auto& sect = g.entity_manager.peek_sectormap(g.snum(), g.pnum())
                           ->get(landed_target->land_coords);
    if (sect.get_owner() != 0 && sect.get_owner() != Playernum &&
        !g.deduct_ap(g.snum(), 1)) {
      g.out << "You don't have 1 action points there.\n";
      return false;
    }
  }

  const auto& race = g.race();
  if (ship_target != nullptr) {
    dispatch_ship_to_ship_transfer(s, cargo, amt, race, g);
  } else if (dispatch_planet_transfer(s, PlanetId{g.snum(), g.pnum()}, cargo,
                                      amt, race, g)) {
    should_return_early = true;
    return true;
  }

  if (auto* trans = s.as<TransporterShip>()) {
    if (trans->on()) {
      dispatch_transporter(race, g, *trans);
    }
  }
  return true;
}

bool load(CommandArgs args, GameObj& g) {
  const std::string_view ship_selector = args.word("ship");
  const std::string_view commod_arg = args.word("commodity");

  std::int64_t requested_amt = 0;
  if (!args.exhausted()) {
    requested_amt = args.integer<std::int64_t>("amount");
  }

  const char commod = commod_arg.front();
  bool success = false;
  for (auto ship_handle : ScopedCommandableShips(g, ship_selector)) {
    bool should_return_early = false;
    if (dispatch_cargo_transfer(*ship_handle, commod, requested_amt, false, g,
                                should_return_early)) {
      success = true;
      if (should_return_early) {
        return true;
      }
    }
  }
  return success;
}

const CommandDescriptor load_cmd{
    .name = "load",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::dynamic(),
    .min_args = 3,
    .max_args = 4,
    .syntax = "load <ship> <commodity> [<amount>]",
    .description = "Load commodities onto a ship",
    .handler = &load,
};

}  // namespace GB::commands
