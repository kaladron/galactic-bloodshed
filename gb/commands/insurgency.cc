// SPDX-License-Identifier: Apache-2.0

/// \file insurgency.cc
/// \brief Finance a planetary insurgency against an occupying player.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {

namespace {

/// Scales star-system civilian population differential onto the morale_factor
/// curve (500,000 popn difference -> 10,000 morale-equivalent).
constexpr double POPULATION_DIFF_SCALE = 50.0;

/// Scales planetary effective troop strength differential (fighters * troops)
/// onto the morale_factor curve (1,000 effective strength -> 10,000).
constexpr double TROOP_STRENGTH_SCALE = 10.0;

/// Divisor normalizing raw insurgency strength x before arctangent conversion.
constexpr double INSURGENCY_ODDS_DIVISOR = 50.0;

/// Converts atan(x) in [0, pi/2) to a percentage in [0, 100): 100 / (pi / 2) =
/// 200 / pi.
constexpr double ATAN_TO_PERCENT_SCALE = 200.0 * std::numbers::inv_pi;

}  // namespace

bool insurgency(CommandArgs args, GameObj& g) {
  const player_t who = require_active_player(g, args.word("race"));
  const auto amount = args.positive<money_t>("money");

  const player_t Playernum = g.player();
  const governor_t Governor = g.governor();
  population_t eligible = 0;
  population_t them = 0;

  const auto& star = *g.entity_manager.peek_star(g.snum());
  const auto* alien = g.entity_manager.peek_race(who);
  if (alien->guest()) {
    g.out << "Don't be such a dickweed.\n";
    return false;
  }
  if (who == Playernum) {
    g.out << "You can't revolt against yourself!\n";
    return false;
  }
  for (const Planet& pl :
       PlanetList::readonly(g.entity_manager, g.snum(), star)) {
    eligible = std::add_sat(eligible, pl.colony(Playernum).popn());
    them = std::add_sat(them, pl.colony(who).popn());
  }
  if (!eligible) {
    g.out << "You must have population in the star system to attempt "
             "insurgency.\n";
    return false;
  }
  bool ok = false;
  g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& p) {
    if (!p.colony(who).popn()) {
      g.out << "This player does not occupy this planet.\n";
      return;
    }

    if (g.current_governor().money() < amount) {
      g.out << "Nice try.\n";
      return;
    }

    const population_t target_planet_pop = p.colony(who).popn();
    const int target_tax_rate = p.colony(who).tax().value();
    double x = INSURG_FACTOR * static_cast<double>(amount) *
               static_cast<double>(target_tax_rate) /
               static_cast<double>(target_planet_pop);
    x *= morale_factor(std::sub_sat(g.race().morale(), alien->morale()));
    x *= morale_factor(
        (static_cast<double>(eligible) - static_cast<double>(them)) /
        POPULATION_DIFF_SCALE);
    const double attacker_troops =
        g.race().fighters().as_double() *
        static_cast<double>(p.colony(Playernum).troops());
    const double defender_troops = alien->fighters().as_double() *
                                   static_cast<double>(p.colony(who).troops());
    x *= morale_factor(TROOP_STRENGTH_SCALE *
                       (attacker_troops - defender_troops)) /
         INSURGENCY_ODDS_DIVISOR;
    const int chance = round_rand(ATAN_TO_PERCENT_SCALE * std::atan(x));
    const bool succeeded = success(chance);
    int changed_hands = 0;
    if (succeeded) {
      g.entity_manager.mutate_sectormap(
          g.snum(), g.pnum(), [&](SectorMap& smap) {
            changed_hands = p.revolt(smap, *alien, Playernum);
          });
      p.ensure_colony(Playernum).set_tax(p.colony(who).tax());
      /* you inherit their tax rate (insurgency wars he he ) */
    }

    const presentation::InsurgencyResult result{
        .star_name = star.get_name(),
        .planet_name = star.get_planet_name(g.pnum()),
        .instigator_id = Playernum,
        .instigator_name = g.race().name(),
        .target_id = who,
        .target_name = alien->name(),
        .instigator_system_pop = eligible,
        .target_system_pop = them,
        .instigator_morale = g.race().morale(),
        .target_morale = alien->morale(),
        .money = amount,
        .target_planet_pop = target_planet_pop,
        .target_tax_rate = target_tax_rate,
        .raw_factor = x,
        .success_chance = chance,
        .succeeded = succeeded,
        .sectors_changed = changed_hands,
    };
    g.present(result);
    warn_player(g.session_registry, g.entity_manager, who, star.governor(who),
                presentation::render_insurgency_telegram(result));
    post(g.entity_manager, presentation::render_insurgency_news(result),
         NewsType::DECLARATION);

    g.entity_manager.mutate_race(Playernum, [&](Race& race) {
      std::ignore = race.governor(Governor).try_spend_money(amount);
    });
    ok = true;
  });
  return ok;
}

const CommandDescriptor insurgency_cmd{
    .name = "insurgency",
    .roles =
        {
            .star_control = true,
        },
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::fixed_star(10),
    .min_args = 3,
    .max_args = 3,
    .syntax = "insurgency <race> <money>",
    .description = "Finance a planetary insurgency against an occupying player",
    .handler = &insurgency,
};

}  // namespace GB::commands
