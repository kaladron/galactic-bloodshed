// SPDX-License-Identifier: Apache-2.0

/// \file capture.cc
/// \brief Capture ship command.

module;

import std;
import gb.entities;
import gb.mechanics;
import gb.presentation.combat;
import gb.services;

module commands;

namespace {

struct ParsedCaptureArgs {
  PopulationType what{PopulationType::CIV};
  std::optional<population_t> boarders{std::nullopt};
};

ParsedCaptureArgs parse_capture_args(GB::commands::CommandArgs& args) {
  ParsedCaptureArgs parsed{};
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
        throw GB::commands::UsageError("Capture with what?\n");
      }
    }
  }
  return parsed;
}

void notify_capture_result(GameObj& g, const LandedBoardingResult& res) {
  warn_player(g.session_registry, g.entity_manager, res.old_defender_owner,
              res.old_defender_gov,
              GB::presentation::render_capture_defender_telegram(res));

  const auto news = GB::presentation::render_capture_news(res);
  if (res.captured || !res.ship_alive) {
    post(g.entity_manager, news, NewsType::COMBAT);
  }
  notify_star(g.session_registry, g.entity_manager, g.player(), g.governor(),
              res.star_id, news);
}

}  // namespace

namespace GB::commands {

bool capture(const command_t& argv, GameObj& g) {
  CommandArgs args{argv};
  const auto target_shipno = string_to_shipnum(args.word("ship"));
  if (!target_shipno) {
    g.out << "Illegal ship value.\n";
    return false;
  }

  const auto parsed = parse_capture_args(args);
  auto res = capture_landed_ship(g.entity_manager, g.snum(), g.pnum(),
                                 *target_shipno, parsed.boarders, parsed.what,
                                 g.player(), g.governor(), g.god());
  if (!res) {
    g.out << GB::presentation::format_capture_error(res.error());
    return false;
  }

  notify_capture_result(g, *res);
  g.present(*res);
  return true;
}

const CommandDescriptor capture_cmd{
    .name = "capture",
    .roles = {.no_guests = true, .star_control = true},
    .scopes = AllowedScopes::planet_only(),
    .ap = APCost::dynamic(),
    .min_args = 2,
    .max_args = 4,
    .syntax = "capture <ship> [<number>] [civilians|military]",
    .description = "Attempt to capture a landed enemy ship with ground forces",
    .handler = &capture,
};

}  // namespace GB::commands
