// SPDX-License-Identifier: Apache-2.0

/// \file domain_types.cppm
/// \brief Module interface partition for foundational game types, vectors,
/// coordinates, and scopes.

export module gb.entities:types;

import gb.log;
import std;

// Re-export basic types from standalone types module
export import types;

/// \brief Strictly parses a base-10 integer consuming the entire string_view
/// (rejecting leading '+' or whitespace, trailing characters, and overflow).
export template <std::integral T = int>
  requires(!std::same_as<std::remove_cv_t<T>, bool>)
[[nodiscard]] constexpr std::optional<T>
parse_int(std::string_view s) noexcept {
  T value{};
  const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
  if (ec != std::errc{} || ptr != s.data() + s.size()) {
    return std::nullopt;
  }
  return value;
}

// Hierarchical scope level for UI/command navigation and AimedAtData::level.
export enum class ScopeLevel {
  LEVEL_UNIV = 0,
  LEVEL_STAR = 1,
  LEVEL_PLAN = 2,
  LEVEL_SHIP = 3,
};
static_assert(std::to_underlying(ScopeLevel::LEVEL_UNIV) == 0 &&
              std::to_underlying(ScopeLevel::LEVEL_STAR) == 1 &&
              std::to_underlying(ScopeLevel::LEVEL_PLAN) == 2 &&
              std::to_underlying(ScopeLevel::LEVEL_SHIP) == 3);

export enum class PlanetType : int {
  EARTH = 0,
  ASTEROID = 1,
  MARS = 2,
  ICEBALL = 3,
  GASGIANT = 4,
  WATER = 5,
  FOREST = 6,
  DESERT = 7,
};

static_assert(std::to_underlying(PlanetType::ASTEROID) == 1,
              "Keep in sync with Database::count_non_asteroid_planets() in "
              "gb/dal/database.cc");

export constexpr std::array all_planet_types = {
    PlanetType::EARTH,   PlanetType::ASTEROID, PlanetType::MARS,
    PlanetType::ICEBALL, PlanetType::GASGIANT, PlanetType::WATER,
    PlanetType::FOREST,  PlanetType::DESERT,
};

export constexpr std::array habitable_planet_types = {
    PlanetType::EARTH,    PlanetType::MARS,  PlanetType::ICEBALL,
    PlanetType::GASGIANT, PlanetType::WATER, PlanetType::FOREST,
    PlanetType::DESERT,
};

/// Named values indexed by PlanetType.
export template <typename T>
struct PlanetValues {
  T earth{};
  T asteroid{};
  T mars{};
  T iceball{};
  T gasgiant{};
  T water{};
  T forest{};
  T desert{};

  [[nodiscard]] constexpr T& operator[](PlanetType type) {
    switch (type) {
      case PlanetType::EARTH:
        return earth;
      case PlanetType::ASTEROID:
        return asteroid;
      case PlanetType::MARS:
        return mars;
      case PlanetType::ICEBALL:
        return iceball;
      case PlanetType::GASGIANT:
        return gasgiant;
      case PlanetType::WATER:
        return water;
      case PlanetType::FOREST:
        return forest;
      case PlanetType::DESERT:
        return desert;
    }
    throw std::out_of_range("Invalid PlanetType");
  }

  [[nodiscard]] constexpr const T& operator[](PlanetType type) const {
    switch (type) {
      case PlanetType::EARTH:
        return earth;
      case PlanetType::ASTEROID:
        return asteroid;
      case PlanetType::MARS:
        return mars;
      case PlanetType::ICEBALL:
        return iceball;
      case PlanetType::GASGIANT:
        return gasgiant;
      case PlanetType::WATER:
        return water;
      case PlanetType::FOREST:
        return forest;
      case PlanetType::DESERT:
        return desert;
    }
    throw std::out_of_range("Invalid PlanetType");
  }

  template <typename U>
    requires(!std::same_as<U, PlanetType>)
  constexpr T&
  operator[](U) = delete ("PlanetValues requires PlanetType index");

  template <typename U>
    requires(!std::same_as<U, PlanetType>)
  constexpr const T&
  operator[](U) const = delete ("PlanetValues requires PlanetType index");

  constexpr bool operator==(const PlanetValues&) const noexcept = default;
};

/// Returns the display string for a PlanetType.
export constexpr std::string_view to_string(PlanetType type) noexcept {
  switch (type) {
    case PlanetType::EARTH:
      return "Earth";
    case PlanetType::ASTEROID:
      return "Asteroid";
    case PlanetType::MARS:
      return "Airless";
    case PlanetType::ICEBALL:
      return "Iceball";
    case PlanetType::GASGIANT:
      return "Jovian";
    case PlanetType::WATER:
      return "Waterball";
    case PlanetType::FOREST:
      return "Forest";
    case PlanetType::DESERT:
      return "Desert";
  }
  return "Unknown";
}

namespace detail {

constexpr std::string_view trim_ascii(std::string_view s) noexcept {
  constexpr std::string_view ws = " \t\n\r\v\f";
  const auto first = s.find_first_not_of(ws);
  if (first == std::string_view::npos) return {};
  const auto last = s.find_last_not_of(ws);
  s.remove_suffix(s.size() - last - 1);
  s.remove_prefix(first);
  return s;
}

}  // namespace detail

/// Parses a habitable planet type name or single-letter alias
/// (case-sensitive lowercase, ASCII-trimmed).
export constexpr std::optional<PlanetType>
parse_planet_type(std::string_view input) noexcept {
  static constexpr std::array<std::pair<std::string_view, PlanetType>, 21>
      aliases{{
          {"earth", PlanetType::EARTH},
          {"class m", PlanetType::EARTH},
          {"e", PlanetType::EARTH},
          {"forest", PlanetType::FOREST},
          {"f", PlanetType::FOREST},
          {"desert", PlanetType::DESERT},
          {"d", PlanetType::DESERT},
          {"water", PlanetType::WATER},
          {"waterball", PlanetType::WATER},
          {"w", PlanetType::WATER},
          {"mars", PlanetType::MARS},
          {"airless", PlanetType::MARS},
          {"a", PlanetType::MARS},
          {"iceball", PlanetType::ICEBALL},
          {"ice", PlanetType::ICEBALL},
          {"i", PlanetType::ICEBALL},
          {"gasgiant", PlanetType::GASGIANT},
          {"jovian", PlanetType::GASGIANT},
          {"gas", PlanetType::GASGIANT},
          {"j", PlanetType::GASGIANT},
          {"g", PlanetType::GASGIANT},
      }};
  const std::string_view key = detail::trim_ascii(input);
  for (const auto& [name, val] : aliases) {
    if (name == key) return val;
  }
  return std::nullopt;
}

export template <>
struct std::formatter<PlanetType> {
  enum class Mode {
    String,
    Int
  };
  Mode mode{Mode::String};
  std::formatter<std::string_view> str_fmt;
  std::formatter<int> int_fmt;

  constexpr auto parse(std::format_parse_context& ctx) {
    auto it = ctx.begin();
    const auto end = ctx.end();
    while (it != end && *it != '}') {
      if (*it == 'd') {
        mode = Mode::Int;
        break;
      }
      ++it;
    }
    if (mode == Mode::Int) {
      return int_fmt.parse(ctx);
    }
    return str_fmt.parse(ctx);
  }

  auto format(PlanetType type, format_context& ctx) const {
    if (mode == Mode::Int) {
      return int_fmt.format(std::to_underlying(type), ctx);
    }
    return str_fmt.format(to_string(type), ctx);
  }
};

// Persisted as type integer column in tbl_news.
export enum class NewsType {
  ANNOUNCE = 0,
  COMBAT = 1,
  DECLARATION = 2,
  TRANSFER = 3,
};
static_assert(std::to_underlying(NewsType::ANNOUNCE) == 0 &&
              std::to_underlying(NewsType::COMBAT) == 1 &&
              std::to_underlying(NewsType::DECLARATION) == 2 &&
              std::to_underlying(NewsType::TRANSFER) == 3);

/// Named values indexed by NewsType (e.g., last-read SQLite news item IDs).
export template <typename T = news_id_t>
struct NewsValues {
  T announce{0};
  T combat{0};
  T declaration{0};
  T transfer{0};

  [[nodiscard]] constexpr T& operator[](NewsType type) {
    switch (type) {
      case NewsType::ANNOUNCE:
        return announce;
      case NewsType::COMBAT:
        return combat;
      case NewsType::DECLARATION:
        return declaration;
      case NewsType::TRANSFER:
        return transfer;
    }
    throw std::out_of_range("Invalid NewsType");
  }

  [[nodiscard]] constexpr const T& operator[](NewsType type) const {
    switch (type) {
      case NewsType::ANNOUNCE:
        return announce;
      case NewsType::COMBAT:
        return combat;
      case NewsType::DECLARATION:
        return declaration;
      case NewsType::TRANSFER:
        return transfer;
    }
    throw std::out_of_range("Invalid NewsType");
  }

  template <typename U>
    requires(!std::same_as<U, NewsType>)
  constexpr T& operator[](U) = delete ("NewsValues requires NewsType index");

  template <typename U>
    requires(!std::same_as<U, NewsType>)
  constexpr const T&
  operator[](U) const = delete ("NewsValues requires NewsType index");

  constexpr bool operator==(const NewsValues&) const noexcept = default;
};

export struct NewsItem {
  news_id_t id{0};
  NewsType type{NewsType::ANNOUNCE};
  std::string message;
  std::int64_t timestamp{0};
};

export struct TelegramItem {
  telegram_id_t id{0};
  player_t recipient_player{0};
  governor_t recipient_governor{1};
  std::string message;
  std::int64_t timestamp{0};
};

export enum class SectorType : int {
  SEC_SEA = 0,
  SEC_LAND = 1,
  SEC_MOUNT = 2,
  SEC_GAS = 3,
  SEC_ICE = 4,
  SEC_FOREST = 5,
  SEC_DESERT = 6,
  SEC_PLATED = 7,
  SEC_WASTED = 8,
};

export constexpr std::array all_sector_types = {
    SectorType::SEC_SEA,    SectorType::SEC_LAND,   SectorType::SEC_MOUNT,
    SectorType::SEC_GAS,    SectorType::SEC_ICE,    SectorType::SEC_FOREST,
    SectorType::SEC_DESERT, SectorType::SEC_PLATED, SectorType::SEC_WASTED,
};

export constexpr std::array settleable_sector_types = {
    SectorType::SEC_SEA,    SectorType::SEC_LAND,   SectorType::SEC_MOUNT,
    SectorType::SEC_GAS,    SectorType::SEC_ICE,    SectorType::SEC_FOREST,
    SectorType::SEC_DESERT, SectorType::SEC_PLATED,
};

/// Named values indexed by SectorType.
export template <typename T = double, T DefaultPlated = T{}>
struct SectorValues {
  T sea{};
  T land{};
  T mount{};
  T gas{};
  T ice{};
  T forest{};
  T desert{};
  T plated{DefaultPlated};
  T wasted{};

  [[nodiscard]] constexpr T& operator[](SectorType type) {
    switch (type) {
      case SectorType::SEC_SEA:
        return sea;
      case SectorType::SEC_LAND:
        return land;
      case SectorType::SEC_MOUNT:
        return mount;
      case SectorType::SEC_GAS:
        return gas;
      case SectorType::SEC_ICE:
        return ice;
      case SectorType::SEC_FOREST:
        return forest;
      case SectorType::SEC_DESERT:
        return desert;
      case SectorType::SEC_PLATED:
        return plated;
      case SectorType::SEC_WASTED:
        return wasted;
    }
    throw std::out_of_range("Invalid SectorType");
  }

  [[nodiscard]] constexpr const T& operator[](SectorType type) const {
    switch (type) {
      case SectorType::SEC_SEA:
        return sea;
      case SectorType::SEC_LAND:
        return land;
      case SectorType::SEC_MOUNT:
        return mount;
      case SectorType::SEC_GAS:
        return gas;
      case SectorType::SEC_ICE:
        return ice;
      case SectorType::SEC_FOREST:
        return forest;
      case SectorType::SEC_DESERT:
        return desert;
      case SectorType::SEC_PLATED:
        return plated;
      case SectorType::SEC_WASTED:
        return wasted;
    }
    throw std::out_of_range("Invalid SectorType");
  }

  template <typename U>
    requires(!std::same_as<U, SectorType>)
  constexpr T&
  operator[](U) = delete ("SectorValues requires SectorType index");

  template <typename U>
    requires(!std::same_as<U, SectorType>)
  constexpr const T&
  operator[](U) const = delete ("SectorValues requires SectorType index");

  [[nodiscard]] constexpr std::array<std::pair<SectorType, T>, 8>
  settleable() const noexcept {
    return {{
        {SectorType::SEC_SEA, sea},
        {SectorType::SEC_LAND, land},
        {SectorType::SEC_MOUNT, mount},
        {SectorType::SEC_GAS, gas},
        {SectorType::SEC_ICE, ice},
        {SectorType::SEC_FOREST, forest},
        {SectorType::SEC_DESERT, desert},
        {SectorType::SEC_PLATED, plated},
    }};
  }

  constexpr bool operator==(const SectorValues&) const noexcept = default;
};

/// Named sector compatibility ratings (0.0 to 1.0) for each terrain type.
export using SectorCompatibilities = SectorValues<double, 1.0>;

export constexpr std::optional<SectorType> to_sector_type(int val) noexcept {
  if (val >= std::to_underlying(SectorType::SEC_SEA) &&
      val <= std::to_underlying(SectorType::SEC_WASTED)) {
    return static_cast<SectorType>(val);
  }
  return std::nullopt;
}

/// Returns the display string for a SectorType.
export constexpr std::string_view to_string(SectorType type) noexcept {
  switch (type) {
    case SectorType::SEC_SEA:
      return "ocean";
    case SectorType::SEC_LAND:
      return "land";
    case SectorType::SEC_MOUNT:
      return "mountainous";
    case SectorType::SEC_GAS:
      return "gaseous";
    case SectorType::SEC_ICE:
      return "ice";
    case SectorType::SEC_FOREST:
      return "forest";
    case SectorType::SEC_DESERT:
      return "desert";
    case SectorType::SEC_PLATED:
      return "plated";
    case SectorType::SEC_WASTED:
      return "wasted";
  }
  return "unknown";
}

/// Parses a settleable sector type name or alias (case-sensitive lowercase,
/// ASCII-trimmed).
export constexpr std::optional<SectorType>
parse_sector_type(std::string_view input) noexcept {
  static constexpr std::array<std::pair<std::string_view, SectorType>, 13>
      aliases{{
          {"ocean", SectorType::SEC_SEA},
          {"sea", SectorType::SEC_SEA},
          {"water", SectorType::SEC_SEA},
          {"land", SectorType::SEC_LAND},
          {"mountainous", SectorType::SEC_MOUNT},
          {"mountain", SectorType::SEC_MOUNT},
          {"mount", SectorType::SEC_MOUNT},
          {"gaseous", SectorType::SEC_GAS},
          {"gas", SectorType::SEC_GAS},
          {"ice", SectorType::SEC_ICE},
          {"forest", SectorType::SEC_FOREST},
          {"desert", SectorType::SEC_DESERT},
          {"plated", SectorType::SEC_PLATED},
      }};
  const std::string_view key = detail::trim_ascii(input);
  for (const auto& [name, val] : aliases) {
    if (name == key) return val;
  }
  return std::nullopt;
}

export template <>
struct std::formatter<SectorType> {
  enum class Mode {
    String,
    Int
  };
  Mode mode{Mode::String};
  std::formatter<std::string_view> str_fmt;
  std::formatter<int> int_fmt;

  constexpr auto parse(std::format_parse_context& ctx) {
    auto it = ctx.begin();
    const auto end = ctx.end();
    while (it != end && *it != '}') {
      if (*it == 'd') {
        mode = Mode::Int;
        break;
      }
      ++it;
    }
    if (mode == Mode::Int) {
      return int_fmt.parse(ctx);
    }
    return str_fmt.parse(ctx);
  }

  auto format(SectorType type, format_context& ctx) const {
    if (mode == Mode::Int) {
      return int_fmt.format(std::to_underlying(type), ctx);
    }
    return str_fmt.format(to_string(type), ctx);
  }
};

export enum class PopulationType {
  CIV,
  MIL,
};

// These values are persisted to SQL
export enum class CommodType {
  RESOURCE = 0,
  DESTRUCT = 1,
  FUEL = 2,
  CRYSTAL = 3,
};
static_assert(std::to_underlying(CommodType::RESOURCE) == 0 &&
              std::to_underlying(CommodType::DESTRUCT) == 1 &&
              std::to_underlying(CommodType::FUEL) == 2 &&
              std::to_underlying(CommodType::CRYSTAL) == 3);

/// Parses a single-character commodity abbreviation ('r', 'd', 'f', 'x').
export constexpr std::optional<CommodType>
char_to_commod_type(char c) noexcept {
  switch (c) {
    case 'r':
      return CommodType::RESOURCE;
    case 'd':
      return CommodType::DESTRUCT;
    case 'f':
      return CommodType::FUEL;
    case 'x':
      return CommodType::CRYSTAL;
    default:
      return std::nullopt;
  }
}
export template <>
struct std::formatter<CommodType> : std::formatter<std::string_view> {
  auto format(CommodType type, format_context& ctx) const {
    switch (type) {
      case CommodType::RESOURCE:
        return formatter<std::string_view>::format("resources", ctx);
      case CommodType::DESTRUCT:
        return formatter<std::string_view>::format("destruct", ctx);
      case CommodType::FUEL:
        return formatter<std::string_view>::format("fuel", ctx);
      case CommodType::CRYSTAL:
        return formatter<std::string_view>::format("crystals", ctx);
    }
  }
};

export enum class AtmosphereConditions : int {
  METHANE = 0, /* %age of gases for terraforming */
  OXYGEN = 1,
  CO2 = 2,
  HYDROGEN = 3,
  NITROGEN = 4,
  SULFUR = 5,
  HELIUM = 6,
  OTHER = 7,
};

export constexpr std::array all_atmosphere_conditions = {
    AtmosphereConditions::METHANE,  AtmosphereConditions::OXYGEN,
    AtmosphereConditions::CO2,      AtmosphereConditions::HYDROGEN,
    AtmosphereConditions::NITROGEN, AtmosphereConditions::SULFUR,
    AtmosphereConditions::HELIUM,   AtmosphereConditions::OTHER,
};

// Diagnostic logging for invariant violations
export constexpr bool DEBUG_INVARIANTS = true;

export template <typename T, typename U>
void log_invariant_violation(
    std::string_view entity, std::string_view field, T attempted, U clamped_to,
    std::source_location loc = std::source_location::current()) {
  if constexpr (DEBUG_INVARIANTS) {
    GB::log::warn("[INVARIANT] {}::{}: attempted {}, clamped to {} (at {}:{})",
                  entity, field, attempted, clamped_to, loc.file_name(),
                  loc.line());
  }
}

namespace domain_numeric_detail {

template <typename T>
concept NumericIntegral =
    std::integral<T> && requires(T v) { std::saturate_cast<int>(v); };

template <typename T>
concept Numeric = NumericIntegral<T> || std::floating_point<T>;

template <typename T>
concept SignedNumericIntegral = std::signed_integral<T> && NumericIntegral<T>;

template <typename T>
concept SignedOrFloat = SignedNumericIntegral<T> || std::floating_point<T>;

template <Numeric T>
[[nodiscard]] constexpr auto cmp_int_numeric(int a, T b) noexcept {
  if constexpr (NumericIntegral<T>) {
    if (std::cmp_less(a, b)) return std::strong_ordering::less;
    if (std::cmp_greater(a, b)) return std::strong_ordering::greater;
    return std::strong_ordering::equal;
  } else {
    static_assert(std::numeric_limits<int>::digits <=
                  std::numeric_limits<double>::digits);
    using Wide = std::conditional_t<sizeof(T) >= sizeof(double), T, double>;
    return static_cast<Wide>(a) <=> static_cast<Wide>(b);
  }
}

template <int Min, int Max, std::floating_point T>
[[nodiscard]] constexpr std::optional<int> try_round_in_range(T v) noexcept {
  if (!std::isfinite(v)) return std::nullopt;
  using Wide = std::conditional_t<(sizeof(T) > sizeof(double)), T, double>;
  static_assert(std::numeric_limits<Wide>::digits >=
                std::numeric_limits<int>::digits);
  const Wide rounded = std::round(static_cast<Wide>(v));
  if (rounded < static_cast<Wide>(Min) || rounded > static_cast<Wide>(Max)) {
    return std::nullopt;
  }
  return static_cast<int>(rounded);
}

template <int Min, int Max, std::floating_point T>
[[nodiscard]] constexpr int clamp_round_in_range(T v) {
  if (std::isnan(v)) {
    throw std::invalid_argument("Cannot convert NaN to integer");
  }
  if constexpr (sizeof(T) > sizeof(double)) {
    const T rounded = std::round(v);
    if (rounded <= static_cast<T>(Min)) return Min;
    if (rounded >= static_cast<T>(Max)) return Max;
    return static_cast<int>(rounded);
  } else {
    return std::clamp(saturate_round<int>(static_cast<double>(v)), Min, Max);
  }
}

}  // namespace domain_numeric_detail

/// \brief Strongly-typed integer percentage in `[0, 100]`.
///
/// Direct construction fails fast (`std::out_of_range` outside `[0, 100]`,
/// `std::invalid_argument` on `NaN`); `try_from()` returns `std::nullopt` and
/// `clamped()` saturates to `[0, 100]` (still throwing `std::invalid_argument`
/// on `NaN`). Floating-point inputs round to nearest (halfway away from zero).
/// Meaningless binary arithmetic between two `Percentage` instances
/// (`Percentage + Percentage`, `Percentage * Percentage`, etc.) is deleted.
export class Percentage {
public:
  constexpr Percentage() noexcept = default;

  template <domain_numeric_detail::NumericIntegral T>
  constexpr Percentage(T v) : value_(checked_value(v)) {}

  template <std::floating_point T>
  explicit constexpr Percentage(T v) : value_(checked_value(v)) {}

  [[nodiscard]] constexpr int value() const noexcept {
    return value_;
  }

  /// \brief Returns the percentage as a `double` in `[0.0, 100.0]`.
  [[nodiscard]] constexpr double as_double() const noexcept {
    return static_cast<double>(value_);
  }

  /// \brief Constructs a `Percentage` if `v` lies in `[0, 100]` (rounding
  /// floating-point inputs to nearest, halfway away from zero), or returns
  /// `std::nullopt` if out of range or `NaN`.
  template <domain_numeric_detail::Numeric T>
  [[nodiscard]] static constexpr std::optional<Percentage>
  try_from(T v) noexcept {
    Percentage p;
    if constexpr (domain_numeric_detail::NumericIntegral<T>) {
      if (std::cmp_less(v, 0) || std::cmp_greater(v, 100)) {
        return std::nullopt;
      }
      p.value_ = static_cast<int>(v);
      return p;
    } else {
      const auto rounded = domain_numeric_detail::try_round_in_range<0, 100>(v);
      if (!rounded) return std::nullopt;
      p.value_ = *rounded;
      return p;
    }
  }

  /// \brief Constructs a `Percentage` saturated into `[0, 100]` without logging
  /// an invariant violation (rounding floating-point inputs to nearest, halfway
  /// away from zero; throws `std::invalid_argument` on `NaN`).
  template <domain_numeric_detail::Numeric T>
  [[nodiscard]] static constexpr Percentage
  clamped(T v) noexcept(!std::floating_point<T>) {
    Percentage p;
    if constexpr (domain_numeric_detail::NumericIntegral<T>) {
      p.value_ = std::clamp(std::saturate_cast<int>(v), 0, 100);
    } else {
      p.value_ = domain_numeric_detail::clamp_round_in_range<0, 100>(v);
    }
    return p;
  }

  [[nodiscard]] explicit constexpr operator int() const noexcept {
    return value_;
  }

  /// \brief Returns the percentage as a unit fraction in `[0.0, 1.0]`.
  [[nodiscard]] constexpr double as_fraction() const noexcept {
    return static_cast<double>(value_) / 100.0;
  }

  /// \brief Returns the complementary percentage `100 - value()`.
  [[nodiscard]] constexpr Percentage complement() const noexcept {
    Percentage p;
    p.value_ = 100 - value_;
    return p;
  }

  /// \brief Adjusts the percentage by a signed delta, saturating smoothly at
  /// `[0, 100]` without logging an invariant violation.
  constexpr Percentage& adjust(int delta) noexcept {
    value_ = std::clamp(std::add_sat(value_, delta), 0, 100);
    return *this;
  }

  constexpr Percentage& operator+=(int delta) noexcept {
    return adjust(delta);
  }

  constexpr Percentage& operator-=(int delta) noexcept {
    value_ = std::clamp(std::sub_sat(value_, delta), 0, 100);
    return *this;
  }

  template <domain_numeric_detail::NumericIntegral T>
  [[nodiscard]] friend constexpr Percentage operator+(Percentage lhs,
                                                      T delta) noexcept {
    lhs += std::saturate_cast<int>(delta);
    return lhs;
  }

  template <domain_numeric_detail::NumericIntegral T>
  [[nodiscard]] friend constexpr Percentage operator-(Percentage lhs,
                                                      T delta) noexcept {
    lhs -= std::saturate_cast<int>(delta);
    return lhs;
  }

  constexpr Percentage& operator++() noexcept {
    return adjust(1);
  }
  constexpr Percentage operator++(int) noexcept {
    Percentage tmp = *this;
    adjust(1);
    return tmp;
  }
  constexpr Percentage& operator--() noexcept {
    return adjust(-1);
  }
  constexpr Percentage operator--(int) noexcept {
    Percentage tmp = *this;
    adjust(-1);
    return tmp;
  }

  template <std::same_as<Percentage> P1, std::same_as<Percentage> P2>
  friend constexpr void
  operator+(P1, P2) = delete ("Adding two percentages is dimensionally "
                              "invalid; use adjust() or scalar math");
  template <std::same_as<Percentage> P1, std::same_as<Percentage> P2>
  friend constexpr void
  operator-(P1, P2) = delete ("Subtracting two percentages is dimensionally "
                              "invalid; use value() difference");
  template <std::same_as<Percentage> P1, std::same_as<Percentage> P2>
  friend constexpr void
  operator*(P1, P2) = delete ("Multiplying two percentages is dimensionally "
                              "invalid; use fraction() scalars");
  template <std::same_as<Percentage> P1, std::same_as<Percentage> P2>
  friend constexpr void
  operator/(P1, P2) = delete ("Dividing two percentages is dimensionally "
                              "invalid; use fraction() scalars");

  [[nodiscard]] friend constexpr bool operator==(Percentage lhs,
                                                 Percentage rhs) noexcept {
    return lhs.value_ == rhs.value_;
  }
  [[nodiscard]] friend constexpr auto operator<=>(Percentage lhs,
                                                  Percentage rhs) noexcept {
    return lhs.value_ <=> rhs.value_;
  }

  template <domain_numeric_detail::Numeric T>
  [[nodiscard]] friend constexpr bool operator==(Percentage lhs,
                                                 T rhs) noexcept {
    return domain_numeric_detail::cmp_int_numeric(lhs.value_, rhs) == 0;
  }
  template <domain_numeric_detail::Numeric T>
  [[nodiscard]] friend constexpr auto operator<=>(Percentage lhs,
                                                  T rhs) noexcept {
    return domain_numeric_detail::cmp_int_numeric(lhs.value_, rhs);
  }

private:
  template <domain_numeric_detail::Numeric T>
  [[nodiscard]] static constexpr int checked_value(T v) {
    if constexpr (std::floating_point<T>) {
      if (std::isnan(v)) {
        throw std::invalid_argument("Percentage: value must not be NaN");
      }
    }
    const auto parsed = try_from(v);
    if (!parsed) {
      throw std::out_of_range("Percentage: value out of range [0, 100]");
    }
    return parsed->value_;
  }

  int value_{0};
};

export using percent_t = Percentage;
export using fertilize_t = Percentage;
export using damage_t = Percentage;    ///< Hull damage percentage [0..100]
export using hit_odds_t = Percentage;  ///< Weapon hit probability [0..100]
export using radiation_t =
    Percentage;  ///< Accumulated radiation dose percentage [0..100]

export template <>
struct std::formatter<Percentage, char> : std::formatter<int, char> {
  auto format(Percentage p, auto& ctx) const {
    return std::formatter<int, char>::format(p.value(), ctx);
  }
};

/// \brief Planetary and racial temperature in degrees Celsius (`>= -273` °C).
///
/// Models temperature as a 1D affine space over `temp_delta_t` (`int`):
/// - Direct construction fails fast (`std::out_of_range` outside
///   `[ABSOLUTE_ZERO_CELSIUS, INT_MAX]`, `std::invalid_argument` on `NaN`);
///   `try_from()` returns `std::nullopt` and `clamped()` saturates to
///   `[ABSOLUTE_ZERO_CELSIUS, INT_MAX]` (still throwing `std::invalid_argument`
///   on `NaN`). Floating-point inputs round to nearest (halfway away from
///   zero).
/// - Relative thermal adjustments (`adjust(delta)`, `+=`, `-=`) saturate
///   smoothly at `-273` °C (e.g., during nuclear winter bombardment).
/// - Subtracting two `Temperature` values yields a `temp_delta_t` (`int`),
///   while adding or multiplying two `Temperature` values is deleted.
export class Temperature {
public:
  static constexpr int ABSOLUTE_ZERO_CELSIUS = -273;

  constexpr Temperature() noexcept = default;

  template <domain_numeric_detail::SignedNumericIntegral T>
  constexpr Temperature(T v) : value_(checked_value(v)) {}

  template <std::floating_point T>
  explicit constexpr Temperature(T v) : value_(checked_value(v)) {}

  [[nodiscard]] constexpr int value() const noexcept {
    return value_;
  }

  /// \brief Returns the temperature in degrees Celsius as a `double`.
  [[nodiscard]] constexpr double as_double() const noexcept {
    return static_cast<double>(value_);
  }

  /// \brief Constructs a `Temperature` if `v` lies in
  /// `[ABSOLUTE_ZERO_CELSIUS, INT_MAX]` (rounding floating-point inputs to
  /// nearest, halfway away from zero), or returns `std::nullopt` if out of
  /// range or `NaN`.
  template <domain_numeric_detail::SignedOrFloat T>
  [[nodiscard]] static constexpr std::optional<Temperature>
  try_from(T v) noexcept {
    Temperature t;
    constexpr int max_celsius = std::numeric_limits<int>::max();
    if constexpr (std::signed_integral<T>) {
      if (std::cmp_less(v, ABSOLUTE_ZERO_CELSIUS) ||
          std::cmp_greater(v, max_celsius)) {
        return std::nullopt;
      }
      // Preserve sign for narrow signed integers (e.g. signed char); range was
      // just verified above.
      t.value_ = static_cast<int>(v);  // NOLINT(bugprone-signed-char-misuse)
      return t;
    } else {
      const auto rounded =
          domain_numeric_detail::try_round_in_range<ABSOLUTE_ZERO_CELSIUS,
                                                    max_celsius>(v);
      if (!rounded) return std::nullopt;
      t.value_ = *rounded;
      return t;
    }
  }

  /// \brief Constructs a `Temperature` saturated into
  /// `[ABSOLUTE_ZERO_CELSIUS, INT_MAX]` without logging an invariant violation
  /// (rounding floating-point inputs to nearest, halfway away from zero; throws
  /// `std::invalid_argument` on `NaN`).
  template <domain_numeric_detail::SignedOrFloat T>
  [[nodiscard]] static constexpr Temperature
  clamped(T v) noexcept(!std::floating_point<T>) {
    Temperature t;
    constexpr int max_celsius = std::numeric_limits<int>::max();
    if constexpr (std::signed_integral<T>) {
      t.value_ = std::max(std::saturate_cast<int>(v), ABSOLUTE_ZERO_CELSIUS);
    } else {
      t.value_ =
          domain_numeric_detail::clamp_round_in_range<ABSOLUTE_ZERO_CELSIUS,
                                                      max_celsius>(v);
    }
    return t;
  }

  [[nodiscard]] explicit constexpr operator int() const noexcept {
    return value_;
  }

  /// \brief Adjusts the temperature by a signed thermal delta, saturating
  /// smoothly at absolute zero (`-273` °C) without logging an invariant
  /// violation.
  constexpr Temperature& adjust(temp_delta_t delta) noexcept {
    value_ = std::max(std::add_sat(value_, delta), ABSOLUTE_ZERO_CELSIUS);
    return *this;
  }

  constexpr Temperature& operator+=(temp_delta_t delta) noexcept {
    return adjust(delta);
  }

  constexpr Temperature& operator-=(temp_delta_t delta) noexcept {
    value_ = std::max(std::sub_sat(value_, delta), ABSOLUTE_ZERO_CELSIUS);
    return *this;
  }

  [[nodiscard]] friend constexpr Temperature
  operator+(Temperature lhs, temp_delta_t delta) noexcept {
    lhs += delta;
    return lhs;
  }

  [[nodiscard]] friend constexpr Temperature
  operator-(Temperature lhs, temp_delta_t delta) noexcept {
    lhs -= delta;
    return lhs;
  }

  [[nodiscard]] friend constexpr temp_delta_t
  operator-(Temperature lhs, Temperature rhs) noexcept {
    return std::sub_sat(lhs.value_, rhs.value_);
  }

  template <std::same_as<Temperature> T1, std::same_as<Temperature> T2>
  friend constexpr void operator+(T1, T2) =
      delete ("Cannot add two Temperatures; add a temp_delta_t offset instead");
  template <std::same_as<Temperature> T1, std::same_as<Temperature> T2>
  friend constexpr void operator*(T1, T2) =
      delete ("Multiplying two Temperatures is dimensionally invalid");
  template <std::same_as<Temperature> T1, std::same_as<Temperature> T2>
  friend constexpr void operator/(T1, T2) =
      delete ("Dividing two Temperatures is dimensionally invalid");

  [[nodiscard]] friend constexpr bool operator==(Temperature lhs,
                                                 Temperature rhs) noexcept {
    return lhs.value_ == rhs.value_;
  }
  [[nodiscard]] friend constexpr auto operator<=>(Temperature lhs,
                                                  Temperature rhs) noexcept {
    return lhs.value_ <=> rhs.value_;
  }

  template <domain_numeric_detail::Numeric T>
  [[nodiscard]] friend constexpr bool operator==(Temperature lhs,
                                                 T rhs) noexcept {
    return domain_numeric_detail::cmp_int_numeric(lhs.value_, rhs) == 0;
  }
  template <domain_numeric_detail::Numeric T>
  [[nodiscard]] friend constexpr auto operator<=>(Temperature lhs,
                                                  T rhs) noexcept {
    return domain_numeric_detail::cmp_int_numeric(lhs.value_, rhs);
  }

private:
  template <domain_numeric_detail::SignedOrFloat T>
  [[nodiscard]] static constexpr int checked_value(T v) {
    if constexpr (std::floating_point<T>) {
      if (std::isnan(v)) {
        throw std::invalid_argument("Temperature: value must not be NaN");
      }
    }
    const auto parsed = try_from(v);
    if (!parsed) {
      throw std::out_of_range("Temperature: value out of range");
    }
    return parsed->value_;
  }

  int value_{0};
};

export using temperature_t = Temperature;

export template <>
struct std::formatter<Temperature, char> : std::formatter<int, char> {
  auto format(Temperature t, std::format_context& ctx) const {
    return std::formatter<int, char>::format(t.value(), ctx);
  }
};

/// Planetary and racial atmospheric gas composition (`[0, 100]%` percentages).
export struct ConditionValues {
  Percentage methane{0};
  Percentage oxygen{0};
  Percentage co2{0};
  Percentage hydrogen{0};
  Percentage nitrogen{0};
  Percentage sulfur{0};
  Percentage helium{0};
  Percentage other{0};

  [[nodiscard]] constexpr Percentage&
  operator[](AtmosphereConditions cond) noexcept {
    switch (cond) {
      case AtmosphereConditions::METHANE:
        return methane;
      case AtmosphereConditions::OXYGEN:
        return oxygen;
      case AtmosphereConditions::CO2:
        return co2;
      case AtmosphereConditions::HYDROGEN:
        return hydrogen;
      case AtmosphereConditions::NITROGEN:
        return nitrogen;
      case AtmosphereConditions::SULFUR:
        return sulfur;
      case AtmosphereConditions::HELIUM:
        return helium;
      case AtmosphereConditions::OTHER:
        return other;
    }
    std::unreachable();
  }

  [[nodiscard]] constexpr const Percentage&
  operator[](AtmosphereConditions cond) const noexcept {
    switch (cond) {
      case AtmosphereConditions::METHANE:
        return methane;
      case AtmosphereConditions::OXYGEN:
        return oxygen;
      case AtmosphereConditions::CO2:
        return co2;
      case AtmosphereConditions::HYDROGEN:
        return hydrogen;
      case AtmosphereConditions::NITROGEN:
        return nitrogen;
      case AtmosphereConditions::SULFUR:
        return sulfur;
      case AtmosphereConditions::HELIUM:
        return helium;
      case AtmosphereConditions::OTHER:
        return other;
    }
    std::unreachable();
  }

  template <typename U>
    requires(!std::same_as<U, AtmosphereConditions>)
  constexpr Percentage& operator[](U) =
      delete ("ConditionValues requires AtmosphereConditions index");

  template <typename U>
    requires(!std::same_as<U, AtmosphereConditions>)
  constexpr const Percentage& operator[](U) const =
      delete ("ConditionValues requires AtmosphereConditions index");

  constexpr bool operator==(const ConditionValues&) const noexcept = default;
};

export constexpr std::string_view
to_string(AtmosphereConditions cond) noexcept {
  switch (cond) {
    case AtmosphereConditions::METHANE:
      return "methane";
    case AtmosphereConditions::OXYGEN:
      return "oxygen";
    case AtmosphereConditions::CO2:
      return "co2";
    case AtmosphereConditions::HYDROGEN:
      return "hydrogen";
    case AtmosphereConditions::NITROGEN:
      return "nitrogen";
    case AtmosphereConditions::SULFUR:
      return "sulfur";
    case AtmosphereConditions::HELIUM:
      return "helium";
    case AtmosphereConditions::OTHER:
      return "other";
  }
  std::unreachable();
}

export constexpr std::optional<AtmosphereConditions>
parse_condition(std::string_view name) noexcept {
  for (AtmosphereConditions cond : all_atmosphere_conditions) {
    if (to_string(cond) == name) {
      return cond;
    }
  }
  return std::nullopt;
}

export template <>
struct std::formatter<AtmosphereConditions> : std::formatter<std::string_view> {
  auto format(AtmosphereConditions cond, format_context& ctx) const {
    return formatter<std::string_view>::format(to_string(cond), ctx);
  }
};

export struct Vnbrain {
  std::uint32_t total_mad{0}; /* total # of VN's destroyed so far */
  std::optional<player_t> most_mad{std::nullopt}; /* player most mad at */
};

/// \brief Formats a UNIX epoch timestamp in standard 24-character
/// "Day Mon DD HH:MM:SS YYYY" format using C++26 std::chrono formatting
/// (without a trailing newline, thread-safe, no static C buffers).
export [[nodiscard]] inline std::string format_timestamp(std::time_t t) {
  const auto tp = std::chrono::floor<std::chrono::seconds>(
      std::chrono::system_clock::from_time_t(t));
  return std::format("{:%a %b %e %H:%M:%S %Y}", tp);
}

export struct ServerState {
  segments_t segments{1};            // Number of movement segments
  std::time_t next_update_time{0};   // Next update timestamp
  std::time_t next_segment_time{0};  // Next segment timestamp
  int update_time_minutes{10};       // Interval between updates in minutes
  segments_t nsegments_done{0};      // Segments completed this update
  turn_t nupdates_done{0};           // Total updates completed
  std::time_t server_start_time{0};  // Timestamp when server started
  std::time_t last_update_time{0};   // Timestamp of most recent update
  std::time_t last_segment_time{0};  // Timestamp of most recent segment
  std::string welcome_message;  // Welcome message shown to connecting players

  void record_server_start(std::time_t clk) noexcept {
    server_start_time = clk;
  }

  void record_update_completed(std::time_t clk,
                               bool increment_updates) noexcept {
    if (increment_updates) {
      ++nupdates_done;
    }
    last_update_time = clk;
    record_segment_completed(clk);
  }

  void record_segment_completed(std::time_t clk) noexcept {
    last_segment_time = clk;
  }

  [[nodiscard]] constexpr bool has_remaining_segments() const noexcept {
    return segments > 1 && nsegments_done < segments;
  }

  [[nodiscard]] constexpr segments_t next_segment_number() const noexcept {
    return has_remaining_segments() ? nsegments_done + 1 : 1;
  }

  [[nodiscard]] std::string start_line() const {
    if (server_start_time == 0) return {};
    return std::format("Server started  : {}\n",
                       format_timestamp(server_start_time));
  }

  [[nodiscard]] std::string update_line() const {
    if (last_update_time == 0) return {};
    return std::format("Last Update {:3d} : {}\n", nupdates_done,
                       format_timestamp(last_update_time));
  }

  [[nodiscard]] std::string segment_line() const {
    if (last_segment_time == 0) return {};
    return std::format("Last Segment {:2d} : {}\n", nsegments_done,
                       format_timestamp(last_segment_time));
  }
};

export struct Victory {
  std::weak_ordering operator<=>(const Victory& that) const {
    // Ensure that folks who shouldn't count are always ranked last.
    if (no_count && !that.no_count) return std::weak_ordering::greater;
    if (that.no_count && !no_count) return std::weak_ordering::less;

    if (that.rawscore > rawscore) return std::weak_ordering::greater;
    if (that.rawscore < rawscore) return std::weak_ordering::less;

    // Must be equal
    return std::weak_ordering::equivalent;
  }
  player_t racenum{0};
  std::string name;
  bool no_count = false;
  double tech{0.0};
  int thing{0};
  iq_t iq{0};
  victory_score_t rawscore{0};
};

export struct Coordinates {
  int x{0};
  int y{0};

  constexpr Coordinates() = default;
  constexpr Coordinates(int x_val, int y_val) noexcept : x(x_val), y(y_val) {}

  constexpr Coordinates operator+(const Coordinates& other) const noexcept {
    return {x + other.x, y + other.y};
  }
  constexpr Coordinates operator-(const Coordinates& other) const noexcept {
    return {x - other.x, y - other.y};
  }
  constexpr Coordinates& operator+=(const Coordinates& other) noexcept {
    x += other.x;
    y += other.y;
    return *this;
  }
  constexpr Coordinates& operator-=(const Coordinates& other) noexcept {
    x -= other.x;
    y -= other.y;
    return *this;
  }

  constexpr auto operator<=>(const Coordinates&) const = default;
  constexpr bool operator==(const Coordinates&) const = default;

  /// \brief Returns true if this coordinate lies within the inclusive bounding
  /// box [low, high].
  [[nodiscard]] constexpr bool within_bounds(Coordinates low,
                                             Coordinates high) const noexcept {
    return x >= low.x && x <= high.x && y >= low.y && y <= high.y;
  }

  /**
   * \brief Parse a string in the format "x,y" into a Coordinates object.
   * \param str Input string view
   * \return Coordinates if successfully parsed, empty optional otherwise.
   */
  static std::optional<Coordinates> parse(std::string_view str) {
    auto comma_pos = str.find(',');
    if (comma_pos == std::string_view::npos) {
      return std::nullopt;
    }

    auto x_str = str.substr(0, comma_pos);
    auto y_str = str.substr(comma_pos + 1);

    // TODO(C++29): Adopt standard <ascii> character utilities (P3688) once
    // available in libc++.
    while (!x_str.empty() &&
           std::isspace(static_cast<unsigned char>(x_str.front()))) {
      x_str.remove_prefix(1);
    }
    while (!x_str.empty() &&
           std::isspace(static_cast<unsigned char>(x_str.back()))) {
      x_str.remove_suffix(1);
    }
    while (!y_str.empty() &&
           std::isspace(static_cast<unsigned char>(y_str.front()))) {
      y_str.remove_prefix(1);
    }
    while (!y_str.empty() &&
           std::isspace(static_cast<unsigned char>(y_str.back()))) {
      y_str.remove_suffix(1);
    }

    auto x_val = parse_int<int>(x_str);
    auto y_val = parse_int<int>(y_str);
    if (!x_val || !y_val) {
      return std::nullopt;
    }

    return Coordinates{*x_val, *y_val};
  }
};

export template <typename CharT>
struct std::formatter<Coordinates, CharT> {
  constexpr auto parse(std::basic_format_parse_context<CharT>& ctx) {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const Coordinates& c, FormatContext& ctx) const {
    auto out = ctx.out();
    out = std::format_to(out, "{}", c.x);
    *out++ = static_cast<CharT>(',');
    return std::format_to(out, "{}", c.y);
  }
};

/// \brief Continuous 2D position within a star system relative to the host star
/// (+/- SYSTEMSIZE = 2,000).
export struct SystemCoordinates {
  double x{0.0};
  double y{0.0};

  constexpr SystemCoordinates() = default;
  constexpr SystemCoordinates(double x_val, double y_val) noexcept
      : x(x_val), y(y_val) {}

  constexpr SystemCoordinates
  operator+(SystemCoordinates other) const noexcept {
    return {x + other.x, y + other.y};
  }
  constexpr SystemCoordinates
  operator-(SystemCoordinates other) const noexcept {
    return {x - other.x, y - other.y};
  }
  constexpr SystemCoordinates& operator+=(SystemCoordinates other) noexcept {
    x += other.x;
    y += other.y;
    return *this;
  }
  constexpr SystemCoordinates& operator-=(SystemCoordinates other) noexcept {
    x -= other.x;
    y -= other.y;
    return *this;
  }

  constexpr SystemCoordinates operator-() const noexcept {
    return {-x, -y};
  }

  constexpr SystemCoordinates operator*(double scalar) const noexcept {
    return {x * scalar, y * scalar};
  }
  friend constexpr SystemCoordinates operator*(double scalar,
                                               SystemCoordinates c) noexcept {
    return {c.x * scalar, c.y * scalar};
  }
  constexpr SystemCoordinates operator/(double scalar) const noexcept {
    return {x / scalar, y / scalar};
  }
  constexpr SystemCoordinates& operator*=(double scalar) noexcept {
    x *= scalar;
    y *= scalar;
    return *this;
  }
  constexpr SystemCoordinates& operator/=(double scalar) noexcept {
    x /= scalar;
    y /= scalar;
    return *this;
  }

  [[nodiscard]] double distance_to(SystemCoordinates other) const noexcept {
    return std::hypot(x - other.x, y - other.y);
  }
  [[nodiscard]] double bearing_to(SystemCoordinates other) const noexcept {
    return std::atan2(other.y - y, other.x - x);
  }

  constexpr auto operator<=>(const SystemCoordinates&) const = default;
  constexpr bool operator==(const SystemCoordinates&) const = default;
};

export template <typename CharT>
struct std::formatter<SystemCoordinates, CharT> {
  constexpr auto parse(std::basic_format_parse_context<CharT>& ctx) {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const SystemCoordinates& c, FormatContext& ctx) const {
    auto out = ctx.out();
    out = std::format_to(out, "{}", c.x);
    *out++ = static_cast<CharT>(',');
    return std::format_to(out, "{}", c.y);
  }
};

/// \brief Continuous 2D position in the universe (+/- UNIVSIZE = 150,000).
export struct UniverseCoordinates {
  double x{0.0};
  double y{0.0};

  constexpr UniverseCoordinates() = default;
  constexpr UniverseCoordinates(double x_val, double y_val) noexcept
      : x(x_val), y(y_val) {}

  [[nodiscard]] double distance_to(UniverseCoordinates other) const noexcept {
    return std::hypot(x - other.x, y - other.y);
  }
  [[nodiscard]] double bearing_to(UniverseCoordinates other) const noexcept {
    return std::atan2(other.y - y, other.x - x);
  }

  // Cross-frame operations with SystemCoordinates
  constexpr UniverseCoordinates
  operator+(SystemCoordinates offset) const noexcept {
    return {x + offset.x, y + offset.y};
  }
  friend constexpr UniverseCoordinates
  operator+(SystemCoordinates offset, UniverseCoordinates base) noexcept {
    return base + offset;
  }
  constexpr UniverseCoordinates
  operator-(SystemCoordinates offset) const noexcept {
    return {x - offset.x, y - offset.y};
  }
  constexpr UniverseCoordinates& operator+=(SystemCoordinates offset) noexcept {
    x += offset.x;
    y += offset.y;
    return *this;
  }
  constexpr UniverseCoordinates& operator-=(SystemCoordinates offset) noexcept {
    x -= offset.x;
    y -= offset.y;
    return *this;
  }

  // Difference between two UniverseCoordinates is a displacement vector
  // (SystemCoordinates)
  constexpr SystemCoordinates
  operator-(UniverseCoordinates other) const noexcept {
    return {x - other.x, y - other.y};
  }

  constexpr auto operator<=>(const UniverseCoordinates&) const = default;
  constexpr bool operator==(const UniverseCoordinates&) const = default;
};

export template <typename CharT>
struct std::formatter<UniverseCoordinates, CharT> {
  constexpr auto parse(std::basic_format_parse_context<CharT>& ctx) {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const UniverseCoordinates& c, FormatContext& ctx) const {
    auto out = ctx.out();
    out = std::format_to(out, "{}", c.x);
    *out++ = static_cast<CharT>(',');
    return std::format_to(out, "{}", c.y);
  }
};

namespace detail {
[[nodiscard]] constexpr std::optional<std::pair<int, int>>
parse_axis_range(std::string_view part) noexcept {
  const auto colon = part.find(':');
  if (colon != std::string_view::npos) {
    std::string_view low_sv = part;
    low_sv.remove_suffix(part.size() - colon);
    std::string_view high_sv = part;
    high_sv.remove_prefix(colon + 1);
    auto low = parse_int<int>(low_sv);
    auto high = parse_int<int>(high_sv);
    if (!low || !high) {
      return std::nullopt;
    }
    return std::make_pair(*low, *high);
  }
  auto val = parse_int<int>(part);
  if (!val) {
    return std::nullopt;
  }
  return std::make_pair(*val, *val);
}
}  // namespace detail

/**
 * \brief Convert input string to a shipnum_t
 * \param s User-provided input string
 * \return If the user provided a valid number, return it.
 */
export [[nodiscard]] constexpr std::optional<shipnum_t>
string_to_shipnum(std::string_view s) noexcept {
  while (s.starts_with('#')) {
    s.remove_prefix(1);
  }
  auto val = parse_int<shipnum_t::value_type>(s);
  if (val.has_value() && *val > 0) {
    return shipnum_t{*val};
  }
  return std::nullopt;
}

/// \brief Parses a 2D sector coordinate range string ("x,y" or "xl:xh,yl:yh")
/// into a pair of bounding Coordinates (low, high).
export [[nodiscard]] inline std::optional<std::pair<Coordinates, Coordinates>>
get4args(std::string_view s) {
  if (s.empty()) return std::nullopt;

  const auto comma_pos = s.find(',');
  if (comma_pos == std::string_view::npos) return std::nullopt;

  const auto x_range = detail::parse_axis_range(s.substr(0, comma_pos));
  const auto y_range = detail::parse_axis_range(s.substr(comma_pos + 1));

  if (!x_range || !y_range) return std::nullopt;

  return std::make_pair(Coordinates{x_range->first, y_range->first},
                        Coordinates{x_range->second, y_range->second});
}

namespace entity_detail {

template <typename T>
constexpr void require_positive(const T& value, std::string_view context) {
  if (value < 1) {
    throw std::invalid_argument(
        std::format("{} must be >= 1 (got {})", context, value));
  }
}

template <typename Id>
constexpr void require_positive(std::optional<Id> value,
                                std::string_view context) {
  if (value.has_value()) {
    require_positive(*value, context);
  }
}

template <typename Id>
  requires requires(const Id& id) { id.value; }
constexpr void require_id_in_range(const Id& id, std::string_view label) {
  if (id < 1) {
    throw std::out_of_range(
        std::format("{} {} out of range (must be >= 1)", label, id.value));
  }
}

template <typename Id>
  requires requires(const Id& id) { id.value; }
constexpr void require_id_in_range(std::optional<Id> id,
                                   std::string_view label) {
  if (id.has_value()) {
    require_id_in_range(*id, label);
  }
}

constexpr void require_non_negative(std::int64_t value,
                                    std::string_view context) {
  if (value < 0) {
    throw std::invalid_argument(
        std::format("{} must be >= 0 (got {})", context, value));
  }
}

constexpr void require_finite(double value, std::string_view context) {
  if (!std::isfinite(value)) {
    throw std::invalid_argument(
        std::format("{} must be finite (got {})", context, value));
  }
}

constexpr void require_finite_non_negative(double value,
                                           std::string_view context) {
  if (!std::isfinite(value) || value < 0.0) {
    throw std::invalid_argument(
        std::format("{} must be finite and >= 0 (got {})", context, value));
  }
}

template <typename Coord>
constexpr void require_finite_coords(Coord coords, std::string_view context) {
  if (!std::isfinite(coords.x) || !std::isfinite(coords.y)) {
    throw std::invalid_argument(std::format("{} must be finite", context));
  }
}

constexpr void require_in_range(int value, int min_val, int max_val,
                                std::string_view context) {
  if (value < min_val || value > max_val) {
    throw std::invalid_argument(std::format("{} must be in [{}, {}] (got {})",
                                            context, min_val, max_val, value));
  }
}

constexpr void require_in_range(double value, double min_val, double max_val,
                                std::string_view context) {
  require_finite(value, context);
  if (value < min_val || value > max_val) {
    throw std::invalid_argument(std::format("{} must be in [{}, {}] (got {})",
                                            context, min_val, max_val, value));
  }
}

}  // namespace entity_detail

/// Pure aggregate storage record for a planetary destination (`star`,
/// `planet`). Defaults to `(0, 0)` so omitted JSON fields fail `PlanetTarget`
/// validation instead of silently selecting `(1, 1)`.
export struct planet_target_struct {
  starnum_t star{0};
  planetnum_t planet{0};

  [[nodiscard]] constexpr auto
  operator<=>(const planet_target_struct&) const noexcept = default;
};

/// Validated planetary identifier (`star >= 1`, `planet >= 1`).
export class PlanetTarget {
public:
  PlanetTarget() = delete (
      "PlanetId requires explicit (star, planet) >= (1, 1); use "
      "std::optional<PlanetId> when absent");

  constexpr PlanetTarget(starnum_t star, planetnum_t planet)
      : data_{.star = star, .planet = planet} {
    if (star < 1 || planet < 1) {
      throw std::invalid_argument(
          std::format("PlanetTarget ({}, {}) must be >= (1, 1)", star, planet));
    }
  }

  explicit constexpr PlanetTarget(planet_target_struct in)
      : PlanetTarget(in.star, in.planet) {}

  /// Returns a validated identifier when `star >= 1` and `planet >= 1`, or
  /// `std::nullopt` otherwise.
  [[nodiscard]] static constexpr std::optional<PlanetTarget>
  try_from(starnum_t star, planetnum_t planet) noexcept {
    if (star < 1 || planet < 1) {
      return std::nullopt;
    }
    return PlanetTarget(unchecked_tag{}, star, planet);
  }

  [[nodiscard]] constexpr starnum_t star() const noexcept {
    return data_.star;
  }

  [[nodiscard]] constexpr planetnum_t planet() const noexcept {
    return data_.planet;
  }

  [[nodiscard]] constexpr planet_target_struct to_struct() const noexcept {
    return data_;
  }

  [[nodiscard]] constexpr auto
  operator<=>(const PlanetTarget&) const noexcept = default;

private:
  struct unchecked_tag {};

  constexpr PlanetTarget(unchecked_tag, starnum_t star,
                         planetnum_t planet) noexcept
      : data_{.star = star, .planet = planet} {}

  planet_target_struct data_{};
};

/// Canonical validated `(star, planet)` identifier (`>= (1, 1)`).
export using PlanetId = PlanetTarget;

/// \brief Canonical governor ID of a race's leader.
export constexpr governor_t leader_governor_id{1};

/// \brief Identifies a `(player, governor)` recipient within an empire.
export struct Recipient {
  player_t player{0};
  governor_t governor{0};

  [[nodiscard]] constexpr auto
  operator<=>(const Recipient&) const noexcept = default;
};

/// \brief Session actor identity and active deity privilege for authorization
/// and visibility checks (distinct from `Race::is_deity_race()`).
export struct Actor {
  player_t player{0};
  governor_t governor{0};
  bool god{false};

  /// Returns true if the actor holds deity session privileges or the mortal
  /// visibility condition holds.
  [[nodiscard]] constexpr bool can_see(bool mortal_visible) const noexcept {
    return god || mortal_visible;
  }

  /// Returns true if the actor is operating as the race leader.
  [[nodiscard]] constexpr bool is_leader() const noexcept {
    return governor == leader_governor_id;
  }

  /// Returns the actor's `(player, governor)` identity without privilege.
  [[nodiscard]] constexpr Recipient recipient() const noexcept {
    return Recipient{.player = player, .governor = governor};
  }

  [[nodiscard]] constexpr auto
  operator<=>(const Actor&) const noexcept = default;
};

/// \brief Overload set helper for building inline `std::visit` visitors.
export template <typename... Ts>
struct overloaded : Ts... {
  using Ts::operator()...;
};

namespace entity_detail {

template <std::size_t I, typename Visitor, typename Variant>
constexpr decltype(auto) dispatch_nothrow(Visitor&& vis,
                                          Variant&& var) noexcept {
  if (auto* value = std::get_if<I>(std::addressof(var))) {
    return std::forward<Visitor>(vis)(std::forward_like<Variant>(*value));
  }
  constexpr std::size_t size =
      std::variant_size_v<std::remove_cvref_t<Variant>>;
  if constexpr (I + 1 < size) {
    return dispatch_nothrow<I + 1>(std::forward<Visitor>(vis),
                                   std::forward<Variant>(var));
  } else {
    std::terminate();
  }
}

}  // namespace entity_detail

/// \brief Exhaustively visits a non-valueless `std::variant` without
/// `std::visit`'s `std::bad_variant_access` path, terminating if valueless or
/// if a visitor arm throws.
export template <typename Visitor, typename Variant>
  requires(std::variant_size_v<std::remove_cvref_t<Variant>> > 0)
constexpr decltype(auto) visit_nothrow(Visitor&& vis, Variant&& var) noexcept {
  return entity_detail::dispatch_nothrow<0>(std::forward<Visitor>(vis),
                                            std::forward<Variant>(var));
}

/// \brief Interstellar reference frame outside any star system.
export struct DeepSpace {
  [[nodiscard]] constexpr bool
  operator==(const DeepSpace&) const noexcept = default;
};

/// \brief Reference frame orbiting a star system (not a specific planet).
export struct InStar {
  starnum_t star;  ///< 1-based star system ID (`>= 1`)

  InStar() = delete ("InStar requires an explicit star ID (>= 1)");

  explicit constexpr InStar(starnum_t star_id) : star(star_id) {
    if (star < 1) {
      throw std::invalid_argument(
          std::format("InStar ({}) must be >= 1", star));
    }
  }

  /// \brief Returns a validated `InStar` when `star_id >= 1`, or `std::nullopt`
  /// otherwise.
  [[nodiscard]] static constexpr std::optional<InStar>
  try_from(starnum_t star_id) noexcept {
    if (star_id < 1) {
      return std::nullopt;
    }
    return InStar(unchecked_tag{}, star_id);
  }

  [[nodiscard]] constexpr bool
  operator==(const InStar&) const noexcept = default;

private:
  struct unchecked_tag {};

  constexpr InStar(unchecked_tag, starnum_t star_id) noexcept : star(star_id) {}
};

/// \brief Reference frame orbiting a specific planet.
export struct OrbitingPlanet {
  PlanetId planet;

  [[nodiscard]] constexpr bool
  operator==(const OrbitingPlanet&) const noexcept = default;
};

/// \brief Physical orbital reference frame of an unberthed ship (or the
/// effective enclosing frame of a berthed ship's root carrier).
export using OrbitalFrame = std::variant<DeepSpace, InStar, OrbitingPlanet>;

/// \brief Returns the enclosing star system ID (`InStar` or `OrbitingPlanet`),
/// or `std::nullopt` in deep space (`DeepSpace`).
export [[nodiscard]] constexpr std::optional<starnum_t>
enclosing_star(const OrbitalFrame& frame) noexcept {
  return visit_nothrow(
      overloaded{
          [](const DeepSpace&) -> std::optional<starnum_t> {
            return std::nullopt;
          },
          [](const InStar& s) -> std::optional<starnum_t> { return s.star; },
          [](const OrbitingPlanet& p) -> std::optional<starnum_t> {
            return p.planet.star();
          },
      },
      frame);
}

/// \brief Returns the orbited planet ID (`OrbitingPlanet`), or `std::nullopt`
/// in deep space or star orbit.
export [[nodiscard]] constexpr std::optional<PlanetId>
enclosing_planet(const OrbitalFrame& frame) noexcept {
  if (const auto* orbiting = std::get_if<OrbitingPlanet>(&frame)) {
    return orbiting->planet;
  }
  return std::nullopt;
}

/// \brief Projects an `OrbitalFrame` to its corresponding celestial
/// `ScopeLevel` (`LEVEL_UNIV`, `LEVEL_STAR`, or `LEVEL_PLAN`).
export [[nodiscard]] constexpr ScopeLevel
frame_scope(const OrbitalFrame& frame) noexcept {
  return visit_nothrow(
      overloaded{
          [](const DeepSpace&) { return ScopeLevel::LEVEL_UNIV; },
          [](const InStar&) { return ScopeLevel::LEVEL_STAR; },
          [](const OrbitingPlanet&) { return ScopeLevel::LEVEL_PLAN; },
      },
      frame);
}

namespace std {
template <>
struct hash<PlanetTarget> {
  [[nodiscard]] std::size_t operator()(PlanetTarget p) const noexcept {
    static_assert(sizeof(starnum_t::value_type) <= 4 &&
                  sizeof(planetnum_t::value_type) <= 4);
    const auto packed =
        (static_cast<std::uint64_t>(p.star().value) << 32U) | p.planet().value;
    return std::hash<std::uint64_t>{}(packed);
  }
};
}  // namespace std
