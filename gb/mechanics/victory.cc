// SPDX-License-Identifier: Apache-2.0

/// \file victory.cc
/// \brief Victory condition calculation and victory rankings generation.

module;

import std;

module gb.mechanics;

std::vector<Victory> create_victory_list(EntityManager& entity_manager) {
  std::vector<Victory> victories;
  for (const Race& race : RaceList::readonly(entity_manager)) {
    Victory vic{.racenum = race.player_id(),
                .name = race.name(),
                .tech = race.tech(),
                .thing = race.metamorph(),
                .iq = race.iq(),
                .rawscore = race.victory_score()};
    vic.no_count = !race.is_active_mortal();
    victories.emplace_back(vic);
  }
  std::ranges::sort(victories, std::less());

  return victories;
}

void compute_power_blocks(EntityManager& entity_manager) {
  /* compute alliance block power */
  for (const Race& race_i : RaceList::readonly(entity_manager)) {
    const player_t i = race_i.player_id();

    entity_manager.mutate_block(i, [&](Block& block_i) {
      block_i.clear_power_stats();

      for (const Race& race_j : RaceList::readonly(entity_manager)) {
        const player_t j = race_j.player_id();

        if (block_i.is_member(j)) {
          const auto* power_ptr = entity_manager.peek_power(j);
          block_i.accumulate_member_power(*power_ptr);
        }
      }
    });
  }
}
