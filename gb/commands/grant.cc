// SPDX-License-Identifier: Apache-2.0

/// \file grant.cc
/// \brief Grant stars, ships, or treasury funds to governors.

module;

import gb.entities;
import gb.mechanics;
import gb.presentation.ship_ops;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool grant(const command_t& argv, GameObj& g) {
  const player_t Playernum = g.player();
  const governor_t Governor = g.governor();
  CommandArgs args{argv};

  const governor_t gov{args.positive<governor_t::value_type>("governor")};

  if (!g.race->has_governor(gov)) {
    g.out << "That governor is not active.\n";
    return false;
  }

  const auto& race = *g.race;
  const std::string_view what = args.word("target");

  if (what == "star") {
    args.expect_end();
    if (g.level() != ScopeLevel::LEVEL_STAR) {
      g.out << "Please cs to the star system first.\n";
      return false;
    }
    starnum_t snum = g.snum();
    std::string star_name;
    g.entity_manager.mutate_star(snum, [&](Star& star) {
      star.set_governor(Playernum, gov);
      star_name = star.get_name();
    });
    warn_player(
        g.session_registry, g.entity_manager, Playernum, gov,
        std::format("\"{}\" has granted you control of the /{} star system.\n",
                    g.current_governor().name, star_name));
    return true;
  }

  if (what == "ship") {
    const std::string_view shiplist = args.word("shiplist");
    bool any_granted = false;
    for (auto ship_handle : ScopedCommandableShips(g, shiplist)) {
      GrantShipResult res = grant_ship_governor(g.entity_manager, *ship_handle,
                                                gov, g.current_governor().name,
                                                race.governor(gov).name);
      warn_player(g.session_registry, g.entity_manager, Playernum, gov,
                  GB::presentation::render_grant_ship_notification(res));
      g.present(res);
      any_granted = true;
    }
    return any_granted;
  }

  if (what == "money") {
    auto amount = args.integer<money_t>("amount");
    g.entity_manager.mutate_race(Playernum, [&](Race& race_mut) {
      auto& donor = race_mut.governor(Governor);
      auto& recipient = race_mut.governor(gov);
      amount = donor.transfer_money_to(recipient, amount);
      if (amount >= 0) {
        g.present(GB::presentation::make_output_message(std::format(
            "{} money granted to \"{}\".\n", amount, recipient.name)));
        warn_player(
            g.session_registry, g.entity_manager, Playernum, gov,
            std::format("\"{}\" granted you {} money.\n", donor.name, amount));
      } else {
        g.present(GB::presentation::make_output_message(std::format(
            "{} money deducted from \"{}\".\n", -amount, recipient.name)));
        warn_player(
            g.session_registry, g.entity_manager, Playernum, gov,
            std::format("\"{}\" docked you {} money.\n", donor.name, -amount));
      }
    });
    return true;
  }

  g.out << "You can't grant that.\n";
  return false;
}

const CommandDescriptor grant_cmd{
    .name = "grant",
    .roles = {.leader_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 3,
    .max_args = 4,
    .syntax = "grant <governor #> <star|ship|money> [<shiplist|amount>]",
    .description =
        "Grant control of stars, ships, or treasury funds to a governor",
    .handler = &grant,
};

}  // namespace GB::commands
