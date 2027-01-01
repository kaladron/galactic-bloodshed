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

// Parse via speed_t::try_from so values outside 0..9 report UsageError.
ShipOrder parse_speed_order(GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    throw GB::commands::UsageError(
        "Specify a speed between 0 and 9 (or 'max').\n");
  }
  args.expect_end();
  if (*tok == "max") {
    return SpeedOrder{.target = MaxSpeed{}};
  }
  const auto speed = parse_int<speed_t::value_type>(*tok).and_then(
      [](speed_t::value_type v) { return speed_t::try_from(v); });
  if (!speed) {
    throw GB::commands::UsageError(
        "Specify a speed between 0 and 9 (or 'max').\n");
  }
  return SpeedOrder{.target = *speed};
}

// Parse via gun_count_t::try_from so values above 10000 report UsageError.
GunOrderTarget parse_gun_count_target(std::string_view tok) {
  if (tok == "max") {
    return MaxGuns{};
  }
  const auto parsed =
      GB::commands::parse_non_negative<gun_count_t::value_type>(tok);
  if (!parsed) {
    throw GB::commands::UsageError(
        "Specify a nonnegative number of guns (or 'max').\n");
  }
  if (const auto count = gun_count_t::try_from(*parsed)) {
    return *count;
  }
  throw GB::commands::UsageError(
      std::format("Specify a number of guns between 0 and {} (or 'max').\n",
                  gun_count_t::max()));
}

ShipOrder parse_salvo_order(GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    throw GB::commands::UsageError(
        "Specify a nonnegative number of guns (or 'max').\n");
  }
  args.expect_end();
  return SalvoOrder{.target = parse_gun_count_target(*tok)};
}

ShipOrder parse_battery_order(ActiveBattery mode,
                              GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    return BatteryOrder{.mode = mode};
  }
  args.expect_end();
  return BatteryOrder{.mode = mode, .salvo = parse_gun_count_target(*tok)};
}

ShipOrder parse_primary_order(GB::commands::CommandArgs& args) {
  return parse_battery_order(PRIMARY, args);
}

ShipOrder parse_secondary_order(GB::commands::CommandArgs& args) {
  return parse_battery_order(SECONDARY, args);
}

ShipOrder parse_intensity_order(GB::commands::CommandArgs& args) {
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

ShipOrder parse_laser_order(GB::commands::CommandArgs& args) {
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

ShipOrder parse_trigger_order(GB::commands::CommandArgs& args) {
  if (args.exhausted()) {
    return TriggerOrder{.radius = 0};
  }
  const auto radius = args.non_negative<weapon_range_t>("trigger radius");
  args.expect_end();
  return TriggerOrder{.radius = radius};
}

std::optional<shipnum_t>
parse_optional_ship_target(GB::commands::CommandArgs& args) {
  if (args.exhausted()) {
    return std::nullopt;
  }
  const std::string_view tok = args.word("target ship");
  args.expect_end();
  const auto target = string_to_shipnum(tok);
  if (!target) {
    throw GB::commands::UsageError("Invalid target ship.\n");
  }
  return *target;
}

ShipOrder parse_impact_order(GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    throw GB::commands::UsageError("Usage: order <ship> impact <x>,<y>\n");
  }
  args.expect_end();
  const auto coords = Coordinates::parse(*tok);
  if (!coords) {
    throw GB::commands::UsageError("Usage: order <ship> impact <x>,<y>\n");
  }
  return ImpactOrder{.coords = *coords};
}

ShipOrder parse_protect_order(GB::commands::CommandArgs& args) {
  return ProtectOrder{.target = parse_optional_ship_target(args)};
}

ShipOrder parse_navigate_order(GB::commands::CommandArgs& args) {
  if (args.exhausted()) {
    return NavigateOrder{};
  }
  if (args.accept("off")) {
    args.expect_end();
    return NavigateOrder{};
  }
  const auto bearing = args.integer<bearing_t::value_type>("bearing");
  const auto turns = args.integer<std::uint32_t>("turns");
  args.expect_end();
  if (turns == 0) {
    return NavigateOrder{};
  }
  return NavigateOrder{
      .course = NavigateCourse{.bearing = bearing_t{bearing}, .turns = turns},
  };
}

ShipOrder parse_destination_order(GB::commands::CommandArgs& args) {
  const std::string_view target = args.word("destination");
  args.expect_end();
  return DestinationOrder{.target = std::string{target}};
}

ShipOrder parse_merchant_order(GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    throw GB::commands::UsageError("Bad route number.\n");
  }
  args.expect_end();
  if (*tok == "off") {
    return MerchantOrder{};
  }
  const auto route = parse_int<int>(*tok);
  if (!route || *route < 1 || *route > MAX_ROUTES) {
    throw GB::commands::UsageError("Bad route number.\n");
  }
  return MerchantOrder{.route = *route};
}

ShipOrder parse_move_order(GB::commands::CommandArgs& args) {
  if (args.exhausted()) {
    return MoveOrder{.sequence = "5"};
  }
  const std::string_view seq = args.word("move sequence");
  args.expect_end();
  return MoveOrder{.sequence = std::string{seq}};
}

ShipOrder parse_transport_order(GB::commands::CommandArgs& args) {
  return TransportOrder{.target = parse_optional_ship_target(args)};
}

ShipOrder parse_aim_order(GB::commands::CommandArgs& args) {
  const auto tok = args.next();
  if (!tok) {
    throw GB::commands::UsageError("Error in destination.\n");
  }
  args.expect_end();
  return AimOrder{.target = std::string{*tok}};
}

using ShipOrderParser = ShipOrder (*)(GB::commands::CommandArgs&);

ShipOrder parse_ship_order(std::string_view subcmd,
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
  static constexpr std::array<std::pair<std::string_view, ShipOrderParser>, 15>
      table{{
          {"speed", &parse_speed_order},
          {"salvo", &parse_salvo_order},
          {"primary", &parse_primary_order},
          {"secondary", &parse_secondary_order},
          {"intensity", &parse_intensity_order},
          {"laser", &parse_laser_order},
          {"trigger", &parse_trigger_order},
          {"impact", &parse_impact_order},
          {"protect", &parse_protect_order},
          {"navigate", &parse_navigate_order},
          {"destination", &parse_destination_order},
          {"merchant", &parse_merchant_order},
          {"move", &parse_move_order},
          {"transport", &parse_transport_order},
          {"aim", &parse_aim_order},
      }};
  for (const auto& [key, parser] : table) {
    if (subcmd == key) {
      return parser(args);
    }
  }
  throw GB::commands::UsageError(std::format("Unknown order '{}'.\n", subcmd));
}

}  // namespace

namespace GB::commands {
bool order(CommandArgs args, GameObj& g) {
  if (!args.has_at_least(2)) {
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
  const ShipOrder parsed_order = parse_ship_order(subcmd, args);

  g.present(ShipOrdersHeader{});
  for (auto ship_handle : ScopedCommandableShips(g, ship_filter)) {
    Ship& ship = *ship_handle;
    auto res =
        give_orders(g.entity_manager, g.scope_context(), parsed_order, ship);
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
