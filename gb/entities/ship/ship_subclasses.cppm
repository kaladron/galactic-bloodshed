// SPDX-License-Identifier: Apache-2.0

/// \file ship_subclasses.cppm
/// \brief Specialized Ship domain subclasses and downcast type traits.

export module gb.entities:ship_subclasses;

import std;

import :planet;
import :sector;
import :ship_base;
import :ship_types;
import :types;

// =========================================================================
// AutonomousShip and Derived Specialty Subclasses
// =========================================================================

export class AutonomousShip : public Ship {
protected:
  [[nodiscard]] MindData& mind() noexcept {
    if (!std::holds_alternative<MindData>(data_.special)) {
      data_.special =
          MindData{.progenitor = data_.owner, .generation = 1, .busy = true};
    }
    return std::get<MindData>(data_.special);
  }
  [[nodiscard]] const MindData& mind() const noexcept {
    if (!std::holds_alternative<MindData>(data_.special)) {
      data_.special =
          MindData{.progenitor = data_.owner, .generation = 1, .busy = true};
    }
    return std::get<MindData>(data_.special);
  }

  AutonomousShip() {
    data_.type = ShipType::OTYPE_VN;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  explicit AutonomousShip(ship_struct in) : Ship(std::move(in)) {}

  void validate_subclass_invariants() const override;

public:
  [[nodiscard]] bool is_busy() const noexcept {
    return mind().busy;
  }
  void set_busy(bool busy) noexcept {
    mind().busy = busy;
  }

  [[nodiscard]] player_t progenitor() const noexcept {
    return mind().progenitor;
  }
  void set_progenitor(player_t p) noexcept {
    mind().progenitor = p;
  }
  [[nodiscard]] std::optional<player_t> target() const noexcept {
    return mind().target_player;
  }
  void set_target(std::optional<player_t> target) noexcept {
    mind().target_player = target;
  }
  [[nodiscard]] std::optional<player_t> who_killed() const noexcept {
    return mind().who_killed;
  }
  void set_who_killed(std::optional<player_t> killer) noexcept {
    mind().who_killed = killer;
  }
  [[nodiscard]] std::uint32_t generation() const noexcept {
    return mind().generation;
  }
  [[nodiscard]] bool is_tampered() const noexcept {
    return mind().tampered;
  }
  void set_tampered(bool tampered) noexcept {
    mind().tampered = tampered;
  }

  /// \brief Initializes this machine's brain as a replicated Von Neumann
  /// offspring of `parent`.
  void inherit_vn_mind_from(const AutonomousShip& parent) noexcept {
    data_.special = MindData{
        .progenitor = parent.progenitor(),
        .target_player = parent.target(),
        .generation = parent.generation() + 1,
        .busy = false,
        .tampered = parent.is_tampered(),
        .who_killed = parent.who_killed(),
    };
  }

  /// \brief Initializes this machine's brain as a newly constructed Berserker
  /// offspring of `parent` targeting `target_player`.
  void
  inherit_berserker_mind_from(const AutonomousShip& parent,
                              std::optional<player_t> target_player) noexcept {
    data_.special = MindData{
        .progenitor = parent.progenitor(),
        .target_player = target_player,
        .generation = parent.generation() + 1,
        .busy = false,
        .tampered = false,
        .who_killed = parent.who_killed(),
    };
  }

  /// \brief Accumulates mined or raided mineral feedstock for self-replication
  /// without clamping to the manual cargo bay limit.
  void accumulate_replication_resources(resource_t amt) noexcept {
    if (amt <= 0) return;
    data_.resource += amt;
  }

  /// \brief Mines resources from a sector, transferring extracted yield to
  /// cargo and fuel.
  resource_t mine_sector(Sector& sector);

  /// \brief Moves an autonomous machine to an adjacent sector when current
  /// sector is depleted.
  Coordinates roam_to_adjacent_sector(const Planet& planet);

  [[nodiscard]] bool can_navigate() const noexcept override {
    return false;
  }

  /// \brief Generates a random binary name for a new Von Neumann machine.
  [[nodiscard]] static std::string generate_binary_name();

protected:
  /// \brief Shared replication setup for spawned Von Neumann / Berserker
  /// offspring: identity, coordinates, combat stats, fuel share, and landing.
  void deploy_replicated_hull(std::string_view name,
                              const AutonomousShip& parent, armor_t armor_bonus,
                              double tech_bonus, double fuel_multiplier,
                              starnum_t snum, planetnum_t pnum) noexcept;
};

export class VonNeumannShip : public AutonomousShip {
  friend class ShipFactory;

protected:
  VonNeumannShip() = default;
  using AutonomousShip::AutonomousShip;

public:
  [[nodiscard]] bool can_exceed_resource_capacity() const noexcept override {
    return true;
  }

  /// \brief Initializes a replicated Von Neumann offspring from its parent.
  void initialize_replicated_from(const AutonomousShip& parent, starnum_t snum,
                                  planetnum_t pnum);
};

export class BerserkerShip : public AutonomousShip {
  friend class ShipFactory;

protected:
  BerserkerShip() {
    data_.type = ShipType::OTYPE_BERS;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using AutonomousShip::AutonomousShip;

public:
  /// \brief Initializes a replicated Berserker warship from its parent.
  void initialize_replicated_from(const AutonomousShip& parent, starnum_t snum,
                                  planetnum_t pnum,
                                  std::optional<player_t> target_player);
};

export class SpaceMirrorShip : public Ship {
  friend class ShipFactory;

private:
  [[nodiscard]] AimedAtData& aim() noexcept {
    if (!std::holds_alternative<AimedAtData>(data_.special)) {
      data_.special = AimedAtData{};
    }
    return std::get<AimedAtData>(data_.special);
  }
  [[nodiscard]] const AimedAtData& aim() const noexcept {
    if (!std::holds_alternative<AimedAtData>(data_.special)) {
      data_.special = AimedAtData{};
    }
    return std::get<AimedAtData>(data_.special);
  }

protected:
  SpaceMirrorShip() {
    data_.type = ShipType::STYPE_MIRROR;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using Ship::Ship;

  void validate_subclass_invariants() const override;

public:
  [[nodiscard]] Percentage intensity() const noexcept {
    return aim().intensity;
  }
  void set_intensity(int intensity) noexcept {
    aim().intensity = Percentage::clamped(intensity);
  }
  [[nodiscard]] std::optional<starnum_t> aimed_star() const noexcept {
    return aim().snum;
  }
  [[nodiscard]] std::optional<planetnum_t> aimed_planet() const noexcept {
    return aim().pnum;
  }
  [[nodiscard]] std::optional<shipnum_t> aimed_ship() const noexcept {
    return aim().shipno;
  }
  [[nodiscard]] ScopeLevel aimed_level() const noexcept {
    return aim().level;
  }

  void clear_aim() noexcept {
    aim() = AimedAtData::unaimed(aim().intensity);
  }
  void aim_at_star(starnum_t star) noexcept {
    aim() = AimedAtData::at_star(star, aim().intensity);
  }
  void aim_at_planet(starnum_t star, planetnum_t planet) noexcept {
    aim() = AimedAtData::at_planet(star, planet, aim().intensity);
  }
  void aim_at_ship(shipnum_t target_ship) noexcept {
    aim() = AimedAtData::at_ship(target_ship, aim().intensity);
  }

  /// Calculates the 0..7 compass aim direction heading toward the given target
  /// coordinates.
  [[nodiscard]] compass_octant_t
  aim_direction(UniverseCoordinates target_coords) const noexcept;

  /// Applies mirror thermal/laser strike damage to an in-system target ship.
  [[nodiscard]] DamageResult strike_ship(Ship& target) const;

  /// Computes planetary surface heating delta at the given coordinates.
  [[nodiscard]] int heat_planet_delta(UniverseCoordinates planet_coords) const;
};

export class SporePodShip : public Ship {
  friend class ShipFactory;

private:
  [[nodiscard]] PodData& pod() noexcept {
    if (!std::holds_alternative<PodData>(data_.special)) {
      data_.special = PodData{};
    }
    return std::get<PodData>(data_.special);
  }
  [[nodiscard]] const PodData& pod() const noexcept {
    if (!std::holds_alternative<PodData>(data_.special)) {
      data_.special = PodData{};
    }
    return std::get<PodData>(data_.special);
  }

protected:
  SporePodShip() {
    data_.type = ShipType::STYPE_POD;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using Ship::Ship;

  void validate_subclass_invariants() const override;

public:
  [[nodiscard]] int decay() const noexcept {
    return pod().decay;
  }
  void set_decay(int decay) noexcept {
    pod().decay = std::max(0, decay);
  }
  [[nodiscard]] int temperature() const noexcept {
    return pod().temperature;
  }
  void set_temperature(int temp) noexcept {
    pod().temperature = std::max(0, temp);
  }

  /// Warms pod toward detonation threshold. Returns true while still below
  /// POD_THRESHOLD, false once ready to explode.
  [[nodiscard]] bool warm(int star_temp, segments_t segments);

  /// Advances pod decay. Returns true while below POD_DECAY, false once
  /// expired.
  [[nodiscard]] bool tick_decay(segments_t segments);
};

export class CanisterShip : public Ship {
  friend class ShipFactory;

protected:
  CanisterShip() {
    data_.type = ShipType::OTYPE_CANIST;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  explicit CanisterShip(ship_struct in) : Ship(std::move(in)) {}

public:
  [[nodiscard]] std::optional<AtmosphericEffectKind>
  atmospheric_effect_kind() const noexcept override {
    return data_.type == ShipType::OTYPE_GREEN
               ? AtmosphericEffectKind::Greenhouse
               : AtmosphericEffectKind::Dust;
  }
};

export class MissileShip : public Ship {
  friend class ShipFactory;

private:
  [[nodiscard]] ImpactData& impact() noexcept {
    if (!std::holds_alternative<ImpactData>(data_.special)) {
      data_.special = ImpactData{};
    }
    return std::get<ImpactData>(data_.special);
  }
  [[nodiscard]] const ImpactData& impact() const noexcept {
    if (!std::holds_alternative<ImpactData>(data_.special)) {
      data_.special = ImpactData{};
    }
    return std::get<ImpactData>(data_.special);
  }

protected:
  MissileShip() {
    data_.type = ShipType::STYPE_MISSILE;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using Ship::Ship;

  void validate_subclass_invariants() const override;

public:
  [[nodiscard]] Coordinates impact_coords() const noexcept {
    return impact().coords;
  }
  [[nodiscard]] bool is_scatter() const noexcept {
    return impact().scatter;
  }
  void set_impact_coords(Coordinates coords) noexcept {
    impact().coords = coords;
    impact().scatter = false;
  }
  void set_scatter() noexcept {
    impact().coords = Coordinates{0, 0};
    impact().scatter = true;
  }

  [[nodiscard]] bool
  preserves_planet_destination_on_arrival() const noexcept override {
    return data_.on != 0;
  }

  /// Resolves wrapped planetary impact coordinates, or std::nullopt in scatter
  /// mode.
  [[nodiscard]] std::optional<Coordinates>
  resolve_impact_coords(const Planet& planet) const noexcept {
    if (is_scatter()) {
      return std::nullopt;
    }
    auto coords = planet.wrap(impact_coords());
    coords.y = std::clamp(coords.y, 0, planet.dimensions().y - 1);
    return coords;
  }
};

export class MineShip : public Ship {
  friend class ShipFactory;

private:
  [[nodiscard]] TriggerData& trigger() noexcept {
    if (!std::holds_alternative<TriggerData>(data_.special)) {
      data_.special = TriggerData{};
    }
    return std::get<TriggerData>(data_.special);
  }
  [[nodiscard]] const TriggerData& trigger() const noexcept {
    if (!std::holds_alternative<TriggerData>(data_.special)) {
      data_.special = TriggerData{};
    }
    return std::get<TriggerData>(data_.special);
  }

protected:
  MineShip() {
    data_.type = ShipType::STYPE_MINE;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using Ship::Ship;

  void validate_subclass_invariants() const override;

public:
  [[nodiscard]] weapon_range_t trigger_radius() const noexcept {
    return trigger().radius;
  }
  void set_trigger_radius(weapon_range_t radius) noexcept {
    trigger().radius = std::max<weapon_range_t>(0, radius);
  }
  [[nodiscard]] bool is_radiative() const noexcept {
    return data_.mode;
  }
  void set_radiative(bool rad) noexcept {
    data_.mode = rad;
  }
};

export enum class GroundMovementError {
  NotTerraformVehicle,
  Stopped,
  EmptyOrders,
  InvalidIndex,
};

export struct GroundStepOutcome {
  Coordinates destination;
  bool out_of_orders{false};
};

export class TerraformerShip : public Ship {
  friend class ShipFactory;

protected:
  [[nodiscard]] TerraformData& terraform() noexcept {
    if (!std::holds_alternative<TerraformData>(data_.special)) {
      data_.special = TerraformData{};
    }
    return std::get<TerraformData>(data_.special);
  }
  [[nodiscard]] const TerraformData& terraform() const noexcept {
    if (!std::holds_alternative<TerraformData>(data_.special)) {
      data_.special = TerraformData{};
    }
    return std::get<TerraformData>(data_.special);
  }

  TerraformerShip() {
    data_.type = ShipType::OTYPE_TERRA;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using Ship::Ship;

  void validate_subclass_invariants() const override;

public:
  [[nodiscard]] std::size_t index() const noexcept {
    return terraform().index;
  }
  void set_index(std::size_t idx) noexcept {
    terraform().index = idx;
  }

  /// Executes one ground movement order step and advances or reflects orders.
  [[nodiscard]] std::expected<GroundStepOutcome, GroundMovementError>
  step_ground_order(const Planet& planet);
};

export class GroundPlowShip : public TerraformerShip {
  friend class ShipFactory;

protected:
  GroundPlowShip() {
    data_.type = ShipType::OTYPE_PLOW;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using TerraformerShip::TerraformerShip;
};

export class TransporterShip : public Ship {
  friend class ShipFactory;

private:
  [[nodiscard]] TransportData& transport() noexcept {
    if (!std::holds_alternative<TransportData>(data_.special)) {
      data_.special = TransportData{};
    }
    return std::get<TransportData>(data_.special);
  }
  [[nodiscard]] const TransportData& transport() const noexcept {
    if (!std::holds_alternative<TransportData>(data_.special)) {
      data_.special = TransportData{};
    }
    return std::get<TransportData>(data_.special);
  }

protected:
  TransporterShip() {
    data_.type = ShipType::OTYPE_TRANSDEV;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using Ship::Ship;

  void validate_subclass_invariants() const override;

public:
  [[nodiscard]] std::optional<shipnum_t> target_ship() const noexcept {
    return transport().target_ship;
  }
  void set_target_ship(std::optional<shipnum_t> target) noexcept {
    transport().target_ship = target;
  }
};

export class ToxicWasteShip : public Ship {
  friend class ShipFactory;

private:
  [[nodiscard]] WasteData& waste() noexcept {
    if (!std::holds_alternative<WasteData>(data_.special)) {
      data_.special = WasteData{};
    }
    return std::get<WasteData>(data_.special);
  }
  [[nodiscard]] const WasteData& waste() const noexcept {
    if (!std::holds_alternative<WasteData>(data_.special)) {
      data_.special = WasteData{};
    }
    return std::get<WasteData>(data_.special);
  }

protected:
  ToxicWasteShip() {
    data_.type = ShipType::OTYPE_TOXWC;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using Ship::Ship;

  void validate_subclass_invariants() const override;

public:
  [[nodiscard]] Percentage toxic_level() const noexcept {
    return waste().toxic;
  }
  void set_toxic_level(int toxic) noexcept {
    waste().toxic = Percentage::clamped(toxic);
  }
};

export class FactoryShip : public Ship {
  friend class ShipFactory;

protected:
  FactoryShip() {
    data_.type = ShipType::OTYPE_FACTORY;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  explicit FactoryShip(ship_struct in) : Ship(std::move(in)) {
    data_.type = ShipType::OTYPE_FACTORY;
  }

  void validate_subclass_invariants() const override;

private:
  [[nodiscard]] FactoryBlueprint& blueprint_mut() noexcept {
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
    return std::get<FactoryBlueprint>(data_.special);
  }

public:
  [[nodiscard]] const FactoryBlueprint& blueprint() const noexcept {
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
    return std::get<FactoryBlueprint>(data_.special);
  }
  /// \brief Replaces the stored blueprint after validating `build_type`,
  /// clamping numeric capacities and weapon ratings to finite non-negative
  /// values.
  void restore_blueprint(FactoryBlueprint bp);

  /// \brief Updates the manufactured ship class label on the blueprint.
  void set_blueprint_class(std::string_view shipclass) {
    blueprint_mut().shipclass = std::string(shipclass);
  }
  /// \brief Updates the designated target hull type on the blueprint.
  void set_blueprint_build_type(ShipType build_type) {
    validate_ship_type(build_type, "Ship blueprint.build_type");
    blueprint_mut().build_type = build_type;
  }
  /// \brief Sets CEW weapon power and range on the blueprint (`>= 0`).
  void set_blueprint_cew(weapon_power_t power, weapon_range_t range) noexcept {
    auto& bp = blueprint_mut();
    bp.cew = std::max<weapon_power_t>(0, power);
    bp.cew_range = std::max<weapon_range_t>(0, range);
  }
  /// \brief Sets the primary weapon battery on the stored blueprint.
  void set_blueprint_primary_battery(GunBattery battery) noexcept {
    blueprint_mut().primary_battery = battery;
  }
  /// \brief Sets stealth cloaking on the stored blueprint.
  void set_blueprint_cloak(bool enabled) noexcept {
    blueprint_mut().cloak = enabled;
  }
  /// \brief Sets combat laser equipment on the stored blueprint.
  void set_blueprint_laser(bool enabled) noexcept {
    blueprint_mut().laser = enabled;
  }
  /// \brief Sets hyperdrive equipment on the stored blueprint.
  void set_blueprint_hyperdrive(bool enabled) noexcept {
    blueprint_mut().has_hyperdrive = enabled;
  }
  /// \brief Sets blueprint build cost (clamped `>= 0`).
  void set_blueprint_build_cost(resource_t cost) noexcept {
    blueprint_mut().build_cost = std::max<resource_t>(0, cost);
  }
  /// \brief Sets blueprint hangar bay capacity (clamped `>= 0`).
  void set_blueprint_max_hangar(hangar_t max_h) noexcept {
    blueprint_mut().max_hangar = std::max<hangar_t>(0, max_h);
  }
  [[nodiscard]] bool has_design() const noexcept {
    return blueprint().is_configured();
  }

  /// Resets the manufactured vessel blueprint to the defaults of `build_type`
  /// gated by `race` discoveries, without altering this factory's physical
  /// hull.
  void configure_blueprint(ShipType build_type, const Race* race = nullptr,
                           std::string_view shipclass = {});

  /// Recomputes `build_cost`, `base_mass`, and `complexity` on the stored
  /// blueprint using `Ship`'s canonical hull formulas, returning the
  /// manufactured ship's physical size.
  ship_size_t recalculate_blueprint_stats(bool free_build = false);

  /// Computes the physical hull volume of the manufactured vessel design.
  [[nodiscard]] ship_size_t blueprint_size() const noexcept;

  /// Computes the hangar volume occupied once brought online inside a Habitat.
  [[nodiscard]] ship_size_t online_habitat_size() const noexcept {
    return 1 + static_cast<ship_size_t>(HAB_FACT_SIZE *
                                        static_cast<double>(blueprint_size()));
  }

  [[nodiscard]] ship_size_t calculate_size() const noexcept override {
    if (data_.on && data_.whatorbits == ScopeLevel::LEVEL_SHIP) {
      return online_habitat_size();
    }
    return Ship::calculate_size();
  }

  /// Materializes a standalone prototype `Ship` from this factory's blueprint.
  [[nodiscard]] std::unique_ptr<Ship> instantiate_blueprint() const;

  [[nodiscard]] bool can_be_activated_in_hangar() const noexcept override {
    return true;
  }

  [[nodiscard]] long repair_capacity() const noexcept override {
    return data_.on;
  }

  [[nodiscard]] long effective_cost() const noexcept override {
    return 2L * blueprint().build_cost * data_.on + get_template().build_cost;
  }

  [[nodiscard]] int capture_morale_value() const noexcept override {
    return 0;
  }

  void sync_factory_technology(const Race& race) noexcept override {
    if (!data_.on) {
      data_.tech = race.tech();
    }
  }
};

/// \brief Utility shuttle supporting hull-strapped external resource cargo when
/// not berthed inside a carrier hangar.
export class ShuttleShip : public Ship {
  friend class ShipFactory;

protected:
  ShuttleShip() {
    data_.type = ShipType::STYPE_SHUTTLE;
    ship_detail::ensure_valid_special_data(data_.type, data_.owner,
                                           data_.special);
  }
  using Ship::Ship;

public:
  [[nodiscard]] bool can_strap_cargo_to_hull() const noexcept override {
    return data_.whatorbits != ScopeLevel::LEVEL_SHIP;
  }
};

/// \brief Transient in-memory ship clone for "what-if" flight simulations.
/// Guarantees that hypothetical modifications cannot be persisted to the
/// database.
export class SimulatedShip : public Ship {
  shipnum_t source_ship_number_{0};

  SimulatedShip(ship_struct in, shipnum_t source_num)
      : Ship(std::move(in)), source_ship_number_(source_num) {}

public:
  explicit SimulatedShip(const Ship& base);

  SimulatedShip(const SimulatedShip&) =
      delete ("SimulatedShip is polymorphic/non-copyable; use clone()");
  SimulatedShip& operator=(const SimulatedShip&) =
      delete ("SimulatedShip is polymorphic/non-copyable; use clone()");
  SimulatedShip(SimulatedShip&&) =
      delete ("SimulatedShip is non-movable; pass by reference or unique_ptr");
  SimulatedShip& operator=(SimulatedShip&&) =
      delete ("SimulatedShip is non-movable; pass by reference or unique_ptr");

  template <typename Derived>
  Derived* as() =
      delete ("SimulatedShip cannot be downcast to a concrete Ship subclass");
  template <typename Derived>
  const Derived* as() const =
      delete ("SimulatedShip cannot be downcast to a concrete Ship subclass");

  [[nodiscard]] bool is_simulation() const noexcept override {
    return true;
  }

  [[nodiscard]] std::unique_ptr<Ship> clone() const override {
    return std::unique_ptr<Ship>(
        new SimulatedShip(to_struct(), source_ship_number_));
  }

  /// \brief Original carrier ship ID for read-only hangar mass aggregation.
  [[nodiscard]] shipnum_t source_ship_number() const noexcept {
    return source_ship_number_;
  }

  /// \brief Sets simulated fuel clamped to max capacity.
  void set_simulated_fuel(fuel_t fuel) noexcept {
    const auto max_cap = static_cast<double>(max_fuel_capacity());
    data_.fuel = std::clamp(fuel, 0.0, max_cap);
  }
};

static_assert(sizeof(AutonomousShip) == sizeof(Ship));
static_assert(sizeof(VonNeumannShip) == sizeof(Ship));
static_assert(sizeof(BerserkerShip) == sizeof(Ship));
static_assert(sizeof(SpaceMirrorShip) == sizeof(Ship));
static_assert(sizeof(SporePodShip) == sizeof(Ship));
static_assert(sizeof(CanisterShip) == sizeof(Ship));
static_assert(sizeof(MissileShip) == sizeof(Ship));
static_assert(sizeof(MineShip) == sizeof(Ship));
static_assert(sizeof(TerraformerShip) == sizeof(Ship));
static_assert(sizeof(GroundPlowShip) == sizeof(Ship));
static_assert(sizeof(TransporterShip) == sizeof(Ship));
static_assert(sizeof(ToxicWasteShip) == sizeof(Ship));
static_assert(sizeof(FactoryShip) == sizeof(Ship));
static_assert(sizeof(ShuttleShip) == sizeof(Ship));

export template <>
struct ShipTypeTraits<AutonomousShip> {
  using payload_type = MindData;
  [[nodiscard]] static constexpr bool matches(ShipType type) noexcept {
    return type == ShipType::OTYPE_VN || type == ShipType::OTYPE_BERS;
  }
};

export template <>
struct ShipTypeTraits<VonNeumannShip> {
  using payload_type = MindData;
  static constexpr ShipType expected_type = ShipType::OTYPE_VN;
};

export template <>
struct ShipTypeTraits<BerserkerShip> {
  using payload_type = MindData;
  static constexpr ShipType expected_type = ShipType::OTYPE_BERS;
};

export template <>
struct ShipTypeTraits<SpaceMirrorShip> {
  using payload_type = AimedAtData;
  [[nodiscard]] static constexpr bool matches(ShipType type) noexcept {
    switch (type) {
      case ShipType::STYPE_MIRROR:
      case ShipType::OTYPE_STELE:
      case ShipType::OTYPE_GTELE:
      case ShipType::OTYPE_TRACT:
        return true;
      default:
        return false;
    }
  }
};

export template <>
struct ShipTypeTraits<SporePodShip> {
  using payload_type = PodData;
  static constexpr ShipType expected_type = ShipType::STYPE_POD;
};

export template <>
struct ShipTypeTraits<CanisterShip> {
  using payload_type = std::monostate;
  [[nodiscard]] static constexpr bool matches(ShipType type) noexcept {
    return type == ShipType::OTYPE_CANIST || type == ShipType::OTYPE_GREEN;
  }
};

export template <>
struct ShipTypeTraits<MissileShip> {
  using payload_type = ImpactData;
  static constexpr ShipType expected_type = ShipType::STYPE_MISSILE;
};

export template <>
struct ShipTypeTraits<MineShip> {
  using payload_type = TriggerData;
  static constexpr ShipType expected_type = ShipType::STYPE_MINE;
};

export template <>
struct ShipTypeTraits<TerraformerShip> {
  using payload_type = TerraformData;
  [[nodiscard]] static constexpr bool matches(ShipType type) noexcept {
    return type == ShipType::OTYPE_TERRA || type == ShipType::OTYPE_PLOW;
  }
};

export template <>
struct ShipTypeTraits<GroundPlowShip> {
  using payload_type = TerraformData;
  static constexpr ShipType expected_type = ShipType::OTYPE_PLOW;
};

export template <>
struct ShipTypeTraits<TransporterShip> {
  using payload_type = TransportData;
  static constexpr ShipType expected_type = ShipType::OTYPE_TRANSDEV;
};

export template <>
struct ShipTypeTraits<ToxicWasteShip> {
  using payload_type = WasteData;
  static constexpr ShipType expected_type = ShipType::OTYPE_TOXWC;
};

export template <>
struct ShipTypeTraits<FactoryShip> {
  using payload_type = FactoryBlueprint;
  static constexpr ShipType expected_type = ShipType::OTYPE_FACTORY;
};

export template <>
struct ShipTypeTraits<ShuttleShip> {
  using payload_type = std::monostate;
  static constexpr ShipType expected_type = ShipType::STYPE_SHUTTLE;
};

// ShipFactory - instantiates polymorphic Ship subclasses from canonical
// ShipType templates (persistence hydration goes through ShipPersistence)
export class ShipFactory {
  friend class Ship;
  friend class FactoryShip;
  friend struct ShipPersistence;

  [[nodiscard]] static std::unique_ptr<Ship> create(ship_struct data);

public:
  [[nodiscard]] static std::unique_ptr<Ship>
  create_from_template(ShipType type, player_t owner = 1);
};

/// Persistence hydration boundary between aggregate `ship_struct` storage
/// records (used by Glaze JSON reflection) and polymorphic `Ship` entities.
export struct ShipPersistence {
  [[nodiscard]] static std::unique_ptr<Ship> from_struct(ship_struct data) {
    return ShipFactory::create(std::move(data));
  }
  [[nodiscard]] static ship_struct to_struct(const Ship& ship) {
    if (ship.is_simulation()) {
      throw std::logic_error("SimulatedShip is a transient simulation clone "
                             "and cannot be persisted");
    }
    return ship.to_struct();
  }
  static ship_struct to_struct(const SimulatedShip&) = delete (
      "SimulatedShip is a transient simulation clone and cannot be "
      "persisted");
};

export std::expected<char, GroundMovementError>
get_ground_order(const Ship& ship, std::size_t index);

/// \brief Result of a single ground vehicle movement step.
export struct GroundStepResult {
  Coordinates destination;
  bool bounced{false};

  constexpr bool operator==(const GroundStepResult&) const = default;
};

/// \brief Reflects a keypad movement direction vertically across a polar
/// boundary.
export constexpr char reflect_polar_order(char order) noexcept {
  switch (order) {
    case '1':
      return '7';
    case '2':
      return '8';
    case '3':
      return '9';
    case '7':
      return '1';
    case '8':
      return '2';
    case '9':
      return '3';
    default:
      return order;
  }
}

/// \brief Calculates destination coordinates and polar bounce status for a
/// ground movement step.
export GroundStepResult calculate_ground_step(const Planet& planet, char order,
                                              Coordinates from) noexcept;
