// SPDX-License-Identifier: Apache-2.0

/// \file parsers_fuzz.cc
/// \brief libFuzzer harness for ArgCursor, scalar parsers, Coordinates::parse,
/// Place resolution, and ship-filter helpers.

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

struct ParserFuzzEnv {
  TestContext ctx;
  TestRaces races{};
  ScopeContext scope{};

  ParserFuzzEnv() {
    races = ctx.with_races();
    scope = {
        .player = races.empire,
        .governor = governor_t{1},
        .god = false,
        .level = ScopeLevel::LEVEL_PLAN,
        .snum = starnum_t{1},
        .pnum = planetnum_t{1},
        .shipno = shipnum_t{0},
    };
  }
};

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
  static ParserFuzzEnv env;
  const std::string_view input(reinterpret_cast<const char*>(data), size);

  GB::commands::ArgCursor cursor(input);
  (void)cursor.count_up_to(8);
  (void)cursor.has_at_least(3);
  (void)cursor.peek();
  (void)cursor.accept("all");
  for (int i = 0; i < 4; ++i) {
    if (!cursor.next()) break;
  }
  (void)cursor.rest_text();

  (void)parse_int<int>(input);
  (void)parse_int<std::int64_t>(input);
  (void)parse_int<std::uint32_t>(input);
  (void)GB::commands::parse_percentage(input);
  (void)GB::commands::parse_positive<int>(input);
  (void)GB::commands::parse_non_negative<std::int64_t>(input);
  (void)Coordinates::parse(input);

  (void)GB::is_ship_number_filter(input);
  (void)string_to_shipnum(input);
  const auto* cruiser = env.ctx.em.peek_ship(env.races.empire_cruiser);
  (void)GB::ship_matches_filter(input, *cruiser);

  (void)Place::resolve_visible(env.ctx.em, env.scope, input);
  (void)Place::resolve_star_or_destination(env.ctx.em, env.scope, input);
  (void)Place::resolve_any_target(env.ctx.em, env.scope, input);
  return 0;
}
