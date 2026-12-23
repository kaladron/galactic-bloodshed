// SPDX-License-Identifier: Apache-2.0

/// \file dispatch_property_test.cc
/// \brief Deterministic property test fuzzing every registered command across
/// roles, scopes, and adversarial inputs.

import commands;
import dallib;
import gb.entities;
import gb.presentation;
import gb.services;
import test;
import std;

namespace {

constexpr std::array<std::string_view, 13> all_tables = {
    "tbl_star",     "tbl_race",     "tbl_planet",       "tbl_sector",
    "tbl_power",    "tbl_universe", "tbl_server_state", "tbl_block",
    "tbl_commod",   "tbl_ship",     "tbl_ship_exam",    "tbl_news",
    "tbl_telegram",
};

constexpr std::array<std::string_view, 11> single_pk_tables = {
    "tbl_star",         "tbl_race",  "tbl_power",    "tbl_universe",
    "tbl_server_state", "tbl_block", "tbl_commod",   "tbl_ship",
    "tbl_ship_exam",    "tbl_news",  "tbl_telegram",
};

struct DbSnapshot {
  std::vector<std::vector<std::string>> rows;
  std::vector<std::vector<std::int64_t>> ids;

  [[nodiscard]] bool operator==(const DbSnapshot&) const = default;
};

DbSnapshot snapshot_db(Database& db) {
  JsonStore store(db);
  DbSnapshot snap;
  snap.rows.reserve(all_tables.size());
  for (const std::string_view table : all_tables) {
    auto table_rows = store.retrieve_where(table);
    std::ranges::sort(table_rows);
    snap.rows.push_back(std::move(table_rows));
  }
  snap.ids.reserve(single_pk_tables.size());
  for (const std::string_view table : single_pk_tables) {
    snap.ids.push_back(store.list_ids(table));
  }
  return snap;
}

struct SeededWorld {
  TestContext ctx;
  TestRaces races{};
  player_t guest{5};
  shipnum_t guest_ship{0};
};

void seed_world(SeededWorld& world) {
  world.races = world.ctx.with_races();

  world.ctx.em.mutate_race(world.races.empire, [](Race& r) {
    r.appoint_governor(2);
    r.governor(2).set_money(5000);
    r.leader().set_money(5000);
  });
  world.ctx.em.mutate_star(1, [&](Star& st) {
    st.set_governor(world.races.empire, governor_t{2});
    st.set_AP(world.races.empire, 100);
  });
  world.ctx.em.mutate_block(world.races.empire, [&](Block& b) {
    b.invite(world.races.empire);
    b.pledge(world.races.empire);
    b.invite(world.races.newcomer);
  });

  // Ensure the empire cruiser holds cargo, crew, fuel, and destruct for ship
  // transfer/combat/load commands.
  world.ctx.em.mutate_ship(world.races.empire_cruiser, [](Ship& s) {
    s.set_governor(governor_t{1});
    s.set_max_fuel(100.0);
    s.add_fuel(50.0);
    s.set_max_destruct(50);
    s.add_destruct(20);
    s.set_max_resource(50);
    s.add_resource(20);
    s.set_max_crew(50);
    s.admin_override_crew(10, 10);
  });

  (void)world.ctx.em.create_commod(world.races.empire, governor_t{1},
                                   CommodType::RESOURCE, 50,
                                   PlanetTarget{1, 1});
  (void)world.ctx.em.create_commod(world.races.newcomer, governor_t{1},
                                   CommodType::FUEL, 25, PlanetTarget{3, 1});

  world.ctx.em.create_race(make_test_race({.player = world.guest,
                                           .name = "GuestVisitor",
                                           .role = RaceRole::Guest}));
  world.guest_ship = TestShipBuilder(world.ctx.em, ShipType::STYPE_SHUTTLE)
                         .owned_by(world.guest, governor_t{1})
                         .in_planet_orbit(1, 1)
                         .with_fuel(10.0)
                         .build();
  world.ctx.em.mutate_star(1, [&](Star& st) {
    st.mark_explored_by(world.guest);
    st.mark_inhabited_by(world.guest);
  });
  world.ctx.em.mutate_planet(
      1, 1, [&](Planet& p) { p.mark_explored_by(world.guest); });

  world.ctx.verify_universe_invariants();
}

struct ActorSpec {
  std::string_view label;
  player_t player;
  governor_t gov;
  bool is_guest;
  shipnum_t ship_id;
};

void apply_scope(GameObj& g, ScopeLevel level, shipnum_t ship_id) {
  switch (level) {
    case ScopeLevel::LEVEL_UNIV:
      g.set_scope_univ();
      return;
    case ScopeLevel::LEVEL_STAR:
      g.set_scope_star(starnum_t{1});
      return;
    case ScopeLevel::LEVEL_PLAN:
      g.set_scope_planet(starnum_t{1}, planetnum_t{1});
      return;
    case ScopeLevel::LEVEL_SHIP:
      g.set_scope_ship(ship_id);
      return;
  }
}

std::vector<const GB::commands::CommandDescriptor*> unique_descriptors() {
  std::flat_set<const GB::commands::CommandDescriptor*> seen;
  std::vector<const GB::commands::CommandDescriptor*> result;
  for (const auto [name, desc] : GB::commands::get_command_registry()) {
    (void)name;
    if (seen.insert(desc).second) {
      result.push_back(desc);
    }
  }
  return result;
}

std::string format_printable(std::string_view text) {
  std::string out;
  out.reserve(std::min<std::size_t>(text.size(), 96));
  const std::size_t limit = std::min<std::size_t>(text.size(), 80);
  for (std::size_t i = 0; i < limit; ++i) {
    const auto ch = static_cast<unsigned char>(text[i]);
    if (ch >= 0x20 && ch < 0x7f) {
      out.push_back(static_cast<char>(ch));
    } else {
      out += std::format("\\x{:02x}", ch);
    }
  }
  if (text.size() > limit) {
    out += "...";
  }
  return out;
}

[[noreturn]] void fail_witness(std::string_view reason,
                               const GB::commands::CommandDescriptor& desc,
                               const ActorSpec& actor, ScopeLevel level,
                               std::string_view line) {
  std::println(std::cerr, "FAIL: {} | cmd={} actor={} scope={} line='{}'",
               reason, desc.name, actor.label, static_cast<int>(level),
               format_printable(line));
  std::abort();
}

std::vector<std::string> build_arg_tokens(const SeededWorld& world) {
  return {
      "0",
      "-1",
      "-2147483648",
      "2147483647",
      "9223372036854775807",
      "-9223372036854775808",
      "#0",
      "#-1",
      "#999999",
      std::format("#{}", world.races.empire_cruiser.value),
      std::format("#{}", world.races.empire_gov_ship.value),
      std::format("#{}", world.races.nomad_cruiser.value),
      "999,999",
      "-1,-1",
      "0,0",
      "\xff\xfe\xfd",
      std::string(512, 'A'),
      "Sol",
      "/Sol/Earth",
      "Vega",
      "1",
      "2",
      "4",
      "5",
      "*",
      "f",
      "r",
      "d",
      "x",
      "c",
      "m",
      "100%",
      "all",
      "on",
      "off",
      "yes",
  };
}

}  // namespace

int main() {
  SeededWorld baseline;
  seed_world(baseline);
  const DbSnapshot baseline_snapshot = snapshot_db(baseline.ctx.db);
  const std::vector<std::string> tokens = build_arg_tokens(baseline);
  const std::vector<const GB::commands::CommandDescriptor*> descriptors =
      unique_descriptors();
  test::expect_gt(descriptors.size(), 50uz);

  const std::array<ActorSpec, 3> actors = {{
      {.label = "empire_leader",
       .player = baseline.races.empire,
       .gov = governor_t{1},
       .is_guest = false,
       .ship_id = baseline.races.empire_cruiser},
      {.label = "empire_subgov",
       .player = baseline.races.empire,
       .gov = governor_t{2},
       .is_guest = false,
       .ship_id = baseline.races.empire_cruiser},
      {.label = "guest",
       .player = baseline.guest,
       .gov = governor_t{1},
       .is_guest = true,
       .ship_id = baseline.guest_ship},
  }};

  const std::array<ScopeLevel, 4> scopes = {
      ScopeLevel::LEVEL_UNIV,
      ScopeLevel::LEVEL_STAR,
      ScopeLevel::LEVEL_PLAN,
      ScopeLevel::LEVEL_SHIP,
  };

  const std::string long_arg(512, 'A');
  const std::array<std::string_view, 8> fixed_suffixes = {
      "",        "0",       "-1",           "9223372036854775807",
      "#999999", "999,999", "\xff\xfe\xfd", "a b c d e f g h",
  };

  TestContext ctx;
  baseline.ctx.db.copy_to(ctx.db);
  ctx.em.clear_cache();

  RecordingSessionRegistry reg;
  std::mt19937_64 rng{0x20261223ULL};
  std::uniform_int_distribution<std::size_t> tok_dist(0, tokens.size() - 1);

  std::size_t total_dispatches = 0;
  std::size_t total_succeeded = 0;
  std::size_t total_restores = 0;

  auto run_one = [&](const GB::commands::CommandDescriptor& desc,
                     const ActorSpec& actor, ScopeLevel level,
                     std::string_view suffix, bool json_mode) {
    std::string line(desc.name);
    if (!suffix.empty()) {
      line.push_back(' ');
      line += suffix;
    }

    GameObj g(ctx.em, reg);
    ctx.setup_game_obj(g, actor.player, actor.gov);
    apply_scope(g, level, actor.ship_id);
    g.set_ui_mode(json_mode ? GB::presentation::UiMode::JSON
                            : GB::presentation::UiMode::ASCII);
    reg.clear_notifications();

    const std::int64_t changes_before = ctx.db.total_changes();
    bool ok = false;
    try {
      ok = GB::commands::dispatch_command(g, desc, line);
    } catch (const std::exception& e) {
      fail_witness(std::format("unexpected exception: {}", e.what()), desc,
                   actor, level, line);
    } catch (...) {
      fail_witness("unexpected non-std exception", desc, actor, level, line);
    }

    ++total_dispatches;
    if (ok) ++total_succeeded;

    if (ctx.db.is_in_transaction()) {
      fail_witness("left SQLite transaction open", desc, actor, level, line);
    }
    if (ctx.db.is_read_only()) {
      fail_witness("left SQLite read-only guard active", desc, actor, level,
                   line);
    }
    if (reg.outbox_active()) {
      fail_witness("left session outbox active", desc, actor, level, line);
    }
    if (desc.roles.god_only && ok) {
      fail_witness("god-only command succeeded for non-deity", desc, actor,
                   level, line);
    }

    const bool db_touched = (ctx.db.total_changes() != changes_before);
    if (actor.is_guest) {
      if (!reg.notifications.empty()) {
        fail_witness("guest emitted live notifications", desc, actor, level,
                     line);
      }
      if (db_touched && snapshot_db(ctx.db) != baseline_snapshot) {
        fail_witness("guest mutated database", desc, actor, level, line);
      }
      if (db_touched) {
        ctx.verify_universe_invariants();
      }
      return;
    }

    if (!ok) {
      if (desc.transactional && !reg.notifications.empty()) {
        fail_witness("failed transactional command emitted notifications", desc,
                     actor, level, line);
      }
      if (db_touched) {
        if (snapshot_db(ctx.db) != baseline_snapshot) {
          fail_witness("failed command did not roll back database", desc, actor,
                       level, line);
        }
        ctx.verify_universe_invariants();
      }
      return;
    }

    if (db_touched) {
      ctx.verify_universe_invariants();
      baseline.ctx.db.copy_to(ctx.db);
      ctx.em.clear_cache();
      ++total_restores;
    }
  };

  for (const auto* desc : descriptors) {
    const std::size_t min_toks = desc->min_args > 1 ? desc->min_args - 1 : 1;
    const std::size_t max_toks =
        desc->max_args ? (*desc->max_args > 1 ? *desc->max_args - 1 : 1)
                       : std::min<std::size_t>(min_toks + 3, 5);
    std::uniform_int_distribution<std::size_t> len_dist(
        min_toks, std::max(min_toks, max_toks));

    for (const ActorSpec& actor : actors) {
      for (const ScopeLevel level : scopes) {
        const bool role_blocked =
            desc->roles.god_only || (desc->roles.no_guests && actor.is_guest) ||
            (desc->roles.leader_only && actor.gov != governor_t{1});
        const bool reaches_handler =
            !role_blocked && desc->scopes.allows(level);
        if (!reaches_handler) {
          run_one(*desc, actor, level, "", false);
          run_one(*desc, actor, level, "\xff\xfe\xfd", false);
          continue;
        }
        for (const std::string_view suffix : fixed_suffixes) {
          run_one(*desc, actor, level, suffix, (total_dispatches % 7) == 0);
        }
        run_one(*desc, actor, level, long_arg, false);
        for (int i = 0; i < 3; ++i) {
          const std::size_t count = len_dist(rng);
          std::string suffix;
          for (std::size_t k = 0; k < count; ++k) {
            if (k > 0) suffix.push_back(' ');
            suffix += tokens[tok_dist(rng)];
          }
          run_one(*desc, actor, level, suffix, (total_dispatches % 5) == 0);
        }
      }
    }
  }

  ctx.verify_universe_invariants();
  std::println(std::cout,
               "✅ dispatch_property_test passed: {} descriptors, {} "
               "dispatches ({} succeeded, {} DB restores)",
               descriptors.size(), total_dispatches, total_succeeded,
               total_restores);
  return 0;
}
