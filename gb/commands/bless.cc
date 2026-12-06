// SPDX-License-Identifier: Apache-2.0

/// \file bless.cc
/// \brief Bestow divine blessings upon a player.

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import scnlib;
import std;

module commands;

namespace GB::commands {

namespace {

using GB::presentation::BlessProperty;
using GB::presentation::BlessResult;
using GB::presentation::BlessValue;

void emit_blessing(GameObj& g, const BlessResult& result) {
  warn_player(g.session_registry, g.entity_manager, result.target_player,
              Race::leader_id,
              GB::presentation::render_bless_notification(result));
}

void emit_planet_blessing(GameObj& g, player_t who, BlessProperty prop,
                          BlessValue value = {}) {
  const auto& star = *g.entity_manager.peek_star(g.snum());
  emit_blessing(g, BlessResult{
                       .target_player = who,
                       .property = prop,
                       .value = std::move(value),
                       .star_name = star.get_name(),
                       .planet_name = star.get_planet_name(g.pnum()),
                   });
}

struct RaceIntProp {
  std::string_view name;
  BlessProperty property;
  int (*apply)(Race&, int);
};

constexpr std::array<RaceIntProp, 7> race_int_props{{
    {.name = "money",
     .property = BlessProperty::Money,
     .apply =
         [](Race& r, int amt) {
           r.leader().adjust_money(amt);
           return amt;
         }},
    {.name = "morale",
     .property = BlessProperty::Morale,
     .apply =
         [](Race& r, int amt) {
           r.adjust_morale(amt);
           return amt;
         }},
    {.name = "fertility",
     .property = BlessProperty::Fertility,
     .apply =
         [](Race& r, int amt) {
           r.set_fertilize(fertilize_t::clamped(amt));
           return r.fertilize().value();
         }},
    {.name = "IQ",
     .property = BlessProperty::Iq,
     .apply =
         [](Race& r, int amt) {
           const iq_t clamped = std::max(iq_t{0}, amt);
           r.set_iq(clamped);
           return clamped;
         }},
    {.name = "fight",
     .property = BlessProperty::Fight,
     .apply =
         [](Race& r, int amt) {
           const fighters_t clamped = std::max(fighters_t{0}, amt);
           r.set_fighters(clamped);
           return clamped;
         }},
    {.name = "technology",
     .property = BlessProperty::Technology,
     .apply =
         [](Race& r, int amt) {
           r.adjust_tech(static_cast<double>(amt));
           return amt;
         }},
    {.name = "maxiq",
     .property = BlessProperty::MaxIq,
     .apply =
         [](Race& r, int amt) {
           const iq_t clamped = std::max(iq_t{0}, amt);
           r.set_iq_limit(clamped);
           return clamped;
         }},
}};

struct RaceFloatProp {
  std::string_view name;
  BlessProperty property;
  void (*apply)(Race&, double);
};

constexpr std::array<RaceFloatProp, 4> race_float_props{{
    {.name = "mass",
     .property = BlessProperty::Mass,
     .apply = [](Race& r, double v) { r.set_mass(v); }},
    {.name = "metabolism",
     .property = BlessProperty::Metabolism,
     .apply = [](Race& r, double v) { r.set_metabolism(v); }},
    {.name = "adventurism",
     .property = BlessProperty::Adventurism,
     .apply = [](Race& r, double v) { r.set_adventurism(v); }},
    {.name = "birthrate",
     .property = BlessProperty::Birthrate,
     .apply = [](Race& r, double v) { r.set_birthrate(v); }},
}};

struct RaceFlagProp {
  std::string_view name;
  BlessProperty property;
  void (*apply)(Race&);
};

constexpr std::array<RaceFlagProp, 7> race_flag_props{{
    {.name = "pods",
     .property = BlessProperty::Pods,
     .apply = [](Race& r) { r.set_pods(true); }},
    {.name = "nopods",
     .property = BlessProperty::NoPods,
     .apply = [](Race& r) { r.set_pods(false); }},
    {.name = "collectiveiq",
     .property = BlessProperty::CollectiveIq,
     .apply = [](Race& r) { r.set_collective_iq(true); }},
    {.name = "nocollectiveiq",
     .property = BlessProperty::NoCollectiveIq,
     .apply = [](Race& r) { r.set_collective_iq(false); }},
    {.name = "guest",
     .property = BlessProperty::Guest,
     .apply = [](Race& r) { r.set_role(RaceRole::Guest); }},
    {.name = "god",
     .property = BlessProperty::God,
     .apply = [](Race& r) { r.set_role(RaceRole::God); }},
    {.name = "mortal",
     .property = BlessProperty::Mortal,
     .apply = [](Race& r) { r.set_role(RaceRole::Mortal); }},
}};

std::optional<bool> bless_race_flags(player_t who, std::string_view prop,
                                     GameObj& g) {
  for (const auto& entry : race_flag_props) {
    if (entry.name == prop) {
      bool new_god = false;
      g.entity_manager.mutate_race(who, [&](Race& race) {
        entry.apply(race);
        new_god = race.god();
      });
      if (who == g.player()) {
        g.sync_god_from_race(new_god);
      }
      g.session_registry.sync_race_god(who, new_god);
      emit_blessing(g, {.target_player = who, .property = entry.property});
      return true;
    }
  }
  return std::nullopt;
}

std::optional<int> parse_bless_int(std::string_view val_str) noexcept {
  if (val_str.starts_with('+') && val_str.size() > 1 && val_str[1] != '-') {
    val_str.remove_prefix(1);
  }
  return parse_int<int>(val_str);
}

std::optional<bool> bless_race_floats(player_t who, std::string_view prop,
                                      std::string_view val_str, GameObj& g) {
  for (const auto& entry : race_float_props) {
    if (entry.name == prop) {
      auto val = scn::scan<double>(val_str, "{}");
      if (!val || !val->range().empty() || !std::isfinite(val->value()) ||
          val->value() < 0.0) {
        g.out << "Invalid numeric value.\n";
        return false;
      }
      g.entity_manager.mutate_race(
          who, [&](Race& race) { entry.apply(race, val->value()); });
      emit_blessing(g, {.target_player = who,
                        .property = entry.property,
                        .value = val->value()});
      return true;
    }
  }
  return std::nullopt;
}

std::optional<bool> bless_race_ints(player_t who, std::string_view prop,
                                    std::string_view val_str, GameObj& g) {
  for (const auto& entry : race_int_props) {
    if (entry.name == prop) {
      auto val = parse_bless_int(val_str);
      if (!val) {
        g.out << "Invalid amount.\n";
        return false;
      }
      int reported = *val;
      g.entity_manager.mutate_race(
          who, [&](Race& race) { reported = entry.apply(race, *val); });
      emit_blessing(g, {.target_player = who,
                        .property = entry.property,
                        .value = reported});
      return true;
    }
  }
  return std::nullopt;
}

std::optional<bool> bless_race_prefs(player_t who, std::string_view prop,
                                     std::string_view val_str, GameObj& g) {
  auto sec = parse_sector_type(prop);
  if (!sec) return std::nullopt;

  auto val = parse_bless_int(val_str);
  if (!val || *val < 0 || *val > 100) {
    g.out << "Invalid preference percentage.\n";
    return false;
  }
  g.entity_manager.mutate_race(who, [&](Race& race) {
    race.set_like(*sec, static_cast<double>(*val) / 100.0);
  });
  emit_blessing(g, {.target_player = who,
                    .property = BlessProperty::SectorPreference,
                    .value = GB::presentation::SectorPrefBlessing{
                        .sector = *sec, .percent = *val}});
  return true;
}

std::optional<bool> bless_race_property(player_t who, std::string_view prop,
                                        std::string_view val_str, GameObj& g) {
  if (prop == "password") {
    if (!Race::is_valid_password(val_str)) {
      g.out << "Password must be non-empty and contain no whitespace.\n";
      return false;
    }
    g.entity_manager.mutate_race(
        who, [&](Race& race) { race.set_password(val_str); });
    emit_blessing(g, {.target_player = who,
                      .property = BlessProperty::Password,
                      .value = std::string(val_str)});
    return true;
  }

  if (auto res = bless_race_flags(who, prop, g); res.has_value()) {
    return res;
  }
  if (auto res = bless_race_floats(who, prop, val_str, g); res.has_value()) {
    return res;
  }
  if (auto res = bless_race_ints(who, prop, val_str, g); res.has_value()) {
    return res;
  }
  return bless_race_prefs(who, prop, val_str, g);
}

std::optional<bool> bless_planet_or_star(player_t who, std::string_view prop,
                                         std::string_view val_str, GameObj& g) {
  if (prop == "explorebit") {
    g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& planet) {
      planet.mark_explored_by(who);
    });
    g.entity_manager.mutate_star(
        g.snum(), [&](Star& star) { star.mark_explored_by(who); });
    emit_planet_blessing(g, who, BlessProperty::ExploreBit);
    return true;
  }

  if (prop == "noexplorebit") {
    g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& planet) {
      planet.clear_explored_by(who);
    });
    emit_planet_blessing(g, who, BlessProperty::NoExploreBit);
    return true;
  }

  if (prop == "planetpopulation") {
    auto val = parse_bless_int(val_str);
    if (!val || *val < 0) {
      g.out << "Invalid population count.\n";
      return false;
    }
    g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& planet) {
      planet.admin_override_colony_demographics(who, {.popn = *val});
    });
    emit_planet_blessing(g, who, BlessProperty::PlanetPopulation, *val);
    return true;
  }

  if (prop == "inhabited") {
    g.entity_manager.mutate_star(
        g.snum(), [&](Star& star) { star.mark_inhabited_by(who); });
    emit_planet_blessing(g, who, BlessProperty::Inhabited);
    return true;
  }

  if (prop == "numsectsowned") {
    auto val = parse_bless_int(val_str);
    if (!val || *val < 0) {
      g.out << "Invalid sector count.\n";
      return false;
    }
    g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& planet) {
      planet.admin_override_colony_demographics(
          who, {.numsectsowned = static_cast<sector_count_t>(*val)});
    });
    emit_planet_blessing(g, who, BlessProperty::NumSectsOwned, *val);
    return true;
  }

  return std::nullopt;
}

struct CommodityAlias {
  std::string_view alias;
  std::optional<CommodType> commodity;
  BlessProperty property;
};

constexpr std::array<CommodityAlias, 13> commodity_aliases{{
    {"r", CommodType::RESOURCE, BlessProperty::Resources},
    {"resource", CommodType::RESOURCE, BlessProperty::Resources},
    {"resources", CommodType::RESOURCE, BlessProperty::Resources},
    {"d", CommodType::DESTRUCT, BlessProperty::Destruct},
    {"destruct", CommodType::DESTRUCT, BlessProperty::Destruct},
    {"f", CommodType::FUEL, BlessProperty::Fuel},
    {"fuel", CommodType::FUEL, BlessProperty::Fuel},
    {"x", CommodType::CRYSTAL, BlessProperty::Crystals},
    {"crystal", CommodType::CRYSTAL, BlessProperty::Crystals},
    {"crystals", CommodType::CRYSTAL, BlessProperty::Crystals},
    {"a", std::nullopt, BlessProperty::ActionPoints},
    {"ap", std::nullopt, BlessProperty::ActionPoints},
    {"action", std::nullopt, BlessProperty::ActionPoints},
}};

std::optional<CommodityAlias> parse_commodity(std::string_view prop) {
  for (const auto& entry : commodity_aliases) {
    if (entry.alias == prop) {
      return entry;
    }
  }
  return std::nullopt;
}

bool bless_commodity(player_t who, CommodityAlias commod, int amount,
                     GameObj& g) {
  if (commod.commodity) {
    g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& planet) {
      planet.ensure_colony(who).deposit(*commod.commodity, amount);
    });
  } else {
    g.entity_manager.mutate_star(g.snum(),
                                 [&](Star& s) { s.add_AP(who, amount); });
  }
  emit_planet_blessing(g, who, commod.property, amount);
  return true;
}

}  // namespace

bool bless(const command_t& argv, GameObj& g) {
  if (argv.size() > 4) {
    g.out << "Syntax: bless <player> <what> <+amount>\n";
    return false;
  }

  const player_t who = get_player(g.entity_manager, argv[1]);
  if (who == 0) {
    g.out << "No such player number.\n";
    return false;
  }

  std::string_view prop = argv[2];
  std::string_view val_str = argv[3];

  if (auto res = bless_race_property(who, prop, val_str, g); res.has_value()) {
    return *res;
  }

  if (auto res = bless_planet_or_star(who, prop, val_str, g); res.has_value()) {
    return *res;
  }

  auto commod = parse_commodity(prop);
  if (!commod) {
    g.out << "No such commodity.\n";
    return false;
  }

  auto parsed_amount = parse_bless_int(val_str);
  if (!parsed_amount) {
    g.out << "Invalid amount.\n";
    return false;
  }

  return bless_commodity(who, *commod, *parsed_amount, g);
}

const CommandDescriptor bless_cmd{
    .name = "bless",
    .roles = {.god_only = true},
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::free(),
    .min_args = 4,
    .syntax = "bless <player> <what> <+amount>",
    .description = "Bestow divine blessings upon a player (deity only)",
    .handler = &bless,
};

}  // namespace GB::commands
