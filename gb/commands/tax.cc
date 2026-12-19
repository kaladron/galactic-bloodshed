// SPDX-License-Identifier: Apache-2.0

/// \file tax.cc
/// \brief Query or set planetary tax rate.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool tax(const command_t& argv, GameObj& g) {
  player_t Playernum = g.player();

  if (!g.race->has_government_center()) {
    g.out << "You have no government center active.\n";
    return false;
  }

  ArgCursor args(argv);
  const auto rate_arg = args.next();
  if (!rate_arg) {
    g.present(GB::presentation::TaxStatusViewModel{
        .planet = GB::presentation::project_planet_view(
            g.entity_manager, g.scope_context(), g.snum(), g.pnum())});
    return true;
  }

  const auto new_tax = parse_percentage(*rate_arg);
  if (!new_tax) {
    g.out << "Illegal value.\n";
    return false;
  }

  g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& planet) {
    planet.ensure_colony(Playernum).set_newtax(*new_tax);
  });
  g.present(GB::presentation::make_output_message("Set.\n"));
  return true;
}

const CommandDescriptor tax_cmd{
    .name = "tax",
    .roles = {.no_guests = true, .star_control = true},
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "tax [<rate>]",
    .description = "Query or set planetary tax rate",
    .handler = &tax,
};

}  // namespace GB::commands