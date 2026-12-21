// SPDX-License-Identifier: Apache-2.0

/// \file governors.cc
/// \brief Governor management commands.

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool governors(CommandArgs args, GameObj& g) {
  const player_t Playernum = g.player();
  const governor_t Governor = g.governor();

  if (!args.exhausted()) {
    const governor_t gov{args.positive<governor_t::value_type>("governor")};
    if (!args.accept("password")) {
      throw UsageError("Expected 'password'.\n");
    }
    const std::string_view new_password = args.word("password");
    if (Governor != gov) {
      require_roles(g, {.leader_only = true},
                    "You can only change your own password.\n");
    }
    require_roles(g, {.no_guests = true},
                  "Guest races cannot change passwords.\n");
    const auto& current_race = *g.entity_manager.peek_race(Playernum);
    if (!current_race.has_governor(gov)) {
      g.out << "That governor is inactive.\n";
      return false;
    }
    g.entity_manager.mutate_race(Playernum, [&](Race& race) {
      race.governor(gov).password = std::string{new_password};
    });
    g.present(GB::presentation::make_output_message("Password changed.\n"));
    return true;
  }

  const auto viewer = g.scope_context();
  GB::presentation::GovernorsViewModel vm{
      .is_leader = g.is_leader(),
      .race = GB::presentation::project_race_view(g.entity_manager, viewer,
                                                  Playernum),
  };
  g.entity_manager.with_race(Playernum, [&](const Race& race) {
    for (auto [i, g_entry] : race.active_governors()) {
      const bool can_see_private = viewer.can_see(
          GB::presentation::mortal_can_see_governor_finances(Governor, i));
      vm.rows.push_back(GB::presentation::GovernorRow{
          .governor = i,
          .name = std::string(g_entry.name),
          .money = can_see_private ? std::optional<money_t>{g_entry.money()}
                                   : std::nullopt,
          .last_login =
              can_see_private
                  ? std::optional<std::string>{format_timestamp(g_entry.login)}
                  : std::nullopt,
          .password = g.is_leader()
                          ? std::optional<std::string>{g_entry.password}
                          : std::nullopt,
      });
    }
  });
  g.present(vm);
  return true;
}

const CommandDescriptor governors_cmd{
    .name = "governors",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 4,
    .syntax = "governors [<gov> password <password>]",
    .description = "List race governors or change governor password",
    .handler = &governors,
};

}  // namespace GB::commands
