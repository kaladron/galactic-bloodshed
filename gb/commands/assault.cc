// SPDX-License-Identifier: Apache-2.0

/// \file assault.cc
/// \brief Assault and attempt to capture a target ship.

module;

import std;
import gb.entities;
import gb.mechanics;
import gb.presentation.combat;
import gb.services;

module commands;

namespace GB::commands {

namespace {

struct ParsedAssaultArgs {
  PopulationType what{PopulationType::MIL};
  std::optional<population_t> boarders{std::nullopt};
};

ParsedAssaultArgs parse_assault_args(CommandArgs& args) {
  ParsedAssaultArgs parsed{};
  if (const auto first = args.peek()) {
    if (first->starts_with("civ")) {
      (void)args.next();
      args.expect_end();
      parsed.what = PopulationType::CIV;
      return parsed;
    }
    if (first->starts_with("mil")) {
      (void)args.next();
      args.expect_end();
      parsed.what = PopulationType::MIL;
      return parsed;
    }
    parsed.boarders = args.positive<population_t>("boarders");
    if (const auto kind = args.next()) {
      if (kind->starts_with("civ")) {
        parsed.what = PopulationType::CIV;
      } else if (kind->starts_with("mil")) {
        parsed.what = PopulationType::MIL;
      } else {
        throw UsageError("Assault with what?\n");
      }
    }
  }
  return parsed;
}

void notify_boarding_outcome(GameObj& g, const BoardingOutcomeReport& b) {
  warn_player(g.session_registry, g.entity_manager, b.old_defender_owner,
              b.old_defender_gov,
              GB::presentation::render_boarding_defender_telegram(b));

  const std::string news = GB::presentation::render_boarding_news(b);
  if (b.captured || !b.defender_alive) {
    post(g.entity_manager, news, NewsType::COMBAT);
  }
  if (b.scope != ScopeLevel::LEVEL_UNIV) {
    notify_star(g.session_registry, g.entity_manager, g.player(), g.governor(),
                b.star_id, news);
  }
}

}  // namespace

bool assault(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  const std::string_view ship_selector = args.word("ship");
  const auto target_id = string_to_shipnum(args.word("target ship"));
  if (!target_id) {
    g.out << "Invalid ship number.\n";
    return false;
  }
  const auto parsed = parse_assault_args(args);

  bool any_assaulted = false;
  for (auto ship_handle : ScopedCommandableShips(g, ship_selector)) {
    auto res = assault_single_ship(g.entity_manager, *ship_handle, *target_id,
                                   parsed.what, parsed.boarders, g.player(),
                                   g.governor(), g.god());
    if (!res) {
      g.out << GB::presentation::render_assault_error(res.error());
      if (res.error().abort_loop) {
        return any_assaulted;
      }
      continue;
    }

    if (res->defensive_fire) {
      notify_ship_combat_exchange(g, *res->defensive_fire,
                                  res->defensive_fire->shooter_owner,
                                  res->defensive_fire->shooter_governor);
    }
    if (res->boarding) {
      notify_boarding_outcome(g, *res->boarding);
    }
    g.present(*res);
    any_assaulted = true;
    if (res->abort_loop) {
      return any_assaulted;
    }
  }

  return any_assaulted;
}

const CommandDescriptor assault_cmd{
    .name = "assault",
    .roles = {.no_guests = true},
    .scopes = AllowedScopes::any(),
    .ap = APCost::dynamic(),
    .min_args = 3,
    .max_args = 5,
    .syntax = "assault <ship> <target_ship> [<boarders>] [civilians|military]",
    .description = "Assault and attempt to capture a target ship",
    .handler = &assault,
};

}  // namespace GB::commands
