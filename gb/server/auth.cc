// SPDX-License-Identifier: Apache-2.0

/// \file auth.cc
/// \brief Implementation of authentication, password parsing, and login
/// handshake.

module;

import commands;
import gb.entities;
import gb.log;
import gb.presentation;
import gb.services;
import gb.turn;
import session;
import std;

module auth;

/**
 * \brief Parse input string for player and governor password
 * \param message Input string from the user
 * \return player and governor password or empty strings if invalid
 */
ConnectionPassword parse_connect(const std::string_view message) {
  GB::commands::ArgCursor args{message};
  const auto player = args.next();
  const auto gov = args.next();
  if (!player || !gov) {
    return {"", "", UiMode::ASCII};
  }
  const auto mode = args.next();
  if (!mode) {
    return {std::string{*player}, std::string{*gov}, UiMode::ASCII};
  }
  if (args.exhausted() && (*mode == "json" || *mode == "JSON")) {
    return {std::string{*player}, std::string{*gov}, UiMode::JSON};
  }

  return {"", "", UiMode::ASCII};
}

void welcome_user(Session& session, EntityManager& entity_manager) {
  session.send(std::format("***   Welcome to Galactic Bloodshed v{} ***\n"
                           "Please enter your password:\n",
                           GB_VERSION));

  const auto* state = entity_manager.peek_server_state();
  if (state && !state->welcome_message.empty()) {
    session.send(state->welcome_message);
    if (!state->welcome_message.ends_with('\n')) {
      session.send("\n");
    }
  }

  // Immediately flush welcome message (before command loop starts)
  session.flush_to_network();
}

void check_connect(Session& session, std::string_view message) {
  auto [race_password, gov_password, requested_mode] = parse_connect(message);
  if (requested_mode == UiMode::JSON) {
    session.set_ui_mode(UiMode::JSON);
  }

  const auto creds =
      getracenum(session.entity_manager(), race_password, gov_password);

  if (!creds) {
    session.send("Connection refused.\n");
    GB::log::warn("FAILED CONNECT {},{}", race_password, gov_password);
    return;
  }
  const auto [Playernum, Governor] = *creds;

  bool authenticated = false;
  GB::presentation::LoginViewModel login_vm{};
  try {
    session.entity_manager().with_race(Playernum, [&](const Race& race) {
      // Check if player is already connected
      if (session.registry().is_connected(Playernum, Governor)) {
        session.send("Connection refused.\n");
        return;
      }
      authenticated = true;

      const auto& gov = race.governor(Governor);
      GB::log::info("CONNECTED {} \"{}\" [{},{}]", race.name(), gov.name,
                    Playernum, Governor);
      session.set_connected(true);
      session.set_god(race.god());
      session.set_player(Playernum);
      session.set_governor(Governor);

      // Initialize scope to governor's persistent default and reconcile
      session.game_obj().set_default_scope(gov);

      login_vm = GB::presentation::LoginViewModel{
          .race_id = Playernum,
          .gov_id = Governor,
          .race_name = race.name(),
          .gov_name = gov.name,
          .invisible = gov.toggle.invisible,
          .last_login = format_timestamp(gov.login),
          .gov_ship = race.gov_ship(),
          .morale = race.morale(),
      };
    });
  } catch (const EntityNotFoundError&) {
    session.send("Connection refused.\n");
    return;
  }
  if (!authenticated) return;

  // End any deity emulation of this governor so two live sessions cannot
  // mutate the same identity concurrently.
  session.registry().restore_emulators(
      Playernum, Governor,
      std::format("Player {} governor {} has logged in.\n", Playernum,
                  Governor));

  // Update login time
  session.entity_manager().mutate_race(Playernum, [&](Race& race_mut) {
    race_mut.governor(Governor).login = std::time(nullptr);
  });

  auto& g = session.game_obj();
  g.race = session.entity_manager().peek_race(Playernum);
  if (session.ui_mode() != UiMode::JSON) {
    session.request_terminal_type();
    session.send(GB::presentation::render_login_banner(login_vm));
    g.out.clear();
    GB::commands::dispatch_command(g, "time");
    session.send(g.out);
    g.out.clear();
    session.send(GB::presentation::render_login_status(login_vm));
  }

  GB::commands::dispatch_command(g, "treasury");
  session.send(g.out);
  g.out.clear();
  g.race = nullptr;

  if (session.god()) {
    d_shout(session.registry(), session.entity_manager(), Playernum, Governor,
            std::format(
                "\n*** Deity {} \"{}\" [{},{}] has entered the universe. ***\n",
                login_vm.race_name, login_vm.gov_name, Playernum, Governor));
  }
}
