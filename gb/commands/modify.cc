// SPDX-License-Identifier: Apache-2.0

/// \file modify.cc
/// \brief Factory ship blueprint attribute modification command.

module;

import gb.entities;
import gb.mechanics;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace {

std::optional<ShipToggleAttr> parse_toggle_attr(std::string_view name) {
  static constexpr std::array<std::pair<std::string_view, ShipToggleAttr>, 3>
      table{{
          {"mount", ShipToggleAttr::Mount},
          {"hyperdrive", ShipToggleAttr::Hyperdrive},
          {"laser", ShipToggleAttr::Laser},
      }};
  for (const auto& [key, val] : table) {
    if (name == key) {
      return val;
    }
  }
  return std::nullopt;
}

std::optional<ShipScalarAttr> parse_scalar_attr(std::string_view name) {
  static constexpr std::array<std::pair<std::string_view, ShipScalarAttr>, 8>
      table{{
          {"armor", ShipScalarAttr::Armor},
          {"crew", ShipScalarAttr::Crew},
          {"cargo", ShipScalarAttr::Cargo},
          {"resource", ShipScalarAttr::Cargo},
          {"hangar", ShipScalarAttr::Hangar},
          {"fuel", ShipScalarAttr::Fuel},
          {"destruct", ShipScalarAttr::Destruct},
          {"speed", ShipScalarAttr::Speed},
      }};
  for (const auto& [key, val] : table) {
    if (name == key) {
      return val;
    }
  }
  return std::nullopt;
}

ShipSpecChange parse_battery_change(GB::commands::CommandArgs& args,
                                    BatterySlot slot) {
  const std::string_view prop = args.word("gun characteristic");
  if (prop == "strength") {
    const auto strength = args.non_negative<gun_count_t>("strength");
    args.expect_end();
    return BatteryStrengthChange{.slot = slot, .strength = strength};
  }
  if (prop == "caliber") {
    const std::string_view cal_tok = args.word("caliber");
    const auto cal = parse_caliber_name(cal_tok);
    if (!cal) {
      throw GB::commands::UsageError(
          "Invalid caliber: expected light, medium, or heavy.\n");
    }
    args.expect_end();
    return BatteryCaliberChange{.slot = slot, .caliber = *cal};
  }
  throw GB::commands::UsageError(
      "Invalid gun characteristic: expected strength or caliber.\n");
}

ShipSpecChange parse_cew_change(GB::commands::CommandArgs& args) {
  const std::string_view prop = args.word("CEW option");
  if (prop != "strength" && prop != "range") {
    throw GB::commands::UsageError(
        "Invalid CEW option: expected strength or range.\n");
  }
  const auto attr = prop == "strength" ? CewAttr::Strength : CewAttr::Range;
  const auto value = args.non_negative<int>(prop);
  args.expect_end();
  return CewAttributeChange{.attr = attr, .value = value};
}

}  // namespace

namespace GB::commands {

ShipSpecChange parse_ship_spec_change(CommandArgs& args) {
  const std::string_view name = args.word("characteristic");
  if (const auto toggle = parse_toggle_attr(name)) {
    args.expect_end();
    return ToggleAttributeChange{.attr = *toggle};
  }
  if (const auto scalar = parse_scalar_attr(name)) {
    const auto value = args.non_negative<int>("value");
    args.expect_end();
    return ScalarAttributeChange{.attr = *scalar, .value = value};
  }
  if (name == "primary") {
    return parse_battery_change(args, BatterySlot::Primary);
  }
  if (name == "secondary") {
    return parse_battery_change(args, BatterySlot::Secondary);
  }
  if (name == "cew") {
    return parse_cew_change(args);
  }
  throw UsageError("Unknown characteristic.\n");
}

bool modify(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  const ShipSpecChange change = parse_ship_spec_change(args);

  const Ship& ship = *g.entity_manager.peek_ship(g.shipno());
  if (!g.check_commandable(ship)) {
    return false;
  }
  const auto* fac_view = ship.as<FactoryShip>();
  if (!fac_view) {
    g.out << "That is not a factory.\n";
    return false;
  }
  if (fac_view->on()) {
    g.out << "This factory is already online.\n";
    return false;
  }

  bool ok = false;
  g.entity_manager.mutate_ship(g.shipno(), [&](Ship& dirship) {
    auto res =
        modify_factory_attribute(*dirship.as<FactoryShip>(), *g.race, change);
    if (!res) {
      g.out << GB::presentation::format_factory_modify_error(res.error());
      return;
    }
    g.present(*res);
    ok = true;
  });
  return ok;
}

constexpr std::array<std::string_view, 1> modify_aliases{"mod"};

const CommandDescriptor modify_cmd{
    .name = "modify",
    .aliases = modify_aliases,
    .roles = {.no_guests = true},
    .scopes = AllowedScopes::ship_only(),
    .ap = APCost::free(),
    .min_args = 2,
    .max_args = 4,
    .syntax = "modify <characteristic> [<value>] [<extra>]",
    .description = "Modify ship specifications at a factory installation",
    .handler = &modify,
};

}  // namespace GB::commands
