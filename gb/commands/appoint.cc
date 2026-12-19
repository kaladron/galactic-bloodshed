// SPDX-License-Identifier: Apache-2.0

/// \file appoint.cc
/// \brief Appoint race governors command.

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool appoint(const command_t& argv, GameObj& g) {
  const player_t Playernum = g.player();
  CommandArgs args{argv};

  if (args.remaining() == 1) {
    const std::string_view password = args.word("password");
    if (!Race::is_valid_password(password)) {
      g.out << "Password must be non-empty and contain no whitespace.\n";
      return false;
    }
    governor_t gov{0};
    g.entity_manager.mutate_race(Playernum, [&](Race& race) {
      gov = race.appoint_governor({.password = std::string{password}});
    });
    g.present(GB::presentation::GovernorAppointedResult{
        .governor = gov,
        .auto_assigned = true,
    });
    return true;
  }

  const governor_t gov{args.positive<governor_t::value_type>("governor")};
  const std::string_view password = args.word("password");
  if (!Race::is_valid_password(password)) {
    g.out << "Password must be non-empty and contain no whitespace.\n";
    return false;
  }

  bool success = false;
  g.entity_manager.mutate_race(Playernum, [&](Race& race) {
    if (Race::is_leader(gov) || race.has_governor(gov)) {
      g.out << "That governor is already appointed.\n";
      return;
    }
    race.appoint_governor(gov, {.password = std::string{password}});
    success = true;
  });
  if (success) {
    g.present(GB::presentation::GovernorAppointedResult{
        .governor = gov,
        .auto_assigned = false,
    });
  }
  return success;
}

const CommandDescriptor appoint_cmd{
    .name = "appoint",
    .roles = {.no_guests = true, .leader_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 2,
    .max_args = 3,
    .syntax = "appoint [<gov>] <password>",
    .description = "Appoint a new race governor",
    .handler = &appoint,
};

}  // namespace GB::commands
