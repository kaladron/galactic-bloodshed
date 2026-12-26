// SPDX-License-Identifier: Apache-2.0

/// \file survey.cc
/// \brief Detailed survey of planet, sector, or star.

module;

import gb.entities;
import gb.mechanics;
import gb.presentation.planet_views;
import gb.services;
import std;

module commands;

namespace {

struct SurveyRequest {
  Place where;
  bool all_sectors{false};
  std::string range_arg;
};

// Helper: Parse survey arguments and determine location
std::optional<SurveyRequest>
parse_survey_location(GB::commands::CommandArgs args, GameObj& g) {
  const auto target = args.next();
  if (!target) {
    // No args - use current scope
    return SurveyRequest{
        .where = g.place(),
    };
  }

  const char c = target->front();
  const bool is_range =
      std::isdigit(static_cast<unsigned char>(c)) && target->contains(',');
  const bool is_all = c == '-';
  if (is_range || is_all) {
    // Sector range or full survey
    if (g.level() != ScopeLevel::LEVEL_PLAN) {
      g.out << "There are no sectors here.\n";
      return std::nullopt;
    }
    return SurveyRequest{
        .where = g.place(),
        .all_sectors = is_all,
        .range_arg = is_range ? std::string{*target} : std::string{},
    };
  }

  // Survey a named location
  auto where =
      Place::resolve_visible(g.entity_manager, g.scope_context(), *target);
  if (!where) {
    g.out << format_place_error(where.error());
    return std::nullopt;
  }
  if (where->level == ScopeLevel::LEVEL_SHIP) {
    return std::nullopt;
  }
  return SurveyRequest{.where = *where};
}

// Helper: Survey planet sectors (detailed sector-by-sector view)
bool survey_planet_sectors(GameObj& g, const Place& where,
                           const std::string& range_arg, bool all) {
  const auto& race = g.race();
  const auto viewer = g.scope_context();
  const auto& star = *g.entity_manager.peek_star(where.snum);
  const auto& p = *g.entity_manager.peek_planet(where.snum, where.pnum);
  if (g.ui_mode() == UiMode::ASCII && !viewer.can_see_planet(p) &&
      !has_planet_sight(g.entity_manager, where.snum, where.pnum, g.player(),
                        g.god())) {
    g.out << std::format("You have not explored {} yet.\n",
                         star.get_planet_name(where.pnum));
    return false;
  }
  const auto* smap = g.entity_manager.peek_sectormap(where.snum, where.pnum);

  // Determine sector range
  std::pair<Coordinates, Coordinates> bounds{
      Coordinates{0, 0}, p.dimensions() - Coordinates{1, 1}};

  if (!all) {
    auto coords = get4args(range_arg);
    if (!coords) {
      g.out << "Invalid coordinate format. Use: x,y or xl:xh,yl:yh\n";
      return true;
    }
    bounds = *coords;
  }
  const auto [low, high] = bounds;

  const double compat = p.compatibility(race);
  const Stockpile stock = p.colony(g.player()).stockpile();

  GB::presentation::SurveySectorViewModel vm{
      .dimensions = p.dimensions(),
      .star_name = star.get_name(),
      .planet_name = star.get_planet_name(where.pnum),
      .resource_stock = stock.resources,
      .fuel_stock = stock.fuel,
      .destruct_stock = stock.destruct,
      .popn = p.popn(),
      .maxpopn = p.maxpopn(),
      .toxicity = p.toxic(),
      .compatibility = compat,
      .enslaved_to = p.slaved_to().value_or(0),
  };

  std::flat_set<Coordinates> filter;
  for (const Sector& s : smap->within_box(low, high)) {
    const Coordinates c = s.coords();
    if (!all) {
      filter.insert(c);
    }
    vm.sectors.push_back({
        .coords = c,
        .sect_char = s.condition_symbol(),
        .type_char = s.type_symbol(),
        .desshow_char = desshow(g.player(), g.governor(), race, s),
        .wasted = s.is_wasted(),
        .owner = s.get_owner(),
        .eff = s.get_eff(),
        .fert = s.get_fert(),
        .mobilization = viewer.can_see_sector_details(s)
                            ? std::optional<Percentage>{s.get_mobilization()}
                            : std::nullopt,
        .crystals =
            s.get_crystals() > 0 && viewer.can_see(race.discoveries().crystal),
        .resource = s.get_resource(),
        .popn = s.get_popn(),
        .troops = s.get_troops(),
        .maxpopn = maxsupport(race, s, compat, p.toxic()),
    });
  }

  vm.planet = GB::presentation::project_planet_view(g.entity_manager, viewer,
                                                    where.snum, where.pnum);
  vm.grid = GB::presentation::project_sector_grid_view(g.entity_manager, viewer,
                                                       where.snum, where.pnum,
                                                       all ? nullptr : &filter);

  g.present(vm);
  return true;
}

// Helper: Survey planet overview (conditions, stats, etc.)
bool survey_planet_overview(GameObj& g, const Place& where) {
  const auto& race = g.race();
  const auto viewer = g.scope_context();
  const auto& star = *g.entity_manager.peek_star(where.snum);
  const auto& p = *g.entity_manager.peek_planet(where.snum, where.pnum);
  if (g.ui_mode() == UiMode::ASCII && !viewer.can_see_planet(p) &&
      !has_planet_sight(g.entity_manager, where.snum, where.pnum, g.player(),
                        g.god())) {
    g.out << std::format("You have not explored {} yet.\n",
                         star.get_planet_name(where.pnum));
    return false;
  }
  const auto* smap = g.entity_manager.peek_sectormap(where.snum, where.pnum);

  sector_count_t crystal_count = 0;
  int total_fert = 0;
  resource_t total_resource = 0;
  for (const auto& s : *smap) {
    total_fert += s.get_fert().value();
    total_resource += s.get_resource();
    if (viewer.can_see(race.discoveries().crystal) && s.get_crystals() > 0) {
      ++crystal_count;
    }
  }

  const Stockpile stock = p.colony(g.player()).stockpile();
  const int num_sects = std::max(1, p.num_sectors());
  const GB::presentation::SurveyPlanetOverviewViewModel vm{
      .planet_name = star.get_planet_name(where.pnum),
      .star_name = star.get_name(),
      .gravity = p.gravity(),
      .absolute_coords = p.absolute_coordinates(star),
      .system_coords = p.system_coordinates(),
      .planet_conditions = p.conditions(),
      .race_conditions = race.conditions(),
      .planet_temp = p.temp(),
      .race_temp = race.temp(),
      .normal_temp = p.rtemp(),
      .toxicity = p.toxic(),
      .compatibility = p.compatibility(race),
      .avg_fertility = Percentage{total_fert / num_sects},
      .avg_resource = total_resource / num_sects,
      .crystal_sectors = crystal_count,
      .total_resources = p.total_resources(),
      .is_metamorph = race.metamorph(),
      .fuel_stock = stock.fuel,
      .resource_stock = stock.resources,
      .destruct_stock = stock.destruct,
      .popn = p.popn(),
      .maxpopn = p.maxpopn(),
      .slaved_to = p.slaved_to(),
      .planet = GB::presentation::project_planet_view(g.entity_manager, viewer,
                                                      where.snum, where.pnum),
  };
  g.present(vm);
  return true;
}

// Helper: Survey star system
bool survey_star(GameObj& g, const Place& where) {
  const auto& race = g.race();
  const auto viewer = g.scope_context();
  const auto& star = *g.entity_manager.peek_star(where.snum);
  if (g.ui_mode() == UiMode::ASCII && !viewer.can_see_star(star)) {
    g.out << std::format("You have not explored {} yet.\n", star.get_name());
    return false;
  }

  std::optional<int> stability = std::nullopt;
  if (viewer.can_see(race.tech() >= TECH_SEE_STABILITY)) {
    stability = star.stability();
  }

  const GB::presentation::SurveyStarViewModel vm{
      .star_name = star.get_name(),
      .coordinates = star.coordinates(),
      .is_god = viewer.god,
      .gravity = star.gravity(),
      .stability = stability,
      .temperature_class = star.temperature(),
      .planet_names = star.planet_names(),
      .star = GB::presentation::project_star_view(g.entity_manager, viewer,
                                                  where.snum),
  };
  g.present(vm);
  return true;
}

}  // namespace

namespace GB::commands {

bool survey(CommandArgs args, GameObj& g) {
  auto req = parse_survey_location(args, g);
  if (!req) return false;

  // Dispatch based on scope level
  switch (req->where.level) {
    case ScopeLevel::LEVEL_PLAN:
      if (!req->range_arg.empty() || req->all_sectors) {
        return survey_planet_sectors(g, req->where, req->range_arg,
                                     req->all_sectors);
      }
      return survey_planet_overview(g, req->where);

    case ScopeLevel::LEVEL_STAR:
      return survey_star(g, req->where);

    case ScopeLevel::LEVEL_UNIV:
      g.present(GB::presentation::SurveyUniverseViewModel{});
      return true;

    case ScopeLevel::LEVEL_SHIP:
      g.out << "Illegal scope.\n";
      return false;
  }
}

const CommandDescriptor survey_cmd{
    .name = "survey",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 2,
    .syntax = "survey [<coords>|<range>|<place>]",
    .description = "Detailed survey of planet, sector, or star",
    .handler = &survey,
};

}  // namespace GB::commands