// SPDX-License-Identifier: Apache-2.0

/// \file sell.cc
/// \brief Sell commodities on the planetary market.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {

bool sell(CommandArgs args, GameObj& g) {
  const char commod = args.word("commodity").front();
  auto amount = args.positive<resource_t>("amount");

  const player_t Playernum = g.player();
  const governor_t Governor = g.governor();

  const PlanetId planet_id{g.snum(), g.pnum()};

  const auto& p_peek = *g.entity_manager.peek_planet(planet_id);

  /* check to see if there is an undamaged gov center or space port here */
  bool has_starport = false;
  for (const Ship& s : ShipList::readonly(g)) {
    if ((s.owner() == Playernum) && s.is_operational_starport()) {
      has_starport = true;
      break;
    }
  }
  if (!has_starport) {
    g.out << "You don't have an undamaged space port or government center "
             "here.\n";
    return false;
  }

  const auto item_opt = char_to_commod_type(commod);
  if (!item_opt) {
    g.out << "Permitted commodities are r, d, f, and x.\n";
    return false;
  }
  const CommodType item = *item_opt;
  const resource_t available = p_peek.colony(Playernum).commodity(item);
  if (available <= 0) {
    g.out << std::format("You don't have any {} here to sell!\n", item);
    return false;
  }
  amount = std::min(amount, available);

  const ap_t APcount = std::min<ap_t>(20, std::saturate_cast<ap_t>(amount));
  if (!g.deduct_ap(planet_id.star(), APcount)) {
    g.out << std::format("You don't have {} action points there.\n", APcount);
    return false;
  }

  g.entity_manager.mutate_planet(planet_id, [&](Planet& p) {
    std::ignore = p.ensure_colony(Playernum).try_withdraw(item, amount);
  });

  auto commod_handle = g.entity_manager.create_commod(Playernum, Governor, item,
                                                      amount, planet_id);
  const commodnum_t commodno = commod_handle->id();

  g.present(GB::presentation::SellResult{
      .lot = commodno,
      .amount = amount,
      .type = item,
  });
  std::string buf = GB::presentation::render_sell_market_news(
      commodno, amount, item, g.race().name(), Playernum);
  post(g.entity_manager, buf, NewsType::TRANSFER);
  for (const Race& race : RaceList::readonly(g.entity_manager)) {
    g.session_registry.notify_race(race.player_id(), buf);
  }
  return true;
}

const CommandDescriptor sell_cmd{
    .name = "sell",
    .roles =
        {
            .no_guests = true,
            .star_control = true,
            .forbid_enslaved_planet = true,
        },
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::dynamic(),
    .min_args = 3,
    .max_args = 3,
    .syntax = "sell <r|d|f|x> <amount>",
    .description = "Sell commodities on the market",
    .handler = &sell,
};

}  // namespace GB::commands
