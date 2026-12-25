// SPDX-License-Identifier: Apache-2.0

/// \file session_registry.cppm
/// \brief SessionRegistry interface - cross-cutting concern for session
/// management
///
/// This is a cross-cutting interface that provides NOTIFICATION PRIMITIVES.
/// Commands and services use these primitives to send messages to connected
/// players. The actual implementation (Server class) is in the application
/// layer (GB_server.cc).
///
/// Complex notification logic (gag checks, star system filtering) belongs in
/// the notification service layer, which uses these primitives.

export module gb.services:sessionregistry;

import gb.entities;
import std;

/// Session metadata for the 'who' command (without exposing Session type)
export struct SessionInfo {
  player_t player{0};
  governor_t governor{0};
  starnum_t snum{0};
  bool connected{false};
  bool god{false};
  std::chrono::steady_clock::time_point last_time;
};

/// Notification staged in the transactional socket outbox awaiting SQLite
/// commit.
export struct StagedNotification {
  player_t player;
  governor_t governor;
  std::string message;
  bool is_broadcast{false};
  bool disconnect{false};
};

/// Selection mode for in-memory player command logging.
export enum class CommandLogScope : std::uint8_t {
  Off,       ///< Do not log player commands
  Selected,  ///< Log commands only for players in `players()`
  All,       ///< Log commands for all players
};

/// In-memory policy governing which authenticated players' commands are logged.
/// Maintains the invariant that `players()` is non-empty iff `scope() ==
/// CommandLogScope::Selected` and contains only valid 1-based player IDs.
export class CommandLogPolicy {
public:
  [[nodiscard]] static CommandLogPolicy off() noexcept {
    return {};
  }

  [[nodiscard]] static CommandLogPolicy all() noexcept {
    CommandLogPolicy policy;
    policy.scope_ = CommandLogScope::All;
    return policy;
  }

  [[nodiscard]] static CommandLogPolicy
  for_players(std::flat_set<player_t> players) {
    if (std::ranges::any_of(players, [](player_t id) { return id < 1; })) {
      throw std::invalid_argument("CommandLogPolicy player IDs must be >= 1");
    }
    CommandLogPolicy policy;
    if (!players.empty()) {
      policy.scope_ = CommandLogScope::Selected;
      policy.players_ = std::move(players);
    }
    return policy;
  }

  [[nodiscard]] CommandLogScope scope() const noexcept {
    return scope_;
  }

  [[nodiscard]] const std::flat_set<player_t>& players() const noexcept {
    return players_;
  }

  [[nodiscard]] bool matches(player_t player) const noexcept {
    switch (scope_) {
      case CommandLogScope::Off:
        return false;
      case CommandLogScope::All:
        return true;
      case CommandLogScope::Selected:
        return players_.contains(player);
    }
    return false;
  }

  void set_off() noexcept {
    scope_ = CommandLogScope::Off;
    players_.clear();
  }

  void set_all() noexcept {
    scope_ = CommandLogScope::All;
    players_.clear();
  }

  /// Adds `player` to the logged set (switching `Off` to `Selected`). Returns
  /// false if `player < 1`, already present, or `scope() == All`.
  bool add_player(player_t player) {
    if (player < 1 || scope_ == CommandLogScope::All) {
      return false;
    }
    scope_ = CommandLogScope::Selected;
    return players_.insert(player).second;
  }

  /// Removes `player` from the logged set, returning to `Off` when empty.
  /// Returns false if `scope() != Selected` or `player` was not present.
  bool remove_player(player_t player) {
    if (scope_ != CommandLogScope::Selected) {
      return false;
    }
    const bool removed = players_.erase(player) > 0;
    if (players_.empty()) {
      scope_ = CommandLogScope::Off;
    }
    return removed;
  }

  [[nodiscard]] bool operator==(const CommandLogPolicy&) const = default;

private:
  CommandLogScope scope_{CommandLogScope::Off};
  std::flat_set<player_t> players_;
};

/// Abstract interface for session management (cross-cutting concern)
/// Provides notification primitives that don't require game state knowledge.
/// Implementations are in the application layer (Server class).
export class SessionRegistry {
public:
  virtual ~SessionRegistry() = default;

  // Rule of 5 - make non-copyable, non-movable
  SessionRegistry() = default;
  SessionRegistry(const SessionRegistry&) =
      delete ("SessionRegistry manages live session state; pass by reference");
  SessionRegistry& operator=(const SessionRegistry&) =
      delete ("SessionRegistry manages live session state; pass by reference");
  SessionRegistry(SessionRegistry&&) =
      delete ("SessionRegistry manages live session state; pass by reference");
  SessionRegistry& operator=(SessionRegistry&&) =
      delete ("SessionRegistry manages live session state; pass by reference");

  // --- Notification primitives ---

  /// Send message to all governors of a race who are currently connected
  virtual void notify_race(player_t race, const std::string& message) = 0;

  /// Send message to a specific player's governor if connected
  /// Returns true if message was delivered to at least one session
  virtual bool notify_player(player_t race, governor_t gov,
                             const std::string& message) = 0;

  /// Notify and disconnect any active session for `(race, gov)` (or restore
  /// native Deity identity if a Deity is currently emulating `(race, gov)`).
  virtual void disconnect_governor(player_t race, governor_t gov,
                                   const std::string& message) {
    (void)stage_player_disconnect(race, gov, message);
  }

  /// Notify and disconnect all active sessions for `race` (or restore native
  /// Deity identity for any Deity currently emulating `race`).
  virtual void disconnect_race(player_t race, const std::string& message) {
    (void)stage_race_disconnect(race, message);
  }

  // --- Transactional Socket Outbox ---

  /// Begin staging live socket notifications in the transactional outbox.
  virtual void begin_outbox() {
    outbox_.clear();
    outbox_active_ = true;
  }

  /// Flush all staged notifications through notify_race/notify_player and
  /// return any player-targeted notifications that failed delivery during
  /// flush.
  virtual std::vector<StagedNotification> commit_outbox() {
    outbox_active_ = false;
    auto staged = std::exchange(outbox_, {});
    std::vector<StagedNotification> undelivered;
    for (auto& item : staged) {
      if (item.disconnect) {
        if (item.is_broadcast) {
          disconnect_race(item.player, item.message);
        } else {
          disconnect_governor(item.player, item.governor, item.message);
        }
      } else if (item.is_broadcast) {
        notify_race(item.player, item.message);
      } else if (!notify_player(item.player, item.governor, item.message)) {
        undelivered.push_back(std::move(item));
      }
    }
    return undelivered;
  }

  /// Discard all staged notifications without delivering them.
  virtual void rollback_outbox() {
    outbox_.clear();
    outbox_active_ = false;
  }

  /// Check whether the transactional socket outbox is currently active.
  [[nodiscard]] bool outbox_active() const noexcept {
    return outbox_active_;
  }

  /// Check if a player/governor can receive a real-time notification.
  [[nodiscard]] virtual bool is_player_connected(player_t race,
                                                 governor_t gov) const {
    return is_connected(race, gov);
  }

  // --- Update state ---

  /// Check if updates are in progress (suppress real-time notifications)
  [[nodiscard]] virtual bool update_in_progress() const = 0;

  /// Set update in progress flag (used by turn processing)
  virtual void set_update_in_progress(bool) {
    // Default implementation does nothing
  }

  // --- Session management ---

  /// Flush all session output buffers to network (for immediate delivery)
  virtual void flush_all() {
    // Default implementation does nothing
  }

  /// Reconcile the current scope of every connected session against live
  /// ship, planet, and star state (invoked across turn boundaries).
  virtual void reconcile_connected_scopes() {
    // Default implementation does nothing
  }

  /// Synchronize `god` authority and scope across all non-emulating connected
  /// sessions belonging to `race` (invoked when `bless` alters role flags).
  virtual void sync_race_god(player_t, bool) {
    // Default implementation does nothing
  }

  /// Check if a player/governor is currently connected (by real authenticated
  /// identity, ignoring any Deity emulating them).
  [[nodiscard]] virtual bool is_connected(player_t, governor_t) const {
    return false;  // Default: nobody is connected
  }

  /// Check if a connected Deity session is currently emulating `(race, gov)`.
  [[nodiscard]] virtual bool is_emulated(player_t, governor_t) const {
    return false;
  }

  /// End emulation for any Deity session currently emulating `(race, gov)`,
  /// restoring its native identity (or disconnecting it if inactive) and
  /// sending `reason` ahead of the restoration notice.
  virtual void restore_emulators(player_t, governor_t, std::string_view) {
    // Default implementation does nothing
  }

  /// Get list of connected sessions (for 'who' command)
  /// Returns vector of SessionInfo for all connected players
  [[nodiscard]] virtual std::vector<SessionInfo>
  get_connected_sessions() const {
    return {};  // Default: no sessions in test mode
  }

  // --- Turn scheduling requests ---

  /// Request that the server execute the next turn simulation step (segment or
  /// update)
  virtual void request_next_thing() {
    // Default implementation does nothing
  }

  /// Check if a turn simulation step is requested
  [[nodiscard]] virtual bool has_pending_turn() const {
    return false;
  }

  /// Clear pending turn request flag and any armed schedule timer
  virtual void clear_pending_turn() {
    // Default implementation does nothing
  }

  // --- In-memory command logging policy ---

  /// Returns the current in-memory player command logging policy.
  [[nodiscard]] const CommandLogPolicy& command_log_policy() const noexcept {
    return command_log_policy_;
  }

  /// Replaces the current in-memory player command logging policy.
  void set_command_log_policy(CommandLogPolicy policy) noexcept {
    command_log_policy_ = std::move(policy);
  }

  /// Returns mutable access to the in-memory player command logging policy.
  [[nodiscard]] CommandLogPolicy& mutable_command_log_policy() noexcept {
    return command_log_policy_;
  }

protected:
  bool stage_race_notification(player_t race, const std::string& message) {
    if (!outbox_active_) return false;
    outbox_.push_back({
        .player = race,
        .governor = 0,
        .message = message,
        .is_broadcast = true,
    });
    return true;
  }

  bool stage_player_notification(player_t race, governor_t gov,
                                 const std::string& message) {
    if (!outbox_active_) return false;
    outbox_.push_back({
        .player = race,
        .governor = gov,
        .message = message,
        .is_broadcast = false,
    });
    return true;
  }

  bool stage_race_disconnect(player_t race, const std::string& message) {
    if (!outbox_active_) return false;
    outbox_.push_back({
        .player = race,
        .governor = 0,
        .message = message,
        .is_broadcast = true,
        .disconnect = true,
    });
    return true;
  }

  bool stage_player_disconnect(player_t race, governor_t gov,
                               const std::string& message) {
    if (!outbox_active_) return false;
    outbox_.push_back({
        .player = race,
        .governor = gov,
        .message = message,
        .is_broadcast = false,
        .disconnect = true,
    });
    return true;
  }

private:
  bool outbox_active_{false};
  std::vector<StagedNotification> outbox_;
  CommandLogPolicy command_log_policy_;
};

/// Null implementation of SessionRegistry for tests (does nothing)
export class NullSessionRegistry : public SessionRegistry {
  bool pending_turn_{false};

public:
  void notify_race(player_t, const std::string&) override {
    // No sessions in test mode - silently ignore
  }

  bool notify_player(player_t, governor_t, const std::string&) override {
    return false;  // Not delivered in test mode
  }

  [[nodiscard]] bool update_in_progress() const override {
    return false;  // Never in update mode during tests
  }

  void request_next_thing() override {
    pending_turn_ = true;
  }

  [[nodiscard]] bool has_pending_turn() const override {
    return pending_turn_;
  }

  void clear_pending_turn() override {
    pending_turn_ = false;
  }

  NullSessionRegistry() = default;
};

/// Get singleton NullSessionRegistry instance for tests
export inline SessionRegistry& get_null_session_registry() {
  static NullSessionRegistry null_registry;
  return null_registry;
}
