// SPDX-License-Identifier: Apache-2.0

/// \file transfer.cc
/// \brief Transfer command implementation.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {
bool transfer(const command_t& argv, GameObj& g) {
  CommandArgs args(argv);
  const player_t player = require_active_player(g, args.word("player"));
  const std::string_view commod_arg = args.word("commodity");
  const auto give = args.positive<resource_t>("amount");
  const player_t Playernum = g.player();

  std::string star_name;
  std::string planet_name;
  g.entity_manager.with_star(g.snum(), [&](const Star& star) {
    star_name = star.get_name();
    planet_name = star.get_planet_name(g.pnum());
  });

  if (commod_arg.size() != 1) {
    g.out << "Invalid commodity type.\n";
    return false;
  }
  const char commod = commod_arg[0];

  const auto type_opt = char_to_commod_type(commod);
  if (!type_opt) {
    g.out << "What?\n";
    return false;
  }
  const CommodType type = *type_opt;

  bool ok = false;
  g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& planet) {
    auto sender = planet.find_colony_mut(Playernum);
    if (!sender || !sender->try_withdraw(type, give)) {
      g.out << std::format("You don't have {} {} on this planet.\n", give,
                           type);
      return;
    }
    planet.ensure_colony(player).deposit(type, give);
    ok = true;
  });

  if (ok) {
    const presentation::TransferResult result{
        .star_name = star_name,
        .planet_name = planet_name,
        .type = type,
        .amount = give,
        .sender = Playernum,
        .recipient = player,
    };
    g.present(result);
    warn_race(g.session_registry, g.entity_manager, player,
              presentation::render_transfer_result(result));
  }

  return ok;
}

const CommandDescriptor transfer_cmd{
    .name = "transfer",
    .roles = {.no_guests = true,
              .star_control = true,
              .forbid_enslaved_planet = true},
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::fixed_star(1),
    .min_args = 4,
    .max_args = 4,
    .syntax = "transfer <player> <commodity> <amount>",
    .description = "Transfer supplies to alien stockpiles on a planet",
    .handler = &transfer,
};

}  // namespace GB::commands