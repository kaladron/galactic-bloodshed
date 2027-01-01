// SPDX-License-Identifier: Apache-2.0

/// \file tweakables.cppm
/// \brief Module interface partition for game constants, build options, and
/// tweakables.

export module gb.entities:tweakables;

import std;
import :types;

// Racegen options.
export constexpr int STARTING_POINTS = 1400;
export constexpr int MIN_PASSWORD_LENGTH = 4;

export constexpr int GB_PORT = 2010;  // change this for your port selection

export constexpr int COMMAND_TIME_MSEC =
    250;  // time slice length in milliseconds
export constexpr int COMMANDS_PER_TIME =
    1;  // commands per time slice after burst
export constexpr int COMMAND_BURST_SIZE =
    250;  // commands allowed per user in a burst

// Session/networking limits
export constexpr int MAX_COMMAND_LEN =
    512;  // Maximum length of a single command
export constexpr std::size_t MAX_ENTITY_NAME_LEN =
    19;  // Maximum length of star/planet/entity names

/// Returns true for ASCII letters and digits without locale dependence.
export [[nodiscard]] constexpr bool is_ascii_alnum(char ch) noexcept {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
         (ch >= '0' && ch <= '9');
}

/// Returns true for characters allowed in single-token addressable entity
/// names (`star`, `planet`, `race`). Spaces are excluded so paths and player
/// names remain unambiguous on the wire.
export [[nodiscard]] constexpr bool
is_valid_addressable_name_char(char ch) noexcept {
  return is_ascii_alnum(ch) || ch == '.' || ch == '-' || ch == '\'';
}

/// Returns true for characters allowed in display-only entity names (`ship`,
/// `class`, `block`, `governor`), which may contain spaces.
export [[nodiscard]] constexpr bool
is_valid_entity_name_char(char ch) noexcept {
  return is_valid_addressable_name_char(ch) || ch == ' ';
}

/// Validates non-empty single-token addressable names (`star`, `planet`,
/// `race`) up to `MAX_ENTITY_NAME_LEN` chars starting with ASCII alphanumeric.
export [[nodiscard]] constexpr bool
is_valid_addressable_name(std::string_view name) noexcept {
  if (name.empty() || name.size() > MAX_ENTITY_NAME_LEN) {
    return false;
  }
  if (!is_ascii_alnum(name.front())) {
    return false;
  }
  return std::ranges::all_of(name, is_valid_addressable_name_char);
}

/// Validates non-empty display entity names (`ship`, `class`, `block`,
/// `governor`) up to `MAX_ENTITY_NAME_LEN` chars starting with ASCII
/// alphanumeric.
export [[nodiscard]] constexpr bool
is_valid_entity_name(std::string_view name) noexcept {
  if (name.empty() || name.size() > MAX_ENTITY_NAME_LEN) {
    return false;
  }
  if (!is_ascii_alnum(name.front())) {
    return false;
  }
  return std::ranges::all_of(name, is_valid_entity_name_char);
}
export constexpr std::size_t MAX_WRITE_QUEUE_SIZE =
    1024UL * 1024UL;  // 1MB - disconnect slow clients
export constexpr std::size_t MAX_INPUT_QUEUE_SIZE =
    1000;  // Maximum queued commands
export constexpr std::size_t MAX_SESSIONS =
    256;  // Maximum concurrent client sessions (authenticated + pre-auth)

// Governor roster limits (Governor 1 is always the leader; subordinates occupy
// sparse IDs in [2, MAX_GOVERNOR_ID], capped at MAX_GOVERNORS total).
// MAX_GOVERNOR_ID <= 99 matches the 2-character ID column in render_governors.
export constexpr governor_t::value_type MAX_GOVERNOR_ID = 99;
export constexpr std::size_t MAX_GOVERNORS = 64;
static_assert(MAX_GOVERNOR_ID >= 2);
static_assert(MAX_GOVERNOR_ID <
              std::numeric_limits<governor_t::value_type>::max());
static_assert(MAX_GOVERNORS >= 2 &&
              std::cmp_less_equal(MAX_GOVERNORS, MAX_GOVERNOR_ID));

using namespace std::chrono_literals;
export constexpr auto LOGIN_TIMEOUT =
    60s;  // Disconnect unauthenticated sessions after 60s
export constexpr auto IDLE_TIMEOUT = 1h;  // Disconnect idle sessions after 1h
export constexpr auto DEFAULT_UPDATE_TIME = 30min;  // update time (minutes!)
export constexpr auto DEFAULT_RANDOM_UPDATE_RANGE = 0min;  // again, in minutes.
export constexpr auto DEFAULT_RANDOM_SEGMENT_RANGE =
    0min;  // again, in minutes.

/**
 * @brief If MOVES_PER_UPDATE is set to 1, there will be no movement segments
 * between updates; the move is counted as part of the update.
 * Set this to something higher to have evenly spaced movement segments.
 */
export constexpr int MOVES_PER_UPDATE = 3;

export constexpr double RATIOXY =
    3.70;  // map ratio between x and y. ranges of map sizes (x usually )

// Maximum planet surface grid dimensions (columns x rows).
export constexpr int MAX_X = 45;
export constexpr int MAX_Y = 19;

export constexpr int TOXMAX = 20;  // max a toxwc can hold

export constexpr bool VICTORY = false;       // Use victory conditions
export constexpr bool SHOW_COWARDS = false;  // Show number of invisible players
export constexpr bool POD_TERRAFORM =
    false;                              // Pods will terraform infected sectors
export constexpr bool VOTING = true;    // Allow player voting
export constexpr bool DISSOLVE = true;  // Allow players to dissolve
export constexpr bool MARKET = true;    // Enable the market

export constexpr Percentage VICTORY_PERCENT{10};
export constexpr int VICTORY_UPDATES = 5;

// Maximum automated merchant shipping route channels per colony (1..MAX_ROUTES)
export constexpr int MAX_ROUTES = 4;

// Number of AP's to add to each player in each system.
export constexpr ap_t LIMIT_APs = 255;  // max # of APs you can have
static_assert(LIMIT_APs == ap_t::max());

export constexpr char CHAR_LAND = '*';
export constexpr char CHAR_SEA = '.';
export constexpr char CHAR_MOUNT = '^';
export constexpr char CHAR_PLATED = 'o';
export constexpr char CHAR_WASTED = '%';
export constexpr char CHAR_GAS = '~';
export constexpr char CHAR_CLOAKED = ' ';
export constexpr char CHAR_ICE = '#';
export constexpr char CHAR_CRYSTAL = 'x';
export constexpr char CHAR_DESERT = '-';
export constexpr char CHAR_FOREST = ')';

export constexpr char CHAR_MY_TROOPS = 'X';
export constexpr char CHAR_ALLIED_TROOPS = 'A';
export constexpr char CHAR_ATWAR_TROOPS = 'E';
export constexpr char CHAR_NEUTRAL_TROOPS = 'N';

// Number of global APs each planet is worth
export constexpr ap_t ASTEROID_POINTS = 1;
export constexpr ap_t EARTH_POINTS_LOW = 5;
export constexpr ap_t EARTH_POINTS_HIGH = 8;
export constexpr ap_t MARS_POINTS_LOW = 2;
export constexpr ap_t MARS_POINTS_HIGH = 3;
export constexpr ap_t ICEBALL_POINTS_LOW = 2;
export constexpr ap_t ICEBALL_POINTS_HIGH = 3;
export constexpr ap_t GASGIANT_POINTS_LOW = 8;
export constexpr ap_t GASGIANT_POINTS_HIGH = 20;
export constexpr ap_t WATER_POINTS_LOW = 2;
export constexpr ap_t WATER_POINTS_HIGH = 3;
export constexpr ap_t FOREST_POINTS_LOW = 2;
export constexpr ap_t FOREST_POINTS_HIGH = 3;
export constexpr ap_t DESERT_POINTS_LOW = 2;
export constexpr ap_t DESERT_POINTS_HIGH = 3;

export constexpr double TECH_INVEST = 0.01;  // invest factor

export constexpr int MAX_CRYSTALS = 127;

export constexpr double UNIVSIZE = 150000;
export constexpr double SYSTEMSIZE = 2000;
export constexpr double PLORBITSIZE = 50;
export constexpr double DEFAULT_MAP_ZOOM = 0.5;

export constexpr charge_t HYPER_DRIVE_READY_CHARGE = 1;
static_assert(charge_t::min() == 0 &&
              HYPER_DRIVE_READY_CHARGE == charge_t::max());
export constexpr double HYPER_DRIVE_FUEL_USE = 5.0;
export constexpr double HYPER_DIST_FACTOR = 200.0;

export constexpr double SHIP_MOVE_SCALE = 3.0;
export constexpr double FOLLOW_RANGE_MULTIPLIER = 4.0;

export constexpr double FUEL_MANEUVER = 0.3;  // Fuel it costs to change aim

// Keep DIST_TO_DOCK == DIST_TO_LAND so entering planet scope cannot assault or
// dock with a ship in close orbit and then immediately land.
export constexpr double DIST_TO_LAND = 10.0;
export constexpr double DIST_TO_DOCK = 10.0;

export constexpr double DOCK_BASE_FUEL_COST =
    0.05;  // base thruster ignition fuel cost for docking/assault
export constexpr double DOCK_DISTANCE_FUEL_FACTOR =
    0.025;  // fuel factor per unit distance per sqrt(mass) for docking
export constexpr double ASSAULT_FUEL_MULTIPLIER =
    2.0;  // distance fuel multiplier during boarding assaults

export constexpr double LAUNCH_GRAV_MASS_FACTOR =
    0.18;  // fuel use modifier for taking off
export constexpr double LAND_GRAV_MASS_FACTOR = 0.0145;

export constexpr double FUEL_GAS_ADD =
    5.0;  // amt of fuel to add to ea ships tanks
export constexpr double FUEL_GAS_ADD_TANKER = 100.0;
export constexpr double FUEL_GAS_ADD_HABITAT = 200.0;
export constexpr double FUEL_USE = 0.02; /* fuel use per ship mass pt. per speed
                                            factor */
export constexpr double HABITAT_PROD_RATE = 0.05;

export constexpr double MASS_FUEL = 0.05;
export constexpr double MASS_RESOURCE = 0.1;
export constexpr double MASS_DESTRUCT = 0.15;
export constexpr double MASS_ARMOR = 1.0;
export constexpr double MASS_SIZE = 0.2;
export constexpr double MASS_HANGAR = 0.1;
export constexpr double MASS_GUNS = 0.2;

export constexpr double SIZE_GUNS = 0.1;
export constexpr double SIZE_CREW = 0.01;
export constexpr double SIZE_RESOURCE = 0.02;
export constexpr double SIZE_FUEL = 0.01;
export constexpr double SIZE_DESTRUCT = 0.02;

// Constants for Factory mass and size
export constexpr double HAB_FACT_SIZE = 0.2;

// Cost factors for factory activation cost
export constexpr resource_t HAB_FACT_ON_COST = 4;
export constexpr resource_t PLAN_FACT_ON_COST = 2;

export constexpr double SECTOR_DAMAGE = 0.3;
export constexpr double SHIP_DAMAGE = 2.0;
export constexpr double ENERGY_WEAPON_FUEL_PER_STRENGTH = 2.0;
export constexpr double LASER_SAFE_STRENGTH_DIVISOR = 4.0;
export constexpr double LASER_EXPLODE_STRENGTH_DIVISOR = 2.0;

export constexpr double VN_RES_TAKE =
    0.5;  // amt of resource of a sector the VN's take
export constexpr int VN_BERSERKER_ANGER_THRESHOLD = 100;
export constexpr double VN_REPLICATION_FUEL_SHARE = 0.5;
export constexpr std::int32_t VN_REPLICATION_ARMOR_BONUS = 1;
export constexpr double VN_REPLICATION_TECH_BONUS = 20.0;
export constexpr double BERSERKER_REPLICATION_FUEL_MULTIPLIER = 5.0;
export constexpr std::int32_t BERSERKER_REPLICATION_ARMOR_BONUS = 11;
export constexpr double BERSERKER_REPLICATION_TECH_BONUS = 100.0;
export constexpr resource_t BERSERKER_INITIAL_DESTRUCT = 500;

export constexpr double REPAIR_RATE = 25.0;  // rate at which ships get repaired
export constexpr resource_t SCRAP_RECOVERY_DIVISOR = 2;
export constexpr resource_t SHIP_MODIFICATION_COST_MULTIPLIER = 2;
export constexpr int SECTOR_REPAIR_COST =
    10;  // how much it costs to remove a wasted status from a sector
export constexpr Percentage NATURAL_REPAIR{
    5};  // chance of the wasted status being removed/update

export constexpr double GRAV_FACTOR =
    0.0025;  // not sure as to what this should be

export constexpr double MOB_COST = 0.00;  // mobiliz.c, planet.c cost/mob points
export constexpr double MESO_POP_SCALE = 20000.0;
export constexpr population_t OVERPOPULATION_DIE_OFF_MULTIPLIER = 2;
export constexpr temp_delta_t PLANET_TEMP_RANDOM_VARIANCE = 5;
export constexpr int MAX_TAX_STEP_PER_UPDATE = 5;
export constexpr double STAR_AP_POPULATION_SCALE = 5.0;

export constexpr double FUEL_COST_TERRA = 3.0;   // cost to terraform
export constexpr double FUEL_COST_QUARRY = 2.0;  // cost to mine resources
export constexpr double FUEL_COST_PLOW = 2.0;
export constexpr fuel_t ATMOSPHERE_PROCESSOR_FUEL_USE = 3.0;
export constexpr int RES_COST_DOME = 1;
export constexpr int RES_COST_WPLANT = 1;
export constexpr double FUEL_COST_WPLANT = 1.0;

export constexpr int UPDATE_TROOP_COST = 1;

export constexpr resource_t MOB_POINTS_PER_PLANET_GUN = 1000;
export constexpr gun_count_t PLAN_FIRE_LIM =
    20;  // max fire strength from planets

export constexpr int TECH_SEE_STABILITY = 15;  // min tech to see star stability
export constexpr int TERMINAL_NOVA_STAGE = 14;
export constexpr resource_t NOVA_RESOURCE_DEPOSIT = 1;
export constexpr Percentage NOVA_FERTILITY_LOSS{20};
export constexpr Percentage NOVA_RADIATION_CASUALTY_RATE{50};

export constexpr int TECH_EXPLORE = 10;  // min tech to see your whole planet

// min tox to damage planet
export constexpr Percentage ENVIR_DAMAGE_TOX{70};

export constexpr double SYSTEMGRAVCONST = 150000.0;

export constexpr double MERCHANT_LENGTH = 200000.0;
export constexpr double INCOME_FACTOR = 0.002;
export constexpr int INSURG_FACTOR = 1;
export constexpr Percentage UP_BID{10};

export constexpr double GUN_COST = 1.00;
export constexpr double CREW_COST = 0.05;
export constexpr double CARGO_COST = 0.05;
export constexpr double FUEL_COST = 0.05;
export constexpr double AMMO_COST = 0.05;
export constexpr double SPEED_COST = 0.50;
export constexpr double CEW_COST = 0.003;
export constexpr double ARMOR_COST = 3.50;
export constexpr double HANGAR_COST = 0.50;

export constexpr double AFV_FUEL_COST = 1.0;

export constexpr double MECH_ATTACK = 3.0;

// Ground and boarding combat constants
export constexpr std::int32_t LANDING_DEFENSE_MULTIPLIER = 2;
export constexpr Percentage BOARDING_TRANSLATION_GAIN{25};
export constexpr double COMBAT_TECH_SCALE = 0.01;
export constexpr double MECH_ARMOR_SCALE = 0.01;
export constexpr double GARRISON_FORCE_SCALE = 0.01;
export constexpr population_t MILITARY_COMBAT_MULTIPLIER =
    10;  // Combat weight of 1 military troop relative to 1 civilian
export constexpr double COMBAT_FLOOR_EPSILON =
    0.01;  // Minimum baseline floor for sector compatibility or armor in
           // boarding combat
export constexpr double MAX_BOARDING_COLLATERAL_DAMAGE =
    25.0;  // Base percentage hull damage inflicted in an even (1:1) boarding
           // firefight

// Orbital bombardment thresholds
export constexpr double TROOP_BOMBARD_FORTIFICATION_SCALE =
    5.0;  // Blast intensity multiplier per point of sector defense bonus needed
          // to kill entrenched troops
export constexpr double TERRAFORM_STRIP_BLAST_THRESHOLD =
    5.0;  // Minimum blast intensity required to strip surface terraforming back
          // to base geology

/// Converts a percentage value (0..100) to a fractional multiplier (0.0..1.0).
export template <typename T>
  requires(std::integral<T> || std::floating_point<T>)
constexpr double percent_to_fraction(const T pct) noexcept {
  return static_cast<double>(pct) * 0.01;
}

/// Converts a fractional multiplier (0.0..1.0) to a percentage value (0..100).
export inline constexpr double fraction_to_percent(const double frac) noexcept {
  return frac * 100.0;
}

export constexpr Percentage SPORE_SUCCESS_RATE{25};

export constexpr int VICT_SECT = 1000;
export constexpr int VICT_SHIP = 333;
export constexpr double VICT_TECH = .10;
export constexpr int VICT_RES = 100;
export constexpr int VICT_FUEL = 15;
export constexpr int VICT_MONEY = 5;
export constexpr int VICT_DIVISOR = 10000;

export constexpr double STRIKE_DISTANCE_FACTOR = 5.5;
export constexpr double COMPLEXITY_FACTOR =
    10.0;  // determines steepness of design complexity function

export constexpr int POD_THRESHOLD = 18;
export constexpr int POD_DECAY = 4;
export constexpr double AP_FACTOR =
    50.0;  // how planet size affects the rate of atmosphere processing
export constexpr int DISSIPATE = 80;  // updates to dissipate dust and gases

export constexpr int MOVE_FACTOR = 1;

export constexpr int TELEG_MAX_AUTO =
    7;  // default autoreport countdown turns stored in Colony

export constexpr std::string_view CUTE_MESSAGE = "\nThe Galactic News\n\n";

// Natural defenses for each sector type (maps to SectorType)
export constexpr SectorValues<int> sector_defense_bonus = {
    .sea = 1,
    .land = 1,
    .mount = 3,
    .gas = 2,
    .ice = 2,
    .forest = 3,
    .desert = 2,
    .plated = 4,
    .wasted = 0,
};

/// \brief Calculates maximum weapon range for a given technology level:
/// 0.5 * log10(max(0, tech) + 2) * SYSTEMSIZE.
export [[nodiscard]] constexpr double gun_range(double tech) noexcept {
  if (!(tech > 0.0)) tech = 0.0;
  constexpr double max_tech = std::numeric_limits<double>::max() / 2.0;
  if (tech > max_tech) tech = max_tech;
  return 0.5 * std::log10(tech + 2.0) * SYSTEMSIZE;
}
