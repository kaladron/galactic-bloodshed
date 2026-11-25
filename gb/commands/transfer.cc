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
  player_t Playernum = g.player();
  char commod = 0;

  std::string star_name;
  std::string planet_name;
  g.entity_manager.with_star(g.snum(), [&](const Star& star) {
    star_name = star.get_name();
    planet_name = star.get_planet_name(g.pnum());
  });

  const auto target = g.resolve_active_player(argv[1]);
  if (!target) return false;
  const player_t player = *target;

  if (argv[2].size() != 1) {
    g.out << "Invalid commodity type.\n";
    return false;
  }
  commod = argv[2][0];

  auto parsed_give = parse_int<resource_t>(argv[3]);
  if (!parsed_give || *parsed_give <= 0) {
    g.out << "You must give a positive amount.\n";
    return false;
  }
  resource_t give = *parsed_give;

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
    .syntax = "transfer <player> <commodity> <amount>",
    .description = "Transfer supplies to alien stockpiles on a planet",
    .handler = &transfer,
};

}  // namespace GB::commands