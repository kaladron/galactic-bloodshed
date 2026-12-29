// SPDX-License-Identifier: Apache-2.0

/// \file dispatch_fuzz.cc
/// \brief libFuzzer harness exercising dispatch_command() across registered
/// descriptors, roles, scopes, and UI modes using SeededDispatchWorld.

import commands;
import dallib;
import gb.entities;
import gb.log;
import gb.presentation;
import gb.services;
import test;
import std;

namespace {

struct NullStreamBuf final : std::streambuf {
  int overflow(int ch) override {
    return ch;
  }
};

struct DispatchFuzzEnv {
  NullStreamBuf null_buf;
  std::ostream null_out{&null_buf};
  GB::log::ScopedSink sink{null_out};
  SeededDispatchWorld baseline;
  TestContext ctx;
  RecordingSessionRegistry reg;
  std::vector<const GB::commands::CommandDescriptor*> descriptors;

  DispatchFuzzEnv() {
    seed_dispatch_world(baseline);
    baseline.ctx.db.copy_to(ctx.db);
    ctx.em.clear_cache();
    std::flat_set<const GB::commands::CommandDescriptor*> seen;
    for (const auto [name, desc] : GB::commands::get_command_registry()) {
      (void)name;
      if (seen.insert(desc).second) {
        descriptors.push_back(desc);
      }
    }
  }
};

void set_scope(GameObj& g, ScopeLevel level, shipnum_t ship_id) {
  switch (level) {
    case ScopeLevel::LEVEL_UNIV:
      g.set_scope_univ();
      return;
    case ScopeLevel::LEVEL_STAR:
      g.set_scope_star(starnum_t{1});
      return;
    case ScopeLevel::LEVEL_PLAN:
      g.set_scope_planet(PlanetId{starnum_t{1}, planetnum_t{1}});
      return;
    case ScopeLevel::LEVEL_SHIP:
      g.set_scope_ship(ship_id);
      return;
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
  static DispatchFuzzEnv env;
  if (size < 2 || env.descriptors.empty()) {
    return 0;
  }

  const auto* desc = env.descriptors[data[0] % env.descriptors.size()];
  const std::uint8_t flags = data[1];
  const unsigned role_idx = flags % 3U;
  const auto level = static_cast<ScopeLevel>((flags >> 2U) & 0x3U);
  const bool json_mode = ((flags >> 4U) & 0x1U) != 0U;

  const bool is_guest = (role_idx == 2U);
  const player_t player =
      is_guest ? env.baseline.guest : env.baseline.races.empire;
  const governor_t gov = (role_idx == 1U) ? governor_t{2} : governor_t{1};
  const shipnum_t ship_id =
      is_guest ? env.baseline.guest_ship : env.baseline.races.empire_cruiser;

  const std::string_view suffix(reinterpret_cast<const char*>(data + 2),
                                size - 2);
  std::string line(desc->name);
  if (!suffix.empty()) {
    line.push_back(' ');
    line.append(suffix);
  }

  GameObj g(env.ctx.em, env.reg, player, gov);
  env.ctx.setup_game_obj(g, player, gov);
  set_scope(g, level, ship_id);
  g.set_ui_mode(json_mode ? GB::presentation::UiMode::JSON
                          : GB::presentation::UiMode::ASCII);
  env.reg.clear_notifications();

  const std::int64_t changes_before = env.ctx.db.total_changes();
  const bool ok = GB::commands::dispatch_command(g, *desc, line);
  if (env.ctx.db.is_in_transaction() || env.ctx.db.is_read_only() ||
      env.reg.outbox_active() || (desc->roles.god_only && ok)) {
    std::abort();
  }
  if ((is_guest || (!ok && desc->transactional)) &&
      !env.reg.notifications.empty()) {
    std::abort();
  }
  if (env.ctx.db.total_changes() != changes_before) {
    env.baseline.ctx.db.copy_to(env.ctx.db);
    env.ctx.em.clear_cache();
  }
  return 0;
}
