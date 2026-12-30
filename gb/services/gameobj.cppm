// SPDX-License-Identifier: Apache-2.0

/// \file gameobj.cppm
/// \brief Module partition for GameObj player command execution context.

export module gb.services:gameobj;

import gb.entities;
import :sessionregistry;  // For SessionRegistry interface
import std;

// Forward declarations to avoid coupling gb.services:gameobj to :services or
// :place
export class EntityManager;
export class Place;

/// Failure reasons when checking whether a ship can be commanded.
export enum class CommandableError {
  NotOwner,
  NotAuthorizedGovernor,
  ShipDead,
  ShipIrradiated,
};

/// Outcome of reconciling a session's bound player and governor against live
/// database state.
export enum class SessionStatus {
  Active,             ///< Current player/governor is valid
  EmulationRestored,  ///< Emulated target ended; native Deity identity restored
  Invalidated,  ///< Empire dissolved or governor revoked; disconnect requested
};

/// Why a player name or number does not identify an active empire.
export enum class PlayerLookupError {
  NotFound,   ///< No race has that name or number
  Dissolved,  ///< The matching empire has dissolved
};

/// Outcome of validating an active `ScopeLevel::LEVEL_SHIP` scope.
export enum class ShipScopeStatus {
  Valid,        ///< Scoped ship is alive and owned by player (or Deity)
  ShipMissing,  ///< Scoped ship was destroyed or deleted; stepped up
  NotOwned,     ///< Scoped ship belongs to another empire; stepped up
};

/// Pure validation of whether a ship can be commanded by (player, governor).
/// Checks ownership and governor authorization first (unless god is true), then
/// liveness, and finally activity (radiation).
export [[nodiscard]] std::expected<void, CommandableError>
validate_commandable(const Ship& ship, player_t player, governor_t governor,
                     bool god = false) noexcept;

/// Action point pool targeted by a command or domain action.
export enum class APPool : std::uint8_t {
  Star,
  Universe
};

/// Error payload returned when a player lacks action points for an action.
export struct APShortfall {
  APPool pool{APPool::Star};
  ap_t required{0};
};

/// Checks whether `player` has at least `amount` AP in `*star_id` (when
/// present) or the global universe pool (when `std::nullopt`). Returns empty
/// expected for non-positive cost or Deity (`god == true`).
export [[nodiscard]] std::expected<void, APShortfall>
check_ap(EntityManager& em, player_t player, bool god,
         std::optional<starnum_t> star_id, ap_t amount);

/// Atomically verifies and deducts `amount` AP from `*star_id` (when present)
/// or the global universe pool (when `std::nullopt`). Returns `APShortfall`
/// without mutating entities when insufficient.
export [[nodiscard]] std::expected<void, APShortfall>
try_deduct_ap(EntityManager& em, player_t player, bool god,
              std::optional<starnum_t> star_id, ap_t amount);

export namespace GB::presentation {
/// Wire protocol / presentation mode for a client session.
enum class UiMode {
  ASCII,  ///< Server-rendered ASCII text and tables for raw Telnet clients
  JSON,   ///< Newline-delimited JSON envelopes for structured clients
};
}  // namespace GB::presentation

export using GB::presentation::UiMode;

/// Pure snapshot of a session's player, governor, god flag, and scope location.
export struct ScopeContext {
  player_t player{0};
  governor_t governor{0};
  bool god{false};
  ScopeLevel level{ScopeLevel::LEVEL_UNIV};
  starnum_t snum{0};
  planetnum_t pnum{0};
  shipnum_t shipno{0};

  /// Returns the viewer's identity and session privilege without scope state.
  [[nodiscard]] constexpr Actor actor() const noexcept {
    return Actor{.player = player, .governor = governor, .god = god};
  }

  /// Returns true if the viewer has deity privileges or the mortal visibility
  /// condition holds.
  [[nodiscard]] constexpr bool can_see(bool mortal_visible) const noexcept {
    return actor().can_see(mortal_visible);
  }

  /// Returns true if the viewer has explored the star system (or is a Deity).
  [[nodiscard]] bool can_see_star(const Star& star) const noexcept {
    return can_see(star.is_explored_by(player));
  }

  /// Returns true if the viewer has explored or colonized the planet (or is a
  /// Deity).
  [[nodiscard]] bool can_see_planet(const Planet& planet) const noexcept {
    const auto& pinfo = planet.colony(player);
    return can_see(pinfo.explored() || pinfo.has_sectors());
  }

  /// Returns true if private sector telemetry (such as mobilization) is visible
  /// to the viewer (unowned sector, owned by viewer, or Deity).
  [[nodiscard]] bool
  can_see_sector_details(const Sector& sector) const noexcept {
    return can_see(sector.get_owner() == 0 || sector.get_owner() == player);
  }

  /// Returns true if the ship belongs to the viewer's empire (or viewer is a
  /// Deity).
  [[nodiscard]] bool owns_ship(const Ship& ship) const noexcept {
    return can_see(ship.is_owned_by(player));
  }

  /// Returns true if the ship belongs to the viewer's empire and governor is
  /// authorized (or viewer is a Deity).
  [[nodiscard]] bool can_command_ship(const Ship& ship) const noexcept {
    return can_see(ship.is_owned_by(player) &&
                   ship.is_authorized_for(governor));
  }

  /// Returns the enclosing star system ID when this scope is inside a star
  /// system (`LEVEL_STAR`, `LEVEL_PLAN`, or an in-system `LEVEL_SHIP`), or
  /// `std::nullopt` at `LEVEL_UNIV` / deep space.
  [[nodiscard]] constexpr std::optional<starnum_t>
  enclosing_star() const noexcept {
    return (snum > 0) ? std::optional<starnum_t>{snum} : std::nullopt;
  }
};

/// Lightweight, zero-locale string buffer for command and error output.
/// Accepts only `std::string_view`-convertible formatted text, preventing
/// accidental `std::ostream` insertion of raw numbers or domain entities.
export class OutputBuffer {
public:
  struct Span {
    std::size_t offset{0};
    std::size_t length{0};
    bool is_json{false};
  };

  OutputBuffer() = default;

  OutputBuffer& operator<<(std::string_view text) {
    append(text);
    return *this;
  }

  void append(std::string_view text) {
    append_span(text, false);
  }

  void append_json(std::string_view ndjson) {
    append_span(ndjson, true);
  }

  [[nodiscard]] const std::string& str() const noexcept
      [[clang::lifetimebound]] {
    return buffer_;
  }

  void str(std::string_view text) {
    buffer_.assign(text);
    spans_.clear();
    if (!text.empty()) {
      spans_.push_back(
          Span{.offset = 0, .length = text.size(), .is_json = false});
    }
  }

  [[nodiscard]] std::string_view view() const noexcept
      [[clang::lifetimebound]] {
    return buffer_;
  }

  [[nodiscard]] std::span<const Span> spans() const noexcept
      [[clang::lifetimebound]] {
    return spans_;
  }

  [[nodiscard]] std::string_view span_view(const Span& span) const noexcept
      [[clang::lifetimebound]] {
    std::string_view sv{buffer_};
    const std::size_t offset = std::min(span.offset, sv.size());
    sv.remove_prefix(offset);
    if (span.length < sv.size()) {
      sv.remove_suffix(sv.size() - span.length);
    }
    return sv;
  }

  void clear() noexcept {
    buffer_.clear();
    spans_.clear();
  }

  void truncate(std::size_t size) {
    if (size >= buffer_.size()) {
      return;
    }
    buffer_.resize(size);
    while (!spans_.empty() && spans_.back().offset >= size) {
      spans_.pop_back();
    }
    if (!spans_.empty()) {
      spans_.back().length = size - spans_.back().offset;
    }
  }

  [[nodiscard]] bool empty() const noexcept {
    return buffer_.empty();
  }

private:
  void append_span(std::string_view text, bool is_json) {
    if (text.empty()) {
      return;
    }
    const std::size_t offset = buffer_.size();
    buffer_.append(text);
    if (!spans_.empty() && spans_.back().is_json == is_json) {
      spans_.back().length += text.size();
    } else {
      spans_.push_back(
          Span{.offset = offset, .length = text.size(), .is_json = is_json});
    }
  }

  std::string buffer_;
  std::vector<Span> spans_;
};

export class GameObj {
public:
  EntityManager& entity_manager;  ///< Entity lifecycle manager
  OutputBuffer out;               ///< Buffered command and diagnostic output
  SessionRegistry& session_registry;  ///< Session registry for notifications

  // Public utility fields (direct access retained for legacy code patterns)
  std::array<double, 2> zoom = {DEFAULT_MAP_ZOOM,
                                DEFAULT_MAP_ZOOM};  ///< last coords for zoom

  /// Constructs an authenticated session context bound to `(player, governor)`.
  /// Throws `std::invalid_argument` if `player <= 0`, or `EntityNotFoundError`
  /// if no race exists for `player`.
  GameObj(EntityManager& em, SessionRegistry& registry, player_t player,
          governor_t governor = Race::leader_id);

  GameObj(const GameObj&) = delete (
      "GameObj represents an active command session; pass by reference");
  GameObj& operator=(const GameObj&) = delete (
      "GameObj represents an active command session; pass by reference");

  // Getters - return local storage
  [[nodiscard]] player_t player() const {
    return player_;
  }
  [[nodiscard]] governor_t governor() const {
    return governor_;
  }
  /// Returns true if the active session is the race leader.
  [[nodiscard]] bool is_leader() const noexcept {
    return Race::is_leader(governor_);
  }
  /// Returns the active player's race by re-peeking `player()` through
  /// `entity_manager` (never stale across cache clears or rollbacks).
  [[nodiscard]] const Race& race() const;
  /// Returns a read-only reference to the active governor's entry on `race()`.
  [[nodiscard]] const Race::gov& current_governor() const
      [[clang::lifetimebound]] {
    return race().governor(governor_);
  }
  [[nodiscard]] bool god() const {
    return god_;
  }
  [[nodiscard]] bool disconnect_requested() const {
    return disconnect_requested_;
  }
  [[nodiscard]] bool shutdown_requested() const {
    return shutdown_requested_;
  }
  [[nodiscard]] starnum_t snum() const {
    return snum_;
  }
  [[nodiscard]] planetnum_t pnum() const {
    return pnum_;
  }
  [[nodiscard]] shipnum_t shipno() const {
    return shipno_;
  }
  [[nodiscard]] ScopeLevel level() const {
    return level_;
  }
  /// Returns the enclosing star system ID when this scope is inside a star
  /// system (`LEVEL_STAR`, `LEVEL_PLAN`, or an in-system `LEVEL_SHIP`), or
  /// `std::nullopt` at `LEVEL_UNIV` / deep space.
  [[nodiscard]] constexpr std::optional<starnum_t>
  enclosing_star() const noexcept {
    return (snum_ > 0) ? std::optional<starnum_t>{snum_} : std::nullopt;
  }
  /// Returns the enclosing planet ID when this scope is inside a planet
  /// (`LEVEL_PLAN`, or a `LEVEL_SHIP` orbiting/landed on a planet), or
  /// `std::nullopt` otherwise.
  [[nodiscard]] constexpr std::optional<PlanetId> planet_id() const noexcept {
    return PlanetId::try_from(snum_, pnum_);
  }
  /// Returns the session's current scope as a `Place` value.
  [[nodiscard]] Place place() const noexcept;
  [[nodiscard]] UiMode ui_mode() const noexcept {
    return ui_mode_;
  }
  [[nodiscard]] bool color() const noexcept {
    return color_;
  }
  /// Returns a pure value snapshot of the session's active actor identity and
  /// deity privilege (without scope state).
  [[nodiscard]] Actor actor() const noexcept {
    return Actor{.player = player_, .governor = governor_, .god = god_};
  }
  /// Returns a pure value snapshot of the session's current scope and identity.
  [[nodiscard]] ScopeContext scope_context() const noexcept {
    return ScopeContext{
        .player = player_,
        .governor = governor_,
        .god = god_,
        .level = level_,
        .snum = snum_,
        .pnum = pnum_,
        .shipno = shipno_,
    };
  }

  // Setters - update local storage
  /// Rebinds `player()` and clears any saved emulation origin. Throws
  /// `std::invalid_argument` if `p <= 0`, or `EntityNotFoundError` if no race
  /// exists for `p` (leaving `player()` and emulation state unchanged).
  void set_player(player_t p);
  void set_governor(governor_t g) {
    governor_ = g;
  }
  void set_god(bool g) {
    god_ = g;
  }
  void set_disconnect_requested(bool value) {
    disconnect_requested_ = value;
  }
  void set_shutdown_requested(bool value) {
    shutdown_requested_ = value;
  }

  /// Sets scope to universe (`/`), clearing child star, planet, and ship
  /// coordinates.
  void set_scope_univ() noexcept {
    level_ = ScopeLevel::LEVEL_UNIV;
    snum_ = 0;
    pnum_ = 0;
    shipno_ = 0;
    carrier_ancestors_.clear();
  }

  /// Sets scope to `star`, clearing child planet and ship coordinates. Throws
  /// `std::invalid_argument` if `star <= 0`.
  void set_scope_star(starnum_t star);

  /// Sets scope to `planet`, clearing child ship coordinates.
  void set_scope_planet(PlanetId planet) noexcept;

  /// Sets scope to `ship`, peeking the ship in `entity_manager` and syncing its
  /// ancestor carrier chain and enclosing celestial coordinates. Throws
  /// `std::invalid_argument` if `ship <= 0` or `EntityNotFoundError` if `ship`
  /// does not exist.
  void set_scope_ship(shipnum_t ship);

  /// Sets scope from a resolved `Place` value.
  void set_scope(const Place& where);

  /// Applies `gov`'s persistent default scope (`deflevel` / `defsystem` /
  /// `defplanetnum`) and reconciles exploration against live database state.
  void set_default_scope(const Race::gov& gov);

  void set_ui_mode(UiMode mode) noexcept {
    ui_mode_ = mode;
  }
  void set_color(bool c) noexcept {
    color_ = c;
  }

  /// Set the universe scope viewport center coordinates.
  void set_universe_center(UniverseCoordinates coords) noexcept {
    universe_center_ = coords;
  }

  /// Get the universe scope viewport center coordinates.
  [[nodiscard]] UniverseCoordinates universe_center() const noexcept {
    return universe_center_;
  }

  /// Set the system scope viewport center coordinates.
  void set_system_center(SystemCoordinates coords) noexcept {
    system_center_ = coords;
  }

  /// Get the system scope viewport center coordinates.
  [[nodiscard]] SystemCoordinates system_center() const noexcept {
    return system_center_;
  }

  /// Checks whether the active player has `amount` AP in `*star_id` (or the
  /// universe pool when `star_id` is `std::nullopt`).
  [[nodiscard]] std::expected<void, APShortfall>
  check_ap(std::optional<starnum_t> star_id, ap_t amount) const;

  /// Atomically checks and deducts `amount` AP from `*star_id` (or the
  /// universe pool when `star_id` is `std::nullopt`).
  [[nodiscard]] std::expected<void, APShortfall>
  try_deduct_ap(std::optional<starnum_t> star_id, ap_t amount);

  /// Deduct action points for a star system.
  /// \param snum Star system number.
  /// \param amount Number of AP to deduct.
  /// \return true if deduction was successful (or 0 cost / god mode), false if
  /// insufficient AP.
  [[nodiscard]] bool deduct_ap(starnum_t snum, ap_t amount);

  /// Deduct global universe action points.
  /// \param amount Number of AP to deduct.
  /// \return true if deduction was successful (or 0 cost / god mode), false if
  /// insufficient AP.
  [[nodiscard]] bool deduct_univ_ap(ap_t amount);

  /// Validates that a ship is owned by player(), authorized for governor()
  /// (unless god() is true), alive, and active (not irradiated). Emits
  /// diagnostic error messages to out and returns false if any precondition
  /// fails.
  [[nodiscard]] bool check_commandable(const Ship& ship);

  /// Emits the diagnostic message for a CommandableError on `ship` to `out`.
  void report_commandable_error(const Ship& ship, CommandableError error);

  /// Returns the authenticated player ID (the originating Deity while
  /// emulating, or `player()` otherwise).
  [[nodiscard]] player_t real_player() const noexcept {
    return emulated_deity_ ? emulated_deity_->player : player_;
  }
  /// Returns the authenticated governor ID (the originating Deity governor
  /// while emulating, or `governor()` otherwise).
  [[nodiscard]] governor_t real_governor() const noexcept {
    return emulated_deity_ ? emulated_deity_->governor : governor_;
  }
  /// Returns true if this session is currently emulating another empire.
  [[nodiscard]] bool is_emulating() const noexcept {
    return emulated_deity_.has_value();
  }
  /// Returns the native Deity identity if this session is currently emulating
  /// another empire, or `std::nullopt` otherwise.
  [[nodiscard]] std::optional<Recipient> emulated_deity() const noexcept {
    return emulated_deity_;
  }

  /// Switches this session to emulate `(target_player, target_governor)` as a
  /// mortal while preserving the native Deity identity for restoration. Throws
  /// `std::logic_error` if already emulating another empire.
  void emulate(player_t target_player, governor_t target_governor);

  /// Ends active emulation and restores the saved native identity (or marks
  /// `disconnect_requested()` if that identity is no longer active). Throws
  /// `std::logic_error` if not currently emulating.
  [[nodiscard]] SessionStatus end_emulation();

  /// Verifies that `player()` / `governor()` still refer to a non-dissolved
  /// race and appointed governor. Restores a saved Deity emulation origin
  /// (`SessionStatus::EmulationRestored`) or marks `disconnect_requested()`
  /// (`SessionStatus::Invalidated`) when not.
  [[nodiscard]] SessionStatus reconcile_session();

  /// Formats the diagnostic notice emitted when an emulated session restores
  /// its native Deity identity.
  [[nodiscard]] std::string format_emulation_restored_message() const;

  /// Resolves `token` by player name or number to an active (non-dissolved)
  /// empire without emitting output.
  [[nodiscard]] std::expected<player_t, PlayerLookupError>
  find_active_player(std::string_view token) const;

  /// Resolves `token` by player name or number, emitting `"No such player.\n"`
  /// when not found or `"That player has dissolved.\n"` when the target empire
  /// has dissolved.
  [[nodiscard]] std::optional<player_t>
  resolve_active_player(std::string_view token);

  /// Validates an active `ScopeLevel::LEVEL_SHIP` scope, refreshing cached
  /// carrier/celestial parent coordinates when alive and owned (or Deity), or
  /// stepping up to the innermost valid ancestor scope when lost or captured.
  [[nodiscard]] ShipScopeStatus reconcile_ship_scope();

  /// Normalizes the session's full scope hierarchy (`LEVEL_SHIP`, `LEVEL_PLAN`,
  /// `LEVEL_STAR`, `LEVEL_UNIV`), stepping up whenever a scoped ship is lost or
  /// foreign, a star has zero planets, or a celestial body is unexplored by a
  /// mortal player.
  void reconcile_scope();

  /// Renders a view model or command result to `out` via the active
  /// polymorphic Presenter.
  template <typename ViewModel>
  void present(const ViewModel& vm) {
    present_to(out, ui_mode_, vm);
  }

private:
  [[nodiscard]] bool is_valid_ship_scope(const Ship& ship) const noexcept;
  void sync_celestial_coords_from_ship(const Ship& root) noexcept;
  void step_up_from_ship_scope();
  void reconcile_celestial_scope();
  ShipScopeStatus reconcile_ship_scope_internal();

  // All state stored locally
  player_t player_;
  governor_t governor_ = Race::leader_id;
  bool god_ = false;
  bool disconnect_requested_ = false;
  bool shutdown_requested_ = false;
  starnum_t snum_{0};
  planetnum_t pnum_{0};
  shipnum_t shipno_{0};
  ScopeLevel level_ = ScopeLevel::LEVEL_UNIV;
  UiMode ui_mode_ = UiMode::ASCII;
  bool color_ = false;
  UniverseCoordinates universe_center_{0.0, 0.0};
  SystemCoordinates system_center_{0.0, 0.0};
  std::vector<shipnum_t> carrier_ancestors_;
  std::optional<Recipient> emulated_deity_;
};
