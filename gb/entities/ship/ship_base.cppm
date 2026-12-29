// SPDX-License-Identifier: Apache-2.0

/// \file ship_base.cppm
/// \brief Base Ship domain entity class and core ship calculations.

export module gb.entities:ship_base;

import std;

import :planet;
import :race;
import :sector;
import :ship_templates;
import :ship_types;
import :types;
import :tweakables;

export class ShipFactory;
export struct ShipPersistence;
export class SimulatedShip;

namespace ship_detail {

struct HullSpec {
  gun_count_t primary_guns{};
  gun_count_t secondary_guns{};
  population_t max_crew{};
  resource_t max_resource{};
  fuel_t max_fuel{};
  resource_t max_destruct{};
  hangar_t max_hangar{};
};

/// \brief Ensures `special` holds the active variant alternative required by
/// `type` for `owner`.
inline void ensure_valid_special_data(ShipType type,
                                      std::optional<player_t> owner,
                                      SpecialData& special) {
  if (!holds_expected_special_data(type, special)) {
    special = default_special_data(type, owner);
  }
}

/// \brief Returns the active `Payload` inside `special`.
///
/// `Ship` constructors and `validate_subclass_invariants()` guarantee that
/// `special` holds the subclass's payload alternative; terminates without UB
/// if an internal invariant was violated.
template <typename Payload, typename Variant>
[[nodiscard]] constexpr decltype(auto)
special_payload(Variant& special) noexcept {
  if (auto* p = std::get_if<Payload>(std::addressof(special))) [[likely]] {
    return *p;
  }
  std::terminate();
}

[[nodiscard]] constexpr double
sanitize_non_negative_double(double value) noexcept {
  return (std::isfinite(value) && value > 0.0) ? value : 0.0;
}

[[nodiscard]] constexpr weapon_power_t clamp_weapon_power(double raw) {
  return raw > 0.0 ? saturate_trunc<weapon_power_t>(raw) : 0;
}

/// \brief Computes physical hull volume from gun counts and capacity limits.
[[nodiscard]] ship_size_t calculate_hull_size(const HullSpec& spec) noexcept;

void require_finite_non_negative(double value, std::string_view field);
void require_non_negative(std::int64_t value, std::string_view field);
void validate_gun_battery(const GunBattery& battery, std::string_view field);
void validate_scope_target(ScopeLevel level, std::optional<starnum_t> star,
                           std::optional<planetnum_t> planet,
                           std::optional<shipnum_t> ship,
                           std::string_view context);
void require_valid_frame(const OrbitalFrame& frame);
void require_valid_destination(const ShipDestination& destination);
void require_valid_flight_order(const FlightOrder& order);

}  // namespace ship_detail

/// \brief Resolves a launch `ScopeLevel` against an optional enclosing
/// `OrbitalFrame`, failing fast when the requested scope is invalid or the
/// enclosing frame lacks the required star/planet.
export [[nodiscard]] inline OrbitalFrame
resolve_launch_frame(const std::optional<OrbitalFrame>& enclosing,
                     ScopeLevel orbit_level) {
  switch (orbit_level) {
    case ScopeLevel::LEVEL_UNIV:
      return DeepSpace{};
    case ScopeLevel::LEVEL_STAR: {
      const auto star = enclosing ? enclosing_star(*enclosing) : std::nullopt;
      if (!star || *star < 1) {
        throw std::logic_error(
            "launch_to_orbit(LEVEL_STAR) requires an enclosing star system");
      }
      return InStar{*star};
    }
    case ScopeLevel::LEVEL_PLAN: {
      const auto pid = enclosing ? enclosing_planet(*enclosing) : std::nullopt;
      if (!pid) {
        throw std::logic_error(
            "launch_to_orbit(LEVEL_PLAN) requires an enclosing planet");
      }
      return OrbitingPlanet{*pid};
    }
    case ScopeLevel::LEVEL_SHIP:
      throw std::invalid_argument("Cannot launch ship into LEVEL_SHIP orbit");
  }
  throw std::invalid_argument("Cannot launch ship into invalid ScopeLevel");
}

export class Ship {
  friend class ShipFactory;
  friend struct ShipPersistence;
  friend class SimulatedShip;

protected:
  ship_struct
      data_;  // Protected data member for encapsulation and subclass access

private:
  ShipLocation location_{Spaceborne{DeepSpace{}}};

protected:
  [[nodiscard]] ship_struct to_struct() const {
    ship_struct out = data_;
    out.location = location_;
    if (const auto* landed = std::get_if<Landed>(&location_)) {
      out.land_coords = landed->sector;
    }
    return out;
  }

  Ship() {
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  explicit Ship(ship_struct in)
      : data_(std::move(in)), location_(data_.location) {
    validate_ship_type(data_.type);
    validate_ship_type(data_.build_type, "Ship build_type");
    if (const auto* landed = std::get_if<Landed>(&location_)) {
      data_.land_coords = landed->sector;
    }
    data_.location = Spaceborne{DeepSpace{}};
    if (std::holds_alternative<std::monostate>(data_.special)) {
      ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                             data_.special);
    }
  }

public:
  /// \brief Validates all intrinsic invariants on this ship entity, throwing
  /// `std::invalid_argument` if any ownership, numeric, equipment, spatial, or
  /// subclass payload invariant is violated.
  void validate_invariants() const;

protected:
  /// \brief Extension hook for subclasses to validate their typed
  /// `SpecialData` payload and subclass-specific invariants.
  virtual void validate_subclass_invariants() const;

public:
  virtual ~Ship() = default;

  Ship(const Ship&) =
      delete ("Ships are polymorphic entities; use clone() or SimulatedShip");
  Ship& operator=(const Ship&) =
      delete ("Ships are polymorphic entities; use clone() or SimulatedShip");
  Ship(Ship&&) =
      delete ("Ships are polymorphic entities; use clone() or SimulatedShip");
  Ship& operator=(Ship&&) =
      delete ("Ships are polymorphic entities; use clone() or SimulatedShip");

  /// \brief Creates a polymorphic deep copy of this ship preserving dynamic
  /// subclass identity and specialized payload state.
  [[nodiscard]] virtual std::unique_ptr<Ship> clone() const;

  /// \brief Downcasts to `Derived` when this ship's `ShipType` matches; returns
  /// `nullptr` for other concrete ship types, and throws `std::logic_error` on
  /// `SimulatedShip` or when the dynamic type disagrees with `ShipTypeTraits`.
  template <typename Derived>
  [[nodiscard]] Derived* as();

  template <typename Derived>
  [[nodiscard]] const Derived* as() const;

  /// \brief Returns whether this ship is an in-memory simulation clone.
  [[nodiscard]] virtual bool is_simulation() const noexcept {
    return false;
  }

  // =========================================================================
  // ACCESSOR METHODS - const and non-const pairs
  // =========================================================================

  // Ship identity
  [[nodiscard]] shipnum_t number() const noexcept {
    return data_.number;
  }
  /// \brief Assigns a positive ship catalog number (`>= 1`).
  bool set_number(shipnum_t num) noexcept {
    if (num == 0) return false;
    data_.number = num;
    return true;
  }

  [[nodiscard]] std::optional<player_t> owner() const noexcept {
    return data_.owner;
  }
  /// \brief Returns the owning player ID (`>= 1`), throwing `std::logic_error`
  /// if the ship is an unowned autonomous hull.
  [[nodiscard]] player_t require_owner(std::string_view operation) const {
    if (!data_.owner.has_value()) {
      throw std::logic_error(std::format("{} requires an owned ship (#{})",
                                         operation, data_.number));
    }
    return *data_.owner;
  }
  /// \brief Returns true when the ship is owned by `player` (`>= 1`).
  [[nodiscard]] bool is_owned_by(player_t player) const noexcept {
    return data_.owner.has_value() && *data_.owner == player;
  }

  [[nodiscard]] governor_t governor() const noexcept {
    return data_.governor;
  }
  /// \brief Returns the ship's `(owner, governor)` recipient pair, or
  /// `std::nullopt` for unowned autonomous ships.
  [[nodiscard]] std::optional<Recipient> commander() const noexcept {
    if (!data_.owner.has_value()) {
      return std::nullopt;
    }
    return Recipient{.player = *data_.owner, .governor = data_.governor};
  }
  /// \brief Returns the ship's `(owner, governor)` recipient pair, throwing
  /// `std::logic_error` if the ship is an unowned autonomous hull.
  [[nodiscard]] Recipient require_commander(std::string_view operation) const {
    return Recipient{
        .player = require_owner(operation),
        .governor = data_.governor,
    };
  }
  /// \brief Atomically assigns the ship's `(owner, governor)` pair (`>= 1`).
  ///
  /// Validates both IDs before mutating either field and throws
  /// `std::invalid_argument` if either is `< 1`.
  void set_commander(Recipient commander) {
    entity_detail::require_positive(commander.player, "Ship owner");
    entity_detail::require_positive(commander.governor, "Ship governor");
    data_.owner = commander.player;
    data_.governor = commander.governor;
  }
  /// \brief Assigns the ship's controlling governor (`>= 1`).
  ///
  /// Throws `std::logic_error` if the ship is unowned.
  bool set_governor(governor_t gov) {
    if (!data_.owner.has_value()) {
      throw std::logic_error("Cannot assign governor to an unowned ship");
    }
    if (gov < 1) return false;
    data_.governor = gov;
    return true;
  }

  [[nodiscard]] const std::string& name() const noexcept
      [[clang::lifetimebound]] {
    return data_.name;
  }
  /// \brief Updates the ship's display name.
  void set_name(std::string_view name) {
    data_.name = std::string(name);
  }

  [[nodiscard]] const std::string& shipclass() const noexcept
      [[clang::lifetimebound]] {
    return data_.shipclass;
  }
  /// \brief Updates the ship class label or ground movement order string.
  void set_shipclass(std::string_view shipclass) {
    data_.shipclass = std::string(shipclass);
  }

  // Position
  /// \brief Returns continuous position in universe coordinates.
  [[nodiscard]] constexpr UniverseCoordinates coordinates() const noexcept {
    return data_.coordinates;
  }

  /// \brief Sets continuous position in universe coordinates.
  constexpr void set_coordinates(UniverseCoordinates coords) noexcept {
    data_.coordinates = coords;
  }

  // Resources
  [[nodiscard]] double fuel() const noexcept {
    return data_.fuel;
  }

  /// \brief Returns physical mass of embarked crew and troops.
  [[nodiscard]] double crew_mass() const noexcept {
    return data_.crew_mass;
  }

  /// \brief Returns physical mass of carried hangar craft.
  [[nodiscard]] double carried_mass() const noexcept {
    return data_.carried_mass;
  }

  /// \brief Computes physical mass of fuel, resource, and destruct cargo.
  [[nodiscard]] double cargo_mass() const noexcept {
    return data_.fuel * MASS_FUEL +
           static_cast<double>(data_.resource) * MASS_RESOURCE +
           static_cast<double>(data_.destruct) * MASS_DESTRUCT;
  }

  /// \brief Computes total physical ship mass (hull + cargo + crew + carried).
  [[nodiscard]] double mass() const noexcept {
    return local_mass() + data_.carried_mass;
  }

  /// \brief Recomputes crew biological mass from current popn and troops.
  void sync_crew_mass(double race_mass = 1.0) noexcept {
    data_.crew_mass =
        (static_cast<double>(data_.popn) + static_cast<double>(data_.troops)) *
        ship_detail::sanitize_non_negative_double(race_mass);
  }

  /// \brief Updates occupied hangar slots and carried craft mass (clamped >=
  /// 0).
  void sync_carried_hangar(hangar_t occupied, double carried_mass) noexcept {
    data_.hangar = std::max<hangar_t>(0, occupied);
    data_.carried_mass =
        ship_detail::sanitize_non_negative_double(carried_mass);
  }

  /// \brief Adjusts carried hangar craft mass by delta (clamped >= 0.0).
  void adjust_carried_mass(double delta_mass) noexcept {
    if (!std::isfinite(delta_mass)) return;
    data_.carried_mass = std::max(0.0, data_.carried_mass + delta_mass);
  }

  [[nodiscard]] Coordinates land_coords() const noexcept {
    if (const auto* landed = std::get_if<Landed>(&location_)) {
      return landed->sector;
    }
    return data_.land_coords;
  }
  void set_land_coords(const Coordinates c) noexcept {
    data_.land_coords = c;
    if (auto* landed = std::get_if<Landed>(&location_)) {
      landed->sector = c;
    }
  }

  // Stats
  [[nodiscard]] constexpr armor_t armor() const noexcept {
    return data_.armor;
  }
  /// \brief Sets ship hull armor rating (clamped `>= 0`).
  void set_armor(armor_t armor) noexcept {
    data_.armor = std::max<armor_t>(0, armor);
  }

  [[nodiscard]] ship_size_t size() const noexcept {
    return data_.size;
  }
  /// \brief Sets physical hull size (clamped `>= 0`) and synchronizes
  /// `base_mass`.
  void set_size(ship_size_t hull_size) noexcept {
    data_.size = std::max<ship_size_t>(0, hull_size);
    sync_base_mass();
  }

  [[nodiscard]] population_t max_crew() const noexcept {
    return data_.max_crew;
  }
  /// \brief Sets maximum civilian/military crew berth capacity (clamped `>=
  /// 0`).
  void set_max_crew(population_t cap) noexcept {
    data_.max_crew = std::max<population_t>(0, cap);
  }

  [[nodiscard]] resource_t max_resource() const noexcept {
    return data_.max_resource;
  }
  /// \brief Sets maximum cargo resource hold capacity (clamped `>= 0`).
  void set_max_resource(resource_t cap) noexcept {
    data_.max_resource = std::max<resource_t>(0, cap);
  }

  [[nodiscard]] resource_t max_destruct() const noexcept {
    return data_.max_destruct;
  }
  /// \brief Sets maximum destruct munitions capacity (clamped `>= 0`).
  void set_max_destruct(resource_t cap) noexcept {
    data_.max_destruct = std::max<resource_t>(0, cap);
  }

  [[nodiscard]] fuel_t max_fuel() const noexcept {
    return data_.max_fuel;
  }
  /// \brief Sets maximum fuel tank capacity (finite, clamped `>= 0.0`).
  void set_max_fuel(fuel_t cap) noexcept {
    data_.max_fuel = ship_detail::sanitize_non_negative_double(cap);
  }

  [[nodiscard]] speed_t max_speed() const noexcept {
    return data_.max_speed;
  }

  // Build info
  [[nodiscard]] ShipType build_type() const noexcept {
    return data_.build_type;
  }

  [[nodiscard]] resource_t build_cost() const noexcept {
    return data_.build_cost;
  }
  /// \brief Sets ship build cost (clamped `>= 0`).
  void set_build_cost(resource_t build_cost) noexcept {
    data_.build_cost = std::max<resource_t>(0, build_cost);
  }

  /// \brief Calculates empty hull baseline mass based on armor, size, hangar,
  /// and gun batteries.
  [[nodiscard]] double base_mass() const noexcept;

  /// \brief Computes the physical hull size (volume) of this ship from its
  /// gun batteries, crew, cargo, fuel, destruct, and hangar capacities.
  [[nodiscard]] virtual ship_size_t calculate_size() const noexcept;

  /// \brief Synchronizes derived hull size, base_mass, mass (preserving loaded
  /// cargo and hangar craft deltas), build_cost, and complexity.
  void recalculate_hull_stats(bool free_build = false);

  /// \brief Synchronizes stored empty-hull baseline mass with `base_mass()`.
  void sync_base_mass() noexcept {
    data_.base_mass = base_mass();
  }

  [[nodiscard]] constexpr double tech() const noexcept {
    return data_.tech;
  }
  /// \brief Sets ship technology level (must be finite and `>= 0.0`).
  bool set_tech(double tech) noexcept {
    if (!std::isfinite(tech) || tech < 0.0) return false;
    data_.tech = tech;
    return true;
  }

  /// \brief Returns the maximum effective range of this ship's gun weaponry.
  [[nodiscard]] constexpr double gun_range() const noexcept {
    return ::gun_range(data_.tech);
  }

  /// \brief Returns the telescope observation range for this ship.
  [[nodiscard]] double tele_range() const noexcept;

  /// \brief Returns the effective weapon caliber for combat resolution (lasers
  /// and mines fire as LIGHT; missiles fire as HEAVY; otherwise uses the
  /// active gun battery's caliber).
  [[nodiscard]] constexpr guntype_t current_caliber() const noexcept {
    if (is_laser_on()) return guntype_t::LIGHT;
    if (type() == ShipType::STYPE_MINE) return guntype_t::LIGHT;
    if (type() == ShipType::STYPE_MISSILE) return guntype_t::HEAVY;
    return active_gun_caliber();
  }

  /// \brief Evaluates whether the ship crashes during a planetary landing
  /// due to insufficient fuel or hull damage.
  [[nodiscard]] std::tuple<bool, int>
  roll_landing_crash(double required_fuel) const noexcept;

  [[nodiscard]] double complexity() const noexcept {
    return data_.complexity;
  }

  // Cargo
  [[nodiscard]] resource_t destruct() const noexcept {
    return data_.destruct;
  }

  [[nodiscard]] resource_t resource() const noexcept {
    return data_.resource;
  }

  [[nodiscard]] constexpr population_t popn() const noexcept {
    return data_.popn;
  }

  [[nodiscard]] constexpr population_t troops() const noexcept {
    return data_.troops;
  }

  [[nodiscard]] resource_t crystals() const noexcept {
    return data_.crystals;
  }

  // Navigation
  [[nodiscard]] constexpr std::optional<NavigateCourse>
  navigation_course() const noexcept {
    if (const auto* spaceborne = std::get_if<Spaceborne>(&location_)) {
      if (const auto* course =
              std::get_if<NavigateCourse>(&spaceborne->order)) {
        return *course;
      }
    }
    return std::nullopt;
  }

  /// \brief Programs an automated sublight navigation course on a `Spaceborne`
  /// ship, clearing any active destination and pending hyperspace jump order.
  /// \return False if `turns > 0` and the ship is not `Spaceborne`.
  bool set_navigation_course(bearing_t bearing, std::uint32_t turns) noexcept {
    if (turns == 0) {
      clear_navigation();
      return true;
    }
    auto* spaceborne = std::get_if<Spaceborne>(&location_);
    if (spaceborne == nullptr) {
      return false;
    }
    spaceborne->order = NavigateCourse{.bearing = bearing, .turns = turns};
    data_.hyper_drive.on = false;
    return true;
  }

  /// \brief Clears any active automated navigation course.
  void clear_navigation() noexcept {
    if (auto* spaceborne = std::get_if<Spaceborne>(&location_);
        spaceborne != nullptr &&
        std::holds_alternative<NavigateCourse>(spaceborne->order)) {
      spaceborne->order = NoDestination{};
    }
  }

  /// \brief Consumes one turn of automated navigation and clears the course
  /// when no turns remain.
  void advance_navigation() noexcept {
    if (auto* spaceborne = std::get_if<Spaceborne>(&location_)) {
      if (auto* course = std::get_if<NavigateCourse>(&spaceborne->order);
          course != nullptr && course->turns > 1) {
        --course->turns;
        return;
      }
    }
    clear_navigation();
  }

  // Protection
  [[nodiscard]] const ProtectData& protect() const noexcept {
    return data_.protect;
  }

  /// \brief Assigns an escort target ship and enables escort mode.
  /// \return False if target is invalid (<= 0) or equals this ship's own ID.
  bool set_protect_ship(shipnum_t target) noexcept {
    if (target <= 0 || target == data_.number) {
      return false;
    }
    data_.protect.ship = target;
    return true;
  }

  /// \brief Disables ship escort mode and clears the escorted ship reference.
  void clear_protect_ship() noexcept {
    data_.protect.ship = std::nullopt;
  }

  /// \brief Enables or disables automated planetary defense interception.
  void set_planet_defense(bool enabled) noexcept {
    data_.protect.planet = enabled;
  }

  /// \brief Enables or disables evasive maneuvering in combat.
  void set_evade(bool enabled) noexcept {
    data_.protect.evade = enabled;
  }

  /// \brief Sets whether this ship automatically retaliates when attacked.
  void set_auto_retaliate(bool enabled) noexcept {
    data_.protect.retaliate = enabled;
  }

  /// \brief Outcome flags reported when a mounted warp crystal is dismounted.
  struct CrystalDismountEffect {
    bool hyperdrive_discharged{false};
    bool laser_deactivated{false};
  };

  // Special systems
  [[nodiscard]] bool mount() const noexcept {
    return data_.mount;
  }

  /// \brief Equips this ship with a warp crystal mount slot.
  void install_crystal_mount() noexcept {
    data_.mount = true;
  }

  [[nodiscard]] const HyperDriveData& hyper_drive() const noexcept {
    return data_.hyper_drive;
  }

  /// \brief Equips this ship with a functional hyperdrive.
  void install_hyperdrive() noexcept {
    data_.hyper_drive.has = true;
  }

  /// \brief Destroys the hyperdrive subsystem, clearing jump order and charge.
  void destroy_hyperdrive() noexcept {
    data_.hyper_drive.has = false;
    data_.hyper_drive.on = false;
    data_.hyper_drive.charge = 0;
  }

  /// \brief Engages the hyperdrive jump order on a `Spaceborne` ship and
  /// clears automated navigation. If a crystal is mounted, capacitors charge
  /// immediately to jump-ready.
  /// \return False if the ship has no functional hyperdrive or is not
  /// `Spaceborne`; true otherwise.
  bool engage_hyperdrive() noexcept {
    if (!data_.hyper_drive.has ||
        !std::holds_alternative<Spaceborne>(location_)) {
      return false;
    }
    clear_navigation();
    data_.hyper_drive.on = true;
    if (data_.mounted) {
      data_.hyper_drive.charge = HYPER_DRIVE_READY_CHARGE;
    }
    return true;
  }

  /// \brief Disengages any active hyperdrive jump order without discharging.
  void disengage_hyperdrive() noexcept {
    data_.hyper_drive.on = false;
  }

  /// \brief Accumulates hyperdrive capacitor charge toward jump readiness.
  void charge_hyperdrive() noexcept {
    if (!data_.hyper_drive.has) {
      return;
    }
    if (data_.mounted) {
      data_.hyper_drive.charge = HYPER_DRIVE_READY_CHARGE;
    } else if (data_.hyper_drive.charge < HYPER_DRIVE_READY_CHARGE) {
      data_.hyper_drive.charge += 1;
    }
  }

  /// \brief Resets hyperdrive charge to zero (e.g., on crystal dismount).
  /// \return True if the drive held non-zero charge before discharging.
  bool discharge_hyperdrive() noexcept {
    const bool discharged = data_.hyper_drive.charge > 0;
    data_.hyper_drive.charge = 0;
    return discharged;
  }

  /// \brief Completes a hyperspace jump by disengaging and discharging the
  /// drive.
  void complete_hyperjump() noexcept {
    data_.hyper_drive.on = false;
    data_.hyper_drive.charge = 0;
  }

  [[nodiscard]] weapon_power_t cew() const noexcept {
    return data_.cew;
  }

  /// \brief Configures Confined Energy Weapon firing strength (clamped >= 0).
  void set_cew_strength(weapon_power_t strength) noexcept {
    data_.cew = std::max<weapon_power_t>(0, strength);
  }

  [[nodiscard]] weapon_range_t cew_range() const noexcept {
    return data_.cew_range;
  }

  /// \brief Configures Confined Energy Weapon effective range (clamped >= 0).
  void set_cew_range(weapon_range_t range) noexcept {
    data_.cew_range = std::max<weapon_range_t>(0, range);
  }

  /// \brief Destroys the Confined Energy Weapon emitter on critical hit.
  void destroy_cew() noexcept {
    data_.cew = 0;
    data_.cew_range = 0;
  }

  [[nodiscard]] bool cloak() const noexcept {
    return data_.cloak;
  }

  /// \brief Equips this ship with an optical cloaking device.
  void install_cloak() noexcept {
    data_.cloak = true;
  }

  /// \brief Destroys the cloaking device on critical hit.
  void destroy_cloak() noexcept {
    data_.cloak = false;
  }

  [[nodiscard]] bool laser() const noexcept {
    return data_.laser;
  }

  /// \brief Equips this ship with a combat laser mount.
  void install_laser() noexcept {
    data_.laser = true;
  }

  /// \brief Destroys the combat laser assembly and clears fire/focus state.
  void destroy_laser() noexcept {
    data_.laser = false;
    data_.fire_laser = 0;
    data_.focus = false;
  }

  [[nodiscard]] bool focus() const noexcept {
    return data_.focus;
  }

  /// \brief Sets combat laser focus mode; fails if no laser is installed.
  bool set_focus(bool enabled) noexcept {
    if (!data_.laser) {
      data_.focus = false;
      return false;
    }
    data_.focus = enabled;
    return true;
  }

  [[nodiscard]] weapon_power_t fire_laser() const noexcept {
    return data_.fire_laser;
  }

  /// \brief Sets combat laser firing power (clamped >= 0); fails if no laser
  /// is installed.
  bool set_fire_laser(weapon_power_t power) noexcept {
    if (!data_.laser) {
      data_.fire_laser = 0;
      return false;
    }
    data_.fire_laser = std::max<weapon_power_t>(0, power);
    return true;
  }

  // Location and destination
  [[nodiscard]] constexpr const ShipLocation& location() const noexcept {
    return location_;
  }
  [[nodiscard]] constexpr ShipDestination destination() const noexcept {
    if (const auto* spaceborne = std::get_if<Spaceborne>(&location_)) {
      return flight_destination(spaceborne->order);
    }
    return NoDestination{};
  }

  /// Returns the directly orbited star, or `std::nullopt` for deep-space and
  /// `Berthed` ships (resolve a berthed ship's enclosing orbit via
  /// `EntityManager::effective_ship_orbit()`).
  [[nodiscard]] std::optional<starnum_t> orbited_star() const noexcept {
    return visit_nothrow(
        overloaded{
            [](const Spaceborne& s) { return enclosing_star(s.frame); },
            [](const Moored& m) { return enclosing_star(m.frame); },
            [](const Landed& l) -> std::optional<starnum_t> {
              return l.planet.star();
            },
            [](const Berthed&) -> std::optional<starnum_t> {
              return std::nullopt;
            },
        },
        location_);
  }

  /// Returns the directly orbited planet, or `std::nullopt` for non-planetary
  /// and `Berthed` ships (resolve a berthed ship's enclosing orbit via
  /// `EntityManager::effective_ship_orbit()`).
  [[nodiscard]] std::optional<planetnum_t> orbited_planet() const noexcept {
    return visit_nothrow(
        overloaded{
            [](const Spaceborne& s) { return frame_planet(s.frame); },
            [](const Moored& m) { return frame_planet(m.frame); },
            [](const Landed& l) -> std::optional<planetnum_t> {
              return l.planet.planet();
            },
            [](const Berthed&) -> std::optional<planetnum_t> {
              return std::nullopt;
            },
        },
        location_);
  }
  [[nodiscard]] std::optional<PlanetId> orbited_planet_id() const noexcept {
    if (const auto frame = unberthed_frame(location_)) {
      return enclosing_planet(*frame);
    }
    return std::nullopt;
  }

  // Combat
  [[nodiscard]] constexpr damage_t damage() const noexcept {
    return data_.damage;
  }

  [[nodiscard]] radiation_t rad() const noexcept {
    return data_.rad;
  }

  [[nodiscard]] weapon_power_t retaliate() const noexcept {
    return data_.retaliate;
  }

  // Type and speed
  [[nodiscard]] constexpr ShipType type() const noexcept {
    return data_.type;
  }

  /// \brief Returns the immutable class template for this ship's type.
  [[nodiscard]] constexpr const ShipTemplate& get_template() const noexcept {
    return ship_template(data_.type);
  }

  /// \brief Indicates whether this ship class has self/fleet repair capability.
  [[nodiscard]] constexpr bool can_repair() const noexcept {
    return get_template().can_repair;
  }

  /// \brief Indicates whether this ship class incurs ongoing economic
  /// maintenance costs.
  [[nodiscard]] constexpr bool requires_maintenance() const noexcept {
    return get_template().requires_maintenance;
  }

  /// \brief Indicates whether this ship class is capable of planetary landing.
  [[nodiscard]] constexpr bool can_land() const noexcept {
    return get_template().can_land;
  }

  /// \brief Indicates whether this ship class is equipped with a hyperjump
  /// drive.
  [[nodiscard]] constexpr bool can_hyperjump() const noexcept {
    return get_template().can_hyperjump;
  }

  /// \brief Indicates whether this ship class can be modified or customized.
  [[nodiscard]] constexpr bool can_modify() const noexcept {
    return get_template().can_modify;
  }

  /// \brief Indicates whether this ship class can mount warp crystals.
  [[nodiscard]] constexpr bool can_mount() const noexcept {
    return get_template().can_mount;
  }

  /// \brief Indicates whether this ship class can be equipped with a combat
  /// laser.
  [[nodiscard]] constexpr bool can_mount_laser() const noexcept {
    return get_template().can_mount_laser;
  }

  /// \brief Indicates whether this ship class operates as a space port.
  [[nodiscard]] constexpr bool is_starport() const noexcept {
    return get_template().is_starport;
  }

  /// \brief Returns whether this ship currently functions as an operational
  /// planetary starport (alive, undamaged, starport-capable, and landed for
  /// ground-only facilities such as Space Ports and Government Centers).
  [[nodiscard]] constexpr bool is_operational_starport() const noexcept {
    if (!data_.alive || data_.damage != 0 || !is_starport()) {
      return false;
    }
    return get_template().has_engines() ||
           std::holds_alternative<Landed>(location_);
  }

  /// \brief Indicates whether this ship class is equipped to construct other
  /// ships.
  [[nodiscard]] constexpr bool can_construct_ships() const noexcept {
    return get_template().can_construct_ships();
  }

  /// \brief Returns whether this ship is capable of exploring stars and planets
  /// (carrying population/crew or being an automated sensor probe).
  [[nodiscard]] constexpr bool is_exploration_capable() const noexcept {
    return has_sight();
  }

  [[nodiscard]] speed_t speed() const noexcept {
    return data_.speed;
  }
  void set_speed(speed_t spd) noexcept {
    data_.speed = std::clamp<speed_t>(spd, speed_t{}, max_speed_capacity());
  }
  void set_max_speed(speed_t max_spd) noexcept {
    data_.max_speed = std::max<speed_t>(speed_t{}, max_spd);
    data_.speed = std::min(data_.speed, max_speed_capacity());
  }

  // Status flags
  [[nodiscard]] bool active() const noexcept {
    return data_.active;
  }

  /// \brief Sets whether the ship is active (non-irradiated) or disabled by
  /// crew radiation.
  void set_active(bool enabled) noexcept {
    data_.active = enabled;
  }

  [[nodiscard]] bool alive() const noexcept {
    return data_.alive;
  }

  /// \brief Marks the ship as destroyed (`alive = false`).
  void mark_destroyed() noexcept {
    data_.alive = false;
  }

  /// \brief Test/admin helper to forcibly set alive status.
  void admin_override_alive(bool alive) noexcept {
    data_.alive = alive;
  }

  [[nodiscard]] bool mode() const noexcept {
    return data_.mode;
  }

  /// \brief Sets radiative vs explosive warhead detonation mode.
  void set_radiative_mode(bool enabled) noexcept {
    data_.mode = enabled;
  }

  [[nodiscard]] bool bombard() const noexcept {
    return data_.bombard;
  }

  /// \brief Enables or disables automated planetary bombardment orders.
  void set_bombard(bool enabled) noexcept {
    data_.bombard = enabled;
  }

  [[nodiscard]] bool mounted() const noexcept {
    return data_.mounted;
  }

  /// \brief Installs a warp crystal into the mount slot if equipped.
  /// \return False if the ship lacks a crystal mount (`mount()` is false).
  bool mount_crystal() noexcept {
    if (!data_.mount) {
      return false;
    }
    data_.mounted = true;
    return true;
  }

  /// \brief Dismounts any active crystal, discharging hyperdrive and cutting
  /// laser fire power.
  CrystalDismountEffect dismount_crystal() noexcept {
    data_.mounted = false;
    const bool discharged = discharge_hyperdrive();
    const bool deactivated = data_.laser && data_.fire_laser > 0;
    data_.fire_laser = 0;
    return {
        .hyperdrive_discharged = discharged,
        .laser_deactivated = deactivated,
    };
  }

  /// \brief Shatters the mounted crystal during overload, cutting laser fire
  /// power without touching hyperdrive charge.
  void shatter_crystal() noexcept {
    data_.mounted = false;
    data_.fire_laser = 0;
  }

  [[nodiscard]] bool notified() const noexcept {
    return data_.notified;
  }

  /// \brief Records whether the owner has already been sent an alert telegram
  /// for the current stalled/out-of-fuel state.
  void set_notified(bool notified) noexcept {
    data_.notified = notified;
  }

  [[nodiscard]] bool examined() const noexcept {
    return data_.examined;
  }

  /// \brief Marks this ship as having been examined by a player.
  void mark_examined() noexcept {
    data_.examined = true;
  }

  [[nodiscard]] bool on() const noexcept {
    return data_.on;
  }

  /// \brief Turns ship main power/systems on.
  void power_on() noexcept {
    data_.on = true;
  }

  /// \brief Turns ship main power/systems off.
  void power_off() noexcept {
    data_.on = false;
  }

  /// \brief Toggles ship power state and returns the resulting state.
  bool toggle_power() noexcept {
    data_.on = !data_.on;
    return data_.on;
  }

  [[nodiscard]] constexpr const SpecialData& special() const noexcept {
    return data_.special;
  }

  // Merchant and weapons
  /// Returns assigned merchant shipping route channel (1..MAX_ROUTES), or
  /// std::nullopt if unconfigured, invalid, or hull cannot land.
  [[nodiscard]] std::optional<int> merchant() const noexcept {
    if (!can_land() || data_.merchant < 1 || data_.merchant > MAX_ROUTES) {
      return std::nullopt;
    }
    return data_.merchant;
  }

  /// \brief Assigns or clears the automated merchant shipping route channel.
  /// \return False if setting a channel on a hull that cannot land or outside
  /// [1, MAX_ROUTES]; true on success.
  [[nodiscard]] bool set_merchant_route(std::optional<int> route) noexcept {
    if (!route) {
      data_.merchant = 0;
      return true;
    }
    if (!can_land() || *route < 1 || *route > MAX_ROUTES) {
      return false;
    }
    data_.merchant = *route;
    return true;
  }

  [[nodiscard]] ActiveBattery guns() const noexcept {
    return data_.guns;
  }
  [[nodiscard]] ActiveBattery active_battery() const noexcept {
    return data_.guns;
  }

  /// \brief Selects the active gun battery (`PRIMARY`/`SECONDARY` require
  /// mounted guns; `NONE` is always permitted).
  bool set_active_battery(ActiveBattery battery) noexcept {
    if (battery == ActiveBattery::PRIMARY &&
        !data_.primary_battery.has_guns()) {
      return false;
    }
    if (battery == ActiveBattery::SECONDARY &&
        !data_.secondary_battery.has_guns()) {
      return false;
    }
    data_.guns = battery;
    return true;
  }

  // Gun Batteries
  [[nodiscard]] const GunBattery& primary_battery() const noexcept {
    return data_.primary_battery;
  }
  [[nodiscard]] const GunBattery& secondary_battery() const noexcept {
    return data_.secondary_battery;
  }

  /// \brief Returns a pointer to the active gun battery mount, or nullptr if
  /// gun battery mode is NONE or the selected battery has no guns mounted.
  [[nodiscard]] const GunBattery* active_gun_battery() const noexcept {
    if (data_.guns == ActiveBattery::PRIMARY &&
        data_.primary_battery.has_guns()) {
      return &data_.primary_battery;
    }
    if (data_.guns == ActiveBattery::SECONDARY &&
        data_.secondary_battery.has_guns()) {
      return &data_.secondary_battery;
    }
    return nullptr;
  }

  /// \brief Caliber of the active gun battery, or guntype_t::NONE if
  /// offline/empty.
  [[nodiscard]] guntype_t active_gun_caliber() const noexcept {
    const auto* battery = active_gun_battery();
    return battery ? battery->caliber() : guntype_t::NONE;
  }

  /// \brief Formats a summary of both batteries, e.g. "10H/5L" or "0 /0 ".
  [[nodiscard]] std::string battery_summary() const {
    return std::format("{}/{}", primary_battery().to_string(),
                       secondary_battery().to_string());
  }

  /// \brief Atomically sets the primary battery count and caliber.
  void set_primary_battery(gun_count_t count, guntype_t caliber) noexcept {
    data_.primary_battery.set(count, caliber);
  }

  /// \brief Atomically sets the primary battery from a GunBattery value object.
  void set_primary_battery(GunBattery battery) noexcept {
    data_.primary_battery.set(battery.count(), battery.caliber());
  }

  /// \brief Atomically sets the secondary battery count and caliber.
  void set_secondary_battery(gun_count_t count, guntype_t caliber) noexcept {
    data_.secondary_battery.set(count, caliber);
  }

  /// \brief Atomically sets the secondary battery from a GunBattery value
  /// object.
  void set_secondary_battery(GunBattery battery) noexcept {
    data_.secondary_battery.set(battery.count(), battery.caliber());
  }

  /// \brief Applies collateral damage to the primary gun battery mounts and
  /// keeps physical hull size synchronized.
  /// \return The actual number of primary guns destroyed.
  gun_count_t damage_primary_guns(gun_count_t hits) noexcept {
    const auto destroyed = data_.primary_battery.damage(hits);
    if (data_.guns == ActiveBattery::PRIMARY) {
      data_.retaliate = std::min<weapon_power_t>(data_.retaliate,
                                                 data_.primary_battery.count());
    }
    if (destroyed > 0) {
      data_.size = calculate_size();
    }
    return destroyed;
  }

  /// \brief Applies collateral damage to the secondary gun battery mounts and
  /// keeps physical hull size synchronized.
  /// \return The actual number of secondary guns destroyed.
  gun_count_t damage_secondary_guns(gun_count_t hits) noexcept {
    const auto destroyed = data_.secondary_battery.damage(hits);
    if (data_.guns == ActiveBattery::SECONDARY) {
      data_.retaliate = std::min<weapon_power_t>(
          data_.retaliate, data_.secondary_battery.count());
    }
    if (destroyed > 0) {
      data_.size = calculate_size();
    }
    return destroyed;
  }

  /// \brief Sets kinetic retaliation salvo limit clamped to the active gun
  /// battery's mounted count (or 0 if no guns are active).
  void set_retaliate(weapon_power_t salvo) noexcept {
    const auto* battery = active_gun_battery();
    data_.retaliate =
        battery ? std::clamp<weapon_power_t>(salvo, 0, battery->count()) : 0;
  }

  // Hangar
  [[nodiscard]] hangar_t hangar() const noexcept {
    return data_.hangar;
  }

  [[nodiscard]] hangar_t max_hangar() const noexcept {
    return data_.max_hangar;
  }

  /// \brief Adjusts used hangar bay space clamped to [0, max_hangar()].
  void adjust_hangar(hangar_t delta) noexcept {
    if (delta < 0) {
      const hangar_t release = -delta;
      data_.hangar = (release >= data_.hangar) ? 0 : (data_.hangar - release);
    } else {
      data_.hangar += std::min(delta, hangar_space());
    }
  }

  // =========================================================================
  // DOMAIN QUERIES & COMPUTED PROPERTIES
  // =========================================================================

  /// Returns the carrier ship ID if currently berthed inside a carrier hangar.
  [[nodiscard]] std::optional<shipnum_t> carrier_id() const noexcept {
    if (const auto* berthed = std::get_if<Berthed>(&location_)) {
      return berthed->carrier;
    }
    return std::nullopt;
  }

  /// Returns the host ship ID when berthed or moored, or std::nullopt.
  [[nodiscard]] std::optional<shipnum_t> docked_host_id() const noexcept {
    return visit_nothrow(overloaded{
                             [](const Spaceborne&) -> std::optional<shipnum_t> {
                               return std::nullopt;
                             },
                             [](const Landed&) -> std::optional<shipnum_t> {
                               return std::nullopt;
                             },
                             [](const Moored& m) -> std::optional<shipnum_t> {
                               return m.partner;
                             },
                             [](const Berthed& b) -> std::optional<shipnum_t> {
                               return b.carrier;
                             },
                         },
                         location_);
  }

  /// Returns the other ship ID if currently moored ship-to-ship.
  [[nodiscard]] std::optional<shipnum_t> moored_ship_id() const noexcept {
    if (const auto* moored = std::get_if<Moored>(&location_)) {
      return moored->partner;
    }
    return std::nullopt;
  }

  /// Places the ship into deep space (universe scope), undocking if berthed and
  /// clearing any planet orbit field. Throws `std::logic_error` if `Moored`.
  void enter_deep_space() {
    enter_spaceborne(DeepSpace{}, "enter_deep_space");
  }

  /// Places the ship into orbit around its current star system, clearing any
  /// planet orbit field. Throws `std::logic_error` if `Moored` or without an
  /// enclosing star system.
  void enter_star_orbit() {
    require_not_moored("enter_star_orbit");
    const auto star = orbited_star();
    if (!star || *star < 1) {
      throw std::logic_error(
          "enter_star_orbit requires an enclosing star system");
    }
    enter_spaceborne(InStar{*star}, "enter_star_orbit");
  }

  /// Places the ship into orbit around the specified star system. Throws
  /// `std::logic_error` if `Moored`.
  void enter_star_orbit(starnum_t star) {
    if (star < 1) {
      throw std::invalid_argument(
          std::format("enter_star_orbit ({}) must be >= 1", star));
    }
    enter_spaceborne(InStar{star}, "enter_star_orbit");
  }

  /// Places the ship into orbit around the specified planet in its current star
  /// system. Throws `std::logic_error` if `Moored`.
  void enter_planet_orbit(planetnum_t planet) {
    require_not_moored("enter_planet_orbit");
    enter_planet_orbit(PlanetId{orbited_star().value_or(0), planet});
  }

  /// Places the ship into orbit around the specified planet. Throws
  /// `std::logic_error` if `Moored`.
  void enter_planet_orbit(PlanetId planet) {
    enter_spaceborne(OrbitingPlanet{planet}, "enter_planet_orbit");
  }

  /// Lands the ship on the specified sector of its currently orbited planet.
  /// Throws `std::logic_error` if `Moored` or without an enclosing planet.
  void land_on_planet(Coordinates coords) {
    require_not_moored("land_on_planet");
    const auto pid = orbited_planet_id();
    if (!pid) {
      throw std::logic_error("land_on_planet requires an enclosing planet");
    }
    place_on_planet(*pid, coords);
  }

  /// Places the ship directly on a specific sector of `planet` (used for
  /// construction, replication, enrollment, and carrier deployment). Throws
  /// `std::logic_error` if `Moored`.
  void place_on_planet(PlanetId planet, Coordinates coords) {
    require_not_moored("place_on_planet");
    location_ = Landed{.planet = planet, .sector = coords};
    data_.land_coords = coords;
    clear_flight_orders();
  }

  /// Deploys a carried craft from a landed carrier onto the same planetary
  /// surface sector and coordinates. Throws `std::logic_error` if `Moored`.
  void land_on_planet(const Ship& carrier) {
    const auto pid = carrier.orbited_planet_id();
    if (!pid) {
      throw std::logic_error(
          "land_on_planet(carrier) requires carrier at a planet");
    }
    require_not_moored("land_on_planet");
    set_coordinates(carrier.coordinates());
    place_on_planet(*pid, carrier.land_coords());
  }

  /// Berths the ship inside a carrier ship's hangar. Throws `std::logic_error`
  /// if `Moored`.
  void dock_into_carrier(shipnum_t carrier) {
    if (carrier < 1) {
      throw std::invalid_argument("dock_into_carrier requires carrier >= 1");
    }
    require_not_moored("dock_into_carrier");
    location_ = Berthed{.carrier = carrier};
    clear_flight_orders();
  }

  /// Berths the ship inside a carrier ship's hangar.
  void dock_into_carrier(const Ship& carrier) {
    dock_into_carrier(carrier.number());
  }

  /// Synchronizes a berthed ship's celestial coordinates and surface sector
  /// with its root carrier's physical position.
  void sync_carrier_position(UniverseCoordinates coords,
                             Coordinates surface_coords) noexcept {
    set_coordinates(coords);
    set_land_coords(surface_coords);
  }

  /// Whether this ship can be deployed onto a planetary surface from a landed
  /// carrier (true for landable vessels and surface-only ground units).
  [[nodiscard]] constexpr bool can_deploy_to_planet_surface() const noexcept {
    return can_land() || !get_template().has_engines();
  }

  /// Whether this ship can launch into space (true for vessels with engines;
  /// false for speed-0 surface installations and ground vehicles).
  [[nodiscard]] constexpr bool can_launch_into_space() const noexcept {
    return max_speed_capacity() > 0;
  }

  /// Whether this ship can be activated (`order on`) while berthed inside
  /// another vessel's hangar (true only for factories inside a Habitat).
  [[nodiscard]] virtual bool can_be_activated_in_hangar() const noexcept {
    return false;
  }

  /// Symmetrically moors this ship and `other` together in their shared orbital
  /// frame. Both ships must be distinct, have positive ship IDs, be
  /// `Spaceborne`, and occupy the same `OrbitalFrame`; otherwise throws
  /// without mutating either ship.
  void moor_together(Ship& other) {
    require_distinct_numbered_partner(other, "moor_together");
    const auto* self_space = std::get_if<Spaceborne>(&location_);
    const auto* other_space = std::get_if<Spaceborne>(&other.location_);
    if (self_space == nullptr || other_space == nullptr) {
      throw std::logic_error(
          "moor_together requires both ships to be spaceborne");
    }
    if (self_space->frame != other_space->frame) {
      throw std::logic_error(
          "moor_together requires both ships to share an orbital frame");
    }
    const OrbitalFrame frame = self_space->frame;
    dock_with_ship(frame, other.number());
    other.dock_with_ship(frame, number());
  }

  /// Symmetrically unmoors this ship and `other` back into their shared orbital
  /// frame, leaving both `Spaceborne` with `NoDestination`. Both ships must be
  /// distinct, have positive ship IDs, and be mutually `Moored` to each other
  /// in the same `OrbitalFrame`; otherwise throws without mutating either ship.
  void unmoor_together(Ship& other) {
    require_distinct_numbered_partner(other, "unmoor_together");
    const auto* self_moored = std::get_if<Moored>(&location_);
    const auto* other_moored = std::get_if<Moored>(&other.location_);
    if (self_moored == nullptr || other_moored == nullptr) {
      throw std::logic_error(
          "unmoor_together requires both ships to be moored");
    }
    if (self_moored->partner != other.number() ||
        other_moored->partner != number()) {
      throw std::logic_error(
          "unmoor_together requires both ships to be moored to each other");
    }
    if (self_moored->frame != other_moored->frame) {
      throw std::logic_error(
          "unmoor_together requires both ships to share an orbital frame");
    }
    const OrbitalFrame frame = self_moored->frame;
    location_ = Spaceborne{frame};
    clear_flight_orders();
    other.location_ = Spaceborne{frame};
    other.clear_flight_orders();
  }

  /// Whether the ship has an active navigation destination (star, planet, or
  /// ship).
  [[nodiscard]] constexpr bool has_destination() const noexcept {
    return !std::holds_alternative<NoDestination>(destination());
  }

  /// Whether this ship retains its planetary destination upon arriving within
  /// landing distance (e.g. armed missiles awaiting impact in `domissile()`).
  [[nodiscard]] virtual bool
  preserves_planet_destination_on_arrival() const noexcept {
    return false;
  }

  /// Whether the ship has a celestial navigation destination (star or planet).
  [[nodiscard]] constexpr bool has_celestial_destination() const noexcept {
    const ShipDestination dest = destination();
    return std::holds_alternative<StarDestination>(dest) ||
           std::holds_alternative<PlanetDestination>(dest);
  }

  /// Clears any active navigation destination and any active hyperdrive jump
  /// order. No-op when not `Spaceborne` (does not unmoor `Moored` ships).
  void clear_destination() noexcept {
    auto* spaceborne = std::get_if<Spaceborne>(&location_);
    if (spaceborne == nullptr) return;
    if (!std::holds_alternative<NavigateCourse>(spaceborne->order)) {
      spaceborne->order = NoDestination{};
    }
    data_.hyper_drive.on = false;
  }

  /// Sets the navigation destination from a `ShipDestination`, clearing any
  /// active automated navigation course for non-empty destinations and
  /// disabling any active hyperdrive jump order for `NoDestination` or
  /// `ShipTarget`. Validates positive target IDs before mutating.
  /// `NoDestination` is a no-op when not `Spaceborne` (matching
  /// `clear_destination()`); non-empty destinations require a `Spaceborne`
  /// ship and throw `std::logic_error` on `Moored`, `Berthed`, or `Landed`
  /// ships without mutating state.
  void set_destination(ShipDestination dest) {
    ship_detail::require_valid_destination(dest);
    if (std::holds_alternative<NoDestination>(dest)) {
      clear_destination();
      return;
    }
    require_not_moored("set_destination");
    auto* spaceborne = std::get_if<Spaceborne>(&location_);
    if (spaceborne == nullptr) {
      throw std::logic_error("set_destination requires a spaceborne ship");
    }
    spaceborne->order = visit_nothrow(
        [](const auto& target) -> FlightOrder { return target; }, dest);
    if (std::holds_alternative<ShipTarget>(dest)) {
      data_.hyper_drive.on = false;
    }
  }

  /// Sets navigation destination to a star system, clearing any planet or ship
  /// destination. Requires a `Spaceborne` ship.
  void set_star_destination(starnum_t star) {
    set_destination(StarDestination{star});
  }

  /// Sets navigation destination to a planet, clearing any ship destination.
  /// Requires a `Spaceborne` ship.
  void set_planet_destination(PlanetId planet) {
    set_destination(PlanetDestination{planet});
  }

  /// Sets navigation destination to follow or intercept another ship, disabling
  /// any active hyperdrive jump order. Requires a `Spaceborne` ship.
  void set_ship_destination(shipnum_t target_ship) {
    set_destination(ShipTarget{target_ship});
  }

  /// Returns true if governor is authorized to command this ship (the race
  /// leader or the assigned governor).
  [[nodiscard]] bool is_authorized_for(governor_t gov) const noexcept {
    return Race::is_leader(gov) || data_.governor == gov;
  }

  /// Returns true if this ship is alive, active, owned by player, and
  /// authorized for governor.
  [[nodiscard]] bool is_commandable_by(player_t player,
                                       governor_t gov) const noexcept {
    return alive() && active() && is_owned_by(player) && is_authorized_for(gov);
  }

  /// Initializes pure domain state for a newly constructed ship from template
  /// defaults, race attributes, and autoloaded crew/fuel quantities.
  void initialize_constructed_state(const Race& race, governor_t gov,
                                    double load_fuel, population_t load_crew);

  /// Computes the fuel required to maneuver and dock with or assault target.
  [[nodiscard]] double
  docking_fuel_cost(const Ship& target,
                    bool is_assault = false) const noexcept {
    const double dist = target.coordinates().distance_to(coordinates());
    const double multiplier = is_assault ? ASSAULT_FUEL_MULTIPLIER : 1.0;
    return DOCK_BASE_FUEL_COST +
           dist * DOCK_DISTANCE_FUEL_FACTOR * multiplier * std::sqrt(mass());
  }

  /// Returns the base sublight travel distance (in UniverseCoordinates units
  /// per full turn before SHIP_MOVE_SCALE and speed_multiplier scaling) for
  /// this ship's current gravitational scope:
  /// - DeepSpace (600.0): fast interstellar cruise across UNIVSIZE (150,000).
  /// - InStar (300.0): reduced interplanetary cruise inside a star system's
  ///   gravity well (SYSTEMSIZE = 2,000).
  /// - OrbitingPlanet (50.0): fine orbital maneuvering within a planet's
  ///   gravity well (matching PLORBITSIZE = 50) so ships do not overshoot
  ///   orbit.
  /// - Berthed (0.0): ships berthed inside a carrier cannot move on their own.
  [[nodiscard]] constexpr double scope_move_distance() const noexcept {
    const auto frame = unberthed_frame(location_);
    if (!frame) return 0.0;
    return visit_nothrow(
        overloaded{
            [](const DeepSpace&) noexcept { return 600.0; },
            [](const InStar&) noexcept { return 300.0; },
            [](const OrbitingPlanet&) noexcept { return PLORBITSIZE; },
        },
        *frame);
  }

  /// Maps the ship's integer impulse throttle (speed_t 0..9, where 0 is
  /// stationary and 9 is maximum sublight impulse) to its empirical velocity
  /// multiplier. While fuel consumption scales linearly with the throttle
  /// setting (speed * mass * FUEL_USE), sublight distance follows this
  /// diminishing-returns curve (0.61 at speed 1 up to 1.97 at speed 9), making
  /// low throttle settings fuel-efficient for long cruises and high throttle
  /// settings expensive tactical sprints.
  [[nodiscard]] constexpr double speed_multiplier() const {
    switch (data_.speed.value()) {
      case 0:
        return 0.0;
      case 1:
        return 0.61;
      case 2:
        return 1.26;
      case 3:
        return 1.50;
      case 4:
        return 1.73;
      case 5:
        return 1.81;
      case 6:
        return 1.90;
      case 7:
        return 1.93;
      case 8:
        return 1.96;
      case 9:
        return 1.97;
      default:
        throw std::out_of_range("Invalid ship speed");
    }
  }

  /// Computes the sublight distance (in UniverseCoordinates units) traveled in
  /// a single movement segment, scaling the orbital scope base distance by
  /// SHIP_MOVE_SCALE (3.0), the engine throttle multiplier, radiation and hull
  /// damage penalties, and 1 / segments.
  [[nodiscard]] constexpr double
  sublight_move_factor(segments_t segments) const {
    return SHIP_MOVE_SCALE * data_.rad.complement().as_fraction() *
           hull_efficiency() * speed_multiplier() * scope_move_distance() /
           static_cast<double>(segments);
  }

  /// Undocks or launches the ship (including a `Berthed` ship) into an
  /// explicit validated `OrbitalFrame`, clearing any active destination and
  /// disabling hyperdrive. Throws `std::logic_error` if `Moored`; use
  /// `unmoor_together()` instead.
  void undock_into_frame(OrbitalFrame frame) {
    ship_detail::require_valid_frame(frame);
    launch_into_frame(frame, "undock_into_frame");
  }

  /// Launches the ship into orbit or deep space, clearing any active
  /// destination. Throws `std::logic_error` if `Moored`.
  void launch_to_orbit(ScopeLevel orbit_level = ScopeLevel::LEVEL_PLAN) {
    const OrbitalFrame frame =
        resolve_launch_frame(unberthed_frame(location_), orbit_level);
    launch_into_frame(frame, "launch_to_orbit");
  }

  /// Launches a ship into an unberthed carrier's orbital scope, synchronizing
  /// orbital coordinates. Throws `std::logic_error` if `Moored`.
  void launch_from_carrier_to_orbit(const Ship& carrier) {
    const auto frame = unberthed_frame(carrier.location());
    if (!frame) {
      throw std::logic_error(
          "launch_from_carrier_to_orbit requires an unberthed carrier");
    }
    require_not_moored("launch_from_carrier_to_orbit");
    set_coordinates(carrier.coordinates());
    launch_into_frame(*frame, "launch_from_carrier_to_orbit");
  }

  /// \brief Returns true if a craft of the given physical size can fit inside
  /// this ship's remaining hangar space.
  [[nodiscard]] bool can_fit_in_hangar(ship_size_t craft_size) const noexcept {
    return craft_size >= 0 && data_.hangar + craft_size <= data_.max_hangar;
  }

  /// \brief Returns true if the given child craft can fit inside this ship's
  /// remaining hangar space.
  [[nodiscard]] bool can_fit_in_hangar(const Ship& craft) const noexcept {
    return can_fit_in_hangar(craft.size());
  }

  /// \brief Embeds a child craft into this carrier's hangar, updating occupied
  /// hangar space and carried craft mass.
  void load_docked_craft(ship_size_t craft_size, double craft_mass) noexcept {
    data_.hangar += std::max<ship_size_t>(0, craft_size);
    data_.carried_mass += ship_detail::sanitize_non_negative_double(craft_mass);
  }

  /// \brief Embeds a child craft into this carrier's hangar, updating occupied
  /// hangar space and carried craft mass.
  void load_docked_craft(const Ship& craft) noexcept {
    load_docked_craft(craft.size(), craft.mass());
  }

  /// \brief Removes a child craft from this carrier's hangar, updating occupied
  /// hangar space and carried craft mass (both clamped to 0).
  void unload_docked_craft(ship_size_t craft_size, double craft_mass) noexcept {
    data_.hangar = std::max<hangar_t>(
        0, data_.hangar - std::max<ship_size_t>(0, craft_size));
    data_.carried_mass = std::max(
        0.0, data_.carried_mass -
                 ship_detail::sanitize_non_negative_double(craft_mass));
  }

  /// \brief Removes a child craft from this carrier's hangar, updating occupied
  /// hangar space (clamped to 0) and aggregate mass.
  void unload_docked_craft(const Ship& craft) noexcept {
    unload_docked_craft(craft.size(), craft.mass());
  }

  /// \brief Atomically transfers cargo or personnel from this ship to a
  /// destination ship, updating inventories, capacity limits, and physical
  /// masses.
  /// \param destination Target vessel receiving the cargo.
  /// \param cargo Type of cargo or personnel being transferred.
  /// \param amount Maximum quantity to transfer (must be positive).
  /// \param race_mass Biological mass factor for crew and troops.
  /// \return Quantity of cargo actually transferred.
  std::int64_t transfer_cargo_to(Ship& destination, ShipCargoType cargo,
                                 std::int64_t amount,
                                 double race_mass = 1.0) noexcept;

  /// Whether ship has an active combat laser armed and ready to fire.
  [[nodiscard]] constexpr bool is_laser_on() const noexcept {
    return data_.laser && data_.fire_laser > 0;
  }

  /// \brief Computes kinetic retaliation firepower bounded by crew staffing,
  /// programmed salvo limit, and stored destruct munitions.
  [[nodiscard]] weapon_power_t retal_strength() const noexcept {
    if (!alive()) return 0;
    if (get_template().base_speed == 0 &&
        !std::holds_alternative<Landed>(location_)) {
      return 0;
    }
    if (!popn() && type() != ShipType::OTYPE_BERS) return 0;

    const auto* battery = active_gun_battery();
    if (!battery) return 0;

    weapon_power_t avail =
        (type() == ShipType::STYPE_FIGHTER || type() == ShipType::OTYPE_AFV ||
         type() == ShipType::OTYPE_BERS)
            ? battery->count()
            : std::min(std::saturate_cast<weapon_power_t>(
                           std::max<population_t>(0, popn())),
                       battery->count());

    avail = std::min(retaliate(), avail);
    return std::max<weapon_power_t>(0, std::min(destruct_power(), avail));
  }

  /// \brief Computes effective defensive or offensive weapon strength (armed
  /// combat laser strength bounded by fuel, or kinetic retaliation strength).
  [[nodiscard]] weapon_power_t check_retal_strength() const {
    if (!active() || !alive()) return 0;
    if (is_laser_on()) {
      return std::max<weapon_power_t>(
          0, std::min(fire_laser(),
                      ship_detail::clamp_weapon_power(
                          fuel() / ENERGY_WEAPON_FUEL_PER_STRENGTH)));
    }
    return retal_strength();
  }

  /// \brief Consumes weapon fuel (if combat laser or CEW is fired) or destruct
  /// munitions for a weapon discharge of the given strength.
  void consume_weapon_resources(weapon_power_t strength,
                                bool is_cew = false) noexcept {
    if (is_laser_on() || is_cew) {
      consume_fuel(ENERGY_WEAPON_FUEL_PER_STRENGTH *
                   static_cast<double>(strength));
    } else {
      consume_destruct(strength);
    }
  }

  /// \brief Computes effective orbital bombardment firepower based on gun
  /// capacity, hull efficiency, and available destruct munitions.
  [[nodiscard]] weapon_power_t bombardment_strength() const noexcept {
    const auto effective_guns = static_cast<weapon_power_t>(
        static_cast<double>(max_guns_capacity()) * hull_efficiency());
    return std::max<weapon_power_t>(0,
                                    std::min(effective_guns, destruct_power()));
  }

  /// Whether hyperspace jump drive has accumulated sufficient charge to jump.
  [[nodiscard]] bool is_hyper_drive_ready() const noexcept {
    return data_.hyper_drive.is_ready();
  }

  /// Whether ship cargo, fuel, crew, or ammo exceeds design storage limits.
  [[nodiscard]] bool is_overloaded() const noexcept {
    return (data_.resource > max_resource_capacity()) ||
           (data_.fuel > max_fuel_capacity()) ||
           (data_.popn + data_.troops > max_crew_capacity()) ||
           (data_.destruct > max_destruct_capacity());
  }

  /// Whether ship type has an operational on/off activation switch.
  [[nodiscard]] bool has_switch() const noexcept {
    return get_template().has_switch;
  }

  /// Whether ship has planetary bombardment weapon capabilities.
  [[nodiscard]] bool can_bombard() const noexcept {
    return get_template().max_guns != 0;
  }

  /// Whether ship is capable of manual independent orbital navigation.
  [[nodiscard]] virtual bool can_navigate() const noexcept {
    return max_speed_capacity() > 0;
  }

  /// Whether ship can be aimed at specific orbital targets (mirrors/tractors).
  [[nodiscard]] bool can_aim() const noexcept;

  /// Whether ship has sensor visibility / crew sight range.
  [[nodiscard]] constexpr bool has_sight() const noexcept {
    return (data_.type == ShipType::OTYPE_PROBE) || data_.popn > 0;
  }

  /// Effective armor accounting for structural damage.
  [[nodiscard]] constexpr armor_t effective_armor() const noexcept {
    return static_cast<armor_t>(
        (std::int64_t{data_.armor} * data_.damage.complement().value()) / 100);
  }

  /// Active weapon battery strength based on selected gun mode.
  [[nodiscard]] gun_count_t active_guns() const noexcept {
    const auto* battery = active_gun_battery();
    return battery ? battery->count() : 0;
  }

  /// Structural body size excluding maximum hangar bay space.
  [[nodiscard]] ship_size_t shipbody() const noexcept {
    return std::max<ship_size_t>(0, data_.size - data_.max_hangar);
  }

  /// Remaining available hangar space for docking smaller craft.
  [[nodiscard]] hangar_t hangar_space() const noexcept {
    return std::max<hangar_t>(0, data_.max_hangar - data_.hangar);
  }

  /// Available civilian crew capacity accounting for military troops on board.
  [[nodiscard]] population_t available_crew() const noexcept {
    return std::max<population_t>(0, data_.max_crew - data_.troops);
  }

  /// Available military troop capacity accounting for civilian crew on board.
  [[nodiscard]] population_t available_mil() const noexcept {
    return std::max<population_t>(0, data_.max_crew - data_.popn);
  }

  /// \brief Available berth capacity for crew and troops combined
  /// (max_crew_capacity() - (popn + troops)).
  [[nodiscard]] population_t available_crew_capacity() const noexcept {
    const auto total = data_.popn + data_.troops;
    const auto max_cap = max_crew_capacity();
    return (total >= max_cap) ? 0 : (max_cap - total);
  }

  /// \brief Epsilon threshold for fuel comparisons and consumption tests.
  static constexpr double FUEL_EPSILON = 1e-4;

  /// Maximum total crew capacity.
  [[nodiscard]] population_t max_crew_capacity() const noexcept {
    return data_.max_crew;
  }

  /// Maximum cargo resource capacity.
  [[nodiscard]] resource_t max_resource_capacity() const noexcept {
    return data_.max_resource;
  }

  /// Maximum fuel tank capacity.
  [[nodiscard]] fuel_t max_fuel_capacity() const noexcept {
    return data_.max_fuel;
  }

  /// Maximum ammo / ordnance capacity.
  [[nodiscard]] resource_t max_destruct_capacity() const noexcept {
    return data_.max_destruct;
  }

  /// Maximum impulse engine speed throttle.
  [[nodiscard]] constexpr speed_t max_speed_capacity() const noexcept {
    return data_.max_speed;
  }

  /// Maximum alien power crystal storage capacity.
  [[nodiscard]] resource_t max_crystals_capacity() const noexcept {
    return MAX_CRYSTALS;
  }

  /// Repair work capacity per turn (operational status for factories, crew for
  /// others).
  [[nodiscard]] virtual long repair_capacity() const noexcept {
    return available_crew();
  }

  /// Effective build / maintenance cost including factory activation scaling.
  [[nodiscard]] virtual long effective_cost() const noexcept {
    return data_.build_cost;
  }

  /// Morale swing awarded when capturing a defended ship in boarding combat.
  [[nodiscard]] virtual int capture_morale_value() const noexcept {
    return std::saturate_cast<int>(data_.build_cost);
  }

  /// Atmospheric effect dispersed when this ship is launched into planetary
  /// orbit (`std::nullopt` for non-canister hulls).
  [[nodiscard]] virtual std::optional<AtmosphericEffectKind>
  atmospheric_effect_kind() const noexcept {
    return std::nullopt;
  }

  /// Ship classification type letter code.
  [[nodiscard]] char type_letter() const noexcept {
    return get_template().letter;
  }

  /// Ship classification type name.
  [[nodiscard]] std::string_view type_name() const noexcept {
    return get_template().name;
  }

  /// Maximum gun mount capacity from ship template.
  [[nodiscard]] gun_count_t max_guns_capacity() const noexcept {
    return get_template().max_guns;
  }

  /// \brief Hull operational efficiency in [0.0, 1.0] based on damage (1.0 at
  /// 0% damage, 0.0 at 100% damage).
  [[nodiscard]] constexpr double hull_efficiency() const noexcept {
    return data_.damage.complement().as_fraction();
  }

  /// \brief Maximum crystal laser or CEW power rating before risking crystal
  /// burnout: floor(max(0, hull_efficiency * tech /
  /// LASER_SAFE_STRENGTH_DIVISOR)).
  [[nodiscard]] constexpr weapon_power_t max_safe_laser_strength() const {
    return scaled_laser_threshold(LASER_SAFE_STRENGTH_DIVISOR);
  }

  /// \brief Crystal laser or CEW power threshold above which reactor overload
  /// can destroy the ship: floor(max(0, hull_efficiency * tech /
  /// LASER_EXPLODE_STRENGTH_DIVISOR)).
  [[nodiscard]] constexpr weapon_power_t laser_explosion_threshold() const {
    return scaled_laser_threshold(LASER_EXPLODE_STRENGTH_DIVISOR);
  }

  /// \brief Ratio of carried crew to maximum capacity in [0.0, 1.0] (0.0 if
  /// ship has zero capacity).
  [[nodiscard]] double crew_ratio() const noexcept {
    const auto max_crew = max_crew_capacity();
    if (max_crew <= 0) return 0.0;
    return std::clamp(static_cast<double>(data_.popn) /
                          static_cast<double>(max_crew),
                      0.0, 1.0);
  }

  /// \brief Returns whether ship is fueled to maximum capacity (within
  /// epsilon).
  [[nodiscard]] bool is_fully_fueled() const noexcept {
    const auto max_fuel = max_fuel_capacity();
    if (max_fuel == 0) return false;
    return data_.fuel >= static_cast<double>(max_fuel) - FUEL_EPSILON;
  }

  /// \brief Returns whether ship has non-negligible fuel remaining.
  [[nodiscard]] bool has_fuel() const noexcept {
    return data_.fuel > FUEL_EPSILON;
  }

  /// \brief Returns whether ship has at least the requested amount of fuel
  /// (within floating-point epsilon). Non-positive costs are always satisfied.
  [[nodiscard]] bool has_fuel(fuel_t cost) const noexcept {
    return cost <= 0.0 || data_.fuel + FUEL_EPSILON >= cost;
  }

  /// \brief Available cargo capacity remaining for resources.
  [[nodiscard]] resource_t available_resource_capacity() const noexcept {
    return std::max<resource_t>(0, max_resource_capacity() - data_.resource);
  }

  /// \brief Available cargo capacity remaining for destructive munitions.
  [[nodiscard]] resource_t available_destruct_capacity() const noexcept {
    return std::max<resource_t>(0, max_destruct_capacity() - data_.destruct);
  }

  /// \brief Available cargo capacity remaining for warp crystals.
  [[nodiscard]] resource_t available_crystals_capacity() const noexcept {
    return std::max<resource_t>(0, max_crystals_capacity() - data_.crystals);
  }

  /// \brief Returns carried destructive munitions expressed as weapon power
  /// (for warhead detonation yield and ammunition-limited salvo caps).
  [[nodiscard]] weapon_power_t destruct_power() const noexcept {
    return std::saturate_cast<weapon_power_t>(
        std::max<resource_t>(0, data_.destruct));
  }

  // =========================================================================
  // DOMAIN OPERATIONS & STATE TRANSITIONS
  // =========================================================================

  // =========================================================================
  // ADMIN / DEITY OVERRIDES (Commands: fix, do_god)
  // =========================================================================

  /// \brief Applies supernova radiation and blast damage scaled by armor
  /// and segment count.
  [[nodiscard]] DamageResult
  apply_supernova_damage(int nova_stage, segments_t segments) noexcept;

  /// \brief Whether this ship's location is valid for an empire capital
  /// (landed on a planet, or berthed inside a planet-/star-orbiting Habitat).
  [[nodiscard]] bool
  is_valid_capital_site(const Ship* carrier = nullptr) const noexcept {
    if (std::holds_alternative<Landed>(location_)) {
      return true;
    }
    if (const auto* berthed = std::get_if<Berthed>(&location_);
        berthed != nullptr && carrier != nullptr &&
        carrier->number() == berthed->carrier &&
        carrier->type() == ShipType::STYPE_HABITAT) {
      const auto frame = unberthed_frame(carrier->location());
      return frame && enclosing_star(*frame).has_value();
    }
    return false;
  }

  /// \brief Deity override: sets hull damage clamped to [0, 100]%.
  void admin_override_damage(int amt) noexcept {
    data_.damage = Percentage::clamped(amt);
  }

  /// \brief Deity override: sets radiation dosage clamped to [0, 100]%.
  void admin_override_radiation(int amt) noexcept {
    data_.rad = radiation_t::clamped(amt);
  }

  /// \brief Deity override: sets fuel clamped to capacity.
  void admin_override_fuel(fuel_t amt) noexcept {
    data_.fuel = std::clamp(amt, 0.0, static_cast<double>(max_fuel_capacity()));
  }

  /// \brief Deity override: sets cargo resources clamped to capacity.
  void admin_override_resource(resource_t amt) noexcept {
    data_.resource = std::clamp<resource_t>(amt, 0, max_resource_capacity());
  }

  /// \brief Deity override: sets destruct charges clamped to capacity.
  void admin_override_destruct(resource_t amt) noexcept {
    data_.destruct = std::clamp<resource_t>(amt, 0, max_destruct_capacity());
  }

  /// \brief Deity override: sets civilian crew count clamped to available
  /// berth capacity (popn + troops <= max_crew_capacity()) and updates
  /// crew_mass.
  void admin_override_popn(population_t amt, double race_mass = 1.0) noexcept {
    data_.popn = std::clamp<population_t>(amt, 0, available_crew());
    sync_crew_mass(race_mass);
  }

  /// \brief Deity override: sets military troops count clamped to available
  /// berth capacity (popn + troops <= max_crew_capacity()) and updates
  /// crew_mass.
  void admin_override_troops(population_t amt,
                             double race_mass = 1.0) noexcept {
    data_.troops = std::clamp<population_t>(amt, 0, available_mil());
    sync_crew_mass(race_mass);
  }

  /// \brief Deity override: atomically replaces civilian crew and military
  /// troops clamped to joint crew capacity and updates crew_mass.
  void admin_override_crew(population_t popn_amt, population_t troops_amt,
                           double race_mass = 1.0) noexcept {
    clear_crew();
    add_popn(popn_amt, race_mass);
    add_troops(troops_amt, race_mass);
  }

  /// \brief Deity override: sets warp crystal charges clamped to capacity.
  void admin_override_crystals(resource_t count) noexcept {
    data_.crystals = std::clamp<resource_t>(count, 0, max_crystals_capacity());
  }

  /// \brief Deity override: sets maximum fuel tank capacity and clamps loaded
  /// fuel to the new capacity.
  void admin_override_max_fuel(fuel_t amt) noexcept {
    data_.max_fuel = std::max(0.0, amt);
    if (data_.fuel > static_cast<double>(max_fuel_capacity())) {
      admin_override_fuel(static_cast<double>(max_fuel_capacity()));
    }
  }

  /// \brief Deity override: sets used hangar capacity clamped to [0,
  /// max_hangar()].
  void admin_override_hangar(hangar_t amt) noexcept {
    data_.hangar = std::clamp<hangar_t>(amt, 0, data_.max_hangar);
  }

  /// \brief Deity override: sets maximum hangar bay capacity and clamps used
  /// hangar space to the new capacity.
  void admin_override_max_hangar(hangar_t amt) noexcept {
    data_.max_hangar = std::max<hangar_t>(0, amt);
    data_.hangar = std::min(data_.hangar, data_.max_hangar);
  }

  /// \brief Deity override: marks a ship as destroyed.
  void admin_destroy() noexcept {
    data_.alive = false;
    data_.active = false;
    data_.damage = Percentage::clamped(100);
  }

  /// \brief Atomically eliminates all crew and troops and zeroes biological
  /// crew mass.
  void clear_crew() noexcept {
    data_.popn = 0;
    data_.troops = 0;
    data_.crew_mass = 0.0;
  }

  /// \brief Consumes crystals clamped to available stock; returns actual
  /// consumed.
  resource_t consume_crystals(resource_t amt) noexcept {
    if (amt <= 0) return 0;
    const auto actual = std::min<resource_t>(data_.crystals, amt);
    data_.crystals -= actual;
    return actual;
  }

  /// \brief Adds crystals clamped to max capacity. Negative values delegate to
  /// consume_crystals(-amt).
  void add_crystals(resource_t amt) noexcept {
    if (amt < 0) {
      consume_crystals(-amt);
      return;
    }
    const auto actual =
        std::min<resource_t>(amt, available_crystals_capacity());
    data_.crystals += actual;
  }

  /// \brief Authoritative single-ship intrinsic physical mass calculation.
  [[nodiscard]] double local_mass() const noexcept;

  /// \brief Attempts to consume an exact amount of fuel; returns true on
  /// success, false if insufficient fuel.
  [[nodiscard]] bool try_consume_fuel(fuel_t cost) noexcept {
    if (cost <= 0.0) return true;
    if (!has_fuel(cost)) return false;
    const auto actual = std::min(data_.fuel, cost);
    data_.fuel -= actual;
    if (data_.fuel < 0.0) data_.fuel = 0.0;
    return true;
  }

  /// \brief Consumes up to the requested amount of fuel, returning the amount
  /// actually consumed.
  [[nodiscard]] fuel_t consume_up_to_fuel(fuel_t max_amount) noexcept {
    if (max_amount <= 0.0) return 0.0;
    const auto actual = std::min(data_.fuel, max_amount);
    data_.fuel -= actual;
    if (data_.fuel < 0.0) data_.fuel = 0.0;
    return actual;
  }

  /// \brief Attempts to consume an exact amount of resource cargo; returns
  /// true on success, false if insufficient resources.
  [[nodiscard]] bool try_consume_resource(resource_t cost) noexcept {
    if (cost <= 0) return true;
    if (data_.resource < cost) return false;
    data_.resource -= cost;
    return true;
  }

  /// \brief Consumes up to the requested amount of resource cargo, returning
  /// the amount actually consumed.
  [[nodiscard]] resource_t
  consume_up_to_resource(resource_t max_amount) noexcept {
    if (max_amount <= 0) return 0;
    const auto actual = std::min(data_.resource, max_amount);
    data_.resource -= actual;
    return actual;
  }

  /// \brief Attempts to consume an exact amount of destructive charges; returns
  /// true on success, false if insufficient charges.
  [[nodiscard]] bool try_consume_destruct(resource_t cost) noexcept {
    if (cost <= 0) return true;
    if (data_.destruct < cost) return false;
    data_.destruct -= cost;
    return true;
  }

  /// \brief Consumes up to the requested amount of destructive charges,
  /// returning the amount actually consumed.
  [[nodiscard]] resource_t
  consume_up_to_destruct(resource_t max_amount) noexcept {
    if (max_amount <= 0) return 0;
    const auto actual = std::min(data_.destruct, max_amount);
    data_.destruct -= actual;
    return actual;
  }

  /// \brief Increases hull damage by the specified amount, clamped to 100%.
  ///
  /// Protected against overflow and negative values. Returns a DamageResult
  /// indicating actual damage added, new damage level, and whether the ship was
  /// destroyed.
  [[nodiscard]] DamageResult apply_damage(int amt) noexcept {
    if (data_.damage >= 100) {
      return {
          .damage_applied = Percentage{},
          .new_damage = Percentage::clamped(100),
          .destroyed = true,
      };
    }
    if (amt <= 0) {
      return {
          .damage_applied = Percentage{},
          .new_damage = data_.damage,
          .destroyed = false,
      };
    }
    const damage_t prev = data_.damage;
    data_.damage.adjust(amt);
    return {
        .damage_applied =
            Percentage::clamped(data_.damage.value() - prev.value()),
        .new_damage = data_.damage,
        .destroyed = (data_.damage >= 100),
    };
  }

  /// \overload
  [[nodiscard]] DamageResult apply_damage(Percentage amt) noexcept {
    return apply_damage(amt.value());
  }

  /// \brief Increases hull damage by a floating-point amount, rounding and
  /// guarding against negative values.
  template <std::floating_point T>
  [[nodiscard]] DamageResult apply_damage(T amt) noexcept {
    if (!(amt > 0.0)) {
      return {
          .damage_applied = Percentage{},
          .new_damage = data_.damage,
          .destroyed = (data_.damage >= 100),
      };
    }
    if (amt >= 100.0) {
      return apply_damage(100);
    }
    return apply_damage(static_cast<int>(std::lround(amt)));
  }

  /// \brief Repairs hull damage by the specified amount, clamped to 0%.
  void repair_damage(int amt) noexcept {
    if (amt <= 0) return;
    data_.damage -= amt;
  }

  /// \brief Applies radiation dosage following peak-dose semantics.
  void apply_radiation(radiation_t dosage) noexcept {
    data_.rad = std::max(data_.rad, dosage);
  }

  /// \brief Reduces accumulated radiation dose, clamped to 0%.
  void repair_radiation(int amt) noexcept {
    if (amt <= 0) return;
    data_.rad -= amt;
  }

  /// \brief Consumes fuel, clamped to 0.
  void consume_fuel(fuel_t amt) noexcept {
    if (amt <= 0.0) return;
    const auto actual = std::min(data_.fuel, amt);
    data_.fuel -= actual;
    if (data_.fuel < 0.0) data_.fuel = 0.0;
  }

  /// \brief Adds fuel clamped to max fuel capacity. If amt is negative,
  /// delegates to consume_fuel(-amt).
  void add_fuel(fuel_t amt) noexcept {
    if (amt < 0.0) {
      consume_fuel(-amt);
      return;
    }
    const auto max_cap = static_cast<double>(max_fuel_capacity());
    if (data_.fuel >= max_cap) return;
    const auto actual = std::min(amt, max_cap - data_.fuel);
    data_.fuel += actual;
  }

  /// \brief Consumes resources clamped to 0.
  void consume_resource(resource_t amt) noexcept {
    if (amt <= 0) return;
    const auto actual = std::min(data_.resource, amt);
    data_.resource -= actual;
  }

  /// Whether this vessel can strap mineral resources to its external hull
  /// beyond its internal cargo bay capacity (overridden on `ShuttleShip`).
  [[nodiscard]] virtual bool can_strap_cargo_to_hull() const noexcept {
    return false;
  }

  /// Whether carried mineral resources may legally exceed
  /// `max_resource_capacity()` (hull-strapping shuttles and Von Neumann
  /// self-replicators).
  [[nodiscard]] virtual bool can_exceed_resource_capacity() const noexcept {
    return can_strap_cargo_to_hull();
  }

  /// Returns the current fuel level truncated to integer cargo units.
  [[nodiscard]] resource_t fuel_units() const {
    return data_.fuel > 0.0 ? saturate_trunc<resource_t>(data_.fuel) : 0;
  }

  /// Returns remaining fuel capacity in integer cargo units.
  [[nodiscard]] resource_t available_fuel_capacity() const {
    const double diff = max_fuel_capacity() - data_.fuel;
    return diff > 0.0 ? saturate_trunc<resource_t>(diff) : 0;
  }

  /// \brief Adds resources clamped to max resource capacity unless the ship can
  /// strap cargo to its external hull. If amt is negative, delegates to
  /// consume_resource(-amt).
  void add_resource(resource_t amt) noexcept {
    if (amt < 0) {
      consume_resource(-amt);
      return;
    }
    const auto max_cap = max_resource_capacity();
    if (!can_strap_cargo_to_hull() && data_.resource >= max_cap) return;
    const auto actual = can_strap_cargo_to_hull()
                            ? amt
                            : std::min(amt, max_cap - data_.resource);
    data_.resource += actual;
  }

  /// \brief Consumes destruct ordnance clamped to 0.
  void consume_destruct(resource_t amt) noexcept {
    if (amt <= 0) return;
    const auto actual = std::min(data_.destruct, amt);
    data_.destruct -= actual;
  }

  /// \brief Adds destruct ordnance clamped to max destruct capacity. If amt is
  /// negative, delegates to consume_destruct(-amt).
  void add_destruct(resource_t amt) noexcept {
    if (amt < 0) {
      consume_destruct(-amt);
      return;
    }
    const auto max_cap = max_destruct_capacity();
    if (data_.destruct >= max_cap) return;
    const auto actual = std::min(amt, max_cap - data_.destruct);
    data_.destruct += actual;
  }

  /// \brief Adds population and increments biological crew mass based on race
  /// mass, clamped to available joint crew capacity (popn + troops <=
  /// max_crew_capacity()). If amt is negative, delegates to remove_popn(-amt,
  /// race_mass).
  void add_popn(population_t amt, double race_mass) noexcept {
    if (amt < 0) {
      remove_popn(-amt, race_mass);
      return;
    }
    const auto avail = available_crew_capacity();
    if (avail == 0) return;
    const auto actual = std::min(amt, avail);
    data_.popn += actual;
    adjust_crew_mass(actual, race_mass);
  }

  /// \brief Removes population and decrements biological crew mass based on
  /// race mass, clamped to 0.
  void remove_popn(population_t amt, double race_mass) noexcept {
    if (amt <= 0) return;
    const auto actual = std::min(data_.popn, amt);
    data_.popn -= actual;
    adjust_crew_mass(-actual, race_mass);
  }

  /// \brief Adds troops and increments biological crew mass based on race mass,
  /// clamped to available joint crew capacity (popn + troops <=
  /// max_crew_capacity()). If amt is negative, delegates to remove_troops(-amt,
  /// race_mass).
  void add_troops(population_t amt, double race_mass) noexcept {
    if (amt < 0) {
      remove_troops(-amt, race_mass);
      return;
    }
    const auto avail = available_crew_capacity();
    if (avail == 0) return;
    const auto actual = std::min(amt, avail);
    data_.troops += actual;
    adjust_crew_mass(actual, race_mass);
  }

  /// \brief Removes troops and decrements biological crew mass based on race
  /// mass, clamped to 0.
  void remove_troops(population_t amt, double race_mass) noexcept {
    if (amt <= 0) return;
    const auto actual = std::min(data_.troops, amt);
    data_.troops -= actual;
    adjust_crew_mass(-actual, race_mass);
  }

  /// \brief Casualties inflicted on ship personnel.
  struct Casualties {
    population_t crew{0};
    population_t troops{0};
  };

  /// \brief Inflicts casualties on ship crew and troops, and updates ship mass
  /// accordingly. Neither crew nor troops is reduced below 0.
  /// \return Actual casualties deducted {crew_lost, troops_lost}.
  Casualties apply_casualties(population_t crew_loss, population_t troop_loss,
                              double race_mass = 1.0) noexcept {
    const auto old_popn = data_.popn;
    const auto old_troops = data_.troops;
    remove_popn(crew_loss, race_mass);
    remove_troops(troop_loss, race_mass);
    return {.crew = old_popn - data_.popn, .troops = old_troops - data_.troops};
  }

  /// \brief Refuels ship in orbit around a gas giant planet based on ship type
  /// capacity. Returns amount of fuel added (0.0 if not in orbit or not a gas
  /// giant).
  double refuel_from_gas_giant(const Planet& planet);

  /// \brief Processes radiation effects on ship crew and accumulated radiation
  /// decay.
  /// \param update Whether this is a full turn update pass (true) or segment
  /// (false).
  /// \param race_mass Mass per crew/troop unit for the ship's owning race.
  /// \return Whether the ship remains active/mobile after radiation checks.
  bool process_radiation(bool update, double race_mass = 1.0);

  /// \brief Prepares a ship for turn flight, validating ownership, alive
  /// status, radiation mobility, and derelict uncrewed drifting.
  /// \param update Whether this is a full turn update pass (true) or segment
  /// (false).
  /// \param race_mass Mass per crew/troop unit for the ship's owning race.
  /// \return True if ship is alive and ready for turn processing, false if dead
  /// or unowned.
  bool prepare_for_flight(bool update, double race_mass = 1.0);

  /// \brief Synchronizes offline factory technological capability with current
  /// empire technology.
  virtual void sync_factory_technology(const Race&) noexcept {}

  /// \brief Repairs hull damage for a single segment/turn, charging resources
  /// unless self-repairing or docked at a station. Returns damage repaired.
  int repair_hull(segments_t segments, bool docked_at_station = false) noexcept;

  /// \brief Manufactures destructive ordnance from aboard resources and fuel,
  /// consuming inputs proportionally. Returns ordnance units produced.
  resource_t produce_ordnance(
      double owner_tech,
      resource_t max_output = std::numeric_limits<resource_t>::max());

  /// \brief Synthesizes resources from fuel when habitat systems are online.
  /// Returns resource units synthesized.
  resource_t synthesize_habitat_resources() noexcept;

  /// \brief Breeds aboard civilian crew according to race birthrate while
  /// maintaining biological crew_mass. Returns crew added.
  population_t breed_crew(double birthrate, double race_mass);

  /// \brief Recharges fuel, destruct, and resource stores to full hull
  /// capacity for deity-owned ships.
  void recharge_divine_supplies() noexcept;

private:
  [[nodiscard]] constexpr weapon_power_t
  scaled_laser_threshold(double divisor) const {
    return ship_detail::clamp_weapon_power(hull_efficiency() * data_.tech /
                                           divisor);
  }

  [[nodiscard]] static constexpr std::optional<planetnum_t>
  frame_planet(const OrbitalFrame& frame) noexcept {
    if (const auto planet = enclosing_planet(frame)) {
      return planet->planet();
    }
    return std::nullopt;
  }

  void clear_flight_orders() noexcept {
    if (auto* spaceborne = std::get_if<Spaceborne>(&location_)) {
      spaceborne->order = NoDestination{};
    }
    data_.hyper_drive.on = false;
  }

  void dock_with_ship(OrbitalFrame frame, shipnum_t other_ship) noexcept {
    location_ = Moored{.frame = frame, .partner = other_ship};
    clear_flight_orders();
  }

  void require_not_moored(std::string_view operation) const {
    if (std::holds_alternative<Moored>(location_)) {
      throw std::logic_error(
          std::format("{} cannot unilaterally unmoor a moored ship; use "
                      "unmoor_together first",
                      operation));
    }
  }

  void require_distinct_numbered_partner(const Ship& other,
                                         std::string_view operation) const {
    if (this == &other) {
      throw std::logic_error(
          std::format("{} cannot target the same ship instance", operation));
    }
    if (number() < 1 || other.number() < 1) {
      throw std::invalid_argument(std::format(
          "{} requires positive ship IDs on both ships", operation));
    }
    if (number() == other.number()) {
      throw std::logic_error(std::format(
          "{} cannot target two ships with the same ship ID", operation));
    }
  }

  void detach_simulated_mooring() {
    const auto* moored = std::get_if<Moored>(&location_);
    if (moored == nullptr) {
      throw std::logic_error(
          "release_simulated_mooring requires a moored ship");
    }
    const OrbitalFrame frame = moored->frame;
    location_ = Spaceborne{frame};
    clear_flight_orders();
  }

  void enter_spaceborne(OrbitalFrame frame, std::string_view operation) {
    require_not_moored(operation);
    if (auto* spaceborne = std::get_if<Spaceborne>(&location_)) {
      spaceborne->frame = frame;
      return;
    }
    location_ = Spaceborne{frame};
    clear_flight_orders();
  }

  void launch_into_frame(OrbitalFrame frame, std::string_view operation) {
    require_not_moored(operation);
    location_ = Spaceborne{frame};
    clear_flight_orders();
  }

  void validate_numeric_invariants() const;
  void validate_equipment_invariants() const;
  void validate_spatial_invariants() const;
  void adjust_crew_mass(population_t signed_delta, double race_mass) noexcept;
};

// Type traits mapping concrete Ship subclasses to matching ShipType values
// (specialized in ship_subclasses).
export template <typename T>
struct ShipTypeTraits {
  static_assert(std::is_base_of_v<Ship, T>, "T must derive from Ship");
};

namespace ship_detail {

template <typename Derived>
[[nodiscard]] constexpr bool matches_ship_type(ShipType type) noexcept {
  if constexpr (requires { ShipTypeTraits<Derived>::matches(type); }) {
    return ShipTypeTraits<Derived>::matches(type);
  } else {
    return type == ShipTypeTraits<Derived>::expected_type;
  }
}

template <typename Derived, typename Self>
[[nodiscard]] auto* checked_ship_cast(Self* self, const SpecialData& special) {
  static_assert(std::is_base_of_v<Ship, Derived>,
                "Derived must inherit from Ship");
  using Result =
      std::conditional_t<std::is_const_v<Self>, const Derived*, Derived*>;
  if (self->is_simulation()) {
    throw std::logic_error(
        "SimulatedShip cannot be downcast to a concrete Ship subclass");
  }
  if (!matches_ship_type<Derived>(self->type())) {
    return Result{nullptr};
  }
  auto* derived = dynamic_cast<Result>(self);
  if (derived == nullptr) {
    throw std::logic_error(
        "Ship dynamic type does not match ShipTypeTraits for its ShipType");
  }
  if (!holds_expected_special_data(self->type(), special)) {
    throw std::logic_error("Ship payload variant does not match its ShipType");
  }
  return derived;
}

}  // namespace ship_detail

template <typename Derived>
Derived* Ship::as() {
  return ship_detail::checked_ship_cast<Derived>(this, data_.special);
}

template <typename Derived>
const Derived* Ship::as() const {
  return ship_detail::checked_ship_cast<Derived>(this, data_.special);
}

export double raw_cost(const Ship&);
export resource_t cost(const Ship&);
export double complexity(const Ship&);
export double tele_range(ShipType tech_level, double base_range);

/// \brief Returns true when both ships are owned by the same player (`>= 1`).
///
/// Two unowned ships are not treated as having the same owner.
export [[nodiscard]] bool same_owner(const Ship& a, const Ship& b) noexcept {
  return a.owner().has_value() && a.owner() == b.owner();
}

export template <std::derived_from<Ship> T>
struct std::formatter<T> {
  constexpr auto parse(std::format_parse_context& ctx) {
    return ctx.begin();
  }

  auto format(const T& s, auto& ctx) const {
    if (const auto owner = s.owner()) {
      if (s.name().empty()) {
        return std::format_to(ctx.out(), "{}{} [{}]", s.type_letter(),
                              s.number(), *owner);
      }
      return std::format_to(ctx.out(), "{}{} {} [{}]", s.type_letter(),
                            s.number(), s.name(), *owner);
    }
    if (s.name().empty()) {
      return std::format_to(ctx.out(), "{}{} [auto]", s.type_letter(),
                            s.number());
    }
    return std::format_to(ctx.out(), "{}{} {} [auto]", s.type_letter(),
                          s.number(), s.name());
  }
};
