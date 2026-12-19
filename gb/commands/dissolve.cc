// SPDX-License-Identifier: Apache-2.0

/// \file dissolve.cc
/// \brief Dissolve empire, destroying all ships and sectors.

module;

import std;
import gb.entities;
import gb.mechanics;
import gb.presentation;
import gb.services;

module commands;

namespace {

/**
 * @brief Destroy all living ships owned by the dissolving player.
 */
std::vector<shipnum_t> destroy_empire_ships(GameObj& g, player_t playernum) {
  std::vector<shipnum_t> destroyed;
  for (auto ship_handle :
       ShipList(g.entity_manager, ShipList::IterationType::AllAlive)) {
    Ship& ship = *ship_handle;
    if (ship.owner() != playernum) {
      continue;
    }
    destroyed.push_back(ship.number());
    kill_ship(g.entity_manager, playernum, ship);
  }
  return destroyed;
}

/**
 * @brief Clear all planetary stockpiles, sector ownership, and star
 * inhabitation flags for the dissolving player.
 */
void dissolve_empire_colonies(GameObj& g, player_t playernum, bool waste) {
  for (auto star_handle : StarList(g.entity_manager)) {
    Star& star = *star_handle;
    for (const auto& planet :
         PlanetList::readonly(g.entity_manager, star.star_id(), star)) {
      if (planet.has_colony(playernum)) {
        g.entity_manager.mutate_planet_and_sectors(
            star.star_id(), planet.planet_order(),
            [&](Planet& pl, SectorMap& smap) {
              if (pl.slaved_to() == playernum) {
                pl.free_slaves();
              }
              pl.remove_colony(playernum);
              for (auto& s : smap.owned_by(playernum)) {
                if (waste) {
                  s.devastate();
                } else {
                  s.clear_colony();
                }
              }
              pl.sync_demographics(smap);
            });
      } else if (planet.slaved_to() == playernum) {
        g.entity_manager.mutate_planet(star.star_id(), planet.planet_order(),
                                       [](Planet& pl) { pl.free_slaves(); });
      }
    }
    star.clear_inhabited_by(playernum);
  }
}

void scrub_empire_market_and_blocks(EntityManager& em, player_t playernum) {
  {
    auto barrier = em.create_deletion_barrier();
    for (auto commod_handle : CommodList(em)) {
      const auto& commod_ro = commod_handle.read();
      if (commod_ro.owner() == playernum) {
        em.delete_commod(commod_ro.id());
      } else if (commod_ro.bidder() == playernum) {
        commod_handle->clear_bid();
      }
    }
  }
  em.mutate_power(playernum, [&](Power& p) { p = Power{playernum}; });
  for (auto block_handle : BlockList(em)) {
    auto& block = *block_handle;
    if (block.Playernum() == playernum) {
      block.clear_membership();
      block.clear_power_stats();
      block.set_systems_owned(0);
    } else {
      block.uninvite(playernum);
      block.unpledge(playernum);
    }
  }
  compute_power_blocks(em);
}

}  // namespace

namespace GB::commands {

namespace {
bool execute_dissolve(const command_t& argv, GameObj& g,
                      bool dissolve_enabled) {
  const player_t playernum = g.player();
  if (!dissolve_enabled) {
    g.out << "Dissolve has been disabled. Please notify diety.\n";
    return false;
  }

  CommandArgs args{argv};
  const std::string_view race_pw = args.word("race password");
  const std::string_view leader_pw = args.word("leader password");
  bool waste = false;
  if (const auto opt = args.next()) {
    if (!opt->starts_with('w')) {
      throw UsageError("Invalid option: expected 'waste'.\n");
    }
    waste = true;
  }

  const auto creds = getracenum(g.entity_manager, race_pw, leader_pw);
  if (!creds || creds->first != playernum || !Race::is_leader(creds->second)) {
    g.out << "Password mismatch, self-destruct not initiated!\n";
    return false;
  }

  GB::presentation::DissolveResult result{
      .player = playernum,
      .waste = waste,
      .destroyed_ships = destroy_empire_ships(g, playernum),
  };
  dissolve_empire_colonies(g, playernum, waste);

  g.entity_manager.mutate_race(playernum, [&](Race& race) {
    race.set_dissolved(true);
    result.race_name = race.name();
    post(g.entity_manager,
         GB::presentation::render_dissolve_declaration_news(result),
         NewsType::DECLARATION);
  });
  scrub_empire_market_and_blocks(g.entity_manager, playernum);
  g.session_registry.disconnect_race(playernum,
                                     "Your empire has been dissolved.\n");

  g.present(result);
  return true;
}

bool dissolve_disabled_handler(const command_t& argv, GameObj& g) {
  return execute_dissolve(argv, g, false);
}

}  // namespace

bool dissolve(const command_t& argv, GameObj& g) {
  return execute_dissolve(argv, g, DISSOLVE);
}

bool dispatch_dissolve(const command_t& argv, GameObj& g,
                       bool dissolve_enabled) {
  CommandDescriptor desc = dissolve_cmd;
  if (!dissolve_enabled) {
    desc.handler = &dissolve_disabled_handler;
  }
  return dispatch_command(g, desc, argv);
}

const CommandDescriptor dissolve_cmd{
    .name = "dissolve",
    .roles =
        {
            .no_guests = true,
            .leader_only = true,
        },
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 3,
    .max_args = 4,
    .syntax = "dissolve <race password> <leader password> [waste]",
    .description = "Dissolve empire, destroying all ships and sectors",
    .handler = &dissolve,
};

}  // namespace GB::commands
