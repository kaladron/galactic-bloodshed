// SPDX-License-Identifier: Apache-2.0

/// \file dispatch.cc
/// \brief Centralized player command precondition, transaction, and Guest
/// read-only dispatch pipeline.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {

void require_star_control(const GameObj& g, const Star& star) {
  if (g.god()) {
    return;
  }
  if (!star.control(g.player(), g.governor())) {
    throw AccessDeniedError(
        "You are not authorized to do that in this system.\n");
  }
}

void require_not_foreign_enslaved(const GameObj& g, const Planet& planet) {
  if (g.god()) {
    return;
  }
  if (const auto enslaver = planet.slaved_to();
      enslaver && *enslaver != g.player()) {
    throw AccessDeniedError(
        std::format("This planet is enslaved to player {}.\n", *enslaver));
  }
}

void require_roles(const GameObj& g, const RoleRequirements& roles,
                   std::string_view reason_override) {
  auto deny = [&](std::string_view default_msg) -> std::string {
    return std::string{reason_override.empty() ? default_msg : reason_override};
  };
  const bool has_deity_role =
      g.god() || (roles.allow_emulating_deity && g.is_emulating());
  if (roles.god_only && !has_deity_role) {
    throw AccessDeniedError(deny("Only deity can use this command.\n"));
  }
  if (roles.no_guests && g.race && g.race->guest()) {
    throw AccessDeniedError(deny("Guest races cannot use this command.\n"));
  }
  if (roles.leader_only && !g.is_leader()) {
    throw AccessDeniedError(
        deny("Only the leader (Governor 1) may use this command.\n"));
  }
  if (roles.star_control && !g.god()) {
    const auto star_id = g.enclosing_star();
    if (!star_id) {
      throw AccessDeniedError(
          deny("You are not authorized to do that in this system.\n"));
    }
    try {
      const auto& star = *g.entity_manager.peek_star(*star_id);
      require_star_control(g, star);
    } catch (const AccessDeniedError& e) {
      throw AccessDeniedError(deny(e.what()));
    } catch (const EntityNotFoundError&) {
      throw AccessDeniedError(
          deny("You are not authorized to do that in this system.\n"));
    }
  }
  if (roles.forbid_enslaved_planet && !g.god() &&
      g.level() == ScopeLevel::LEVEL_PLAN) {
    try {
      const auto& planet = *g.entity_manager.peek_planet(g.snum(), g.pnum());
      require_not_foreign_enslaved(g, planet);
    } catch (const AccessDeniedError& e) {
      throw AccessDeniedError(deny(e.what()));
    }
  }
}

player_t require_active_player(const GameObj& g, std::string_view token) {
  const auto found = g.find_active_player(token);
  if (found) {
    return *found;
  }
  switch (found.error()) {
    case PlayerLookupError::NotFound:
      throw CommandRejected("No such player.\n");
    case PlayerLookupError::Dissolved:
      throw CommandRejected("That player has dissolved.\n");
  }
  std::unreachable();
}

std::string_view CommandArgs::word(std::string_view label) {
  const auto tok = next();
  if (!tok) {
    throw UsageError(std::format("Missing {}.\n", label));
  }
  return *tok;
}

void CommandArgs::expect_end() const {
  if (!exhausted()) {
    throw UsageError("Too many arguments.\n");
  }
}

Percentage CommandArgs::percentage(std::string_view label) {
  const std::string_view tok = word(label);
  const auto parsed = parse_percentage(tok);
  if (!parsed) {
    throw_invalid(label, "a percentage from 0 to 100");
  }
  return *parsed;
}

void CommandArgs::throw_invalid(std::string_view label,
                                std::string_view expected) {
  throw UsageError(std::format("Invalid {}: expected {}.\n", label, expected));
}

bool dispatch_command(GameObj& g, const CommandDescriptor& desc,
                      std::string_view command_line) {
  switch (g.reconcile_session()) {
    case SessionStatus::Active:
      break;
    case SessionStatus::EmulationRestored:
      g.present(GB::presentation::make_output_message(
          g.format_emulation_restored_message()));
      return false;
    case SessionStatus::Invalidated:
      g.present(GB::presentation::make_output_message(
          "Your session is no longer active.\n"));
      return false;
  }

  // 1. Role & Scope Verification
  try {
    require_roles(g,
                  {
                      .god_only = desc.roles.god_only,
                      .allow_emulating_deity = desc.roles.allow_emulating_deity,
                      .no_guests = desc.roles.no_guests,
                      .leader_only = desc.roles.leader_only,
                  });
    if (!desc.scopes.allows(g.level())) {
      g.out << "Invalid scope for this command.\n";
      return false;
    }
    require_roles(
        g, {
               .star_control = desc.roles.star_control,
               .forbid_enslaved_planet = desc.roles.forbid_enslaved_planet,
           });
  } catch (const AccessDeniedError& e) {
    g.present(GB::presentation::make_output_message(e.what()));
    return false;
  }

  // 3. Argument Count Check
  CommandArgs args{command_line};
  const std::size_t count_limit =
      desc.max_args ? (*desc.max_args + 1) : desc.min_args;
  const std::size_t token_count = args.count_up_to(count_limit);
  if (token_count < desc.min_args ||
      (desc.max_args && token_count > *desc.max_args)) {
    g.present(GB::presentation::make_output_message(
        std::format("Syntax: {}\n", desc.syntax)));
    return false;
  }
  (void)args.next();

  // 3b. Active LEVEL_SHIP Liveness, Ownership, & Parent-Scope Refresh
  if (g.level() == ScopeLevel::LEVEL_SHIP && desc.name != "cs") {
    const shipnum_t prev_shipno = g.shipno();
    const ShipScopeStatus status = g.reconcile_ship_scope();
    if (status != ShipScopeStatus::Valid) {
      const std::string dest = g.place().to_string(g.entity_manager);
      std::string msg;
      switch (status) {
        case ShipScopeStatus::Valid:
          std::unreachable();
        case ShipScopeStatus::ShipMissing:
          msg = std::format("Ship #{} no longer exists; scope reset to {}.\n",
                            prev_shipno, dest);
          break;
        case ShipScopeStatus::NotOwned:
          msg = std::format("You don't own ship #{}. Scope reset to {}.\n",
                            prev_shipno, dest);
          break;
      }
      g.present(GB::presentation::make_output_message(msg));
      return false;
    }
  }

  // 4. Fixed-Cost AP Pre-check
  const bool has_fixed_ap = desc.ap.is_fixed();
  std::optional<starnum_t> fixed_ap_star;
  if (has_fixed_ap && !g.god()) {
    if (desc.ap.model == APModel::FixedStar) {
      fixed_ap_star = g.enclosing_star();
      if (!fixed_ap_star) {
        g.out << GB::presentation::format_ap_shortfall(
            {.pool = APPool::Star, .required = desc.ap.amount});
        return false;
      }
    } else if (desc.ap.model == APModel::FixedStarOrUniv) {
      fixed_ap_star = g.enclosing_star();
    }
    try {
      if (const auto ok = g.check_ap(fixed_ap_star, desc.ap.amount); !ok) {
        g.out << GB::presentation::format_ap_shortfall(ok.error());
        return false;
      }
    } catch (const EntityNotFoundError&) {
      g.out << GB::presentation::format_ap_shortfall(
          {.pool = APPool::Star, .required = desc.ap.amount});
      return false;
    }
  }

  // 5. Open Transaction and Execute Command
  if (!desc.handler) {
    return false;
  }

  bool track_json_deltas = false;
  if (g.ui_mode() == UiMode::JSON) {
    if (g.player() > 0) {
      track_json_deltas = true;
      g.entity_manager.begin_mutation_tracking();
    }
  }

  std::optional<EntityManager::Transaction> txn;
  if (desc.transactional) {
    txn.emplace(g.entity_manager.begin_transaction());
    g.session_registry.begin_outbox();
  }

  const auto abort_dispatch = [&]() {
    if (track_json_deltas) {
      g.entity_manager.clear_dirty_entities();
      g.entity_manager.stop_mutation_tracking();
    }
    if (txn) {
      g.session_registry.rollback_outbox();
      txn->rollback();
    }
  };

  const bool guest_read_only =
      (g.race != nullptr && g.race->guest() && !g.god());
  const std::size_t out_checkpoint = g.out.view().size();

  bool success = false;
  try {
    std::optional<EntityManager::ReadOnlyScope> guest_guard;
    if (guest_read_only) {
      guest_guard.emplace(g.entity_manager);
    }
    success = desc.handler(args, g);

    // 6. Deduct Fixed AP on success (rolls back transaction if AP was
    // exhausted during handler execution)
    if (success && has_fixed_ap && !g.god()) {
      if (const auto deducted = g.try_deduct_ap(fixed_ap_star, desc.ap.amount);
          !deducted) {
        g.out.truncate(out_checkpoint);
        g.out << GB::presentation::format_ap_shortfall(deducted.error());
        success = false;
      }
    }
  } catch (const CommandRejected& e) {
    abort_dispatch();
    if (g.player() > 0) {
      g.race = g.entity_manager.peek_race(g.player());
    }
    g.out.truncate(out_checkpoint);
    std::string msg = e.what();
    if (e.show_syntax() && !desc.syntax.empty()) {
      msg += std::format("Syntax: {}\n", desc.syntax);
    }
    g.present(GB::presentation::make_output_message(msg));
    return false;
  } catch (const ReadOnlyError&) {
    abort_dispatch();
    if (!guest_read_only) {
      g.race = nullptr;
      throw;
    }
    g.race = g.entity_manager.peek_race(g.player());
    g.out.truncate(out_checkpoint);
    g.present(GB::presentation::make_output_message(
        "Guest races cannot modify game state.\n"));
    return false;
  } catch (...) {
    abort_dispatch();
    g.race = nullptr;
    throw;
  }

  if (txn) {
    if (success) {
      txn->commit();
    } else {
      g.session_registry.rollback_outbox();
      txn->rollback();
    }
  }

  // Reconcile g.race and identity after commit/rollback before flushing the
  // socket outbox so self-dissolving sessions mark disconnect_requested() (or
  // restore Deity emulation) prior to disconnect_race() broadcast delivery.
  switch (g.reconcile_session()) {
    case SessionStatus::Active:
    case SessionStatus::Invalidated:
      break;
    case SessionStatus::EmulationRestored:
      g.present(GB::presentation::make_output_message(
          g.format_emulation_restored_message()));
      break;
  }

  if (txn && success) {
    if (guest_read_only) {
      g.session_registry.rollback_outbox();
    } else {
      for (const auto& item : g.session_registry.commit_outbox()) {
        push_telegram(g.entity_manager, item.player, item.governor,
                      item.message);
      }
    }
  }

  if (g.level() == ScopeLevel::LEVEL_SHIP) {
    if (success || desc.name == "cs") {
      g.reconcile_scope();
    }
  }

  if (track_json_deltas) {
    g.entity_manager.stop_mutation_tracking();
    if (success) {
      const auto dirty = g.entity_manager.take_dirty_entities();
      g.out.append_json(GB::presentation::render_dirty_entities_json(
          g.entity_manager, g.scope_context(), dirty));
    } else {
      g.entity_manager.clear_dirty_entities();
    }
  }

  return success;
}

bool dispatch_command(GameObj& g, std::string_view command_line) {
  const auto cmd_name = ArgCursor{command_line}.peek();
  if (!cmd_name) {
    return false;
  }
  const auto* desc = find_command_descriptor(*cmd_name);
  if (!desc) {
    return false;
  }
  return dispatch_command(g, *desc, command_line);
}

}  // namespace GB::commands
