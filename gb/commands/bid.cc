// SPDX-License-Identifier: Apache-2.0

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {
namespace {

std::optional<CommodType> parse_commod_type(std::string_view arg) {
  if (arg.empty()) return std::nullopt;
  return char_to_commod_type(arg[0]);
}

void present_commodities(GameObj& g, std::optional<CommodType> filter) {
  GB::presentation::CommodityMarketViewModel vm{.filter = filter};
  const std::optional<starnum_t> shipping_dest_star = g.enclosing_star();

  for (const Commod& c : CommodList::readonly(g.entity_manager)) {
    if (filter && c.type() != *filter) continue;

    vm.market_lots.push_back(GB::presentation::project_market_lot_view(
        g.entity_manager, g.scope_context(), c, shipping_dest_star));

    std::string destination;
    if (const auto bid = c.active_bid();
        bid && g.scope_context().can_see(bid->bidder() == g.player())) {
      const auto* star_to =
          g.entity_manager.peek_star(bid->destination().star());
      destination =
          std::format("{:4.4s}/{:<4.4s}", star_to->get_name(),
                      star_to->get_planet_name(bid->destination().planet()));
    }

    money_t ship_cost = 0;
    if (shipping_dest_star) {
      std::tie(ship_cost, std::ignore) = shipping_cost(
          g.entity_manager, c.origin().star(), *shipping_dest_star, c.bid());
    }

    vm.rows.push_back(GB::presentation::CommodityLotRow{
        .lot = c.id(),
        .deliver = c.deliver(),
        .amount = c.amount(),
        .type = c.type(),
        .owner = c.owner(),
        .bidder = c.bidder().value_or(player_t{0}),
        .bid = c.bid(),
        .cost_per_unit = c.cost_per_unit(),
        .shipping_cost = ship_cost,
        .destination = std::move(destination),
    });
  }

  g.present(vm);
}

bool place_bid(const command_t& argv, GameObj& g) {
  if (g.level() != ScopeLevel::LEVEL_PLAN) {
    g.out << "You have to be in a planet scope to buy.\n";
    return false;
  }
  auto snum = g.snum();
  auto pnum = g.pnum();
  const auto* star = g.entity_manager.peek_star(snum);
  if (!g.scope_context().can_see(star->control(g.player(), g.governor()))) {
    g.out << "You are not authorized in this system.\n";
    return false;
  }
  const auto* p = g.entity_manager.peek_planet(snum, pnum);

  if (const auto enslaver = p->slaved_to();
      enslaver && *enslaver != g.player()) {
    g.out << std::format("This planet is enslaved to player {}.\n", *enslaver);
    return false;
  }
  /* check to see if there is an undamaged gov center or space port here */
  bool has_starport = false;
  for (const Ship& s : ShipList::readonly(g)) {
    if ((s.owner() == g.player()) && s.is_operational_starport()) {
      has_starport = true;
      break;
    }
  }
  if (!has_starport) {
    g.out << "You don't have an undamaged space port or "
             "government center here.\n";
    return false;
  }

  auto parsed_lot = parse_int<commodnum_t::value_type>(argv[1]);
  if (!parsed_lot) {
    g.out << "Illegal lot number.\n";
    return false;
  }
  auto parsed_bid = parse_int<money_t>(argv[2]);
  if (!parsed_bid) {
    g.out << "Illegal bid amount.\n";
    return false;
  }
  const commodnum_t lot{*parsed_lot};
  money_t bid_amount = *parsed_bid;
  if (lot < 1 || lot > g.entity_manager.max_commod_id()) {
    g.out << "Illegal lot number.\n";
    return false;
  }

  const Commod* c_peek = nullptr;
  try {
    c_peek = g.entity_manager.peek_commod(lot);
  } catch (const EntityNotFoundError&) {
    g.out << "No such lot for sale.\n";
    return false;
  }
  if (c_peek->owner() == g.player() &&
      !c_peek->is_origin(PlanetTarget{g.snum(), g.pnum()})) {
    g.out << "You can only set a minimum price for your "
             "lot from the location it was sold.\n";
    return false;
  }
  const auto minbid = c_peek->min_next_bid();
  if (!minbid) {
    g.out << "This lot is already at the maximum bid.\n";
    return false;
  }
  if (bid_amount < *minbid) {
    g.out << std::format("You must bid at least {}.\n", *minbid);
    return false;
  }
  if (g.race->guest()) {
    g.out << "Guest races cannot bid.\n";
    return false;
  }
  if (bid_amount > g.current_governor().money()) {
    g.out << "Sorry, no buying on credit allowed.\n";
    return false;
  }

  money_t shipping = 0;
  g.entity_manager.mutate_commod(lot, [&](Commod& c) {
    if (const auto prev = c.active_bid()) {
      std::string bid_message = GB::presentation::render_outbid_telegram(
          lot, c.amount(), c.type(), bid_amount, g.race->name(), g.player());
      warn_player(g.session_registry, g.entity_manager, prev->bidder(),
                  prev->governor(), bid_message);
    }
    const PlanetTarget dest{snum, pnum};
    c.place_bid(MarketBid{g.player(), g.governor(), bid_amount, dest});
    auto [ship_cost, dist] = shipping_cost(g.entity_manager, dest.star(),
                                           c.origin().star(), c.bid());
    shipping = ship_cost;
  });

  g.present(GB::presentation::BidPlacedResult{
      .lot = lot,
      .bid = bid_amount,
      .shipping_cost = shipping,
  });
  return true;
}
}  // namespace

bool bid(const command_t& argv, GameObj& g) {
  if (argv.size() == 1) {
    present_commodities(g, std::nullopt);
    return true;
  }
  if (argv.size() == 2) {
    auto item = parse_commod_type(argv[1]);
    if (!item) {
      g.out << "No such type of commodity.\n";
      return false;
    }
    present_commodities(g, item);
    return true;
  }
  return place_bid(argv, g);
}

const CommandDescriptor bid_cmd{
    .name = "bid",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .syntax = "bid [<type> | <lot> <bid>]",
    .description = "View market lots or place bids on commodities",
    .handler = &bid,
};

}  // namespace GB::commands
