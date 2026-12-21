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

bool appoint(CommandArgs args, GameObj& g) {
  const player_t Playernum = g.player();

  if (!args.has_at_least(2)) {
    const std::string_view password = args.word("password");
    const auto next_id =
        g.entity_manager.peek_race(Playernum)->next_available_governor_id();
    if (!next_id) {
      throw CommandRejected(std::format(
          "Maximum number of governors ({}) reached.\n", MAX_GOVERNORS));
    }
    g.entity_manager.mutate_race(Playernum, [&](Race& race) {
      race.appoint_governor(*next_id, {.password = std::string{password}});
    });
    g.present(GB::presentation::GovernorAppointedResult{
        .governor = *next_id,
        .auto_assigned = true,
    });
    return true;
  }

  const governor_t gov{args.positive<governor_t::value_type>("governor")};
  const std::string_view password = args.word("password");

  if (gov.value > MAX_GOVERNOR_ID) {
    throw UsageError(std::format("Governor ID must be between 2 and {}.\n",
                                 MAX_GOVERNOR_ID));
  }

  const auto& current_race = *g.entity_manager.peek_race(Playernum);
  if (Race::is_leader(gov) || current_race.has_governor(gov)) {
    throw CommandRejected("That governor is already appointed.\n");
  }
  if (current_race.active_governors().size() >= MAX_GOVERNORS) {
    throw CommandRejected(std::format(
        "Maximum number of governors ({}) reached.\n", MAX_GOVERNORS));
  }

  g.entity_manager.mutate_race(Playernum, [&](Race& race) {
    race.appoint_governor(gov, {.password = std::string{password}});
  });
  g.present(GB::presentation::GovernorAppointedResult{
      .governor = gov,
      .auto_assigned = false,
  });
  return true;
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
