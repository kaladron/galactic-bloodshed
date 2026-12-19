// SPDX-License-Identifier: Apache-2.0

/// \file pay.cc
/// \brief Pay funds from treasury to another race.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool pay(const command_t& argv, GameObj& g) {
  player_t Playernum = g.player();
  const auto target = g.resolve_active_player(argv[1]);
  if (!target) return false;
  const player_t who = *target;

  auto parsed_amount = parse_int<money_t>(argv[2]);
  if (!parsed_amount) {
    g.out << "Invalid amount.\n";
    return false;
  }
  money_t amount = *parsed_amount;
  if (amount <= 0) {
    g.out << "You have to give a player a positive amount of money.\n";
    return false;
  }

  if (g.current_governor().money() < amount) {
    g.out << "You don't have that much money to give!\n";
    return false;
  }

  std::string alien_name;
  g.entity_manager.mutate_race(who, [&](Race& alien) {
    alien.leader().credit_money(amount);
    alien_name = alien.name();
  });

  g.entity_manager.mutate_race(Playernum, [&](Race& race) {
    std::ignore = race.governor(g.governor()).try_spend_money(amount);
  });

  warn_player(g.session_registry, g.entity_manager, who, Race::leader_id,
              presentation::render_pay_recipient_telegram(g.race->name(),
                                                          Playernum, amount));
  g.present(presentation::PayResult{
      .amount = amount,
      .recipient_id = who,
      .recipient_name = alien_name,
  });

  post(
      g.entity_manager,
      presentation::render_pay_news(g.race->name(), Playernum, alien_name, who),
      NewsType::TRANSFER);
  return true;
}

const CommandDescriptor pay_cmd{
    .name = "pay",
    .roles = {.no_guests = true, .leader_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 3,
    .max_args = 3,
    .syntax = "pay <race> <amount>",
    .description =
        "Transfer money from your treasury to another race's treasury",
    .handler = &pay,
};

}  // namespace GB::commands