// SPDX-License-Identifier: Apache-2.0

/// \file ship_types.cppm
/// \brief Ship domain enums, component value objects, and serialization POD
/// struct.

export module gb.entities:ship_types;

import std;

import :types;
import :tweakables;

export enum class guntype_t : std::uint8_t {
  NONE = 0,
  LIGHT = 1,
  MEDIUM = 2,
  HEAVY = 3,
};

/// \brief Returns the integer caliber multiplier for combat and mass
/// calculations.
export [[nodiscard]] constexpr gun_caliber_t
gun_caliber(guntype_t caliber) noexcept {
  switch (caliber) {
    case guntype_t::LIGHT:
      return 1;
    case guntype_t::MEDIUM:
      return 2;
    case guntype_t::HEAVY:
      return 3;
    case guntype_t::NONE:
      return 0;
  }
  std::unreachable();
}

/// Get display character for gun caliber type
/// \param caliber Gun caliber type (guntype_t::NONE=0, guntype_t::LIGHT=1,
/// guntype_t::MEDIUM=2, guntype_t::HEAVY=3)
/// \return Character representing caliber ('L', 'M', 'H', or ' ' for none)
export constexpr char caliber_char(guntype_t caliber) {
  switch (caliber) {
    case guntype_t::LIGHT:
      return 'L';
    case guntype_t::MEDIUM:
      return 'M';
    case guntype_t::HEAVY:
      return 'H';
    case guntype_t::NONE:
      return ' ';
  }
  return ' ';
}

/// \brief Parses a gun battery caliber name ("light", "medium", "heavy") into a
/// guntype_t.
export constexpr std::optional<guntype_t>
parse_caliber_name(std::string_view name) noexcept {
  if (name == "light") return guntype_t::LIGHT;
  if (name == "medium") return guntype_t::MEDIUM;
  if (name == "heavy") return guntype_t::HEAVY;
  return std::nullopt;
}

export enum class ActiveBattery : std::uint8_t {
  NONE = 0,
  PRIMARY = 1,
  SECONDARY = 2,
};

/// \brief No active navigation destination.
export struct NoDestination {
  [[nodiscard]] constexpr bool
  operator==(const NoDestination&) const noexcept = default;
};

/// \brief Navigation destination targeting a star system.
export struct StarDestination {
  starnum_t star;  ///< 1-based destination star ID (`>= 1`)

  StarDestination() = delete (
      "StarDestination requires an explicit destination star ID (>= 1)");

  explicit constexpr StarDestination(starnum_t star_id) : star(star_id) {
    if (star < 1) {
      throw std::invalid_argument(
          std::format("StarDestination ({}) must be >= 1", star));
    }
  }

  /// \brief Returns a validated `StarDestination` when `star_id >= 1`, or
  /// `std::nullopt` otherwise.
  [[nodiscard]] static constexpr std::optional<StarDestination>
  try_from(starnum_t star_id) noexcept {
    if (star_id < 1) {
      return std::nullopt;
    }
    return StarDestination(unchecked_tag{}, star_id);
  }

  [[nodiscard]] constexpr bool
  operator==(const StarDestination&) const noexcept = default;

private:
  struct unchecked_tag {};

  constexpr StarDestination(unchecked_tag, starnum_t star_id) noexcept
      : star(star_id) {}
};

/// \brief Navigation destination targeting a planet.
export struct PlanetDestination {
  PlanetId planet;

  [[nodiscard]] constexpr bool
  operator==(const PlanetDestination&) const noexcept = default;
};

/// \brief Navigation destination following or intercepting another ship.
export struct ShipTarget {
  shipnum_t ship;  ///< 1-based target ship ID (`>= 1`)

  ShipTarget() =
      delete ("ShipTarget requires an explicit target ship ID (>= 1)");

  explicit constexpr ShipTarget(shipnum_t ship_id) : ship(ship_id) {
    if (ship < 1) {
      throw std::invalid_argument(
          std::format("ShipTarget ({}) must be >= 1", ship));
    }
  }

  /// \brief Returns a validated `ShipTarget` when `ship_id >= 1`, or
  /// `std::nullopt` otherwise.
  [[nodiscard]] static constexpr std::optional<ShipTarget>
  try_from(shipnum_t ship_id) noexcept {
    if (ship_id < 1) {
      return std::nullopt;
    }
    return ShipTarget(unchecked_tag{}, ship_id);
  }

  [[nodiscard]] constexpr bool
  operator==(const ShipTarget&) const noexcept = default;

private:
  struct unchecked_tag {};

  constexpr ShipTarget(unchecked_tag, shipnum_t ship_id) noexcept
      : ship(ship_id) {}
};

/// \brief Active automated sublight navigation course (`turns >= 1` when set).
export struct NavigateCourse {
  bearing_t bearing{0};    ///< Course heading in degrees (0..359)
  std::uint32_t turns{0};  ///< Movement turns remaining (`>= 1` when active)

  [[nodiscard]] constexpr bool
  operator==(const NavigateCourse&) const noexcept = default;
};

/// \brief Active navigation destination of a `Spaceborne` ship.
export using ShipDestination =
    std::variant<NoDestination, StarDestination, PlanetDestination, ShipTarget>;

/// \brief Active flight order of a `Spaceborne` ship (idle, heading toward a
/// destination, or following a fixed sublight course).
export using FlightOrder =
    std::variant<NoDestination, StarDestination, PlanetDestination, ShipTarget,
                 NavigateCourse>;

/// \brief Projects the `ShipDestination` from a `FlightOrder` (`NavigateCourse`
/// maps to `NoDestination`).
export [[nodiscard]] constexpr ShipDestination
flight_destination(const FlightOrder& order) noexcept {
  return visit_nothrow(
      overloaded{
          [](const NoDestination& n) -> ShipDestination { return n; },
          [](const StarDestination& s) -> ShipDestination { return s; },
          [](const PlanetDestination& p) -> ShipDestination { return p; },
          [](const ShipTarget& t) -> ShipDestination { return t; },
          [](const NavigateCourse&) -> ShipDestination {
            return NoDestination{};
          },
      },
      order);
}

/// \brief Free-flying or orbiting ship not landed, berthed, or moored.
export struct Spaceborne {
  OrbitalFrame frame{DeepSpace{}};
  FlightOrder order{NoDestination{}};

  [[nodiscard]] constexpr bool
  operator==(const Spaceborne&) const noexcept = default;
};

/// \brief Ship moored ship-to-ship with `partner` inside `frame`.
export struct Moored {
  OrbitalFrame frame;
  shipnum_t partner;  ///< 1-based partner ship ID (`>= 1`)

  Moored() = delete (
      "Moored requires an explicit orbital frame and partner ship ID (>= 1)");

  explicit constexpr Moored(OrbitalFrame orbital_frame, shipnum_t partner_id)
      : frame(orbital_frame), partner(partner_id) {
    if (partner < 1) {
      throw std::invalid_argument(
          std::format("Moored partner ({}) must be >= 1", partner));
    }
  }

  /// \brief Returns a validated `Moored` when `partner_id >= 1`, or
  /// `std::nullopt` otherwise.
  [[nodiscard]] static constexpr std::optional<Moored>
  try_from(OrbitalFrame orbital_frame, shipnum_t partner_id) noexcept {
    if (partner_id < 1) {
      return std::nullopt;
    }
    return Moored(unchecked_tag{}, orbital_frame, partner_id);
  }

  [[nodiscard]] constexpr bool
  operator==(const Moored&) const noexcept = default;

private:
  struct unchecked_tag {};

  constexpr Moored(unchecked_tag, OrbitalFrame orbital_frame,
                   shipnum_t partner_id) noexcept
      : frame(orbital_frame), partner(partner_id) {}
};

/// \brief Ship landed on a planetary surface sector.
export struct Landed {
  PlanetId planet;
  Coordinates sector;

  [[nodiscard]] constexpr bool
  operator==(const Landed&) const noexcept = default;
};

/// \brief Ship berthed inside a carrier ship's hangar.
export struct Berthed {
  shipnum_t carrier;  ///< 1-based carrier ship ID (`>= 1`)

  Berthed() = delete ("Berthed requires an explicit carrier ship ID (>= 1)");

  explicit constexpr Berthed(shipnum_t carrier_id) : carrier(carrier_id) {
    if (carrier < 1) {
      throw std::invalid_argument(
          std::format("Berthed carrier ({}) must be >= 1", carrier));
    }
  }

  /// \brief Returns a validated `Berthed` when `carrier_id >= 1`, or
  /// `std::nullopt` otherwise.
  [[nodiscard]] static constexpr std::optional<Berthed>
  try_from(shipnum_t carrier_id) noexcept {
    if (carrier_id < 1) {
      return std::nullopt;
    }
    return Berthed(unchecked_tag{}, carrier_id);
  }

  [[nodiscard]] constexpr bool
  operator==(const Berthed&) const noexcept = default;

private:
  struct unchecked_tag {};

  constexpr Berthed(unchecked_tag, shipnum_t carrier_id) noexcept
      : carrier(carrier_id) {}
};

/// \brief Physical location and attachment state of a ship.
export using ShipLocation = std::variant<Spaceborne, Moored, Landed, Berthed>;

/// \brief Returns the direct `OrbitalFrame` of an unberthed ship (`Spaceborne`,
/// `Moored`, or `Landed` mapped to `OrbitingPlanet`), or `std::nullopt` when
/// `Berthed`.
export [[nodiscard]] constexpr std::optional<OrbitalFrame>
unberthed_frame(const ShipLocation& location) noexcept {
  return visit_nothrow(
      overloaded{
          [](const Spaceborne& s) -> std::optional<OrbitalFrame> {
            return s.frame;
          },
          [](const Moored& m) -> std::optional<OrbitalFrame> {
            return m.frame;
          },
          [](const Landed& l) -> std::optional<OrbitalFrame> {
            return OrbitingPlanet{l.planet};
          },
          [](const Berthed&) -> std::optional<OrbitalFrame> {
            return std::nullopt;
          },
      },
      location);
}

/// \brief Maps a `ShipDestination` to its legacy `ScopeLevel` discriminator.
export [[nodiscard]] constexpr ScopeLevel
destination_scope(const ShipDestination& destination) noexcept {
  return visit_nothrow(
      overloaded{
          [](const NoDestination&) { return ScopeLevel::LEVEL_UNIV; },
          [](const StarDestination&) { return ScopeLevel::LEVEL_STAR; },
          [](const PlanetDestination&) { return ScopeLevel::LEVEL_PLAN; },
          [](const ShipTarget&) { return ScopeLevel::LEVEL_SHIP; },
      },
      destination);
}

/// \brief Returns the destination star ID for `StarDestination` or
/// `PlanetDestination`, or `std::nullopt` otherwise.
export [[nodiscard]] constexpr std::optional<starnum_t>
destination_star(const ShipDestination& destination) noexcept {
  return visit_nothrow(
      overloaded{
          [](const NoDestination&) -> std::optional<starnum_t> {
            return std::nullopt;
          },
          [](const StarDestination& s) -> std::optional<starnum_t> {
            return s.star;
          },
          [](const PlanetDestination& p) -> std::optional<starnum_t> {
            return p.planet.star();
          },
          [](const ShipTarget&) -> std::optional<starnum_t> {
            return std::nullopt;
          },
      },
      destination);
}

/// \brief Returns the destination `PlanetId` for `PlanetDestination`, or
/// `std::nullopt` otherwise.
export [[nodiscard]] constexpr std::optional<PlanetId>
destination_planet(const ShipDestination& destination) noexcept {
  if (const auto* p = std::get_if<PlanetDestination>(&destination)) {
    return p->planet;
  }
  return std::nullopt;
}

/// \brief Returns the target ship ID for `ShipTarget`, or `std::nullopt`
/// otherwise.
export [[nodiscard]] constexpr std::optional<shipnum_t>
destination_ship(const ShipDestination& destination) noexcept {
  if (const auto* t = std::get_if<ShipTarget>(&destination)) {
    return t->ship;
  }
  return std::nullopt;
}

/// \brief Commodity and personnel cargo types transferable between ships.
export enum class ShipCargoType : std::uint8_t {
  Resource,
  Destruct,
  Fuel,
  Crystal,
  Crew,
  Troops,
};

export inline constexpr std::array all_ship_cargo_types = {
    ShipCargoType::Resource, ShipCargoType::Destruct, ShipCargoType::Fuel,
    ShipCargoType::Crystal,  ShipCargoType::Crew,     ShipCargoType::Troops,
};

/// \brief Converts single-character commodity abbreviation to ShipCargoType.
export constexpr std::optional<ShipCargoType>
char_to_ship_cargo(char c) noexcept {
  switch (c) {
    case 'r':  // Resources
      return ShipCargoType::Resource;
    case 'd':  // Destruct (munitions)
      return ShipCargoType::Destruct;
    case 'f':  // Fuel
      return ShipCargoType::Fuel;
    case 'x':  // Crystals
      return ShipCargoType::Crystal;
    case 'c':  // Civilian crew
      return ShipCargoType::Crew;
    case 'm':  // Military troops
      return ShipCargoType::Troops;
    default:
      return std::nullopt;
  }
}

/// \brief Value object representing a ship's gun battery mount, encapsulating
/// weapon count and caliber while enforcing domain invariants.
///
/// Invariants enforced:
/// - A battery with 0 guns has caliber guntype_t::NONE.
/// - A battery with guntype_t::NONE caliber has 0 guns.
/// - count > 0 if and only if caliber != guntype_t::NONE.
export class GunBattery {
  gun_count_t count_;
  guntype_t caliber_{guntype_t::NONE};

public:
  constexpr GunBattery() noexcept = default;
  constexpr GunBattery(gun_count_t count, guntype_t caliber) noexcept {
    set(count, caliber);
  }

  /// \brief Factory method that normalizes empty states to count 0 and caliber
  /// NONE.
  [[nodiscard]] static constexpr GunBattery create(gun_count_t count,
                                                   guntype_t caliber) noexcept {
    return GunBattery{count, caliber};
  }

  [[nodiscard]] constexpr gun_count_t count() const noexcept {
    return count_;
  }

  [[nodiscard]] constexpr guntype_t caliber() const noexcept {
    return caliber_;
  }

  /// \brief Returns true if the battery has guns mounted.
  [[nodiscard]] constexpr bool has_guns() const noexcept {
    return count_ > 0;
  }

  /// \brief Returns true if the battery is empty (0 guns or caliber NONE).
  [[nodiscard]] constexpr bool is_empty() const noexcept {
    return !has_guns();
  }

  /// \brief Returns the integer caliber multiplier for mass and combat
  /// calculations (0 for empty/NONE, 1 for LIGHT, 2 for MEDIUM, 3 for HEAVY).
  [[nodiscard]] constexpr gun_caliber_t caliber_multiplier() const noexcept {
    return has_guns() ? gun_caliber(caliber_) : 0;
  }

  /// \brief Returns the mass contribution of this battery (count * caliber
  /// multiplier).
  [[nodiscard]] constexpr double mass_contribution() const noexcept {
    return count_.as_double() * static_cast<double>(caliber_multiplier());
  }

  /// \brief Atomically sets count and caliber, maintaining domain invariants.
  constexpr void set(gun_count_t new_count, guntype_t new_caliber) noexcept {
    if (new_count == 0 || new_caliber == guntype_t::NONE) {
      count_ = gun_count_t{};
      caliber_ = guntype_t::NONE;
    } else {
      count_ = new_count;
      caliber_ = new_caliber;
    }
  }

  /// \brief Applies combat collateral damage to gun mounts.
  /// \param hits Number of gun hits to apply.
  /// \return The actual number of guns destroyed (clamped to available count).
  /// If all guns are destroyed, the caliber is automatically cleared to NONE.
  constexpr gun_count_t damage(gun_count_t hits) noexcept {
    if (hits == 0) {
      return gun_count_t{};
    }
    const gun_count_t lost = std::min(hits, count_);
    count_ -= lost.value();
    if (count_ == 0) {
      caliber_ = guntype_t::NONE;
    }
    return lost;
  }

  /// \brief Formats the battery as "<count><caliber_char>", e.g. "10L", or "0 "
  /// if empty.
  [[nodiscard]] std::string to_string() const {
    return std::format("{}{}", count_, caliber_char(caliber_));
  }

  constexpr auto operator<=>(const GunBattery&) const noexcept = default;
};

/// \brief Structured outcome of applying damage to a ship.
export struct DamageResult {
  damage_t damage_applied{0};  ///< Actual damage added (clamped to 100 max)
  damage_t new_damage{0};      ///< New total damage percentage [0..100]
  bool destroyed{false};       ///< True if new_damage reached 100%
};

export inline constexpr ActiveBattery PRIMARY = ActiveBattery::PRIMARY;
export inline constexpr ActiveBattery SECONDARY = ActiveBattery::SECONDARY;

/// \brief Operational and structural ship type classifications.
///
/// Prefix conventions:
/// - `STYPE_*`: Mobile spacefaring vessels, orbital stations, and tactical
/// craft.
/// - `OTYPE_*`: Planetary installations, ground structures, specialized orbital
/// devices, and terraforming machinery.
export enum class ShipType : int {
  /// \brief Biological spore pod ('p') launched to seed meta-colonies across
  /// star systems.
  STYPE_POD = 0,
  /// \brief Light sublight personnel transport and planetary shuttle ('s').
  STYPE_SHUTTLE = 1,
  /// \brief Heavy fleet capital carrier ('X') equipped with massive hangar bays
  /// for carried craft.
  STYPE_CARRIER = 2,
  /// \brief Super-heavy dreadnaught battleship ('D') featuring heavy armor and
  /// dual gun batteries.
  STYPE_DREADNT = 3,
  /// \brief Front-line capital battleship ('B') designed for sustained orbital
  /// and deep-space combat.
  STYPE_BATTLE = 4,
  /// \brief Fast high-acceleration interceptor ('I') optimized for patrol and
  /// dogfighting.
  STYPE_INTCPT = 5,
  /// \brief Medium multi-role combat cruiser ('C') balancing firepower, armor,
  /// and range.
  STYPE_CRUISER = 6,
  /// \brief Fleet escort destroyer ('d') specialized for anti-fighter and
  /// screening operations.
  STYPE_DESTROYER = 7,
  /// \brief Parasite fighter group ('f') carried in hangars for short-range
  /// combat sorties.
  STYPE_FIGHTER = 8,
  /// \brief Long-range sensor explorer ('e') built for stellar reconnaissance
  /// and mapping.
  STYPE_EXPLORER = 9,
  /// \brief Massive self-contained orbital habitat ('H') housing civilian
  /// population and nested factories.
  STYPE_HABITAT = 10,
  /// \brief Heavy orbital space station ('S') serving as a military redoubt or
  /// logistical hub.
  STYPE_STATION = 11,
  /// \brief Orbital Assault Platform ('O') providing orbital bombardment and
  /// surface intimidation.
  STYPE_OAP = 12,
  /// \brief Heavy cargo transport ('c') built for bulk commodity and resource
  /// hauling.
  STYPE_CARGO = 13,
  /// \brief Specialized liquid fuel transport ('t') supplying operational
  /// fleets.
  STYPE_TANKER = 14,
  /// \brief Autonomous proximity space mine ('+') detonating when hostile
  /// vessels enter detection radius.
  STYPE_MINE = 15,
  /// \brief Orbital space mirror ('M') focusing stellar radiation to warm
  /// planets or scorch targets.
  STYPE_MIRROR = 16,
  /// \brief Orbital space telescope ('=') providing long-range stellar
  /// surveillance.
  OTYPE_STELE = 17,
  /// \brief Surface-based ground telescope ('\') providing deep-space tracking
  /// from planetary soil.
  OTYPE_GTELE = 18,
  /// \brief Orbital tractor-repulsor beam projector ('-') manipulating local
  /// ship vectors.
  OTYPE_TRACT = 19,
  /// \brief Atmospheric processor ('a') actively terraforming atmospheric
  /// composition over time.
  OTYPE_AP = 20,
  /// \brief Atmospheric dust canister ('g') cooling planetary climates through
  /// aerosol dispersal.
  OTYPE_CANIST = 21,
  /// \brief Greenhouse gas canister ('h') warming planetary climates through
  /// thermal trapping.
  OTYPE_GREEN = 22,
  /// \brief Self-replicating Von Neumann machine ('v') harvesting resources to
  /// build planetary copies.
  OTYPE_VN = 23,
  /// \brief Rogue autonomous Berserker war machine ('V') hunting and destroying
  /// alien life.
  OTYPE_BERS = 24,
  /// \brief Planetary Government Center ('@') anchoring planetary
  /// administration and sector taxation.
  OTYPE_GOV = 25,
  /// \brief Orbital Mind Control Laser ('l') projecting pacification beams onto
  /// rebellious populations.
  OTYPE_OMCL = 26,
  /// \brief Hazardous toxic waste canister ('w') dumping nuclear and chemical
  /// slag onto planet surfaces.
  OTYPE_TOXWC = 27,
  /// \brief Unmanned automated space probe (':') for expendable planetary and
  /// system reconnaissance.
  OTYPE_PROBE = 28,
  /// \brief Orbital gamma-ray laser weapon ('G') delivering high-energy
  /// directed-energy surface strikes.
  OTYPE_GR = 29,
  /// \brief Surface industrial manufacturing factory ('F') producing weapons
  /// and consumer goods.
  OTYPE_FACTORY = 30,
  /// \brief Mobile planetary terraforming device ('T') engineering surface soil
  /// and vegetation.
  OTYPE_TERRA = 31,
  /// \brief Berserker control center (';') coordinating autonomous machine
  /// fleets.
  OTYPE_BERSCTLC = 32,
  /// \brief Automated Berserker assembly complex ('Z') continuously fabricating
  /// robotic war machines.
  OTYPE_AUTOFAC = 33,
  /// \brief AVPM orbital matter transporter ('[') beaming cargo and resources
  /// directly to surfaces.
  OTYPE_TRANSDEV = 34,
  /// \brief Guided orbital bombardment or anti-ship missile ('^') detonating on
  /// impact.
  STYPE_MISSILE = 35,
  /// \brief Planetary surface defense battery network ('P') firing at hostile
  /// ships in orbit.
  OTYPE_PLANDEF = 36,
  /// \brief Heavy surface mineral extraction quarry ('q') harvesting planetary
  /// metals and resources.
  OTYPE_QUARRY = 37,
  /// \brief Surface-crawling mechanized space plow ('K') excavating and
  /// restructuring terrain sectors.
  OTYPE_PLOW = 38,
  /// \brief Pressurized environmental biodome ('Y') shielding delicate
  /// colonists from hostile climates.
  OTYPE_DOME = 39,
  /// \brief Heavy surface weapons plant ('W') fabricating ordnance and
  /// destructive munitions.
  OTYPE_WPLANT = 40,
  /// \brief Commercial orbital spaceport ('J') facilitating interstellar trade
  /// and passenger embarkation.
  OTYPE_PORT = 41,
  /// \brief Anti-Ballistic Missile battery ('&') intercepting incoming missiles
  /// and orbital strikes.
  OTYPE_ABM = 42,
  /// \brief Armored fighting vehicle / mechanized combat walker ('R') for
  /// planetary ground warfare.
  OTYPE_AFV = 43,
  /// \brief Fortified military command bunker ('b') protecting troops and
  /// leadership from bombardment.
  OTYPE_BUNKER = 44,
  /// \brief Surface assault transport and planetary landing craft ('L').
  STYPE_LANDER = 45,
};

export inline constexpr int NUMSTYPES =
    std::to_underlying(ShipType::STYPE_LANDER) + 1;
static_assert(NUMSTYPES == 46);

/// Returns whether `type` is a valid ShipType enumerator (`0..NUMSTYPES - 1`).
export [[nodiscard]] constexpr bool is_valid_ship_type(ShipType type) noexcept {
  const auto raw = std::to_underlying(type);
  return raw >= 0 && raw < NUMSTYPES;
}

/// Returns whether `type` is a self-replicating autonomous hull (`OTYPE_VN` or
/// `OTYPE_BERS`) permitted to be unowned.
export [[nodiscard]] constexpr bool
is_autonomous_ship_type(ShipType type) noexcept {
  return type == ShipType::OTYPE_VN || type == ShipType::OTYPE_BERS;
}

static_assert(
    std::to_underlying(ShipType::OTYPE_VN) == 23 &&
        std::to_underlying(ShipType::OTYPE_BERS) == 24,
    "Keep in sync with tbl_ship CHECK constraint in gb/dal/schema.cc");

/// Validates that `type` is a known ShipType, throwing `std::invalid_argument`
/// naming the raw integer value otherwise.
export constexpr void
validate_ship_type(ShipType type, std::string_view context = "ShipType") {
  if (!is_valid_ship_type(type)) {
    throw std::invalid_argument(
        std::format("Invalid {} ({})", context, std::to_underlying(type)));
  }
}

export inline constexpr int SHIP_NAMESIZE = 18;

export struct ShipExam {
  ShipType ship_type{ShipType::STYPE_POD};
  std::string name;
  std::string description;
};

// Special ship function data structures (converted from union members)
export struct AimedAtData {
  std::optional<shipnum_t> shipno{std::nullopt}; /* aimed at what ship */
  std::optional<starnum_t> snum{std::nullopt};   /* aimed at what star */
  Percentage intensity; /* beam focus percentage (0-100) */
  std::optional<planetnum_t> pnum{std::nullopt}; /* aimed at what planet */
  ScopeLevel level{ScopeLevel::LEVEL_UNIV};      /* aimed at what level */

  [[nodiscard]] static constexpr AimedAtData
  unaimed(Percentage intensity = Percentage{}) noexcept {
    return AimedAtData{
        .intensity = intensity,
        .level = ScopeLevel::LEVEL_UNIV,
    };
  }
  [[nodiscard]] static constexpr AimedAtData
  at_star(starnum_t star, Percentage intensity = Percentage{}) noexcept {
    return AimedAtData{
        .snum = star,
        .intensity = intensity,
        .level = ScopeLevel::LEVEL_STAR,
    };
  }
  [[nodiscard]] static constexpr AimedAtData
  at_planet(PlanetId planet, Percentage intensity = Percentage{}) noexcept {
    return AimedAtData{
        .snum = planet.star(),
        .intensity = intensity,
        .pnum = planet.planet(),
        .level = ScopeLevel::LEVEL_PLAN,
    };
  }
  [[nodiscard]] static constexpr AimedAtData
  at_ship(shipnum_t ship, Percentage intensity = Percentage{}) noexcept {
    return AimedAtData{
        .shipno = ship,
        .intensity = intensity,
        .level = ScopeLevel::LEVEL_SHIP,
    };
  }
};

/// Brain parameters for Von Neumann machines and Berserkers.
export struct MindData {
  std::optional<player_t> progenitor{
      std::nullopt};  ///< Original race that created this strain
  std::optional<player_t> target_player{
      std::nullopt};            ///< Target player to destroy (for Berserkers)
  std::uint32_t generation{0};  ///< Reproduction generation counter
  bool busy{false};      ///< Whether machine is currently occupied with a task
  bool tampered{false};  ///< Whether machine brain was reprogrammed by an alien
  std::optional<player_t> who_killed{
      std::nullopt};  ///< Player who destroyed progenitor machine
};

export struct PodData {
  int decay{0};
  int temperature{0};
};

export struct ImpactData {
  Coordinates coords{0, 0};
  bool scatter{false};
};

export struct TriggerData {
  weapon_range_t radius{0};
};

export struct TerraformData {
  std::size_t index{0};
};

export struct TransportData {
  std::optional<shipnum_t> target_ship{std::nullopt};
};

export struct WasteData {
  Percentage toxic;
};

/// Manufactured vessel specification stored inside a Factory installation.
export struct FactoryBlueprint {
  ShipType build_type{ShipType::OTYPE_FACTORY};
  std::string shipclass;
  armor_t armor{0};
  population_t max_crew{0};
  resource_t max_resource{0};
  resource_t max_destruct{0};
  fuel_t max_fuel{0.0};
  speed_t max_speed;
  hangar_t max_hangar{0};
  bool mount{false};
  bool has_hyperdrive{false};
  CewStrength cew{0};
  CewRange cew_range{0};
  bool cloak{false};
  bool laser{false};
  GunBattery primary_battery;
  GunBattery secondary_battery;
  resource_t build_cost{0};
  double base_mass{0.0};
  double complexity{0.0};

  /// Returns true if a buildable target hull type has been designated.
  [[nodiscard]] constexpr bool is_configured() const noexcept {
    return build_type != ShipType::STYPE_POD &&
           build_type != ShipType::OTYPE_FACTORY;
  }
};

// Variant type for special ship functions (std::monostate is index 0 for
// standard hulls that have no specialized payload)
export using SpecialData =
    std::variant<std::monostate,  /* standard ships with no special payload */
                 AimedAtData,     /* Space Mirror, telescopes, tractor beams */
                 MindData,        /* VNs and berserkers */
                 PodData,         /* spore pods */
                 ImpactData,      /* missiles */
                 TriggerData,     /* mines */
                 TerraformData,   /* terraformers, ground plows */
                 TransportData,   /* AVPM transporter */
                 WasteData,       /* toxic waste containers */
                 FactoryBlueprint /* manufacturing factory ship designs */
                 >;

/// Returns the canonical default SpecialData variant alternative for a given
/// ShipType and owner. Intentionally omits a `default:` label so the compiler
/// enforces exhaustive coverage across all ShipType enumerators.
export [[nodiscard]] constexpr SpecialData
default_special_data(ShipType type,
                     std::optional<player_t> owner = std::nullopt) {
  switch (type) {
    case ShipType::OTYPE_VN:
    case ShipType::OTYPE_BERS:
      return MindData{.progenitor =
                          (owner && *owner > 0) ? owner : std::nullopt,
                      .target_player = std::nullopt,
                      .generation = 1,
                      .busy = true,
                      .tampered = false,
                      .who_killed = std::nullopt};
    case ShipType::STYPE_MIRROR:
    case ShipType::OTYPE_STELE:
    case ShipType::OTYPE_GTELE:
    case ShipType::OTYPE_TRACT:
      return AimedAtData{};
    case ShipType::STYPE_POD:
      return PodData{};
    case ShipType::STYPE_MISSILE:
      return ImpactData{};
    case ShipType::STYPE_MINE:
      return TriggerData{.radius = 100};
    case ShipType::OTYPE_TERRA:
    case ShipType::OTYPE_PLOW:
      return TerraformData{};
    case ShipType::OTYPE_TRANSDEV:
      return TransportData{};
    case ShipType::OTYPE_TOXWC:
      return WasteData{};
    case ShipType::OTYPE_FACTORY:
      return FactoryBlueprint{};
    case ShipType::OTYPE_CANIST:
    case ShipType::OTYPE_GREEN:
    case ShipType::STYPE_SHUTTLE:
    case ShipType::STYPE_CARRIER:
    case ShipType::STYPE_DREADNT:
    case ShipType::STYPE_BATTLE:
    case ShipType::STYPE_INTCPT:
    case ShipType::STYPE_CRUISER:
    case ShipType::STYPE_DESTROYER:
    case ShipType::STYPE_FIGHTER:
    case ShipType::STYPE_EXPLORER:
    case ShipType::STYPE_HABITAT:
    case ShipType::STYPE_STATION:
    case ShipType::STYPE_OAP:
    case ShipType::STYPE_CARGO:
    case ShipType::STYPE_TANKER:
    case ShipType::OTYPE_AP:
    case ShipType::OTYPE_GOV:
    case ShipType::OTYPE_OMCL:
    case ShipType::OTYPE_PROBE:
    case ShipType::OTYPE_GR:
    case ShipType::OTYPE_BERSCTLC:
    case ShipType::OTYPE_AUTOFAC:
    case ShipType::OTYPE_PLANDEF:
    case ShipType::OTYPE_QUARRY:
    case ShipType::OTYPE_DOME:
    case ShipType::OTYPE_WPLANT:
    case ShipType::OTYPE_PORT:
    case ShipType::OTYPE_ABM:
    case ShipType::OTYPE_AFV:
    case ShipType::OTYPE_BUNKER:
    case ShipType::STYPE_LANDER:
      return std::monostate{};
  }
  throw std::invalid_argument(
      std::format("Invalid ShipType ({})", std::to_underlying(type)));
}

/// Returns true if `special` holds the expected variant alternative for `type`.
export [[nodiscard]] constexpr bool
holds_expected_special_data(ShipType type, const SpecialData& special) {
  return special.index() == default_special_data(type).index();
}

/// Defensive escort and auto-retaliation parameters for a ship.
export struct ProtectData {
  std::optional<shipnum_t> ship{
      std::nullopt};   ///< Target ship number being protected
  bool planet{false};  ///< Whether assigned as a planetary defense interceptor
  bool retaliate{
      false};         ///< Whether ship automatically retaliates when attacked
  bool evade{false};  ///< Whether ship executes evasive maneuvers in combat
};

/// Faster-than-light hyperdrive parameters.
export struct HyperDriveData {
  charge_t charge{0};  ///< Charge accumulator (0..HYPER_DRIVE_READY_CHARGE)
  bool on{false};   ///< Whether hyperdrive charging / jump sequence is engaged
  bool has{false};  ///< Whether ship is equipped with a functional hyperdrive

  /// Returns whether hyperdrive is fully charged and ready for jump.
  [[nodiscard]] constexpr bool is_ready() const noexcept {
    return charge >= HYPER_DRIVE_READY_CHARGE;
  }
};

// POD struct containing all Ship data fields for serialization
export struct ship_struct {
  shipnum_t number{0};  ///< Ship's unique identification number
  std::optional<player_t> owner{
      std::nullopt};       ///< Owner player ID (nullopt for autonomous ships)
  governor_t governor{1};  ///< Governor controlling the ship
  std::string name;        ///< Name of ship (optional)
  std::string shipclass;   ///< Ship class designated by player

  UniverseCoordinates coordinates;  ///< Continuous universe coordinates
  double fuel{0.0};                 ///< Current stored fuel
  double crew_mass{0.0};            ///< Biological mass of embarked crew
  double carried_mass{0.0};         ///< Total mass of carried hangar craft
  Coordinates land_coords{0, 0};  ///< Planetary surface coordinates when landed

  armor_t armor{0};     ///< Armor protection rating
  ship_size_t size{0};  ///< Ship hull volume / physical size

  population_t max_crew{0};    ///< Maximum crew capacity
  resource_t max_resource{0};  ///< Maximum resource cargo capacity
  resource_t max_destruct{0};  ///< Maximum destructive charge capacity
  fuel_t max_fuel{0.0};        ///< Maximum fuel tank capacity
  speed_t max_speed;           ///< Maximum engine impulse speed
  ShipType build_type{
      ShipType::STYPE_POD};  ///< Ship template type when constructed
  resource_t build_cost{0};  ///< Construction cost in resources

  double base_mass{0.0};   ///< Empty hull baseline mass
  double tech{0.0};        ///< Construction technology level
  double complexity{0.0};  ///< Hull structural complexity rating

  resource_t destruct{0};  ///< Current carried destructive charges
  resource_t resource{0};  ///< Current carried resource cargo
  population_t popn{0};    ///< Current carried colonists / crew
  population_t troops{0};  ///< Current carried military troops
  resource_t crystals{0};  ///< Current carried warp crystal charge

  SpecialData special;  ///< Ship-type-specific payload / mode data

  ProtectData protect;  ///< Escort, defense, and evasion orders

  bool mount{false};             ///< Crystal mount equipped
  HyperDriveData hyper_drive;    ///< Hyperspace jump drive systems
  CewStrength cew{0};            ///< Concentrated energy weapon power rating
  CewRange cew_range{0};         ///< CEW beam operational range
  bool cloak{false};             ///< Cloaking device equipped
  bool laser{false};             ///< Combat laser weapon equipped
  bool focus{false};             ///< Laser focus mode enabled
  weapon_power_t fire_laser{0};  ///< Armed combat laser firing strength

  ShipLocation location{
      Spaceborne{DeepSpace{}}};  ///< Physical location, attachment, and order

  damage_t damage{0};        ///< Structural damage percentage (0-100)
  radiation_t rad{0};        ///< Radiation contamination level
  gun_count_t retaliate{0};  ///< Salvo size / max guns used in retaliation

  ShipType type{ShipType::STYPE_POD};  ///< Operational ship type classification
  speed_t speed{0};                    ///< Current impulse speed throttle

  bool active{false};  ///< Operational / crewed status
  bool alive{true};    ///< Ship hull intact / not destroyed
  bool mode{
      false};  ///< Warhead detonation mode (false: explosive, true: radiative)
  bool bombard{false};   ///< Planetary bombardment enabled
  bool mounted{false};   ///< Warp crystal currently mounted in jump drive
  bool notified{false};  ///< Player notified of arrival / event
  bool examined{false};  ///< Ship surveyed / examined
  bool on{false};        ///< Factory / power generator online

  int merchant{0};  ///< Assigned merchant shipping route (0 = off,
                    ///< 1..MAX_ROUTES = route number)
  ActiveBattery guns{ActiveBattery::NONE};  ///< Active gun battery mode
  GunBattery primary_battery;               ///< Primary gun battery
  GunBattery secondary_battery;             ///< Secondary gun battery

  hangar_t hangar{0};      ///< Current docked fighters / payload count
  hangar_t max_hangar{0};  ///< Maximum hangar capacity
};
