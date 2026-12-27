// SPDX-License-Identifier: Apache-2.0

/// \file examine.cc
/// \brief Examine an entity or object in detail.

module;

import std;
import gb.entities;
import gb.mechanics;
import gb.presentation;
import gb.services;

module commands;

namespace GB::commands {
bool examine(CommandArgs args, GameObj& g) {
  auto shipno = string_to_shipnum(args.word("ship"));
  if (!shipno) {
    return false;
  }

  const auto ship = g.entity_manager.find_ship(*shipno);
  if (!ship) {
    g.out << "Ship not found.\n";
    return false;
  }

  if (!ship->alive()) {
    g.out << "Ship not found.\n";
    return false;
  }

  const auto viewer = g.scope_context();
  if (!viewer.god) {
    const auto star_id =
        enclosing_star(g.entity_manager.effective_ship_orbit(*ship));
    if (!star_id) {
      g.out << "That ship is not visible to you.\n";
      return false;
    }
    const bool inhabited =
        g.entity_manager.with_star(*star_id, [&](const Star& star) {
          return star.is_inhabited_by(g.player());
        });
    const bool has_sight =
        inhabited &&
        has_system_sight(g.entity_manager, *star_id, g.player(), false);
    if (!inhabited || !is_ship_visible_to(*ship, viewer, has_sight)) {
      g.out << "That ship is not visible to you.\n";
      return false;
    }
  }

  GB::presentation::ExamineViewModel vm{
      .shipno = *shipno,
      .ship_type = ship->type(),
      .has_switch = ship->has_switch(),
      .irradiated = !ship->active(),
  };
  g.entity_manager.with_ship_exam(ship->type(), [&](const ShipExam& exam) {
    vm.description = exam.description;
  });

  if (!ship->examined() && !g.entity_manager.is_read_only()) {
    g.entity_manager.mutate_ship(*shipno, [](Ship& s) { s.mark_examined(); });
  }

  g.present(vm);
  return true;
}

const CommandDescriptor examine_cmd{
    .name = "examine",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 2,
    .max_args = 2,
    .syntax = "examine <#shipnum>",
    .description = "Examine a ship or object in detail",
    .handler = &examine,
};

}  // namespace GB::commands
