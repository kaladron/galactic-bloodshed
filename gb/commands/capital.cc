// SPDX-License-Identifier: Apache-2.0

/// \file capital.cc
/// \brief Designate a capital.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool capital(CommandArgs args, GameObj& g) {
  constexpr ap_t CAPITAL_AP_COST = 50;

  const auto target_arg = args.next();
  std::optional<shipnum_t> shipno;
  if (!target_arg) {
    shipno = g.race().gov_ship();
  } else {
    shipno = string_to_shipnum(*target_arg);
    if (!shipno) {
      g.out << "Specify a valid ship number.\n";
      return false;
    }
  }

  if (!shipno) {
    g.out << "Change the capital to be what ship?\n";
    return false;
  }

  const auto ship_opt = g.entity_manager.find_ship(*shipno);
  if (!ship_opt) {
    g.out << "Change the capital to be what ship?\n";
    return false;
  }
  const Ship& s = *ship_opt;
  if (target_arg) {
    if (!g.check_commandable(s)) {
      g.out << "You can't do that!\n";
      return false;
    }
    const auto host_id = s.carrier_id();
    const Ship* carrier =
        host_id ? g.entity_manager.peek_ship(*host_id) : nullptr;
    if (!s.is_valid_capital_site(carrier)) {
      g.out << "Try landing this ship first!\n";
      return false;
    }
    const auto snum_opt = carrier ? carrier->orbited_star() : s.orbited_star();
    if (!snum_opt) {
      throw std::logic_error("Valid capital site must have an enclosing star");
    }
    const starnum_t snum = *snum_opt;

    if (s.type() != ShipType::OTYPE_GOV) {
      g.out << std::format("That ship is not a {}.\n",
                           ship_template(ShipType::OTYPE_GOV).name);
      return false;
    }

    if (!g.deduct_ap(snum, CAPITAL_AP_COST)) {
      g.out << std::format("You don't have {} action points there.\n",
                           CAPITAL_AP_COST);
      return false;
    }

    g.entity_manager.mutate_race(
        g.player(), [&](Race& race) { race.set_gov_ship(shipno); });
  }

  const double efficiency =
      s.crew_ratio() * s.damage().complement().as_double();
  g.present(GB::presentation::make_output_message(std::format(
      "Efficiency of governmental center: {:.0f}%.\n", efficiency)));
  return true;
}

const CommandDescriptor capital_cmd{
    .name = "capital",
    .roles = {.leader_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::dynamic(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "capital [<ship>]",
    .description = "Query or designate your governmental center (capital ship)",
    .handler = &capital,
};

}  // namespace GB::commands
