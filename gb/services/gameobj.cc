// SPDX-License-Identifier: Apache-2.0

/// \file gameobj.cc
/// \brief GameObj session state and action point deduction implementations.

module;

import std;

module gb.services;

std::expected<void, APShortfall> check_ap(EntityManager& em, player_t player,
                                          bool god,
                                          std::optional<starnum_t> star_id,
                                          ap_t amount) {
  if (amount <= 0 || god) {
    return {};
  }
  if (star_id) {
    if (em.peek_star(*star_id)->AP(player) < amount) {
      return std::unexpected(
          APShortfall{.pool = APPool::Star, .required = amount});
    }
    return {};
  }
  if (em.peek_universe()->get_AP(player) < amount) {
    return std::unexpected(
        APShortfall{.pool = APPool::Universe, .required = amount});
  }
  return {};
}

std::expected<void, APShortfall> try_deduct_ap(EntityManager& em,
                                               player_t player, bool god,
                                               std::optional<starnum_t> star_id,
                                               ap_t amount) {
  if (const auto ok = check_ap(em, player, god, star_id, amount); !ok) {
    return ok;
  }
  if (amount <= 0 || god) {
    return {};
  }
  if (star_id) {
    em.mutate_star(*star_id, [&](Star& s) { s.deduct_AP(player, amount); });
  } else {
    em.mutate_universe([&](Universe& u) { u.deduct_AP(player, amount); });
  }
  return {};
}

std::expected<void, APShortfall>
GameObj::check_ap(std::optional<starnum_t> star_id, ap_t amount) const {
  return ::check_ap(entity_manager, player_, god_, star_id, amount);
}

std::expected<void, APShortfall>
GameObj::try_deduct_ap(std::optional<starnum_t> star_id, ap_t amount) {
  return ::try_deduct_ap(entity_manager, player_, god_, star_id, amount);
}

bool GameObj::deduct_ap(starnum_t snum, ap_t amount) {
  return try_deduct_ap(snum, amount).has_value();
}

bool GameObj::deduct_univ_ap(ap_t amount) {
  return try_deduct_ap(std::nullopt, amount).has_value();
}

std::expected<void, CommandableError> validate_commandable(const Ship& ship,
                                                           player_t player,
                                                           governor_t governor,
                                                           bool god) noexcept {
  if (!god) {
    if (ship.owner() != player) {
      return std::unexpected(CommandableError::NotOwner);
    }
    if (!ship.is_authorized_for(governor)) {
      return std::unexpected(CommandableError::NotAuthorizedGovernor);
    }
  }
  if (!ship.alive()) {
    return std::unexpected(CommandableError::ShipDead);
  }
  if (!ship.active()) {
    return std::unexpected(CommandableError::ShipIrradiated);
  }
  return {};
}

void GameObj::report_commandable_error(const Ship& ship,
                                       CommandableError error) {
  switch (error) {
    case CommandableError::NotOwner:
    case CommandableError::NotAuthorizedGovernor:
      out << std::format("You don't own ship #{}.\n", ship.number());
      break;
    case CommandableError::ShipDead:
      out << std::format("{} has been destroyed.\n", ship);
      break;
    case CommandableError::ShipIrradiated:
      out << std::format("{} is irradiated {}% and inactive.\n", ship,
                         ship.rad());
      break;
  }
}

bool GameObj::check_commandable(const Ship& ship) {
  const auto result = validate_commandable(ship, player_, governor_, god_);
  if (!result) {
    report_commandable_error(ship, result.error());
    return false;
  }

  return true;
}

GameObj::GameObj(EntityManager& em, SessionRegistry& registry, player_t player,
                 governor_t governor)
    : entity_manager(em), session_registry(registry), player_(player),
      governor_(governor) {
  if (player <= 0) {
    throw std::invalid_argument("GameObj requires positive player ID");
  }
  std::ignore = entity_manager.peek_race(player);
}

void GameObj::set_player(player_t p) {
  if (p <= 0) {
    throw std::invalid_argument("set_player requires positive player ID");
  }
  std::ignore = entity_manager.peek_race(p);
  player_ = p;
  emulated_deity_.reset();
}

const Race& GameObj::race() const {
  return *entity_manager.peek_race(player_);
}

void GameObj::emulate(player_t target_player, governor_t target_governor) {
  if (emulated_deity_.has_value()) {
    throw std::logic_error(
        "GameObj::emulate called while already emulating another empire");
  }
  std::ignore = entity_manager.peek_race(target_player);
  emulated_deity_ = EmulatedIdentity{
      .player = player_,
      .governor = governor_,
  };
  player_ = target_player;
  governor_ = target_governor;
  god_ = false;
  reconcile_scope();
}

SessionStatus GameObj::end_emulation() {
  const auto origin_opt = std::exchange(emulated_deity_, std::nullopt);
  if (!origin_opt) {
    throw std::logic_error("GameObj::end_emulation called when not emulating");
  }
  const auto origin = *origin_opt;
  // Restore authenticated player/governor even on invalidation so disconnect
  // logging reports the real session rather than the emulated target.
  player_ = origin.player;
  governor_ = origin.governor;
  const Race* deity_race = entity_manager.peek_race(origin.player);
  if (!deity_race->dissolved() && deity_race->has_governor(origin.governor)) {
    god_ = deity_race->god();
    reconcile_scope();
    return SessionStatus::EmulationRestored;
  }
  god_ = false;
  disconnect_requested_ = true;
  return SessionStatus::Invalidated;
}

void GameObj::sync_god_from_race(bool race_god) {
  if (emulated_deity_.has_value()) {
    return;
  }
  god_ = race_god;
  reconcile_scope();
}

SessionStatus GameObj::reconcile_session() {
  if (emulated_deity_.has_value()) {
    const auto origin = *emulated_deity_;
    const Race* deity_race = entity_manager.peek_race(origin.player);
    if (deity_race->dissolved() || !deity_race->has_governor(origin.governor)) {
      return end_emulation();
    }
  }
  const Race* current = entity_manager.peek_race(player_);
  if (!current->dissolved() && current->has_governor(governor_)) {
    return SessionStatus::Active;
  }
  if (emulated_deity_.has_value()) {
    return end_emulation();
  }
  disconnect_requested_ = true;
  return SessionStatus::Invalidated;
}

std::string GameObj::format_emulation_restored_message() const {
  return std::format("Emulated session ended; restored {} \"{}\" [{},{}].\n",
                     race().name(), current_governor().name, player_,
                     governor_);
}

std::expected<player_t, PlayerLookupError>
GameObj::find_active_player(std::string_view token) const {
  const std::optional<player_t> target =
      entity_manager.find_player_by_name(token);
  if (!target) {
    return std::unexpected(PlayerLookupError::NotFound);
  }
  if (entity_manager.peek_race(*target)->dissolved()) {
    return std::unexpected(PlayerLookupError::Dissolved);
  }
  return *target;
}

std::optional<player_t> GameObj::resolve_active_player(std::string_view token) {
  const auto found = find_active_player(token);
  if (found) {
    return *found;
  }
  switch (found.error()) {
    case PlayerLookupError::NotFound:
      out << "No such player.\n";
      break;
    case PlayerLookupError::Dissolved:
      out << "That player has dissolved.\n";
      break;
  }
  return std::nullopt;
}

Place GameObj::place() const noexcept {
  return Place{level_, snum_, pnum_, shipno_};
}

void GameObj::set_scope_star(starnum_t star) {
  if (star <= 0) {
    throw std::invalid_argument("set_scope_star requires positive star ID");
  }
  level_ = ScopeLevel::LEVEL_STAR;
  snum_ = star;
  pnum_ = 0;
  shipno_ = 0;
  carrier_ancestors_.clear();
}

void GameObj::set_scope_planet(starnum_t star, planetnum_t planet) {
  if (star <= 0 || planet <= 0) {
    throw std::invalid_argument(
        "set_scope_planet requires positive star and planet IDs");
  }
  level_ = ScopeLevel::LEVEL_PLAN;
  snum_ = star;
  pnum_ = planet;
  shipno_ = 0;
  carrier_ancestors_.clear();
}

void GameObj::set_scope_ship(shipnum_t ship) {
  if (ship <= 0) {
    throw std::invalid_argument("set_scope_ship requires positive ship ID");
  }
  const auto* s = entity_manager.peek_ship(ship);
  auto ancestors = entity_manager.ancestor_carriers(ship);
  const Ship* root =
      ancestors.empty() ? s : entity_manager.peek_ship(ancestors.back());
  level_ = ScopeLevel::LEVEL_SHIP;
  shipno_ = ship;
  carrier_ancestors_ = std::move(ancestors);
  sync_celestial_coords_from_ship(*root);
}

void GameObj::set_scope(const Place& where) {
  switch (where.level) {
    case ScopeLevel::LEVEL_UNIV:
      set_scope_univ();
      break;
    case ScopeLevel::LEVEL_STAR:
      set_scope_star(where.snum);
      break;
    case ScopeLevel::LEVEL_PLAN:
      set_scope_planet(where.snum, where.pnum);
      break;
    case ScopeLevel::LEVEL_SHIP:
      set_scope_ship(where.shipno);
      break;
  }
}

void GameObj::set_default_scope(const Race::gov& gov) {
  switch (gov.default_level()) {
    case ScopeLevel::LEVEL_UNIV:
      set_scope_univ();
      break;
    case ScopeLevel::LEVEL_STAR:
      set_scope_star(gov.default_star());
      break;
    case ScopeLevel::LEVEL_PLAN:
      set_scope_planet(gov.default_star(), gov.default_planet());
      break;
    case ScopeLevel::LEVEL_SHIP:
      throw std::invalid_argument(
          "Governor default scope cannot be LEVEL_SHIP");
  }
  reconcile_scope();
}

bool GameObj::is_valid_ship_scope(const Ship& ship) const noexcept {
  if (!ship.alive()) return false;
  if (god_) return true;
  return ship.owner() == player_;
}

void GameObj::sync_celestial_coords_from_ship(const Ship& root) noexcept {
  switch (root.whatorbits()) {
    case ScopeLevel::LEVEL_PLAN:
      snum_ = root.storbits();
      pnum_ = root.pnumorbits();
      break;
    case ScopeLevel::LEVEL_STAR:
      snum_ = root.storbits();
      pnum_ = 0;
      break;
    case ScopeLevel::LEVEL_UNIV:
    case ScopeLevel::LEVEL_SHIP:
      snum_ = 0;
      pnum_ = 0;
      break;
  }
}

void GameObj::step_up_from_ship_scope() {
  const auto saved_ancestors = std::move(carrier_ancestors_);
  carrier_ancestors_.clear();
  for (const shipnum_t anc_id : saved_ancestors) {
    try {
      const auto* anc = entity_manager.peek_ship(anc_id);
      if (is_valid_ship_scope(*anc)) {
        shipno_ = anc_id;
        carrier_ancestors_ = entity_manager.ancestor_carriers(anc_id);
        const Ship* root =
            carrier_ancestors_.empty()
                ? anc
                : entity_manager.peek_ship(carrier_ancestors_.back());
        sync_celestial_coords_from_ship(*root);
        return;
      }
    } catch (const EntityNotFoundError&) {
    }
  }
  shipno_ = 0;
  if (snum_ <= 0) {
    level_ = ScopeLevel::LEVEL_UNIV;
    snum_ = 0;
    pnum_ = 0;
  } else if (pnum_ <= 0) {
    level_ = ScopeLevel::LEVEL_STAR;
    pnum_ = 0;
  } else {
    level_ = ScopeLevel::LEVEL_PLAN;
  }
}

void GameObj::reconcile_celestial_scope() {
  if (level_ == ScopeLevel::LEVEL_SHIP || level_ == ScopeLevel::LEVEL_UNIV) {
    return;
  }
  const auto* star = entity_manager.peek_star(snum_);
  if (level_ == ScopeLevel::LEVEL_PLAN) {
    const auto* planet = entity_manager.peek_planet(snum_, pnum_);
    if (god_ || planet->is_explored_by(player_)) {
      return;
    }
    level_ = ScopeLevel::LEVEL_STAR;
    pnum_ = 0;
  }
  if (!god_ && !star->is_explored_by(player_)) {
    level_ = ScopeLevel::LEVEL_UNIV;
    snum_ = 0;
  }
}

ShipScopeStatus GameObj::reconcile_ship_scope_internal() {
  try {
    const auto* ship = entity_manager.peek_ship(shipno_);
    auto ancestors = entity_manager.ancestor_carriers(shipno_);
    const Ship* root =
        ancestors.empty() ? ship : entity_manager.peek_ship(ancestors.back());
    sync_celestial_coords_from_ship(*root);
    carrier_ancestors_ = std::move(ancestors);
    if (!ship->alive()) {
      step_up_from_ship_scope();
      reconcile_celestial_scope();
      return ShipScopeStatus::ShipMissing;
    }
    if (!god_ && ship->owner() != player_) {
      step_up_from_ship_scope();
      reconcile_celestial_scope();
      return ShipScopeStatus::NotOwned;
    }
    return ShipScopeStatus::Valid;
  } catch (const EntityNotFoundError&) {
    step_up_from_ship_scope();
    reconcile_celestial_scope();
    return ShipScopeStatus::ShipMissing;
  }
}

ShipScopeStatus GameObj::reconcile_ship_scope() {
  if (level_ != ScopeLevel::LEVEL_SHIP) {
    return ShipScopeStatus::Valid;
  }
  return reconcile_ship_scope_internal();
}

void GameObj::reconcile_scope() {
  if (level_ == ScopeLevel::LEVEL_SHIP) {
    reconcile_ship_scope_internal();
    return;
  }
  carrier_ancestors_.clear();
  reconcile_celestial_scope();
}
