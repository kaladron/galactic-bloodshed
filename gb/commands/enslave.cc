// SPDX-License-Identifier: Apache-2.0

/// \file enslave.cc
/// \brief Enslave planet population.

module commands;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

namespace GB::commands {

bool enslave(CommandArgs args, GameObj& g) {
  const player_t Playernum = g.player();
  constexpr ap_t AP_COUNT = 2;

  auto shipno = string_to_shipnum(args.word("ship"));
  if (!shipno) {
    g.out << "Specify a valid ship number.\n";
    return false;
  }

  const auto s_opt = g.entity_manager.find_ship(*shipno);
  if (!s_opt) {
    g.out << "Ship not found.\n";
    return false;
  }
  const Ship& s = *s_opt;
  if (!g.check_commandable(s)) {
    return false;
  }
  if (s.type() != ShipType::STYPE_OAP) {
    g.out << std::format("This ship is not an {}.\n",
                         ship_template(ShipType::STYPE_OAP).name);
    return false;
  }
  const auto planet_id =
      unberthed_frame(s.location()).and_then(enclosing_planet);
  if (!planet_id) {
    g.out << std::format("{} doesn't orbit a planet.\n", s);
    return false;
  }

  const auto& p_ref = *g.entity_manager.peek_planet(*planet_id);
  if (p_ref.sectors_owned_by(Playernum) == 0) {
    g.out << "You don't have a garrison on the planet.\n";
    return false;
  }

  bool has_aliens = false;
  resource_t defense_strength = 0;
  resource_t attack_strength = 0;
  for (const auto [i, col] : p_ref.colonies()) {
    if (col.has_sectors() && i != Playernum) {
      has_aliens = true;
      defense_strength += col.commodity(CommodType::DESTRUCT);
    }
  }

  if (!has_aliens) {
    g.out << "There is no one else on this planet to enslave!\n";
    return false;
  }

  if (!g.deduct_ap(planet_id->star(), AP_COUNT)) {
    g.out << "You don't have enough action points.\n";
    return false;
  }

  for (const Ship& s2 :
       ShipList::readonly_on_planet(g.entity_manager, *planet_id)) {
    if (s2.alive() && s2.active()) {
      if (const auto owner = s2.owner()) {
        if (p_ref.sectors_owned_by(*owner) && *owner != Playernum) {
          defense_strength += s2.destruct();
        } else if (*owner == Playernum) {
          attack_strength += s2.destruct();
        }
      }
    }
  }

  const bool enslaved = defense_strength <= 2 * attack_strength;
  if (enslaved) {
    g.entity_manager.mutate_planet(*planet_id,
                                   [&](Planet& p) { p.enslave_to(Playernum); });
  }

  const auto& star = *g.entity_manager.peek_star(planet_id->star());
  GB::presentation::EnslaveResult result{
      .enslaved = enslaved,
      .orbit_path = prin_ship_orbits(g.entity_manager, s),
      .enslaver_race_name = g.race().name(),
      .attack_strength = attack_strength,
      .defense_strength = defense_strength,
      .required_garrison = p_ref.popn() * 0.001,
  };
  g.present(result);

  const std::string telegram = GB::presentation::render_enslave_telegram(
      star.get_name(), star.get_planet_name(planet_id->planet()),
      std::format("{}", s), result);
  for (const auto [i, info] : p_ref.colonies()) {
    if (info.has_sectors() && i != Playernum) {
      warn_player(g.session_registry, g.entity_manager, i, star.governor(i),
                  telegram);
    }
  }

  return true;
}

const CommandDescriptor enslave_cmd{
    .name = "enslave",
    .roles =
        {
            .no_guests = true,
        },
    .scopes = AllowedScopes::any(),
    .ap = APCost::dynamic(),
    .min_args = 2,
    .max_args = 2,
    .syntax = "enslave <ship>",
    .description =
        "Enslave enemy planet population using an Orbiting Assault Platform",
    .handler = &enslave,
};

}  // namespace GB::commands
