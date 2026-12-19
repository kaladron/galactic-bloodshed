// SPDX-License-Identifier: Apache-2.0

/// \file relation.cc
/// \brief Display relations among players.

module;

import std;
import gb.entities;
import gb.presentation;
import gb.services;

module commands;

static std::string allied(const Race& r, const player_t p) {
  if (r.is_at_war_with(p)) return "WAR";
  if (r.is_allied_with(p)) return "ALLIED";
  return "neutral";
}

namespace GB::commands {
bool relation(const command_t& argv, GameObj& g) {
  const player_t Playernum = g.player();
  player_t q = Playernum;
  if (argv.size() > 1) {
    q = get_player(g.entity_manager, argv[1]);
    if (q == player_t{0}) {
      g.out << "No such player.\n";
      return false;
    }
  }

  try {
    g.entity_manager.with_race(q, [&](const Race& race) {
      GB::presentation::RelationViewModel vm{
          .subject_player = race.player_id(),
          .subject_race_name = race.name(),
      };
      for (const Race& r : RaceList::readonly(g.entity_manager)) {
        if (r.player_id() == race.player_id()) continue;
        const Percentage know = race.translation_for(r);
        vm.rows.push_back(GB::presentation::RelationRow{
            .player = r.player_id(),
            .is_known_morph = (know > 30 && r.metamorph() && Playernum == q),
            .know = know,
            .race_name = r.name(),
            .yours = allied(race, r.player_id()),
            .theirs = allied(r, q),
        });
        vm.races.push_back(GB::presentation::project_race_view(
            g.entity_manager, g.scope_context(), r.player_id()));
      }
      g.present(vm);
    });
  } catch (const EntityNotFoundError&) {
    g.out << "Race not found.\n";
    return false;
  }
  return true;
}

static constexpr std::array<std::string_view, 1> relation_aliases{"relation"};

const CommandDescriptor relation_cmd{
    .name = "relations",
    .aliases = relation_aliases,
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "relations [<race>]",
    .description =
        "Display diplomatic relations and mutual standing between races",
    .handler = &relation,
};

}  // namespace GB::commands
