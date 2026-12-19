// SPDX-License-Identifier: Apache-2.0

/// \file page.cc
/// \brief Page a player or alliance block.

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import std;

module commands;

namespace {

bool deduct_page_ap(GameObj& g, ap_t ap_cost) {
  if (ap_cost == 0) {
    return true;
  }
  const auto star_id = g.enclosing_star();
  if (!star_id) {
    g.out << "Invalid scope for this command.\n";
    return false;
  }
  if (!g.deduct_ap(*star_id, ap_cost)) {
    g.out << std::format("You don't have {} action points there.\n", ap_cost);
    return false;
  }
  return true;
}

std::string page_origin_name(GameObj& g) {
  const auto star_id = g.enclosing_star();
  if (!star_id) {
    return "universe";
  }
  return g.entity_manager.peek_star(*star_id)->get_name();
}

bool page_alliance_block(GameObj& g) {
  const ap_t ap_cost = g.god() ? 0 : 1;
  if (!deduct_page_ap(g, ap_cost)) {
    return false;
  }

  const auto playernum = g.player();
  const auto msg = GB::presentation::render_page_notification(
      g.race->name(), g.current_governor().name, page_origin_name(g));
  const auto& block_player = *g.entity_manager.peek_block(playernum);

  for (const Race& race : RaceList::readonly(g.entity_manager)) {
    const auto i = race.player_id();
    if (block_player.is_member(i) && i != playernum) {
      g.session_registry.notify_race(i, msg);
    }
  }

  g.present(GB::presentation::PageResult{
      .target = GB::presentation::PageTarget::Block,
  });
  return true;
}

bool page_player(GB::commands::CommandArgs& args, std::string_view target,
                 GameObj& g) {
  const player_t who = GB::commands::require_active_player(g, target);
  const auto& alien = *g.entity_manager.peek_race(who);
  std::optional<governor_t> target_gov;
  if (!args.exhausted()) {
    const governor_t gov{args.positive<governor_t::value_type>("governor")};
    if (!alien.has_governor(gov)) {
      g.out << "No such governor.\n";
      return false;
    }
    target_gov = gov;
  }

  const ap_t ap_cost = (g.god() || alien.god()) ? 0 : 1;
  if (!deduct_page_ap(g, ap_cost)) {
    return false;
  }

  const auto msg = GB::presentation::render_page_notification(
      g.race->name(), g.current_governor().name, page_origin_name(g));
  if (target_gov) {
    g.session_registry.notify_player(who, *target_gov, msg);
  } else {
    g.session_registry.notify_race(who, msg);
  }

  g.present(GB::presentation::PageResult{
      .target = GB::presentation::PageTarget::Player,
  });
  return true;
}

}  // namespace

namespace GB::commands {

bool page(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  if (args.accept("block")) {
    args.expect_end();
    return page_alliance_block(g);
  }
  const std::string_view target = args.word("race");
  return page_player(args, target, g);
}

const CommandDescriptor page_cmd{
    .name = "page",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::dynamic(),
    .min_args = 2,
    .max_args = 3,
    .syntax = "page <race|block> [<governor>]",
    .description = "Page a player or alliance block",
    .handler = &page,
};

}  // namespace GB::commands
