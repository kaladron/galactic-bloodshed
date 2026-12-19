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
  CommandArgs args(argv);
  const std::optional<Percentage> new_tax =
      args.exhausted() ? std::nullopt
                       : std::optional<Percentage>{args.percentage("rate")};

  if (!g.race->has_government_center()) {
    g.out << "You have no government center active.\n";
    return false;
  }

  if (!new_tax) {
    g.present(GB::presentation::TaxStatusViewModel{
        .planet = GB::presentation::project_planet_view(
            g.entity_manager, g.scope_context(), g.snum(), g.pnum())});
    return true;
  }

  const player_t Playernum = g.player();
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