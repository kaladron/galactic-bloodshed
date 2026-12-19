// SPDX-License-Identifier: Apache-2.0

/// \file vote.cc
/// \brief Cast or inspect votes for universe turn updates.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace {

GB::presentation::VoteViewModel
tally_votes(GameObj& g, GB::presentation::VoteViewerRole role) {
  GB::presentation::VoteViewModel vm{
      .viewer_role = role,
      .own_vote_go = g.race->votes(),
  };

  vm.races.push_back(GB::presentation::project_race_view(
      g.entity_manager, g.scope_context(), g.player()));

  for (const Race& race : RaceList::readonly(g.entity_manager)) {
    if (!race.is_active_mortal()) continue;
    vm.total_votes++;
    if (race.votes()) {
      vm.yays++;
    } else {
      vm.nays++;
    }
    if (g.god()) {
      vm.details.push_back(GB::presentation::RaceVoteEntry{
          .race_name = race.name(),
          .vote_go = race.votes(),
      });
      if (race.player_id() != g.player()) {
        vm.races.push_back(GB::presentation::project_race_view(
            g.entity_manager, g.scope_context(), race.player_id()));
      }
    }
  }
  return vm;
}

}  // namespace

namespace GB::commands {

bool vote(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  const auto viewer_role = [&]() {
    if (g.god()) {
      return GB::presentation::VoteViewerRole::God;
    }
    if (g.race->guest()) {
      return GB::presentation::VoteViewerRole::Guest;
    }
    return GB::presentation::VoteViewerRole::Mortal;
  }();

  if (args.exhausted()) {
    g.present(tally_votes(g, viewer_role));
    return true;
  }

  const std::string_view topic = args.word("vote topic");
  if (topic != "update") {
    g.out << std::format("No such vote '{}'\n", topic);
    return false;
  }
  const std::string_view choice = args.word("vote choice");
  args.expect_end();

  bool new_vote = false;
  if (choice == "go") {
    new_vote = true;
  } else if (choice == "wait") {
    new_vote = false;
  } else {
    g.out << std::format("No such update choice '{}'\n", choice);
    return false;
  }

  if (viewer_role != GB::presentation::VoteViewerRole::Mortal) {
    g.present(tally_votes(g, viewer_role));
    return true;
  }

  g.entity_manager.mutate_race(g.player(),
                               [&](Race& race) { race.set_vote(new_vote); });

  if (new_vote) {
    const auto tally = tally_votes(g, GB::presentation::VoteViewerRole::Mortal);
    if (tally.total_votes > 0 && tally.nays == 0) {
      g.session_registry.request_next_thing();
    }
  }

  return true;
}

const CommandDescriptor vote_cmd{
    .name = "vote",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 3,
    .syntax = "vote [update <go|wait>]",
    .description = "Cast or inspect votes for universe turn updates",
    .handler = &vote,
};

}  // namespace GB::commands
