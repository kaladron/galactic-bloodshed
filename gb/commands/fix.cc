// SPDX-License-Identifier: Apache-2.0

/// \file fix.cc
/// \brief Deity fix-it utilities for planets and ships.

module;

import gb.entities;
import gb.presentation.empire_views;
import gb.services;
import std;

module commands;

namespace {

/**
 * @brief Apply or inspect deity overrides on the current planet.
 */
bool fix_planet(GB::commands::CommandArgs& args, GameObj& g) {
  if (g.level() != ScopeLevel::LEVEL_PLAN) {
    g.out << "Change scope to the planet first.\n";
    return false;
  }

  const std::string_view prop = args.word("property");
  std::optional<int> opt_val;
  if (!args.exhausted()) {
    opt_val = args.integer<int>("value");
  }
  args.expect_end();

  std::optional<GB::presentation::FixResult> result;
  g.entity_manager.mutate_planet(g.snum(), g.pnum(), [&](Planet& p) {
    auto make_res = [&](std::string_view prop_name, double val) {
      result = GB::presentation::FixResult{
          .target = GB::presentation::FixTarget::Planet,
          .property = std::string(prop_name),
          .display_property = std::string(prop_name),
          .value = val,
      };
    };
    if (prop == "xpos") {
      if (opt_val) {
        p.set_system_coordinates(
            {static_cast<double>(*opt_val), p.system_coordinates().y});
      }
      make_res("xpos", p.system_coordinates().x);
      return;
    }
    if (prop == "ypos") {
      if (opt_val) {
        p.set_system_coordinates(
            {p.system_coordinates().x, static_cast<double>(*opt_val)});
      }
      make_res("ypos", p.system_coordinates().y);
      return;
    }
    if (prop == "rtemp") {
      if (opt_val) p.set_rtemp(Temperature::clamped(*opt_val));
      make_res("rtemp", p.rtemp().as_double());
      return;
    }
    if (prop == "temperature") {
      if (opt_val) p.set_temp(Temperature::clamped(*opt_val));
      make_res("temperature", p.temp().as_double());
      return;
    }
    if (prop == "toxic") {
      if (opt_val) p.set_toxic(Percentage::clamped(*opt_val));
      make_res("toxic", p.toxic().as_double());
      return;
    }
    if (const auto cond = parse_condition(prop)) {
      if (opt_val) p.set_condition(*cond, Percentage::clamped(*opt_val));
      make_res(to_string(*cond), p.conditions(*cond).as_double());
      return;
    }

    g.out << "No such option for 'fix planet'.\n";
  });
  if (!result) {
    return false;
  }
  g.present(*result);
  return true;
}

/**
 * @brief Apply or inspect deity overrides on the current ship.
 */
bool fix_ship(GB::commands::CommandArgs& args, GameObj& g) {
  if (g.level() != ScopeLevel::LEVEL_SHIP) {
    g.out << "Change scope to the ship you wish to fix.\n";
    return false;
  }

  const std::string_view prop = args.word("property");
  std::optional<int> opt_val;
  if (prop == "dead") {
    args.expect_end();
  } else if (!args.exhausted()) {
    opt_val = args.integer<int>("value");
    args.expect_end();
  }

  std::optional<GB::presentation::FixResult> result;
  double mass_delta = 0.0;
  g.entity_manager.mutate_ship(g.shipno(), [&](Ship& s) {
    const double old_mass = s.mass();
    auto make_res = [&](std::string_view prop_name,
                        std::string_view display_prop, double val) {
      result = GB::presentation::FixResult{
          .target = GB::presentation::FixTarget::Ship,
          .property = std::string(prop_name),
          .display_property = std::string(display_prop),
          .value = val,
      };
    };
    if (prop == "fuel") {
      if (opt_val) s.admin_override_fuel(*opt_val);
      make_res("fuel", "fuel", s.fuel());
    } else if (prop == "max_fuel") {
      if (opt_val) s.admin_override_max_fuel(*opt_val);
      make_res("max_fuel", "fuel", s.max_fuel());
    } else if (prop == "destruct") {
      if (opt_val) s.admin_override_destruct(*opt_val);
      make_res("destruct", "destruct", s.destruct());
    } else if (prop == "resource") {
      if (opt_val) s.admin_override_resource(*opt_val);
      make_res("resource", "resource", s.resource());
    } else if (prop == "damage") {
      if (opt_val) s.admin_override_damage(*opt_val);
      make_res("damage", "damage", s.damage().as_double());
    } else if (prop == "dead") {
      const std::string label = std::format("{}", s);
      s.admin_destroy();
      g.entity_manager.destroy_ship(s);
      result = GB::presentation::FixResult{
          .target = GB::presentation::FixTarget::Ship,
          .property = "dead",
          .display_property = "dead",
          .ship_destroyed = true,
          .ship_label = label,
      };
    } else {
      g.out << "No such option for 'fix ship'.\n";
    }
    if (s.alive()) {
      mass_delta = s.mass() - old_mass;
    }
  });
  if (result && !result->ship_destroyed) {
    g.entity_manager.propagate_carried_mass_delta(
        *g.entity_manager.peek_ship(g.shipno()), mass_delta);
  }
  if (!result) {
    return false;
  }
  g.present(*result);
  return true;
}

}  // namespace

namespace GB::commands {

/** Deity fix-it utilities */
bool fix(CommandArgs args, GameObj& g) {
  if (args.accept("planet")) {
    return fix_planet(args, g);
  }
  if (args.accept("ship")) {
    return fix_ship(args, g);
  }
  g.out << "Fix what?\n";
  return false;
}

const CommandDescriptor fix_cmd{
    .name = "fix",
    .roles = {.god_only = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 3,
    .max_args = 4,
    .syntax = "fix <planet|ship> <property> [<value>]",
    .description = "Deity fix-it utilities for planets and ships",
    .handler = &fix,
};

}  // namespace GB::commands
