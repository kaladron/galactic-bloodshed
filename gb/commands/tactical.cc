// SPDX-License-Identifier: Apache-2.0

/// \file tactical.cc
/// \brief Tactical combat reporting command
///
/// Tactical reports show firing solutions, hit probabilities, and target
/// information for combat scenarios. Unlike other reports, tactical requires
/// collecting all ships and planets in range to calculate distance-based
/// firing solutions.

module;

import gb.entities;
import gb.mechanics;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace {

using GB::presentation::TacticalPlanetHeader;
using GB::presentation::TacticalPlanetTargetRow;
using GB::presentation::TacticalReportEntry;
using GB::presentation::TacticalShipHeader;
using GB::presentation::TacticalShipTargetRow;
using GB::presentation::TacticalTargetEntry;
using GB::presentation::TacticalViewModel;

struct TacticalParams {
  double tech = 0.0;
  double weapon_range = 0.0;
  damage_t damage = 0;
  bool fev = false;
  speed_t fspeed = 0;
  guntype_t caliber = guntype_t::MEDIUM;
  bool laser_focused = false;
};

struct TacticalContext {
  std::string shiplist;
  bool enemies_only = false;
  std::optional<player_t>
      filter_player;  // Filter by player number (nullopt = no filter)
};

class TacticalItem {
protected:
  const UniverseCoordinates coords_;

public:
  explicit TacticalItem(UniverseCoordinates coords) : coords_(coords) {}
  virtual ~TacticalItem() = default;

  // Non-copyable and non-movable (polymorphic base class with unique ownership)
  TacticalItem(const TacticalItem&) =
      delete ("TacticalItem is a polymorphic non-copyable item");
  TacticalItem& operator=(const TacticalItem&) =
      delete ("TacticalItem is a polymorphic non-copyable item");
  TacticalItem(TacticalItem&&) =
      delete ("TacticalItem is a polymorphic non-movable item");
  TacticalItem& operator=(TacticalItem&&) =
      delete ("TacticalItem is a polymorphic non-movable item");

  [[nodiscard]] UniverseCoordinates coordinates() const {
    return coords_;
  }

  [[nodiscard]] virtual std::optional<shipnum_t> ship_number() const {
    return std::nullopt;
  }

  [[nodiscard]] virtual std::optional<std::pair<starnum_t, planetnum_t>>
  planet_id() const {
    return std::nullopt;
  }

  virtual void populate_header(TacticalReportEntry& entry, GameObj& g,
                               player_t player_num,
                               const TacticalParams& params) const = 0;

  virtual std::optional<TacticalTargetEntry>
  build_target_entry(GameObj& g, TacticalContext& ctx, const Race& race,
                     double dist, const TacticalParams& firer) const = 0;

  [[nodiscard]] virtual TacticalParams
  get_tactical_params(const Race&) const = 0;

  [[nodiscard]] virtual bool
  should_report_tactical(const ScopeContext& viewer) const = 0;

  TacticalReportEntry build_report_entry(
      GameObj& g, TacticalContext& ctx, const Race& race,
      const std::vector<std::unique_ptr<TacticalItem>>& items,
      const TacticalParams& params, std::flat_set<shipnum_t>& ship_ids,
      std::flat_set<std::pair<starnum_t, planetnum_t>>& planet_ids) const;
};

class ShipTacticalItem : public TacticalItem {
  const Ship* ship_;

public:
  explicit ShipTacticalItem(const Ship* ship)
      : TacticalItem(ship->coordinates()), ship_(ship) {}

  [[nodiscard]] std::optional<shipnum_t> ship_number() const override {
    return ship_->number();
  }

  void populate_header(TacticalReportEntry& entry, GameObj& g,
                       player_t player_num,
                       const TacticalParams& params) const override;

  std::optional<TacticalTargetEntry>
  build_target_entry(GameObj& g, TacticalContext& ctx, const Race& race,
                     double dist, const TacticalParams& firer) const override;

  [[nodiscard]] TacticalParams
  get_tactical_params(const Race& race) const override;

  [[nodiscard]] bool
  should_report_tactical(const ScopeContext& viewer) const override;
};

class PlanetTacticalItem : public TacticalItem {
  const Planet* planet_;

public:
  PlanetTacticalItem(const Planet* planet, UniverseCoordinates coords)
      : TacticalItem(coords), planet_(planet) {}

  [[nodiscard]] std::optional<std::pair<starnum_t, planetnum_t>>
  planet_id() const override {
    return std::pair{planet_->star_id(), planet_->planet_order()};
  }

  void populate_header(TacticalReportEntry& entry, GameObj& g,
                       player_t player_num,
                       const TacticalParams& params) const override;

  std::optional<TacticalTargetEntry>
  build_target_entry(GameObj& g, TacticalContext& ctx, const Race& race,
                     double dist, const TacticalParams& firer) const override;

  [[nodiscard]] TacticalParams
  get_tactical_params(const Race& race) const override;

  [[nodiscard]] bool
  should_report_tactical(const ScopeContext& viewer) const override;
};

/* Add a ship to the tactical item list if not already present */
void add_tactical_ship(std::vector<std::unique_ptr<TacticalItem>>& items,
                       const Ship* ship) {
  for (const auto& existing : items) {
    if (existing->ship_number() == ship->number()) {
      return;
    }
  }
  items.push_back(std::make_unique<ShipTacticalItem>(ship));
}

void plan_get_tactical_items(GameObj& g,
                             std::vector<std::unique_ptr<TacticalItem>>& items,
                             player_t, starnum_t snum, planetnum_t pnum) {
  const auto* star = g.entity_manager.peek_star(snum);

  const auto* planet = g.entity_manager.peek_planet(snum, pnum);

  // Add planet to tactical list
  items.push_back(std::make_unique<PlanetTacticalItem>(
      planet, planet->absolute_coordinates(*star)));

  if (g.scope_context().can_see_planet(*planet)) {
    for (const Ship& ship :
         ShipList::readonly_on_planet(g.entity_manager, PlanetId{snum, pnum})) {
      add_tactical_ship(items, &ship);
    }
  }
}

void star_get_tactical_items(GameObj& g,
                             std::vector<std::unique_ptr<TacticalItem>>& items,
                             player_t player_num, starnum_t snum) {
  const auto* star = g.entity_manager.peek_star(snum);

  if (g.scope_context().can_see_star(*star)) {
    for (const Ship& ship :
         ShipList::readonly_in_star(g.entity_manager, snum)) {
      add_tactical_ship(items, &ship);
    }

    for (const auto& planet :
         PlanetList::readonly(g.entity_manager, snum, *star)) {
      plan_get_tactical_items(g, items, player_num, snum,
                              planet.planet_order());
    }
  }
}

TacticalReportEntry TacticalItem::build_report_entry(
    GameObj& g, TacticalContext& ctx, const Race& race,
    const std::vector<std::unique_ptr<TacticalItem>>& items,
    const TacticalParams& params, std::flat_set<shipnum_t>& ship_ids,
    std::flat_set<std::pair<starnum_t, planetnum_t>>& planet_ids) const {
  TacticalReportEntry entry{};
  populate_header(entry, g, g.player(), params);
  if (auto snum = ship_number(); snum.has_value()) {
    ship_ids.insert(*snum);
  }
  if (auto pid = planet_id(); pid.has_value()) {
    planet_ids.insert(*pid);
  }

  for (const auto& target : items) {
    if (target.get() == this) continue;

    const double dist = coords_.distance_to(target->coordinates());
    if (dist > params.weapon_range) continue;

    if (auto target_row =
            target->build_target_entry(g, ctx, race, dist, params)) {
      entry.targets.push_back(std::move(*target_row));
      if (auto snum = target->ship_number(); snum.has_value()) {
        ship_ids.insert(*snum);
      }
      if (auto pid = target->planet_id(); pid.has_value()) {
        planet_ids.insert(*pid);
      }
    }
  }

  return entry;
}

void ShipTacticalItem::populate_header(TacticalReportEntry& entry, GameObj& g,
                                       player_t,
                                       const TacticalParams& params) const {
  const auto& s = *ship_;
  std::optional<Coordinates> landed_coords{std::nullopt};
  if (const auto* landed = std::get_if<Landed>(&s.location())) {
    landed_coords = landed->sector;
  }

  entry.ship_header = TacticalShipHeader{
      .number = s.number(),
      .type_letter = s.type_letter(),
      .active = s.active(),
      .name = s.name(),
      .tech = s.tech(),
      .battery_summary = s.battery_summary(),
      .armor = s.armor(),
      .size = s.size(),
      .destruct = s.destruct(),
      .fuel = s.fuel(),
      .damage = s.damage(),
      .fspeed = params.fspeed,
      .evade = params.fev,
      .orbits = dispshiploc(g.entity_manager, s),
      .landed_coords = landed_coords,
      .radiation = s.rad(),
  };
}

bool is_valid_ship_target(const Ship& s, const GameObj& g,
                          const TacticalContext& ctx, const Race& race) {
  if (ctx.filter_player.has_value() && s.owner() != *ctx.filter_player) {
    return false;
  }
  if (!ctx.shiplist.empty() && !listed(s.type(), ctx.shiplist)) {
    return false;
  }
  if (!g.god() && s.owner() == g.player() &&
      s.is_authorized_for(g.governor())) {
    return false;
  }
  if (!is_ship_visible_to(s, g.scope_context(), true)) {
    return false;
  }
  if (ctx.enemies_only && race.is_allied_with(s.owner())) {
    return false;
  }
  return true;
}

std::optional<TacticalTargetEntry>
ShipTacticalItem::build_target_entry(GameObj& g, TacticalContext& ctx,
                                     const Race& race, double dist,
                                     const TacticalParams& firer) const {
  const auto& s = *ship_;
  if (!is_valid_ship_target(s, g, ctx, race)) {
    return std::nullopt;
  }

  // Calculate target ship's evasion and speed (only if moving and active)
  bool tev = false;
  speed_t tspeed = 0;
  if ((s.has_destination() || s.navigation_course().has_value()) &&
      std::holds_alternative<Spaceborne>(s.location()) && s.active()) {
    tspeed = s.speed();
    tev = s.protect().evade;
  }

  // Calculate combat parameters using firer's data and target's data
  ship_size_t body = s.size();
  auto defense = getdefense(g.entity_manager, s);
  auto [prob, factor] =
      hit_odds(dist, firer.tech, firer.damage, firer.fev, tev, firer.fspeed,
               tspeed, body, firer.caliber, defense);

  if (firer.laser_focused) {
    prob = quadratic_hit_odds(prob);
  }

  const char relation_indicator = race.is_at_war_with(s.owner())   ? '-'
                                  : race.is_allied_with(s.owner()) ? '+'
                                                                   : ' ';
  std::optional<Coordinates> landed_coords{std::nullopt};
  if (const auto* landed = std::get_if<Landed>(&s.location())) {
    landed_coords = landed->sector;
  }

  return TacticalTargetEntry{
      .ship =
          TacticalShipTargetRow{
              .number = s.number(),
              .relation_indicator = relation_indicator,
              .owner = s.owner(),
              .governor = s.governor(),
              .type_letter = s.type_letter(),
              .name = s.name(),
              .distance = dist,
              .range_50_pct = factor,
              .size = body,
              .speed = tspeed,
              .evade = tev,
              .hit_prob = prob,
              .damage = s.damage(),
              .landed_coords = landed_coords,
              .active = s.active(),
          },
  };
}

TacticalParams ShipTacticalItem::get_tactical_params(const Race&) const {
  const auto& s = *ship_;
  TacticalParams params{
      .tech = s.tech(),
      .weapon_range = s.gun_range(),
      .damage = s.damage(),
      .caliber = s.current_caliber(),
      .laser_focused = (s.is_laser_on() && s.focus()),
  };

  if ((s.has_destination() || s.navigation_course().has_value()) &&
      std::holds_alternative<Spaceborne>(s.location()) && s.active()) {
    params.fspeed = s.speed();
    params.fev = s.protect().evade;
  }

  return params;
}

bool ShipTacticalItem::should_report_tactical(
    const ScopeContext& viewer) const {
  const auto& s = *ship_;
  return s.alive() && viewer.can_command_ship(s) &&
         viewer.can_see(s.has_sight());
}

void PlanetTacticalItem::populate_header(TacticalReportEntry& entry, GameObj& g,
                                         player_t player_num,
                                         const TacticalParams& params) const {
  const auto& p = *planet_;
  const auto* star = g.entity_manager.peek_star(p.star_id());

  const auto& col = p.colony(player_num);
  entry.planet_header = TacticalPlanetHeader{
      .planet_name = star->get_planet_name(p.planet_order()),
      .tech = params.tech,
      .guns = col.guns(),
      .destruct = col.commodity(CommodType::DESTRUCT),
      .fuel = col.commodity(CommodType::FUEL),
  };
}

std::optional<TacticalTargetEntry>
PlanetTacticalItem::build_target_entry(GameObj& g, TacticalContext&,
                                       const Race&, double dist,
                                       const TacticalParams&) const {
  const auto& p = *planet_;
  const auto* star = g.entity_manager.peek_star(p.star_id());

  return TacticalTargetEntry{
      .planet =
          TacticalPlanetTargetRow{
              .planet_name = star->get_planet_name(p.planet_order()),
              .distance = dist,
          },
  };
}

TacticalParams PlanetTacticalItem::get_tactical_params(const Race& race) const {
  return TacticalParams{
      .tech = race.tech(),
      .weapon_range = race.gun_range(),
  };
}

bool PlanetTacticalItem::should_report_tactical(
    const ScopeContext& viewer) const {
  return viewer.can_see(planet_->colony(viewer.player).has_sectors());
}

void generate_tactical_reports(
    GameObj& g, TacticalContext& ctx,
    const std::vector<std::unique_ptr<TacticalItem>>& items) {
  const auto* race = g.entity_manager.peek_race(g.player());

  TacticalViewModel vm{};
  std::flat_set<shipnum_t> ship_ids;
  std::flat_set<std::pair<starnum_t, planetnum_t>> planet_ids;

  const auto viewer = g.scope_context();
  for (const auto& item : items) {
    if (!item->should_report_tactical(viewer)) {
      continue;
    }
    TacticalParams params = item->get_tactical_params(*race);
    vm.entries.push_back(item->build_report_entry(g, ctx, *race, items, params,
                                                  ship_ids, planet_ids));
  }

  GB::presentation::SightContext sight{};
  for (shipnum_t id : ship_ids) {
    const auto* s = g.entity_manager.peek_ship(id);
    if (auto sv = GB::presentation::project_ship_view(
            g.entity_manager, g.scope_context(), *s, &sight);
        sv.has_value()) {
      vm.ships.push_back(std::move(*sv));
    }
  }
  for (const auto& [snum, pnum] : planet_ids) {
    vm.planets.push_back(GB::presentation::project_planet_view(
        g.entity_manager, g.scope_context(), snum, pnum));
  }

  g.present(vm);
}

void collect_ship_area_items(GameObj& g,
                             std::vector<std::unique_ptr<TacticalItem>>& items,
                             const Ship& ship) {
  add_tactical_ship(items, &ship);
  if (const auto frame = unberthed_frame(ship.location())) {
    std::visit(overloaded{
                   [](const DeepSpace&) {},
                   [&](const InStar& in_star) {
                     star_get_tactical_items(g, items, g.player(),
                                             in_star.star);
                   },
                   [&](const OrbitingPlanet& orbiting) {
                     plan_get_tactical_items(g, items, g.player(),
                                             orbiting.planet.star(),
                                             orbiting.planet.planet());
                   },
               },
               *frame);
  }
}

bool is_ship_number_arg(std::string_view arg) {
  return arg.front() == '#' ||
         std::isdigit(static_cast<unsigned char>(arg.front()));
}

bool parse_tactical_filter_arg(std::string_view arg, TacticalContext& ctx) {
  if (std::isdigit(static_cast<unsigned char>(arg.front()))) {
    auto res = parse_int<player_t::value_type>(arg);
    if (!res || *res < 1) {
      return false;
    }
    ctx.filter_player = player_t{*res};
    return true;
  }
  ctx.shiplist = std::string(arg);
  return true;
}

std::optional<shipnum_t::value_type> parse_ship_arg(std::string_view arg_sv) {
  while (arg_sv.starts_with('#')) {
    arg_sv.remove_prefix(1);
  }
  return parse_int<shipnum_t::value_type>(arg_sv);
}

bool collect_single_explicit_ship_tactical(
    std::string_view arg, GameObj& g,
    std::vector<std::unique_ptr<TacticalItem>>& items) {
  const auto raw_shipno = parse_ship_arg(arg);
  if (!raw_shipno) {
    g.out << std::format("tactical: invalid ship argument {}\n", arg);
    return false;
  }
  const shipnum_t shipno{*raw_shipno};
  std::optional<const Ship&> ship;
  if (*raw_shipno >= 1) {
    ship = g.entity_manager.find_ship(shipno);
  }
  if (!ship || !ship->alive() || !g.scope_context().owns_ship(*ship)) {
    g.out << std::format("tactical: no such ship #{} \n", shipno);
    return false;
  }
  collect_ship_area_items(g, items, *ship);
  return true;
}

bool collect_explicit_ships_tactical(
    GB::commands::CommandArgs args, GameObj& g, TacticalContext& ctx,
    std::vector<std::unique_ptr<TacticalItem>>& items) {
  const std::string_view first = args.word("ship");
  const auto second = args.next();
  if (second && args.exhausted() && second->front() != '#') {
    if (!parse_tactical_filter_arg(*second, ctx)) {
      g.out << "No such player.\n";
      return false;
    }
    return collect_single_explicit_ship_tactical(first, g, items);
  }

  if (!collect_single_explicit_ship_tactical(first, g, items)) {
    return false;
  }
  if (second && !collect_single_explicit_ship_tactical(*second, g, items)) {
    return false;
  }
  while (const auto arg = args.next()) {
    if (!collect_single_explicit_ship_tactical(*arg, g, items)) {
      return false;
    }
  }
  return true;
}

bool collect_scoped_tactical_items(
    GameObj& g, std::vector<std::unique_ptr<TacticalItem>>& items) {
  switch (g.level()) {
    case ScopeLevel::LEVEL_UNIV:
      std::unreachable();
    case ScopeLevel::LEVEL_PLAN:
      plan_get_tactical_items(g, items, g.player(), g.snum(), g.pnum());
      return true;
    case ScopeLevel::LEVEL_STAR:
      star_get_tactical_items(g, items, g.player(), g.snum());
      return true;
    case ScopeLevel::LEVEL_SHIP: {
      const auto& scoped_ship = *g.entity_manager.peek_ship(g.shipno());
      collect_ship_area_items(g, items, scoped_ship);
      return true;
    }
  }
  return false;
}

}  // namespace

namespace GB::commands {
bool tactical(CommandArgs args, GameObj& g) {
  TacticalContext ctx;
  std::vector<std::unique_ptr<TacticalItem>> items;

  if (const auto first = args.peek()) {
    if (is_ship_number_arg(*first)) {
      if (!collect_explicit_ships_tactical(args, g, ctx, items)) {
        return false;
      }
      generate_tactical_reports(g, ctx, items);
      return true;
    }
    ctx.shiplist = std::string{args.word("shiptype")};
    if (const auto filter = args.next()) {
      args.expect_end();
      if (!parse_tactical_filter_arg(*filter, ctx)) {
        g.out << "No such player.\n";
        return false;
      }
    }
  }

  if (!collect_scoped_tactical_items(g, items)) {
    return false;
  }

  generate_tactical_reports(g, ctx, items);
  return true;
}

const CommandDescriptor tactical_cmd{
    .name = "tactical",
    .roles = {},
    .scopes = {.star = true, .planet = true, .ship = true},
    .ap = APCost::free(),
    .min_args = 1,
    .syntax = "tactical [<#ship|shiptype>] [<race>]",
    .description =
        "Report on tactical combat capabilities and firing solutions",
    .handler = &tactical,
};

}  // namespace GB::commands
