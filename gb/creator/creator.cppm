// SPDX-License-Identifier: Apache-2.0

/// \file creator.cppm
/// \brief Module interface for Galactic Bloodshed universe creation and player
/// enrollment.

module;

import strong_id;
import glaze.json;

export module gb.creator;

import dallib;
import gb.entities;
import gb.services;
import gb.repositories.glaze;
import std;

namespace GB::creator {

namespace detail {

[[nodiscard]] constexpr char to_lower_ascii_char(char c) noexcept {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

[[nodiscard]] constexpr std::string to_lower_ascii(std::string_view s) {
  return s | std::views::transform(to_lower_ascii_char) |
         std::ranges::to<std::string>();
}

}  // namespace detail

/// Parses a habitable planet type name or single-letter alias
/// case-insensitively for interactive enrollment and racegen CLIs.
export [[nodiscard]] constexpr std::optional<PlanetType>
parse_planet_type_icase(std::string_view input) {
  return parse_planet_type(detail::to_lower_ascii(input));
}

/// Parses a colonizable sector type name case-insensitively for interactive
/// racegen CLI commands.
export [[nodiscard]] constexpr std::optional<SectorType>
parse_sector_type_icase(std::string_view input) {
  return parse_sector_type(detail::to_lower_ascii(input));
}

/// Returns default pre-rolled sector compatibilities and preferred sector for a
/// given home planet type.
export inline std::pair<SectorType, SectorCompatibilities>
default_sector_compatibilities_for_planet(PlanetType planet) {
  // TODO(C++26): Use std::inplace_vector when it lands in libc++ and make
  // constexpr when P3372 (constexpr containers and adaptors) lands.
  static const std::flat_map<PlanetType,
                             std::pair<SectorType, SectorCompatibilities>>
      defaults = {
          {PlanetType::EARTH,
           {SectorType::SEC_LAND,
            SectorCompatibilities{.sea = 0.5, .land = 1.0, .plated = 1.0}}},
          {PlanetType::FOREST,
           {SectorType::SEC_FOREST,
            SectorCompatibilities{.land = 0.5, .forest = 1.0, .plated = 1.0}}},
          {PlanetType::DESERT,
           {SectorType::SEC_DESERT,
            SectorCompatibilities{.mount = 0.5, .desert = 1.0, .plated = 1.0}}},
          {PlanetType::WATER,
           {SectorType::SEC_SEA,
            SectorCompatibilities{.sea = 1.0, .land = 0.5, .plated = 1.0}}},
          {PlanetType::MARS,
           {SectorType::SEC_LAND,
            SectorCompatibilities{.land = 1.0, .mount = 0.5, .plated = 1.0}}},
          {PlanetType::ICEBALL,
           {SectorType::SEC_ICE,
            SectorCompatibilities{.mount = 0.5, .ice = 1.0, .plated = 1.0}}},
          {PlanetType::GASGIANT,
           {SectorType::SEC_GAS,
            SectorCompatibilities{.gas = 1.0, .plated = 0.0}}},
      };
  if (auto it = defaults.find(planet); it != defaults.end()) {
    return it->second;
  }
  return {SectorType::SEC_LAND,
          SectorCompatibilities{.land = 1.0, .plated = 1.0}};
}

/// Forward declaration for archetype specification generator.
export struct RaceEnrollmentSpec;

/// Preset racial archetype for quick-start player enrollment.
export struct RaceArchetype {
  std::string_view name;
  std::string_view default_race_name;
  PlanetType default_planet{PlanetType::EARTH};
  bool is_metamorphic{false};
  mass_t base_mass{0.5};
  birthrate_t base_birthrate{0.5};
  fighters_t base_fighters{5};
  iq_t base_iq{150};
  iq_t base_iq_limit{0};
  adventurism_t base_adventurism{0.6};
  sexes_t min_sexes{2};
  sexes_t max_sexes{4};
  metabolism_t base_metabolism{1.0};

  [[nodiscard]] mass_t sample_mass() const {
    return std::clamp(base_mass + 0.001 * uniform_rand(-25, 25), 0.10, 3.00);
  }
  [[nodiscard]] birthrate_t sample_birthrate() const {
    return std::clamp(base_birthrate + 0.01 * uniform_rand(-10, 10), 0.20,
                      1.00);
  }
  [[nodiscard]] fighters_t sample_fighters() const {
    return std::clamp(base_fighters + uniform_rand(-1, 1), 1, 20);
  }
  [[nodiscard]] iq_t sample_iq() const {
    if (is_metamorphic) {
      return 0;
    }
    return std::clamp(base_iq + uniform_rand(-10, 10), 50, 220);
  }
  [[nodiscard]] iq_t sample_iq_limit() const {
    if (!is_metamorphic) {
      return 0;
    }
    return std::clamp(base_iq_limit + uniform_rand(-10, 10), 50, 220);
  }
  [[nodiscard]] adventurism_t sample_adventurism() const {
    return std::clamp(base_adventurism + 0.01 * uniform_rand(-10, 10), 0.05,
                      0.99);
  }
  [[nodiscard]] sexes_t sample_sexes() const {
    sexes_t max_val = uniform_rand(min_sexes, max_sexes);
    return uniform_rand(min_sexes, max_val);
  }
  [[nodiscard]] metabolism_t sample_metabolism() const {
    return std::clamp(base_metabolism + 0.01 * uniform_rand(-15, 15), 0.10,
                      4.00);
  }

  /// Generates a complete RaceEnrollmentSpec with pre-rolled sector
  /// compatibilities for the selected planet type.
  [[nodiscard]] RaceEnrollmentSpec
  to_enrollment_spec(std::optional<PlanetType> planet_override = std::nullopt,
                     bool randomize = true) const;
};

export constexpr std::array<RaceArchetype, 11> race_archetypes = {{
    // 1: Metamorphic predators
    {.name = "Metamorphic Predator",
     .default_race_name = "Predators",
     .default_planet = PlanetType::FOREST,
     .is_metamorphic = true,
     .base_mass = 0.30,
     .base_birthrate = 0.80,
     .base_fighters = 8,
     .base_iq = 0,
     .base_iq_limit = 135,
     .base_adventurism = 0.70,
     .min_sexes = 1,
     .max_sexes = 1,
     .base_metabolism = 1.00},
    // 2: Metamorphic heavyweights
    {.name = "Metamorphic Heavyweight",
     .default_race_name = "Heavyweights",
     .default_planet = PlanetType::DESERT,
     .is_metamorphic = true,
     .base_mass = 1.60,
     .base_birthrate = 0.70,
     .base_fighters = 10,
     .base_iq = 0,
     .base_iq_limit = 130,
     .base_adventurism = 0.60,
     .min_sexes = 1,
     .max_sexes = 1,
     .base_metabolism = 1.15},
    // 3: Metamorphic colossi
    {.name = "Metamorphic Colossus",
     .default_race_name = "Colossi",
     .default_planet = PlanetType::MARS,
     .is_metamorphic = true,
     .base_mass = 2.50,
     .base_birthrate = 0.65,
     .base_fighters = 12,
     .base_iq = 0,
     .base_iq_limit = 125,
     .base_adventurism = 0.55,
     .min_sexes = 1,
     .max_sexes = 1,
     .base_metabolism = 1.20},
    // 4: High intelligence, low combat
    {.name = "Cerebral Researcher",
     .default_race_name = "Researchers",
     .default_planet = PlanetType::EARTH,
     .is_metamorphic = false,
     .base_mass = 0.50,
     .base_birthrate = 0.60,
     .base_fighters = 2,
     .base_iq = 190,
     .base_iq_limit = 0,
     .base_adventurism = 0.50,
     .min_sexes = 2,
     .max_sexes = 2,
     .base_metabolism = 1.00},
    // 5
    {.name = "High IQ Scholar",
     .default_race_name = "Scholars",
     .default_planet = PlanetType::WATER,
     .is_metamorphic = false,
     .base_mass = 0.65,
     .base_birthrate = 0.60,
     .base_fighters = 4,
     .base_iq = 185,
     .base_iq_limit = 0,
     .base_adventurism = 0.50,
     .min_sexes = 2,
     .max_sexes = 2,
     .base_metabolism = 1.05},
    // 6
    {.name = "Progressive Technocrat",
     .default_race_name = "Technocrats",
     .default_planet = PlanetType::EARTH,
     .is_metamorphic = false,
     .base_mass = 0.75,
     .base_birthrate = 0.65,
     .base_fighters = 6,
     .base_iq = 175,
     .base_iq_limit = 0,
     .base_adventurism = 0.65,
     .min_sexes = 2,
     .max_sexes = 4,
     .base_metabolism = 1.10},
    // 7
    {.name = "Balanced Expansionist",
     .default_race_name = "Expansionists",
     .default_planet = PlanetType::EARTH,
     .is_metamorphic = false,
     .base_mass = 0.85,
     .base_birthrate = 0.70,
     .base_fighters = 7,
     .base_iq = 160,
     .base_iq_limit = 0,
     .base_adventurism = 0.70,
     .min_sexes = 2,
     .max_sexes = 4,
     .base_metabolism = 1.20},
    // 8
    {.name = "Adaptive Explorer",
     .default_race_name = "Explorers",
     .default_planet = PlanetType::ICEBALL,
     .is_metamorphic = false,
     .base_mass = 0.75,
     .base_birthrate = 0.70,
     .base_fighters = 7,
     .base_iq = 150,
     .base_iq_limit = 0,
     .base_adventurism = 0.85,
     .min_sexes = 2,
     .max_sexes = 4,
     .base_metabolism = 1.40},
    // 9
    {.name = "Aggressive Colonizer",
     .default_race_name = "Colonizers",
     .default_planet = PlanetType::FOREST,
     .is_metamorphic = false,
     .base_mass = 0.85,
     .base_birthrate = 0.85,
     .base_fighters = 8,
     .base_iq = 145,
     .base_iq_limit = 0,
     .base_adventurism = 0.75,
     .min_sexes = 2,
     .max_sexes = 4,
     .base_metabolism = 1.15},
    // 10: Balanced military
    {.name = "Militaristic Legionnaire",
     .default_race_name = "Legionnaires",
     .default_planet = PlanetType::MARS,
     .is_metamorphic = false,
     .base_mass = 1.20,
     .base_birthrate = 0.70,
     .base_fighters = 12,
     .base_iq = 140,
     .base_iq_limit = 0,
     .base_adventurism = 0.65,
     .min_sexes = 2,
     .max_sexes = 4,
     .base_metabolism = 1.20},
    // 11: Jovian gas giant dweller
    {.name = "Jovian Gas Floater",
     .default_race_name = "Floaters",
     .default_planet = PlanetType::GASGIANT,
     .is_metamorphic = false,
     .base_mass = 0.40,
     .base_birthrate = 0.60,
     .base_fighters = 5,
     .base_iq = 165,
     .base_iq_limit = 0,
     .base_adventurism = 0.70,
     .min_sexes = 2,
     .max_sexes = 2,
     .base_metabolism = 1.00},
}};

static_assert(std::ranges::all_of(race_archetypes, [](const RaceArchetype& a) {
  return is_valid_addressable_name(a.default_race_name);
}));

/// Renders a formatted ASCII table summarizing all preset racial archetypes.
export [[nodiscard]] std::string create_archetypes_table();

/// Looks up a preset racial archetype by 1-based index ("1".."11") or
/// case-insensitive name/substring match. Returns nullptr if not found.
export [[nodiscard]] const RaceArchetype*
find_archetype(std::string_view query);

/// Specification for enrolling a new player empire into the game.
export struct RaceEnrollmentSpec {
  std::string name;
  std::string password;
  std::string governor_password{"0"};
  std::string address;
  PlanetType home_planet_type{PlanetType::EARTH};
  std::optional<SectorType> preferred_sector{std::nullopt};
  std::optional<Coordinates> capital_coords{std::nullopt};
  std::optional<std::pair<starnum_t, planetnum_t>> target_planet{std::nullopt};
  std::vector<starnum_t> candidate_stars;
  bool is_guest{false};

  // Biological & racial attributes
  mass_t mass{1.0};
  birthrate_t birthrate{0.6};
  fighters_t fighters{4};
  iq_t iq{150};
  iq_t iq_limit{0};
  bool metamorph{false};
  bool absorb{false};
  bool collective_iq{false};
  bool pods{false};
  adventurism_t adventurism{0.4};
  sexes_t number_sexes{2};
  metabolism_t metabolism{1.0};
  fertilize_t fertilize{0};

  // Sector compatibility preferences (0.0 to 1.0 per SectorType)
  SectorCompatibilities sector_compatibilities{};
};

}  // namespace GB::creator

export namespace glz {

template <>
struct meta<GB::creator::RaceEnrollmentSpec> {
  using T = GB::creator::RaceEnrollmentSpec;
  static constexpr auto value = object(
      "name", &T::name, "password", &T::password, "governor_password",
      &T::governor_password, "address", &T::address, "home_planet_type",
      &T::home_planet_type, "preferred_sector", &T::preferred_sector,
      "capital_coords", &T::capital_coords, "target_planet", &T::target_planet,
      "candidate_stars", &T::candidate_stars, "is_guest", &T::is_guest, "mass",
      &T::mass, "birthrate", &T::birthrate, "fighters", &T::fighters, "iq",
      &T::iq, "iq_limit", &T::iq_limit, "metamorph", &T::metamorph, "absorb",
      &T::absorb, "collective_iq", &T::collective_iq, "pods", &T::pods,
      "adventurism", &T::adventurism, "number_sexes", &T::number_sexes,
      "metabolism", &T::metabolism, "fertilize", &T::fertilize,
      "sector_compatibilities", &T::sector_compatibilities);
};

}  // namespace glz

namespace GB::creator {

/// Default JSON filename for saving and loading race specifications.
export constexpr std::string_view DEFAULT_RACEGEN_FILENAME = "racegen.json";

/// Serializes a RaceEnrollmentSpec to a JSON file using Glaze.
export std::expected<void, std::string>
save_race_spec(const RaceEnrollmentSpec& spec,
               const std::filesystem::path& path = DEFAULT_RACEGEN_FILENAME);

/// Deserializes a RaceEnrollmentSpec from a JSON file using Glaze.
export std::expected<RaceEnrollmentSpec, std::string>
load_race_spec(const std::filesystem::path& path = DEFAULT_RACEGEN_FILENAME);

/// Result of an enrollment attempt.
export struct EnrollmentResult {
  bool success{false};
  player_t player_num{0};
  starnum_t star{0};
  planetnum_t pnum{0};
  Coordinates capital_coords{0, 0};
  shipnum_t gov_ship{0};
  std::string message;
};

/// Domain service coordinating player empire enrollment.
export class EnrollmentService {
public:
  explicit EnrollmentService(EntityManager& em);

  /// Seeds Player 1 as a disembodied Deity race (at universe scope with no
  /// home star, planet, or ships). Throws std::invalid_argument if either
  /// password is empty or contains whitespace.
  void seed_deity(std::string_view password, std::string_view gov_password);

  /// Enrolls a new player empire using the provided specification.
  EnrollmentResult enroll_player(const RaceEnrollmentSpec& spec);

  /// Constructs a Race entity from an enrollment specification and home
  /// planet coordinates without persisting it or commissioning a flagship.
  [[nodiscard]] Race build_race(player_t playernum,
                                const RaceEnrollmentSpec& spec,
                                starnum_t home_star = 1,
                                planetnum_t home_planet = 1);

  /// Discovers a vacant candidate planet of the requested type in an
  /// uninhabited multi-planet system.
  std::optional<std::pair<starnum_t, planetnum_t>>
  find_suitable_planet(PlanetType ppref,
                       std::span<const starnum_t> star_order = {});

private:
  EntityManager& entity_manager_;
};

/// Baseline cosmic temperature floor in Celsius (~4 Kelvin, near cosmic
/// background).
export constexpr int BASELINE_SPACE_TEMP_C = -269;

/// Stellar luminosity scaling coefficient used for orbital radiant flux.
export constexpr double STELLAR_LUMINOSITY_SCALE = 1315.0;

/// Core orbital scale radius offset in orbital distance units.
export constexpr double ORBITAL_SCALE_RADIUS = 40.0;

/// Temperature calculation formula based on orbital distance and star
/// spectral temperature index.
///
/// Equilibrium surface temperature in Celsius:
///   T = T_baseline + (T_star * L_scale * R_core) / (R_core + dist)
export constexpr int calculate_temperature(double dist, int stemp) noexcept {
  return BASELINE_SPACE_TEMP_C +
         static_cast<int>(stemp * STELLAR_LUMINOSITY_SCALE *
                          ORBITAL_SCALE_RADIUS / (ORBITAL_SCALE_RADIUS + dist));
}

/// Generates an individual planet for a star system with procedural terrain.
export Planet makeplanet(double dist, short stemp, PlanetType type,
                         starnum_t star_id, planetnum_t planet_order,
                         std::optional<SectorMap>& out_smap);

/// Outcome of inspecting a target SQLite database path before creation.
export enum class DatabasePathStatus {
  Available,    ///< Target path and SQLite sidecars do not exist, or ":memory:"
  Exists,       ///< Database file and/or one or more SQLite sidecars exist
  EmptyPath,    ///< Caller supplied an empty path
  IsDirectory,  ///< Target path (or a sidecar path) is a directory
  AccessError,  ///< Filesystem error while inspecting the target path
};

/// Result of inspecting a candidate SQLite database path.
export struct DatabasePathCheck {
  DatabasePathStatus status{DatabasePathStatus::Available};
  std::vector<std::filesystem::path> existing_files;
  std::string error_message;
};

/// Returns the primary SQLite database path followed by its `-wal`, `-shm`,
/// and `-journal` sidecar paths.
export [[nodiscard]] std::array<std::filesystem::path, 4>
database_file_paths(const std::filesystem::path& db_path);

/// Inspects `db_path` (and its SQLite sidecar files) without opening SQLite or
/// creating any files. Treats `":memory:"` as `Available`.
export [[nodiscard]] DatabasePathCheck
inspect_database_path(std::string_view db_path);

/// Removes `db_path` and its `-wal`, `-shm`, and `-journal` sidecar files
/// without opening SQLite, returning the count of removed files. Treats
/// `":memory:"` and missing paths as a no-op (`0`). Refuses empty paths and
/// directories (including symlinks to directories).
export [[nodiscard]] std::expected<std::size_t, std::string>
remove_database_files(std::string_view db_path);

/// Configuration parameters for procedural universe creation.
export struct UniverseConfig {
  starnum_t num_stars{128};
  int min_planets{1};
  int max_planets{10};
  int planetless_chance_percent{0};
  bool auto_name_stars{true};
  bool auto_name_planets{true};
  bool print_star_info{false};
  bool print_planet_info{false};
  std::string star_names_file{pkg_data_path("stars.json").string()};
  std::string planet_names_file{pkg_data_path("planets.json").string()};
  std::string exam_file{pkg_data_path("exam.dat").string()};
  std::string deity_password;
  std::string deity_gov_password;
};

/// Summary of a generated universe.
export struct UniverseGenerationResult {
  starnum_t num_stars{0};
  int planet_count{0};
  int total_resources{0};
  PlanetValues<int> planets_by_type{};
};

/// Procedural engine that generates stars, planets, sectormaps, and universe
/// metadata.
export class UniverseGenerator {
public:
  explicit UniverseGenerator(UniverseConfig config = {});

  /// Sets custom star name list (useful for tests or overriding files).
  void set_star_names(std::vector<std::string> names);

  /// Sets custom planet name list (useful for tests or overriding files).
  void set_planet_names(std::vector<std::string> names);

  /// Generates the complete universe into the database.
  UniverseGenerationResult generate(Database& db);

private:
  UniverseConfig config_;
  std::array<std::array<bool, 100>, 100> star_grid_occupancy_{};
  std::vector<std::string> star_names_;
  std::vector<std::size_t> star_indices_;
  std::size_t star_name_cursor_{0};

  std::vector<std::string> planet_names_;
  std::vector<std::size_t> planet_indices_;
  std::size_t planet_name_cursor_{0};

  void load_name_lists();
  std::string next_star_name(starnum_t snum);
  std::string next_planet_name(planetnum_t pnum);
  void place_star(Star& star);
  Star make_star_system(EntityManager& em, starnum_t snum,
                        UniverseGenerationResult& result);
};

/// Attribute slot indices for racegen point cost calculations.
export enum class RaceAttribute : std::size_t {
  Adventurism = 0,
  Absorb = 1,
  Birthrate = 2,
  CollectiveIQ = 3,
  Fertilize = 4,
  IQ = 5,
  Fight = 6,
  Pods = 7,
  Mass = 8,
  Sexes = 9,
  Metabolism = 10,
};

export constexpr std::size_t num_race_attributes = 11;
static_assert(std::to_underlying(RaceAttribute::Metabolism) + 1 ==
              num_race_attributes);

/// Itemized cost breakdown resulting from race point calculations.
export struct RaceCostBreakdown {
  std::array<int, num_race_attributes> attribute_costs{};
  SectorValues<int> sector_costs{.plated = 0};
  int planet_cost{0};
  int race_type_cost{0};
  int sector_count_cost{0};
  int total_cost{0};
  int points_remaining{STARTING_POINTS};

  [[nodiscard]] constexpr int cost_of(RaceAttribute attr) const noexcept {
    return attribute_costs[std::to_underlying(attr)];
  }
  [[nodiscard]] int adventurism() const noexcept {
    return cost_of(RaceAttribute::Adventurism);
  }
  [[nodiscard]] int absorb() const noexcept {
    return cost_of(RaceAttribute::Absorb);
  }
  [[nodiscard]] int birthrate() const noexcept {
    return cost_of(RaceAttribute::Birthrate);
  }
  [[nodiscard]] int collective_iq() const noexcept {
    return cost_of(RaceAttribute::CollectiveIQ);
  }
  [[nodiscard]] int fertilize() const noexcept {
    return cost_of(RaceAttribute::Fertilize);
  }
  [[nodiscard]] int iq() const noexcept {
    return cost_of(RaceAttribute::IQ);
  }
  [[nodiscard]] int fight() const noexcept {
    return cost_of(RaceAttribute::Fight);
  }
  [[nodiscard]] int pods() const noexcept {
    return cost_of(RaceAttribute::Pods);
  }
  [[nodiscard]] int mass() const noexcept {
    return cost_of(RaceAttribute::Mass);
  }
  [[nodiscard]] int sexes() const noexcept {
    return cost_of(RaceAttribute::Sexes);
  }
  [[nodiscard]] int metabolism() const noexcept {
    return cost_of(RaceAttribute::Metabolism);
  }
};

/// Core calculation and validation engine for racegen.
export class RacegenEngine {
public:
  RacegenEngine();

  /// Creates a clean default enrollment specification.
  [[nodiscard]] RaceEnrollmentSpec
  create_default_spec(bool metamorph = false) const noexcept;

  /// Computes the complete itemized cost and remaining points for an enrollment
  /// spec.
  [[nodiscard]] RaceCostBreakdown
  calculate_cost(const RaceEnrollmentSpec& spec) const noexcept;

  /// Validates an enrollment spec against game invariants and budget
  /// constraints.
  [[nodiscard]] std::vector<std::string>
  validate(const RaceEnrollmentSpec& spec, bool is_player = true,
           bool rigorous = false) const;

  /// Returns whether an enrollment spec satisfies all validation invariants.
  [[nodiscard]] bool is_valid(const RaceEnrollmentSpec& spec,
                              bool is_player = true,
                              bool rigorous = false) const {
    return validate(spec, is_player, rigorous).empty();
  }

private:
  struct AttributeParam {
    double e_factor{0.0};
    double e_fudge{0.0};
    double e_hinge{0.0};
    double l_factor{0.0};
    double l_fudge{0.0};
    double minimum{0.0};
    double init{0.0};
    double maximum{0.0};
    int is_integral{0};  // 0 = float, 1 = int, 2 = bool
  };

  std::array<AttributeParam, num_race_attributes> base_attr_{};
  std::array<std::array<double, num_race_attributes>, num_race_attributes>
      normal_cov_{};
  std::array<std::array<double, num_race_attributes>, num_race_attributes>
      morph_cov_{};
};

/// Interactive session for player race generation and customization.
export class RacegenSession {
public:
  explicit RacegenSession(std::istream& in = std::cin,
                          std::ostream& out = std::cout,
                          EnrollmentService* enrollment_service = nullptr);

  /// Runs the interactive command loop until 'quit' or EOF.
  void run();

  /// Executes a single command line. Returns true if session should continue,
  /// false if 'quit' was requested.
  bool execute_command(std::string_view line);

  /// Accessors for state inspection.
  [[nodiscard]] const RaceEnrollmentSpec& spec() const noexcept {
    return spec_;
  }
  [[nodiscard]] RaceEnrollmentSpec& mutable_spec() noexcept {
    return spec_;
  }
  [[nodiscard]] const RaceCostBreakdown& cost() const noexcept {
    return cost_;
  }
  [[nodiscard]] bool should_quit() const noexcept {
    return quit_requested_;
  }

  /// Saves current race specification to a JSON file.
  bool save_to_file(const std::filesystem::path& path);

  /// Loads race specification from a JSON file.
  bool load_from_file(const std::filesystem::path& path);

  /// Loads a preset racial archetype by 1-based index or name into the session,
  /// preserving any already-configured empire name, passwords, email, and role
  /// flags. Defaults to deterministic base stats (randomize = false).
  bool apply_archetype(std::string_view query, bool randomize = false);

  /// Attempts to enroll the player with the current specification.
  EnrollmentResult enroll();

  /// Prints formatted race specification and cost breakdown to output.
  void print_race();

  /// Prints help text for available commands or a specific topic.
  void print_help(std::string_view topic = "");

  /// Modifies a field in the race specification. Returns true on success,
  /// or false (with error output) on invalid field/value/bounds.
  bool modify_field(std::string_view field, std::string_view value);

private:
  std::istream& in_;
  std::ostream& out_;
  EnrollmentService* enrollment_service_{nullptr};
  RacegenEngine engine_;
  RaceEnrollmentSpec spec_;
  RaceCostBreakdown cost_;
  bool quit_requested_{false};

  struct CommandDescriptor {
    std::string_view name;
    std::string_view syntax;
    std::string_view description;
    bool (RacegenSession::*handler)(std::string_view args);
  };
  static const std::array<CommandDescriptor, 8>& commands();

  void update_cost();
  bool do_modify(std::string_view args);
  bool do_archetype(std::string_view args);
  bool do_print(std::string_view args);
  bool do_save(std::string_view args);
  bool do_load(std::string_view args);
  bool do_enroll(std::string_view args);
  bool do_help(std::string_view args);
  bool do_quit(std::string_view args);
};

}  // namespace GB::creator
