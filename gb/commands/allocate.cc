// SPDX-License-Identifier: Apache-2.0

/// \file allocate.cc
/// \brief Allocate action points command implementation.

module commands;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

namespace GB::commands {
bool allocate(CommandArgs args, GameObj& g) {
  const auto requested = args.positive<ap_delta_t>("action points");

  const auto star_id = g.enclosing_star();
  if (!star_id) {
    g.out << "Invalid scope for this command.\n";
    return false;
  }
  const player_t Playernum = g.player();

  const auto& univ = *g.entity_manager.peek_universe();
  const auto& star_ref = *g.entity_manager.peek_star(*star_id);
  const ap_t headroom = LIMIT_APs - star_ref.AP(Playernum).value();
  const ap_t maxalloc = std::min(univ.get_AP(Playernum), headroom);

  if (requested > maxalloc) {
    g.out << std::format("Illegal value ({}) - maximum = {}\n", requested,
                         maxalloc);
    return false;
  }
  const ap_t alloc{requested};
  g.entity_manager.mutate_universe(
      [&](Universe& u) { u.deduct_AP(Playernum, alloc); });
  g.entity_manager.mutate_star(*star_id, [&](Star& star) {
    star.add_AP_capped(Playernum, alloc.value(), LIMIT_APs);
  });
  g.present(GB::presentation::make_output_message("Allocated\n"));
  return true;
}

const CommandDescriptor allocate_cmd{
    .name = "allocate",
    .roles = {.no_guests = true},
    .scopes = AllowedScopes::non_universe(),
    .ap = APCost::free(),
    .min_args = 2,
    .max_args = 2,
    .syntax = "allocate <action points>",
    .description = "Transfer global action points to a star system",
    .handler = &allocate,
};

}  // namespace GB::commands
