// SPDX-License-Identifier: Apache-2.0

/// \file order.cc
/// \brief Handler for order command.

module;

import gb.entities;
import gb.mechanics;
import gb.presentation.navigation;
import gb.presentation.ship_ops;
import gb.services;
import std;

module commands;

namespace {

std::optional<SimpleShipOrder> parse_simple_order(std::string_view name) {
  static constexpr std::array<std::pair<std::string_view, SimpleShipOrder>, 6>
      table{{
          {"scatter", SimpleShipOrder::Scatter},
          {"switch", SimpleShipOrder::Switch},
          {"explosive", SimpleShipOrder::Explosive},
          {"radiative", SimpleShipOrder::Radiative},
          {"on", SimpleShipOrder::PowerOn},
          {"off", SimpleShipOrder::PowerOff},
      }};
  for (const auto& [key, val] : table) {
    if (name == key) {
      return val;
    }
  }
  return std::nullopt;
}

struct ToggleOrderSpec {
  ShipToggleOrderKind kind;
  std::optional<bool> default_when_omitted;
};

std::optional<ToggleOrderSpec> find_toggle_order(std::string_view name) {
  static constexpr std::array<std::pair<std::string_view, ToggleOrderSpec>, 6>
      table{{
          {"defense", {ShipToggleOrderKind::Defense, true}},
          {"jump", {ShipToggleOrderKind::Jump, true}},
          {"focus", {ShipToggleOrderKind::Focus, false}},
          {"evade", {ShipToggleOrderKind::Evade, std::nullopt}},
          {"bombard", {ShipToggleOrderKind::Bombard, std::nullopt}},
          {"retaliate", {ShipToggleOrderKind::Retaliate, std::nullopt}},
      }};
  for (const auto& [key, spec] : table) {
    if (name == key) {
      return spec;
    }
  }
  return std::nullopt;
}

bool parse_on_off(GB::commands::CommandArgs& args,
                  std::optional<bool> default_when_omitted) {
  if (args.exhausted()) {
    if (default_when_omitted) {
      return *default_when_omitted;
    }
    throw GB::commands::UsageError(
        "Missing setting: expected 'on' or 'off'.\n");
  }
  const std::string_view tok = args.word("setting");
  args.expect_end();
  if (tok == "on") {
    return true;
  }
  if (tok == "off") {
    return false;
  }
  throw GB::commands::UsageError("Invalid setting: expected 'on' or 'off'.\n");
}

// Validate against global speed_t bounds before constructing speed_t so values
// outside 0..9 hard-reject instead of silently clamping inside Bounded.
SpeedOrder parse_speed_order(GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    throw GB::commands::UsageError(
        "Specify a speed between 0 and 9 (or 'max').\n");
  }
  args.expect_end();
  if (*tok == "max") {
    return SpeedOrder{.target = MaxSpeed{}};
  }
  const auto res = parse_int<speed_t::value_type>(*tok);
  if (!res || *res < speed_t::min() || *res > speed_t::max()) {
    throw GB::commands::UsageError(
        "Specify a speed between 0 and 9 (or 'max').\n");
  }
  return SpeedOrder{.target = speed_t{*res}};
}

GunOrderTarget parse_gun_count_target(std::string_view tok) {
  if (tok == "max") {
    return MaxGuns{};
  }
  if (const auto res = GB::commands::parse_non_negative<gun_count_t>(tok)) {
    return *res;
  }
  throw GB::commands::UsageError(
      "Specify a nonnegative number of guns (or 'max').\n");
}

SalvoOrder parse_salvo_order(GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    throw GB::commands::UsageError(
        "Specify a nonnegative number of guns (or 'max').\n");
  }
  args.expect_end();
  return SalvoOrder{.target = parse_gun_count_target(*tok)};
}

BatteryOrder parse_battery_order(ActiveBattery mode,
                                 GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    return BatteryOrder{.mode = mode};
  }
  args.expect_end();
  return BatteryOrder{.mode = mode, .salvo = parse_gun_count_target(*tok)};
}

IntensityOrder parse_intensity_order(GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    throw GB::commands::UsageError("Specify an intensity between 0 and 100.\n");
  }
  args.expect_end();
  const auto pct = GB::commands::parse_percentage(*tok);
  if (!pct) {
    throw GB::commands::UsageError("Specify an intensity between 0 and 100.\n");
  }
  return IntensityOrder{.intensity = *pct};
}

LaserOrder parse_laser_order(GB::commands::CommandArgs& args) {
  const std::string_view mode = args.word("setting");
  if (mode == "off") {
    args.expect_end();
    return LaserOrder{.strength = 0};
  }
  if (mode != "on") {
    throw GB::commands::UsageError(
        "Invalid setting: expected 'on' or 'off'.\n");
  }
  if (args.exhausted()) {
    return LaserOrder{.strength = 0};
  }
  const auto strength = args.positive<weapon_power_t>("laser strength");
  args.expect_end();
  return LaserOrder{.strength = strength};
}

TriggerOrder parse_trigger_order(GB::commands::CommandArgs& args) {
  if (args.exhausted()) {
    return TriggerOrder{.radius = 0};
  }
  const auto radius = args.non_negative<weapon_range_t>("trigger radius");
  args.expect_end();
  return TriggerOrder{.radius = radius};
}

std::optional<ShipOrder> try_parse_ship_order(std::string_view subcmd,
                                              GB::commands::CommandArgs& args) {
  if (const auto simple = parse_simple_order(subcmd)) {
    args.expect_end();
    return *simple;
  }
  if (const auto toggle = find_toggle_order(subcmd)) {
    return ShipToggleOrder{
        .kind = toggle->kind,
        .enabled = parse_on_off(args, toggle->default_when_omitted),
    };
  }
  if (subcmd == "speed") {
    return parse_speed_order(args);
  }
  if (subcmd == "salvo") {
    return parse_salvo_order(args);
  }
  if (subcmd == "primary") {
    return parse_battery_order(PRIMARY, args);
  }
  if (subcmd == "secondary") {
    return parse_battery_order(SECONDARY, args);
  }
  if (subcmd == "intensity") {
    return parse_intensity_order(args);
  }
  if (subcmd == "laser") {
    return parse_laser_order(args);
  }
  if (subcmd == "trigger") {
    return parse_trigger_order(args);
  }
  return std::nullopt;
}

}  // namespace

namespace GB::commands {
bool order(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  if (args.remaining() <= 1) {
    g.present(ShipOrdersHeader{});
    const std::string_view filter =
        args.exhausted() ? std::string_view{"*"} : args.word("ship");
    GB::presentation::SightContext sight;
    for (const Ship& ship : ScopedCommandableShips::readonly(g, filter)) {
      g.present(query_ship_order(g.entity_manager, ship));
      if (g.ui_mode() == UiMode::JSON) {
        if (auto sv = GB::presentation::project_ship_view(
                g.entity_manager, g.scope_context(), ship, &sight)) {
          g.out.append_json(GB::presentation::render_json_ship_view(*sv));
        }
      }
    }
    return true;
  }

  const std::string_view ship_filter = args.word("ship");
  const std::string_view subcmd = args.word("order");
  const auto parsed_order = try_parse_ship_order(subcmd, args);

  g.present(ShipOrdersHeader{});
  for (auto ship_handle : ScopedCommandableShips(g, ship_filter)) {
    Ship& ship = *ship_handle;
    auto res = parsed_order ? give_orders(g.entity_manager, g.scope_context(),
                                          *parsed_order, ship)
                            : give_orders(g.entity_manager, g.scope_context(),
                                          argv, ship);
    if (res) {
      g.present(*res);
    } else {
      g.out << GB::presentation::format_order_error(res.error());
    }
    g.present(query_ship_order(g.entity_manager, ship));
  }
  return true;
}

const CommandDescriptor order_cmd{
    .name = "order",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .syntax = "order [<ship> [<order> [<args>]]]",
    .description = "Give standing orders to ships or view ship orders",
    .handler = &order,
};

}  // namespace GB::commands
