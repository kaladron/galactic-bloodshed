// SPDX-License-Identifier: Apache-2.0

/// \file test.cppm
/// \brief Test utilities for command tests (standalone module - not part of
/// gblib)
///
/// Provides TestContext helper to reduce boilerplate in test files.
/// This is a standalone module to avoid linking test utilities into production
/// binaries.

export module test;

import commands;
import dallib; // For Database, initialize_schema
export import gb.entities;
export import gb.services;
export import gb.mechanics;
export import gb.turn;
import gb.creator;
import std;

export namespace test {

template <typename T>
struct is_std_optional : std::false_type {};

template <typename V>
struct is_std_optional<std::optional<V>> : std::true_type {};

template <typename T>
struct is_std_variant : std::false_type {};

template <typename... Ts>
struct is_std_variant<std::variant<Ts...>> : std::true_type {};

[[nodiscard]] inline std::string format_or_fallback(const PlanetId& pid) {
  return std::format("({},{})", pid.star(), pid.planet());
}

[[nodiscard]] inline std::string format_or_fallback(const Recipient& r) {
  return std::format("[{},{}]", r.player, r.governor);
}

[[nodiscard]] inline std::string format_or_fallback(const OrbitalFrame& frame) {
  return std::visit(
      overloaded{
          [](const DeepSpace&) -> std::string { return "DeepSpace"; },
          [](const InStar& s) { return std::format("InStar({})", s.star); },
          [](const OrbitingPlanet& p) {
            return std::format("OrbitingPlanet{}",
                               format_or_fallback(p.planet));
          },
      },
      frame);
}

[[nodiscard]] inline std::string
format_or_fallback(const ShipDestination& dest) {
  return std::visit(
      overloaded{
          [](const NoDestination&) -> std::string { return "NoDestination"; },
          [](const StarDestination& s) {
            return std::format("StarDestination({})", s.star);
          },
          [](const PlanetDestination& p) {
            return std::format("PlanetDestination{}",
                               format_or_fallback(p.planet));
          },
          [](const ShipTarget& s) {
            return std::format("ShipTarget(#{})", s.ship);
          },
      },
      dest);
}

[[nodiscard]] inline std::string format_or_fallback(const NavigateCourse& c) {
  return std::format("NavigateCourse({}, {})", c.bearing, c.turns);
}

[[nodiscard]] inline std::string format_or_fallback(const FlightOrder& order) {
  if (const auto* course = std::get_if<NavigateCourse>(&order)) {
    return format_or_fallback(*course);
  }
  return format_or_fallback(flight_destination(order));
}

[[nodiscard]] inline std::string format_or_fallback(const ShipLocation& loc) {
  return std::visit(
      overloaded{
          [](const Spaceborne& s) {
            if (std::holds_alternative<NoDestination>(s.order)) {
              return std::format("Spaceborne({})", format_or_fallback(s.frame));
            }
            return std::format("Spaceborne({}, {})",
                               format_or_fallback(s.frame),
                               format_or_fallback(s.order));
          },
          [](const Moored& m) {
            return std::format("Moored({}, #{})", format_or_fallback(m.frame),
                               m.partner);
          },
          [](const Landed& l) {
            return std::format("Landed({}, ({}))", format_or_fallback(l.planet),
                               l.sector);
          },
          [](const Berthed& b) {
            return std::format("Berthed(#{})", b.carrier);
          },
      },
      loc);
}

template <typename T>
std::string format_or_fallback(const T& val) {
  using Decayed = std::remove_cvref_t<T>;
  if constexpr (std::same_as<Decayed, std::nullopt_t>) {
    return "nullopt";
  } else if constexpr (std::same_as<Decayed, std::monostate>) {
    return "monostate";
  } else if constexpr (is_std_optional<Decayed>::value) {
    return val ? format_or_fallback(*val) : "nullopt";
  } else if constexpr (is_std_variant<Decayed>::value) {
    if (val.valueless_by_exception()) {
      return "<valueless_by_exception>";
    }
    return std::visit(
        [&](const auto& alt) {
          return std::format("variant[{}]({})", val.index(),
                             format_or_fallback(alt));
        },
        val);
  } else if constexpr (std::formattable<T, char>) {
    return std::format("{}", val);
  } else if constexpr (std::is_enum_v<Decayed>) {
    return std::format("{}", std::to_underlying(val));
  } else {
    return "<unprintable object>";
  }
}

template <typename T>
concept cmp_integer = std::integral<std::remove_cvref_t<T>> &&
                      !std::same_as<std::remove_cvref_t<T>, bool> &&
                      !std::same_as<std::remove_cvref_t<T>, char>;

template <typename T, typename U>
void expect_eq(const T& actual, const U& expected, std::string_view msg = "",
               std::source_location loc = std::source_location::current()) {
  const bool equal = [&] {
    if constexpr (cmp_integer<T> && cmp_integer<U>) {
      return std::cmp_equal(actual, expected);
    } else {
      return actual == expected;
    }
  }();
  if (!equal) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected: {}\n"
                   "    Actual:   {}\n"
                   "    Message:  {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(expected), format_or_fallback(actual),
                   msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected: {}\n"
                   "    Actual:   {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(expected), format_or_fallback(actual));
    }
    // TODO: Print std::stacktrace::current() once compiler/runtime libc++
    // support is fully standardized across build targets.
    std::abort();
  }
}

template <typename T, typename U>
void expect_ne(const T& actual, const U& expected, std::string_view msg = "",
               std::source_location loc = std::source_location::current()) {
  if (actual == expected) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected value not equal to: {}\n"
                   "    Actual:                      {}\n"
                   "    Message:                     {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(expected), format_or_fallback(actual),
                   msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected value not equal to: {}\n"
                   "    Actual:                      {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(expected), format_or_fallback(actual));
    }
    std::abort();
  }
}

/// Asserts that an optional is engaged and returns its value by reference (or
/// by value for rvalues).
template <typename T>
[[nodiscard]] const T&
require_value(const std::optional<T>& opt [[clang::lifetimebound]],
              std::string_view msg = "",
              std::source_location loc = std::source_location::current()) {
  if (!opt.has_value()) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected std::optional to have a value\n"
                   "    Message:  {}",
                   loc.file_name(), loc.line(), loc.function_name(), msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected std::optional to have a value",
                   loc.file_name(), loc.line(), loc.function_name());
    }
    std::abort();
  }
  return *opt;
}

template <typename T>
[[nodiscard]] T&
require_value(std::optional<T>& opt [[clang::lifetimebound]],
              std::string_view msg = "",
              std::source_location loc = std::source_location::current()) {
  if (!opt.has_value()) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected std::optional to have a value\n"
                   "    Message:  {}",
                   loc.file_name(), loc.line(), loc.function_name(), msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected std::optional to have a value",
                   loc.file_name(), loc.line(), loc.function_name());
    }
    std::abort();
  }
  return *opt;
}

template <typename T>
[[nodiscard]] T
require_value(std::optional<T>&& opt, std::string_view msg = "",
              std::source_location loc = std::source_location::current()) {
  if (!opt.has_value()) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected std::optional to have a value\n"
                   "    Message:  {}",
                   loc.file_name(), loc.line(), loc.function_name(), msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected std::optional to have a value",
                   loc.file_name(), loc.line(), loc.function_name());
    }
    std::abort();
  }
  return std::move(*opt);
}

template <typename T, typename U>
void expect_ge(const T& actual, const U& min_expected,
               std::string_view msg = "",
               std::source_location loc = std::source_location::current()) {
  if (actual < min_expected) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected >=: {}\n"
                   "    Actual:      {}\n"
                   "    Message:     {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(min_expected), format_or_fallback(actual),
                   msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected >=: {}\n"
                   "    Actual:      {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(min_expected),
                   format_or_fallback(actual));
    }
    std::abort();
  }
}

template <typename T, typename U>
void expect_le(const T& actual, const U& max_expected,
               std::string_view msg = "",
               std::source_location loc = std::source_location::current()) {
  if (actual > max_expected) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected <=: {}\n"
                   "    Actual:      {}\n"
                   "    Message:     {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(max_expected), format_or_fallback(actual),
                   msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected <=: {}\n"
                   "    Actual:      {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(max_expected),
                   format_or_fallback(actual));
    }
    std::abort();
  }
}

template <typename T, typename U>
void expect_gt(const T& actual, const U& min_expected,
               std::string_view msg = "",
               std::source_location loc = std::source_location::current()) {
  const bool failed = [&] {
    if constexpr (cmp_integer<T> && cmp_integer<U>) {
      return std::cmp_less_equal(actual, min_expected);
    } else {
      return actual <= min_expected;
    }
  }();
  if (failed) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected >: {}\n"
                   "    Actual:     {}\n"
                   "    Message:    {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(min_expected), format_or_fallback(actual),
                   msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected >: {}\n"
                   "    Actual:     {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(min_expected),
                   format_or_fallback(actual));
    }
    std::abort();
  }
}

template <typename T, typename U>
void expect_lt(const T& actual, const U& max_expected,
               std::string_view msg = "",
               std::source_location loc = std::source_location::current()) {
  if (actual >= max_expected) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected <: {}\n"
                   "    Actual:     {}\n"
                   "    Message:    {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(max_expected), format_or_fallback(actual),
                   msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected <: {}\n"
                   "    Actual:     {}",
                   loc.file_name(), loc.line(), loc.function_name(),
                   format_or_fallback(max_expected),
                   format_or_fallback(actual));
    }
    std::abort();
  }
}

inline void
expect_true(bool condition, std::string_view msg = "",
            std::source_location loc = std::source_location::current()) {
  if (!condition) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected: true\n"
                   "    Actual:   false\n"
                   "    Message:  {}",
                   loc.file_name(), loc.line(), loc.function_name(), msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected: true\n"
                   "    Actual:   false",
                   loc.file_name(), loc.line(), loc.function_name());
    }
    std::abort();
  }
}

inline void
expect_false(bool condition, std::string_view msg = "",
             std::source_location loc = std::source_location::current()) {
  if (condition) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected: false\n"
                   "    Actual:   true\n"
                   "    Message:  {}",
                   loc.file_name(), loc.line(), loc.function_name(), msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [ASSERTION FAILED] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected: false\n"
                   "    Actual:   true",
                   loc.file_name(), loc.line(), loc.function_name());
    }
    std::abort();
  }
}

inline void
expect_contains(std::string_view haystack, std::string_view needle,
                std::string_view msg = "",
                std::source_location loc = std::source_location::current()) {
  if (!haystack.contains(needle)) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [STRING MISMATCH] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected to contain: \"{}\"\n"
                   "    Actual output was:\n---\n{}\n---\n"
                   "    Message: {}",
                   loc.file_name(), loc.line(), loc.function_name(), needle,
                   haystack, msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [STRING MISMATCH] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected to contain: \"{}\"\n"
                   "    Actual output was:\n---\n{}\n---",
                   loc.file_name(), loc.line(), loc.function_name(), needle,
                   haystack);
    }
    std::abort();
  }
}

inline void expect_not_contains(
    std::string_view haystack, std::string_view needle,
    std::string_view msg = "",
    std::source_location loc = std::source_location::current()) {
  if (haystack.contains(needle)) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [STRING MISMATCH] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected NOT to contain: \"{}\"\n"
                   "    Actual output was:\n---\n{}\n---\n"
                   "    Message: {}",
                   loc.file_name(), loc.line(), loc.function_name(), needle,
                   haystack, msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [STRING MISMATCH] {}:{}\n"
                   "    Function: {}\n"
                   "    Expected NOT to contain: \"{}\"\n"
                   "    Actual output was:\n---\n{}\n---",
                   loc.file_name(), loc.line(), loc.function_name(), needle,
                   haystack);
    }
    std::abort();
  }
}

/// Counts non-overlapping occurrences of `needle` inside `haystack` using
/// C++23 `std::views::split`.
[[nodiscard]] constexpr std::size_t
count_occurrences(std::string_view haystack, std::string_view needle) noexcept {
  if (haystack.empty() || needle.empty()) {
    return 0;
  }
  return static_cast<std::size_t>(
      std::ranges::distance(haystack | std::views::split(needle)) - 1);
}

inline void
expect_count(std::string_view haystack, std::string_view needle,
             std::size_t expected_count, std::string_view msg = "",
             std::source_location loc = std::source_location::current()) {
  const std::size_t actual_count = count_occurrences(haystack, needle);
  if (actual_count != expected_count) {
    if (!msg.empty()) {
      std::println(std::cerr,
                   "\n❌ [SUBSTRING COUNT MISMATCH] {}:{}\n"
                   "    Function: {}\n"
                   "    Needle:   \"{}\"\n"
                   "    Expected: {}\n"
                   "    Actual:   {}\n"
                   "    Actual output was:\n---\n{}\n---\n"
                   "    Message:  {}",
                   loc.file_name(), loc.line(), loc.function_name(), needle,
                   expected_count, actual_count, haystack, msg);
    } else {
      std::println(std::cerr,
                   "\n❌ [SUBSTRING COUNT MISMATCH] {}:{}\n"
                   "    Function: {}\n"
                   "    Needle:   \"{}\"\n"
                   "    Expected: {}\n"
                   "    Actual:   {}\n"
                   "    Actual output was:\n---\n{}\n---",
                   loc.file_name(), loc.line(), loc.function_name(), needle,
                   expected_count, actual_count, haystack);
    }
    std::abort();
  }
}

template <typename ExceptionType, typename Func>
void expect_throws(Func&& fn, std::string_view msg = "",
                   std::source_location loc = std::source_location::current()) {
  try {
    fn();
    std::println(std::cerr,
                 "\n❌ [EXPECTED EXCEPTION NOT THROWN] {}:{}\n"
                 "    Function: {}\n"
                 "    Message:  {}",
                 loc.file_name(), loc.line(), loc.function_name(),
                 msg.empty() ? "(none)" : msg);
    std::abort();
  } catch (const ExceptionType&) {
    // Expected exception caught
  } catch (const std::exception& ex) {
    std::println(std::cerr,
                 "\n❌ [WRONG EXCEPTION TYPE] {}:{}\n"
                 "    Function: {}\n"
                 "    Caught std::exception: {}\n"
                 "    Message:  {}",
                 loc.file_name(), loc.line(), loc.function_name(), ex.what(),
                 msg.empty() ? "(none)" : msg);
    std::abort();
  } catch (...) {
    std::println(std::cerr,
                 "\n❌ [WRONG EXCEPTION TYPE] {}:{}\n"
                 "    Function: {}\n"
                 "    Caught non-std exception\n"
                 "    Message:  {}",
                 loc.file_name(), loc.line(), loc.function_name(),
                 msg.empty() ? "(none)" : msg);
    std::abort();
  }
}

template <typename Func>
void expect_no_throw(
    Func&& fn, std::string_view msg = "",
    std::source_location loc = std::source_location::current()) {
  try {
    fn();
  } catch (const std::exception& ex) {
    std::println(std::cerr,
                 "\n❌ [UNEXPECTED EXCEPTION] {}:{}\n"
                 "    Function: {}\n"
                 "    Caught:   {}\n"
                 "    Message:  {}",
                 loc.file_name(), loc.line(), loc.function_name(), ex.what(),
                 msg.empty() ? "(none)" : msg);
    std::abort();
  } catch (...) {
    std::println(std::cerr,
                 "\n❌ [UNEXPECTED NON-STD EXCEPTION] {}:{}\n"
                 "    Function: {}\n"
                 "    Message:  {}",
                 loc.file_name(), loc.line(), loc.function_name(),
                 msg.empty() ? "(none)" : msg);
    std::abort();
  }
}

/// Controls how strictly `verify_universe_invariants` /
/// `find_universe_invariant_violations` checks post-turn synchronized
/// aggregates versus universal mid-turn entity invariants.
enum class InvariantMode : std::uint8_t {
  Standard,      ///< Universal invariants valid after every command/setup.
  FullPostTurn,  ///< Also checks per-colony demographic/readiness sums and
                 ///< Star inhabited bits against SectorMap and live ships.
};

/// Collects all cross-entity universe integrity violations without aborting.
[[nodiscard]] std::vector<std::string> find_universe_invariant_violations(
    EntityManager& em, InvariantMode mode = InvariantMode::Standard);

/// Verifies cross-entity universe integrity invariants using range-based
/// entity collections (RaceList, StarList, PlanetList, SectorMap, ShipList,
/// CommodList). Aborts if any domain invariant is violated.
void verify_universe_invariants(
    EntityManager& em, InvariantMode mode,
    std::source_location loc = std::source_location::current());

/// Verifies standard cross-entity universe integrity invariants.
void verify_universe_invariants(
    EntityManager& em,
    std::source_location loc = std::source_location::current());

}  // namespace test

// Get singleton test registry
// Uses NullSessionRegistry from gblib - a no-op registry for tests
export SessionRegistry& get_test_session_registry();

/// Recorded notification structure for test assertion
export struct SentNotification {
  player_t player{0};
  governor_t governor{1};
  std::string message;
  bool is_broadcast{false};
};

/// Recording implementation of SessionRegistry for verifying async
/// notifications, broadcasts, and session queries in unit tests.
export class RecordingSessionRegistry : public NullSessionRegistry {
public:
  std::vector<SessionInfo> sessions;
  std::vector<SentNotification> notifications;
  bool update_in_progress_flag{false};

  [[nodiscard]] std::vector<SessionInfo>
  get_connected_sessions() const override;

  [[nodiscard]] bool is_connected(player_t player,
                                  governor_t gov) const override;

  [[nodiscard]] bool is_player_connected(player_t player,
                                         governor_t gov) const override;

  void notify_race(player_t race, const std::string& message) override;

  bool notify_player(player_t race, governor_t gov,
                     const std::string& message) override;

  void disconnect_governor(player_t race, governor_t gov,
                           const std::string& message) override;

  void disconnect_race(player_t race, const std::string& message) override;

  [[nodiscard]] bool update_in_progress() const override;

  void set_update_in_progress(bool val) override;

  /// Check if a notification containing needle was sent to a specific player.
  [[nodiscard]] bool has_received(player_t player,
                                  std::string_view needle) const;

  /// Check if any broadcast notification containing needle was sent.
  [[nodiscard]] bool has_broadcast(std::string_view needle) const;

  /// Retrieve all messages sent to a specific player.
  [[nodiscard]] std::vector<std::string> messages_for(player_t player) const;

  void clear_notifications();
};

export class TestStarBuilder;
export class TestPlanetBuilder;

/// Named player and ship handles created by `TestContext::with_races()`.
export struct TestRaces {
  player_t deity{1};     ///< Player 1: Disembodied Deity at /
  player_t newcomer{2};  ///< Player 2: Newly enrolled on Antares-Prime
  shipnum_t newcomer_gov_ship{0};  ///< Landed OTYPE_GOV capital of newcomer
  player_t nomad{3};               ///< Player 3: Fleet-only race (0 colonies)
  shipnum_t nomad_cruiser{0};      ///< Nomad cruiser in Sol star orbit
  shipnum_t nomad_shuttle{0};      ///< Nomad shuttle in deep space
  player_t empire{4};              ///< Player 4: Established 2-system empire
  shipnum_t empire_gov_ship{0};    ///< Landed OTYPE_GOV capital on Sol/Earth
  shipnum_t empire_cruiser{0};     ///< Empire cruiser in Sol/Earth planet orbit
};

/// Test context providing database, entity manager, GameObj setup, and
/// dispatch assertion helpers
///
/// Usage pattern:
/// ```cpp
/// TestContext ctx;
/// const TestRaces races = ctx.with_races();
/// auto& registry = get_test_session_registry();
/// GameObj g(ctx.em, registry, races.empire);
/// ctx.setup_game_obj(g, races.empire);
/// ctx.assert_dispatch_success(g, some_cmd, "some arg", 1);
/// ```
export class TestContext {
public:
  Database db;
  EntityManager em;

  /// Initializes an in-memory SQLite database, seeds the universe, and seeds
  /// Player 1 as the disembodied Deity (`godpass` / `govpass`).
  TestContext();

  /// Setup a GameObj for testing.
  /// Rebinds player/governor (appointing `gov` if absent) and syncs god status.
  void setup_game_obj(GameObj& g, player_t player, governor_t gov = 1);

  /// Dispatch a command using an explicit CommandDescriptor.
  /// Automatically clears g.out buffer before executing.
  bool dispatch(GameObj& g, const GB::commands::CommandDescriptor& desc,
                std::string_view command);

  /// Dispatch a command by resolving its name from the command registry.
  /// Automatically clears g.out buffer before executing.
  bool dispatch(GameObj& g, std::string_view command);

  /// Helper to assert successful dispatch and verify expected AP deductions.
  void assert_dispatch_success(GameObj& g,
                               const GB::commands::CommandDescriptor& desc,
                               std::string_view command,
                               ap_t expected_star_ap_deducted = 0,
                               ap_t expected_univ_ap_deducted = 0);

  /// Helper to assert successful dispatch for registered commands.
  void assert_dispatch_success(GameObj& g, std::string_view command,
                               ap_t expected_star_ap_deducted = 0,
                               ap_t expected_univ_ap_deducted = 0);

  /// Helper to assert rejected dispatch and verify 0 AP was deducted.
  void assert_dispatch_rejected(GameObj& g,
                                const GB::commands::CommandDescriptor& desc,
                                std::string_view command);

  /// Helper to assert rejected dispatch for registered commands.
  void assert_dispatch_rejected(GameObj& g, std::string_view command);

  /// RAII guard suspending automatic post-dispatch invariant verification on
  /// this TestContext (e.g. for intentional degraded-table tests).
  class [[nodiscard]] ScopedInvariantSuppression {
  public:
    explicit ScopedInvariantSuppression(TestContext& ctx) noexcept
        : ctx_(ctx), prev_(ctx.auto_verify_invariants_) {
      ctx_.auto_verify_invariants_ = false;
    }
    ~ScopedInvariantSuppression() {
      ctx_.auto_verify_invariants_ = prev_;
    }
    ScopedInvariantSuppression(const ScopedInvariantSuppression&) = delete;
    ScopedInvariantSuppression&
    operator=(const ScopedInvariantSuppression&) = delete;

  private:
    TestContext& ctx_;
    bool prev_;
  };

  /// Suspends automatic post-dispatch invariant verification while alive.
  [[nodiscard]] ScopedInvariantSuppression suppress_auto_invariants() noexcept {
    return ScopedInvariantSuppression(*this);
  }

  /// Helper to verify universe domain invariants across all entities.
  void verify_universe_invariants(
      std::source_location loc = std::source_location::current());

  /// Helper to verify universe domain invariants under a specific mode.
  void verify_universe_invariants(
      test::InvariantMode mode,
      std::source_location loc = std::source_location::current());

  /// Initializes a 3-star galaxy (`Sol`, `Vega`, `Antares`, 2 planets each)
  /// with Player 1 seeded as the disembodied `Deity` (`God = true`, default
  /// scope `/`) and zero mortal colonies or omniscient exploration flags.
  TestContext& with_galaxy();

  /// Populates `with_galaxy()` (if not yet initialized) with three distinct
  /// mortal race archetypes alongside Player 1 (`Deity`):
  /// - `newcomer` (Player 2): freshly enrolled on `/Antares/Antares-Prime`
  ///   (`tech = 0`, 1 sector, landed `OTYPE_GOV`, 5 Star AP, fog-of-war intact)
  /// - `nomad` (Player 3): fleet-only race with 0 colonies, a cruiser in `/Sol`
  ///   orbit, and a shuttle in deep space
  /// - `empire` (Player 4): established 2-system empire across `/Sol/Earth` and
  ///   `/Vega/Vega-Prime` (`tech = 100`, 100 AP, 1000 stockpiles, capital +
  ///   orbital cruiser)
  TestRaces with_races();

  /// Colonizes and seeds population on a planet sector, keeping planet and
  /// sectormap populations aligned for universe invariant verification.
  TestContext& with_populated_planet(starnum_t snum, planetnum_t pnum,
                                     player_t owner, population_t popn = 1000,
                                     Coordinates capital_coords = {0, 0});

  /// Constructs a fluent TestStarBuilder targeting this TestContext.
  TestStarBuilder
  create_star(std::string_view name = "Sol",
              std::optional<starnum_t> explicit_snum = std::nullopt);

  /// Constructs a fluent TestPlanetBuilder targeting this TestContext.
  TestPlanetBuilder
  create_planet(starnum_t snum = 1, PlanetType type = PlanetType::EARTH,
                Coordinates dims = {10, 10},
                std::optional<planetnum_t> explicit_pnum = std::nullopt);

  /// Procedurally generates a universe using UniverseGenerator into the test
  /// database and registers standard test races. Enables fluent chaining.
  TestContext& with_universe(
      const std::optional<GB::creator::UniverseConfig>& config = std::nullopt);

private:
  bool auto_verify_invariants_{true};
};

/// Helper runner to execute standardized 4-way command matrix tests:
/// 1. Insufficient AP rejection (and 0 AP deducted)
/// 2. Scope rejection across invalid scope levels (and 0 AP deducted)
/// 3. Guest role rejection (and 0 AP deducted)
/// 4. Domain error rejection (and 0 AP deducted)
/// 5. Happy path execution (with exact AP deduction verified)
export class TestCommandMatrix {
public:
  TestCommandMatrix(TestContext& ctx,
                    const GB::commands::CommandDescriptor& desc);

  TestCommandMatrix(TestContext& ctx, std::string_view cmd_name);

  TestCommandMatrix& with_valid_command(std::string_view command);
  TestCommandMatrix& with_invalid_command(std::string_view command);
  TestCommandMatrix& with_invalid_scopes(std::vector<Place> scopes);
  TestCommandMatrix& with_expected_star_ap(ap_t ap);
  TestCommandMatrix& with_expected_univ_ap(ap_t ap);

  /// Run Happy Path: executes valid_command in g's configured scope and asserts
  /// exact AP deduction.
  void run_happy_path(GameObj& g) const;

  /// Run Insufficient AP rejection: sets star/univ AP to 0, asserts rejection
  /// + 0 AP deduction, then restores AP.
  void run_insufficient_ap_check(GameObj& g) const;

  /// Run Invalid Scopes rejection: tests each invalid Place scope, asserting
  /// rejection + 0 AP deduction.
  void run_scope_checks(GameObj& g) const;

  /// Run Guest role check: marks race as Guest (non-deity) and verifies
  /// mutating / restricted commands are rejected with 0 DB writes while
  /// permitted read-only commands succeed under ReadOnlyScope with 0 DB writes.
  void run_guest_check(GameObj& g) const;

  /// Run UiMode::JSON check: snapshots and restores the database while
  /// executing valid_command in JSON mode, asserting valid NDJSON envelopes and
  /// at most one "session" stanza. Returns true if valid_command modified the
  /// DB.
  bool run_json_mode_check(GameObj& g) const;

  /// Run Domain Error check: executes invalid_command and asserts rejection + 0
  /// AP deduction.
  void run_domain_error_check(GameObj& g) const;

  /// Run standard command matrix checks in sequence.
  void run_matrix(GameObj& g) const;

private:
  void run_guest_check(GameObj& g, bool expect_rejected) const;
  TestContext& ctx_;
  const GB::commands::CommandDescriptor& desc_;
  std::string valid_command_;
  std::string invalid_command_;
  std::vector<Place> invalid_scopes_;
  ap_t expected_star_ap_{0};
  ap_t expected_univ_ap_{0};
};

/// Fluent builder for constructing consistent test ship entities populated
/// with canonical template defaults from ShipTemplate. Callers must configure
/// ownership via `owned_by()` or `unowned()` before building.
export template <bool HasEntityManager = true>
class TestShipBuilder {
public:
  explicit TestShipBuilder(EntityManager& em,
                           ShipType type = ShipType::STYPE_BATTLE)
    requires HasEntityManager;
  explicit TestShipBuilder(ShipType type = ShipType::STYPE_BATTLE)
    requires(!HasEntityManager);

  TestShipBuilder& numbered(shipnum_t num)
    requires(!HasEntityManager);
  TestShipBuilder& owned_by(player_t owner, governor_t gov = 1);
  TestShipBuilder& unowned();
  TestShipBuilder& named(std::string_view name);
  TestShipBuilder& with_tech(double tech);
  TestShipBuilder& with_alive(bool alive);
  TestShipBuilder& with_active(bool active);
  TestShipBuilder& with_coordinates(UniverseCoordinates coords);
  TestShipBuilder& in_deep_space(UniverseCoordinates coords = {0.0, 0.0});
  TestShipBuilder&
  in_star_orbit(starnum_t snum,
                std::optional<UniverseCoordinates> coords = std::nullopt);
  TestShipBuilder& in_star_orbit(starnum_t snum, SystemCoordinates coords);
  TestShipBuilder& in_star_orbit(starnum_t snum, double x, double y);
  TestShipBuilder&
  in_planet_orbit(starnum_t snum, planetnum_t pnum,
                  std::optional<UniverseCoordinates> coords = std::nullopt);
  TestShipBuilder& in_planet_orbit(starnum_t snum, planetnum_t pnum,
                                   SystemCoordinates coords);
  TestShipBuilder& landed_on(starnum_t snum, planetnum_t pnum,
                             Coordinates coords);
  TestShipBuilder& docked_to(shipnum_t dest_ship);
  TestShipBuilder& with_build_type(ShipType build_type);
  TestShipBuilder& with_build_cost(resource_t cost);
  TestShipBuilder&
  with_guns(guntype_t primtype, gun_count_t count,
            ActiveBattery active_battery = ActiveBattery::PRIMARY);
  TestShipBuilder& with_secondary_guns(guntype_t sectype, gun_count_t count);
  TestShipBuilder& with_retaliate(gun_count_t retaliate);
  TestShipBuilder& with_cew(CewStrength cew_power, CewRange range = 1000);
  TestShipBuilder& with_crew(population_t civilians, population_t military);
  TestShipBuilder& with_max_crew(population_t max_crew);
  TestShipBuilder& with_speed(speed_t speed);
  TestShipBuilder& with_max_speed(speed_t max_speed);
  TestShipBuilder& with_fuel(double fuel);
  TestShipBuilder& with_max_fuel(double max_fuel);
  TestShipBuilder& with_resource(resource_t res);
  TestShipBuilder& with_max_resource(resource_t max_res);
  TestShipBuilder& with_destruct(resource_t destruct);
  TestShipBuilder& with_max_destruct(resource_t max_destruct);
  TestShipBuilder& with_crystals(resource_t crystals);
  TestShipBuilder& with_mount(unsigned char mount = 1);
  TestShipBuilder& with_damage(damage_t damage);
  TestShipBuilder& with_radiation(radiation_t rad);
  TestShipBuilder& with_armor(armor_t armor);
  TestShipBuilder& with_size(ship_size_t size);
  TestShipBuilder& with_hangar(hangar_t hangar);
  TestShipBuilder& with_max_hangar(hangar_t max_hangar);
  TestShipBuilder& with_on(bool on);
  TestShipBuilder& with_special(SpecialData special);
  TestShipBuilder& with_trigger_radius(weapon_range_t radius);
  TestShipBuilder& targeting_planet(starnum_t snum, planetnum_t pnum);
  TestShipBuilder& targeting_ship(shipnum_t target_ship);
  TestShipBuilder& with_impact(Coordinates coords, bool scatter = false);
  TestShipBuilder& with_aim(AimedAtData aim);
  TestShipBuilder& with_pod(unsigned char temp, unsigned char decay = 0);

  shipnum_t build()
    requires HasEntityManager;
  EntityHandle<Ship> build_handle()
    requires HasEntityManager;
  [[nodiscard]] std::unique_ptr<Ship> build_in_memory()
    requires(!HasEntityManager);

private:
  void init(ShipType type);
  void set_spaceborne_frame(OrbitalFrame frame) noexcept;
  [[nodiscard]] std::unique_ptr<Ship> finalize_ship();

  EntityManager* em_{nullptr};
  ship_struct ship_{};
  bool owner_configured_{false};
  bool special_configured_{false};
};

export TestShipBuilder(EntityManager&, ShipType = ShipType::STYPE_BATTLE)
    -> TestShipBuilder<true>;
export TestShipBuilder(ShipType = ShipType::STYPE_BATTLE)
    -> TestShipBuilder<false>;

/// Fluent fixture builder for constructing consistent test star entities.
export class TestStarBuilder {
public:
  explicit TestStarBuilder(
      EntityManager& em, Database& db, std::string_view name = "Sol",
      std::optional<starnum_t> explicit_snum = std::nullopt);
  explicit TestStarBuilder(
      TestContext& ctx, std::string_view name = "Sol",
      std::optional<starnum_t> explicit_snum = std::nullopt);

  TestStarBuilder& named(std::string_view name);
  TestStarBuilder& with_position(UniverseCoordinates coords);
  TestStarBuilder& with_position(double x, double y);
  TestStarBuilder& with_stability(int stability);
  TestStarBuilder& with_nova_stage(int stage);
  TestStarBuilder& with_temperature(int temp);
  TestStarBuilder& with_gravity(double grav);
  TestStarBuilder& with_ap(player_t player, ap_t ap);
  TestStarBuilder& with_governor(player_t player, governor_t gov);
  TestStarBuilder& with_explored(player_t player, bool explored = true);
  TestStarBuilder& with_inhabited(player_t player, bool inhabited = true);
  TestStarBuilder& with_planet_name(planetnum_t pnum, std::string_view name);
  TestStarBuilder&
  with_planet_names(std::initializer_list<std::string_view> names);

  starnum_t build();
  const Star* build_and_peek();

private:
  EntityManager& em_;
  Database& db_;
  Star star_;
};

/// Fluent fixture builder for constructing consistent test planet entities and
/// their associated SectorMap with verified cross-entity invariants.
export class TestPlanetBuilder {
public:
  explicit TestPlanetBuilder(
      EntityManager& em, Database& db, starnum_t snum = 1,
      PlanetType type = PlanetType::EARTH, Coordinates dims = {10, 10},
      std::optional<planetnum_t> explicit_pnum = std::nullopt);
  explicit TestPlanetBuilder(
      TestContext& ctx, starnum_t snum = 1, PlanetType type = PlanetType::EARTH,
      Coordinates dims = {10, 10},
      std::optional<planetnum_t> explicit_pnum = std::nullopt);

  TestPlanetBuilder& named(std::string_view name);
  TestPlanetBuilder& with_type(PlanetType type);
  TestPlanetBuilder& with_dimensions(Coordinates dims);
  TestPlanetBuilder& with_position(SystemCoordinates coords);
  TestPlanetBuilder& with_toxicity(int toxic);
  TestPlanetBuilder& with_temperature(int temp);
  TestPlanetBuilder& with_rtemp(int rtemp);
  TestPlanetBuilder& with_condition(AtmosphereConditions cond, int pct);
  TestPlanetBuilder& with_explored(bool explored = true);
  TestPlanetBuilder& with_explored(player_t player, bool explored = true);
  TestPlanetBuilder& with_enslaved_to(player_t master);
  TestPlanetBuilder& with_tax(player_t player, int tax,
                              std::optional<int> newtax = std::nullopt);
  TestPlanetBuilder& with_crystals(player_t player, resource_t crystals);
  TestPlanetBuilder& with_route(player_t player, int route_number,
                                starnum_t dest_star, planetnum_t dest_planet,
                                CommodityManifest load = {},
                                CommodityManifest unload = {},
                                Coordinates coords = {0, 0});
  TestPlanetBuilder& with_stockpiles(player_t player, resource_t res = 1000,
                                     resource_t fuel = 1000,
                                     resource_t destruct = 1000);
  TestPlanetBuilder& with_sector(Coordinates coords, SectorType type,
                                 int fert = 100, int eff = 100,
                                 resource_t res = 100, player_t owner = 0,
                                 population_t popn = 0,
                                 population_t troops = 0);
  TestPlanetBuilder& with_all_sectors(SectorType type, int fert = 100,
                                      int eff = 100, resource_t res = 100,
                                      player_t owner = 0);
  TestPlanetBuilder& with_colony(player_t owner, population_t popn,
                                 Coordinates capital_coords = {0, 0},
                                 int fert = 100, int eff = 100,
                                 resource_t res = 100, population_t troops = 0);

  planetnum_t build();
  const Planet* build_and_peek();

private:
  EntityManager& em_;
  Database& db_;
  starnum_t snum_;
  std::optional<planetnum_t> explicit_pnum_;
  std::string name_;
  Planet planet_;
  SectorMap smap_;
};

/// Fluent fixture builder for configuring test universes, races, stars, and
/// planets with auto-assigned IDs and semantic exploration bitmask
/// initialization.
export class TestWorldBuilder {
public:
  explicit TestWorldBuilder(TestContext& ctx);
  explicit TestWorldBuilder(EntityManager& em);

  /// Add a race to the test world.
  /// If explicit_id is std::nullopt, auto-assigns the next mortal player ID
  /// (2, 3, ...; Player 1 is reserved for the Deity).
  TestWorldBuilder&
  add_race(std::string_view name = "Federation", double tech = 100.0,
           bool guest = false,
           std::optional<player_t> explicit_id = std::nullopt);

  /// Add a star to the test world.
  /// If explicit_snum is std::nullopt, auto-assigns the next star ID (1, 2,
  /// ...). Automatically marks explored by all races added to this builder.
  TestWorldBuilder&
  add_star(std::string_view name = "Sol", ap_t initial_ap = 100,
           std::optional<starnum_t> explicit_snum = std::nullopt);

  /// Add a planet to a star.
  /// If explicit_pnum is std::nullopt, auto-assigns the next planet order for
  /// this star. Automatically initializes an empty SectorMap and marks explored
  /// by registered races.
  TestWorldBuilder&
  add_planet(starnum_t snum = 1, PlanetType type = PlanetType::EARTH,
             std::string_view name = "", unsigned char maxx = 10,
             unsigned char maxy = 10,
             std::optional<planetnum_t> explicit_pnum = std::nullopt);

private:
  EntityManager& em_;
  int next_player_id_{2};
  int next_star_id_{1};
  std::vector<player_t> registered_races_;
  std::vector<starnum_t> registered_stars_;
};

/// \brief Designated-initializer specification for constructing valid test Race
/// instances with a safe default password.
export struct TestRaceSpec {
  player_t player{2};
  std::string_view name{"TestRace"};
  std::string_view password{"testpass"};
  std::string_view gov_name;
  std::string_view gov_password;
  std::string_view info;
  std::string_view motto;
  RaceRole role{RaceRole::Mortal};
  bool dissolved{false};
  bool metamorph{false};
  bool absorb{false};
  bool collective_iq{false};
  bool pods{false};
  double tech{0.0};
  long morale{0};
  money_t money{0};
  mass_t mass{0.0};
  metabolism_t metabolism{0.0};
  birthrate_t birthrate{0.0};
  adventurism_t adventurism{0.0};
  sexes_t number_sexes{1};
  fertilize_t fertilize{0};
  iq_t iq{0};
  iq_t iq_limit{0};
  fighters_t fighters{0};
  SectorType likesbest{SectorType::SEC_LAND};
};

/// \brief Constructs a Race from `spec`, automatically setting a valid default
/// test password unless overridden.
export [[nodiscard]] Race make_test_race(const TestRaceSpec& spec = {});

/// \brief Designated-initializer specification for constructing valid test
/// Power instances with zeroed stats unless overridden.
export struct TestPowerSpec {
  population_t troops{0};
  population_t popn{0};
  resource_t resource{0};
  resource_t fuel{0};
  resource_t destruct{0};
  std::uint32_t ships_owned{0};
  planet_count_t planets_owned{0};
  money_t money{0};
};

/// \brief Constructs a Power entity for `id` initialized from `spec` via
/// validating domain setters.
export [[nodiscard]] Power make_test_power(player_t id,
                                           const TestPowerSpec& spec = {});

/// \brief Designated-initializer specification for constructing valid test
/// Sector instances with sea/zero defaults unless overridden.
export struct TestSectorSpec {
  Coordinates coords{0, 0};
  Percentage eff{0};
  Percentage fert{0};
  Percentage mobilization{0};
  resource_t crystals{0};
  resource_t resource{0};
  population_t popn{0};
  population_t troops{0};
  std::optional<player_t> owner{std::nullopt};
  SectorType type{SectorType::SEC_SEA};
  SectorType condition{SectorType::SEC_SEA};
};

/// \brief Constructs a validated Sector entity initialized from `spec`.
export [[nodiscard]] Sector make_test_sector(const TestSectorSpec& spec = {});

/// \brief Sample set of player IDs for unit tests, including discontiguous and
/// high player numbers to verify sparse per-player container behavior.
export constexpr std::array<player_t, 9> all_players() noexcept {
  return {player_t{1}, player_t{2},  player_t{3},  player_t{4},  player_t{5},
          player_t{6}, player_t{10}, player_t{42}, player_t{100}};
}

/// \brief Rich seeded galaxy shared by `dispatch_property_test` and
/// `dispatch_fuzz`.
export struct SeededDispatchWorld {
  TestContext ctx;
  TestRaces races{};
  player_t guest{5};
  shipnum_t guest_ship{0};
};

/// \brief Populates `world` with mortal races (including an active subordinate
/// governor), ships stocked with cargo/crew, alliance block entries, market
/// lots, and an exploring guest race with an orbiting shuttle.
export inline void seed_dispatch_world(SeededDispatchWorld& world) {
  world.races = world.ctx.with_races();

  world.ctx.em.mutate_race(world.races.empire, [](Race& r) {
    r.appoint_governor(2);
    r.governor(2).set_money(5000);
    r.leader().set_money(5000);
  });
  world.ctx.em.mutate_star(1, [&](Star& st) {
    st.set_governor(world.races.empire, governor_t{2});
    st.set_AP(world.races.empire, 100);
  });
  world.ctx.em.mutate_block(world.races.empire, [&](Block& b) {
    b.invite(world.races.empire);
    b.pledge(world.races.empire);
    b.invite(world.races.newcomer);
  });

  // Ensure the empire cruiser holds cargo, crew, fuel, and destruct for ship
  // transfer/combat/load commands.
  world.ctx.em.mutate_ship(world.races.empire_cruiser, [](Ship& s) {
    s.set_governor(governor_t{1});
    s.set_max_fuel(100.0);
    s.add_fuel(50.0);
    s.set_max_destruct(50);
    s.add_destruct(20);
    s.set_max_resource(50);
    s.add_resource(20);
    s.set_max_crew(50);
    s.admin_override_crew(10, 10);
  });

  (void)world.ctx.em.create_commod(world.races.empire, governor_t{1},
                                   CommodType::RESOURCE, 50,
                                   PlanetTarget{1, 1});
  (void)world.ctx.em.create_commod(world.races.newcomer, governor_t{1},
                                   CommodType::FUEL, 25, PlanetTarget{3, 1});

  world.ctx.em.create_race(make_test_race({.player = world.guest,
                                           .name = "GuestVisitor",
                                           .role = RaceRole::Guest}));
  world.guest_ship = TestShipBuilder(world.ctx.em, ShipType::STYPE_SHUTTLE)
                         .owned_by(world.guest, governor_t{1})
                         .in_planet_orbit(1, 1)
                         .with_fuel(10.0)
                         .build();
  world.ctx.em.mutate_star(1, [&](Star& st) {
    st.mark_explored_by(world.guest);
    st.mark_inhabited_by(world.guest);
  });
  world.ctx.em.mutate_planet(
      1, 1, [&](Planet& p) { p.mark_explored_by(world.guest); });

  world.ctx.verify_universe_invariants();
}
