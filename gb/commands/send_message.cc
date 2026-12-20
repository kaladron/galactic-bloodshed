// SPDX-License-Identifier: Apache-2.0

/// \file send_message.cc
/// \brief Send telegrams, stargrams, or alliance block messages.

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import std;

module commands;

namespace {

/**
 * @brief Join command tokens from `start` into a space-delimited message body.
 */
std::string join_message_tokens(std::span<const std::string> tokens) {
  return tokens | std::views::join_with(' ') | std::ranges::to<std::string>();
}

/**
 * @brief Deduct dynamic AP cost for sending a message if `ap_cost > 0`.
 */
bool deduct_message_ap(GameObj& g, ap_t ap_cost) {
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

/**
 * @brief Increment recipient race's translation skill toward `sender` by 2%
 * (capped at 100%).
 */
void increment_translation_skill(EntityManager& em, player_t recipient,
                                 player_t sender) {
  em.mutate_race(recipient,
                 [&](Race& alien) { alien.increase_translation(sender, 2); });
}

struct PlayerMessageRoute {
  std::optional<governor_t> target_gov;
};

std::optional<PlayerMessageRoute>
parse_player_message_route(GB::commands::CommandArgs& args, const Race& alien,
                           GameObj& g) {
  const std::string_view first = args.peek().value_or(std::string_view{});
  if (first.empty() || !std::isdigit(static_cast<unsigned char>(first[0]))) {
    return PlayerMessageRoute{};
  }
  if (args.remaining() < 2) {
    g.out << "Syntax: send <race> [<governor>] <message>\n";
    return std::nullopt;
  }
  const std::string_view gov_tok = args.word("governor");
  auto parsed_gov = parse_int<governor_t::value_type>(gov_tok);
  if (!parsed_gov || *parsed_gov < 1 ||
      !alien.has_governor(governor_t{*parsed_gov})) {
    g.out << "No such governor.\n";
    return std::nullopt;
  }
  return PlayerMessageRoute{
      .target_gov = governor_t{*parsed_gov},
  };
}

/**
 * @brief Handle `send block <block> <message>`.
 */
bool send_to_alliance_block(GB::commands::CommandArgs args, GameObj& g) {
  if (args.remaining() < 2) {
    g.out << "Syntax: send block <block> <message>\n";
    return false;
  }
  const auto who = get_player(g.entity_manager, args.word("block"));
  if (who == player_t{0}) {
    g.out << "No such alliance block.\n";
    return false;
  }

  const auto& block_target = *g.entity_manager.peek_block(who);

  const auto playernum = g.player();
  const ap_t ap_cost = g.god() ? 0 : 1;
  if (!deduct_message_ap(g, ap_cost)) {
    return false;
  }

  const auto sender_tag =
      GB::presentation::format_sender_tag(*g.race, playernum, g.governor());
  const auto msg =
      std::format("{} to {} [{}]: {}", sender_tag, block_target.name(), who,
                  join_message_tokens(args.rest()));
  const auto notice = std::format(
      "{} has sent you a telegram. Use `read' to read it.\n", sender_tag);
  const auto block_msg =
      std::format("{} sends a message to {} [{}] alliance block.\n", sender_tag,
                  block_target.name(), who);

  for (const Race& race : RaceList::readonly(g.entity_manager)) {
    const auto i = race.player_id();
    if (block_target.is_member(i) && i != playernum) {
      increment_translation_skill(g.entity_manager, i, playernum);
      g.session_registry.notify_race(i, block_msg);
      g.session_registry.notify_race(i, notice);
      push_telegram(g.entity_manager, i, Race::leader_id, msg);
    }
  }

  g.present(GB::presentation::SendMessageResult{
      .target = GB::presentation::SendMessageTarget::Block,
  });
  return true;
}

/**
 * @brief Handle `send star <star> <message>`.
 */
bool send_to_star_system(GB::commands::CommandArgs args, GameObj& g) {
  if (args.remaining() < 2) {
    g.out << "Syntax: send star <star> <message>\n";
    return false;
  }
  auto where = Place::resolve(g.entity_manager, g.scope_context(),
                              args.word("star"), true);
  if (!where) {
    g.out << format_place_error(where.error());
    g.out << "No such star.\n";
    return false;
  }
  if (where->level != ScopeLevel::LEVEL_STAR) {
    g.out << "No such star.\n";
    return false;
  }

  const ap_t ap_cost = g.god() ? 0 : 1;
  if (!deduct_message_ap(g, ap_cost)) {
    return false;
  }

  const auto playernum = g.player();
  const auto& star_ref = *g.entity_manager.peek_star(where->snum);
  const auto sender_tag =
      GB::presentation::format_sender_tag(*g.race, playernum, g.governor());
  const auto msg =
      std::format("{} to inhabitants of {}: {}", sender_tag,
                  star_ref.get_name(), join_message_tokens(args.rest()));
  const auto notice = std::format(
      "{} has sent you a telegram. Use `read' to read it.\n", sender_tag);
  const auto star_msg = std::format("{} sends a message to {}.\n", sender_tag,
                                    star_ref.get_name());

  for (const Race& race : RaceList::readonly(g.entity_manager)) {
    const auto i = race.player_id();
    if (star_ref.is_inhabited_by(i) && i != playernum) {
      increment_translation_skill(g.entity_manager, i, playernum);
      g.session_registry.notify_race(i, star_msg);
      g.session_registry.notify_race(i, notice);
      push_telegram(g.entity_manager, i, Race::leader_id, msg);
    }
  }

  g.present(GB::presentation::SendMessageResult{
      .target = GB::presentation::SendMessageTarget::Star,
  });
  return true;
}

/**
 * @brief Handle `send <race> [<governor>] <message>`.
 */
bool send_to_player(GB::commands::CommandArgs args, GameObj& g) {
  const auto who = get_player(g.entity_manager, args.word("race"));
  if (who == player_t{0}) {
    g.out << "No such player.\n";
    return false;
  }
  const auto& alien = *g.entity_manager.peek_race(who);
  const auto route = parse_player_message_route(args, alien, g);
  if (!route) {
    return false;
  }

  const auto playernum = g.player();
  const ap_t ap_cost = (g.god() || who == playernum || alien.god()) ? 0 : 1;
  if (!deduct_message_ap(g, ap_cost)) {
    return false;
  }

  const auto sender_tag =
      GB::presentation::format_sender_tag(*g.race, playernum, g.governor());
  const auto msg =
      std::format("{}: {}", sender_tag, join_message_tokens(args.rest()));
  const auto notice = std::format(
      "{} has sent you a telegram. Use `read' to read it.\n", sender_tag);

  if (who != playernum) {
    increment_translation_skill(g.entity_manager, who, playernum);
  }
  if (route->target_gov) {
    g.session_registry.notify_player(who, *route->target_gov, notice);
  } else {
    g.session_registry.notify_race(who, notice);
  }
  push_telegram(g.entity_manager, who,
                route->target_gov.value_or(Race::leader_id), msg);

  g.present(GB::presentation::SendMessageResult{
      .target = GB::presentation::SendMessageTarget::Player,
  });
  return true;
}

}  // namespace

namespace GB::commands {

bool send_message(CommandArgs args, GameObj& g) {
  if (args.accept("block")) {
    return send_to_alliance_block(args, g);
  }
  if (args.accept("star")) {
    return send_to_star_system(args, g);
  }
  return send_to_player(args, g);
}

const CommandDescriptor send_cmd{
    .name = "send",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::dynamic(),
    .min_args = 3,
    .syntax = "send <race|block|star> [<governor>] <message>",
    .description =
        "Send private telegrams, alliance block messages, or stargrams",
    .handler = &send_message,
};

}  // namespace GB::commands
