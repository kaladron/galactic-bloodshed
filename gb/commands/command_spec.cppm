// SPDX-License-Identifier: Apache-2.0

export module commands:spec;

import :arg_parser;
import gb.entities;
import gb.services;
import std;

namespace GB::commands {

/// Role and privilege requirements for a command
export struct RoleRequirements {
  bool god_only = false;  ///< Must have active deity/god privileges
  bool allow_emulating_deity =
      false;                  ///< Also permit a deity currently emulating
  bool no_guests = false;     ///< Guest races are prohibited
  bool leader_only = false;   ///< Only Governor 1 (leader)
  bool star_control = false;  ///< Must control the current star system
  bool forbid_enslaved_planet =
      false;  ///< Prohibited when current planet is enslaved to another empire
};

/// Allowed scope levels for command execution
export struct AllowedScopes {
  bool univ = false;
  bool star = false;
  bool planet = false;
  bool ship = false;

  [[nodiscard]] constexpr bool allows(ScopeLevel level) const {
    switch (level) {
      case ScopeLevel::LEVEL_UNIV:
        return univ;
      case ScopeLevel::LEVEL_STAR:
        return star;
      case ScopeLevel::LEVEL_PLAN:
        return planet;
      case ScopeLevel::LEVEL_SHIP:
        return ship;
    }
    return false;
  }

  // Pre-configured standard presets
  static constexpr AllowedScopes any() {
    return {true, true, true, true};
  }
  static constexpr AllowedScopes planet_or_ship() {
    return {.planet = true, .ship = true};
  }
  static constexpr AllowedScopes planet_only() {
    return {.planet = true};
  }
  static constexpr AllowedScopes ship_only() {
    return {.ship = true};
  }
  static constexpr AllowedScopes star_only() {
    return {.star = true};
  }
  static constexpr AllowedScopes star_or_univ() {
    return {.univ = true, .star = true};
  }
  static constexpr AllowedScopes non_universe() {
    return {.star = true, .planet = true, .ship = true};
  }
};

/// AP cost configuration
export enum class APModel {
  Free,             ///< 0 AP cost
  FixedStar,        ///< Fixed cost deducted from current star system
  FixedUniv,        ///< Fixed cost deducted from universe AP pool
  FixedStarOrUniv,  ///< Fixed cost: current star system, or universe in deep
                    ///< space
  Dynamic           ///< Dynamic cost (deducted per-action via GameObj)
};

export struct APCost {
  APModel model = APModel::Free;
  ap_t amount;

  [[nodiscard]] constexpr bool is_fixed() const noexcept {
    return model == APModel::FixedStar || model == APModel::FixedUniv ||
           model == APModel::FixedStarOrUniv;
  }

  static constexpr APCost free() noexcept {
    return {APModel::Free, ap_t{}};
  }
  static constexpr APCost fixed_star(ap_t cost) noexcept {
    return {APModel::FixedStar, cost};
  }
  static constexpr APCost fixed_univ(ap_t cost) noexcept {
    return {APModel::FixedUniv, cost};
  }
  static constexpr APCost fixed_star_or_univ(ap_t cost) noexcept {
    return {APModel::FixedStarOrUniv, cost};
  }
  static constexpr APCost dynamic() noexcept {
    return {APModel::Dynamic, ap_t{}};
  }
};

export class CommandArgs;

/// Unified command function signature across all commands
export using CommandFn = bool (*)(CommandArgs args, GameObj& g);

/// Non-owning view over a named list of command aliases.
///
/// Accepts default empty construction and lvalue `std::string_view` arrays or
/// `std::array<std::string_view, N>` (tagged `[[clang::lifetimebound]]`), while
/// deleting `std::initializer_list` and rvalue arrays so a descriptor cannot
/// bind `.aliases` to a temporary braced list that dangles past the statement.
export class StaticAliasList {
public:
  using value_type = std::string_view;
  using const_iterator = const std::string_view*;
  using size_type = std::size_t;

  constexpr StaticAliasList() noexcept = default;

  template <std::size_t N>
  constexpr StaticAliasList(
      const std::string_view (&arr [[clang::lifetimebound]])[N]) noexcept
      : data_(arr), size_(N) {}

  template <std::size_t N>
  constexpr StaticAliasList(const std::array<std::string_view, N>& arr
                            [[clang::lifetimebound]]) noexcept
      : data_(arr.data()), size_(N) {}

  template <std::size_t N>
  StaticAliasList(const std::string_view (&&)[N]) = delete (
      "CommandDescriptor::aliases must reference a named static/constexpr "
      "array, not a temporary");

  template <std::size_t N>
  StaticAliasList(std::array<std::string_view, N>&&) = delete (
      "CommandDescriptor::aliases must reference a named static/constexpr "
      "std::array, not a temporary");

  template <std::size_t N>
  StaticAliasList(const std::array<std::string_view, N>&&) = delete (
      "CommandDescriptor::aliases must reference a named static/constexpr "
      "std::array, not a temporary");

  StaticAliasList(std::initializer_list<std::string_view>) = delete (
      "CommandDescriptor::aliases must reference a named static/constexpr "
      "array, not a braced initializer_list");

  [[nodiscard]] constexpr const std::string_view* data() const noexcept {
    return data_;
  }
  [[nodiscard]] constexpr std::size_t size() const noexcept {
    return size_;
  }
  [[nodiscard]] constexpr bool empty() const noexcept {
    return size_ == 0;
  }
  [[nodiscard]] constexpr const std::string_view* begin() const noexcept {
    return data_;
  }
  [[nodiscard]] constexpr const std::string_view* end() const noexcept {
    return data_ + size_;
  }
  [[nodiscard]] constexpr std::span<const std::string_view>
  as_span() const noexcept {
    return {data_, size_};
  }

private:
  const std::string_view* data_{nullptr};
  std::size_t size_{0};
};

export struct CommandDescriptor {
  std::string_view name;
  StaticAliasList aliases;
  RoleRequirements roles = {};
  AllowedScopes scopes = AllowedScopes::any();
  APCost ap = APCost::free();
  std::size_t min_args = 1;
  std::optional<std::size_t> max_args = std::nullopt;
  std::string_view syntax = "";
  std::string_view description = "";
  CommandFn handler = nullptr;
  bool transactional = true;
};

/// Internal command rejection thrown by permission, lookup, or argument
/// helpers and caught by dispatch_command() to roll back mutations and outbox
/// items.
class CommandRejected : public std::runtime_error {
public:
  explicit CommandRejected(const std::string& msg, bool show_syntax = false)
      : std::runtime_error(msg), show_syntax_(show_syntax) {}

  [[nodiscard]] bool show_syntax() const noexcept {
    return show_syntax_;
  }

private:
  bool show_syntax_;
};

/// Internal authorization failure thrown by permission helpers or handlers.
class AccessDeniedError : public CommandRejected {
public:
  explicit AccessDeniedError(const std::string& msg)
      : CommandRejected(msg, false) {}
};

/// Internal argument usage failure triggering syntax display on dispatch catch.
class UsageError : public CommandRejected {
public:
  explicit UsageError(const std::string& msg) : CommandRejected(msg, true) {}
};

/// Argument cursor whose throwing accessors reject invalid input cleanly inside
/// dispatch_command().
export class CommandArgs : public ArgCursor {
public:
  using ArgCursor::ArgCursor;

  [[nodiscard]] std::string_view word(std::string_view label);
  void expect_end() const;
  [[nodiscard]] Percentage percentage(std::string_view label);

  template <std::integral T = int>
    requires(!std::same_as<std::remove_cv_t<T>, bool>)
  [[nodiscard]] T integer(std::string_view label) {
    const std::string_view tok = word(label);
    const auto parsed = parse_int<T>(tok);
    if (!parsed) {
      throw_invalid(label, "an integer");
    }
    return *parsed;
  }

  template <std::integral T = int>
    requires(!std::same_as<std::remove_cv_t<T>, bool>)
  [[nodiscard]] T positive(std::string_view label) {
    const std::string_view tok = word(label);
    const auto parsed = parse_positive<T>(tok);
    if (!parsed) {
      throw_invalid(label, "a positive integer");
    }
    return *parsed;
  }

  template <std::signed_integral T = int>
  [[nodiscard]] T non_negative(std::string_view label) {
    const std::string_view tok = word(label);
    const auto parsed = parse_non_negative<T>(tok);
    if (!parsed) {
      throw_invalid(label, "a non-negative integer");
    }
    return *parsed;
  }

private:
  [[noreturn]] static void throw_invalid(std::string_view label,
                                         std::string_view expected);
};

/// Resolves `token` to an active (non-dissolved) empire, throwing
/// CommandRejected (without syntax) on missing or dissolved races.
[[nodiscard]] player_t require_active_player(const GameObj& g,
                                             std::string_view token);

/// Enforces declarative RoleRequirements checks inside dispatch or handlers.
/// Throws AccessDeniedError with canonical messaging (or reason_override).
void require_roles(const GameObj& g, const RoleRequirements& roles,
                   std::string_view reason_override = {});

/// Enforces star-system control (unless Deity) on an already-peeked Star.
/// Throws AccessDeniedError on failure.
void require_star_control(const GameObj& g, const Star& star);

/// Rejects foreign-enslaved planets (unless Deity). Throws AccessDeniedError
/// on failure.
void require_not_foreign_enslaved(const GameObj& g, const Planet& planet);

/// Centralized command dispatch pipeline executing validation and AP management
export bool dispatch_command(GameObj& g, const CommandDescriptor& desc,
                             std::string_view command_line);

/// Look up a command descriptor by first token and execute it through the
/// centralized dispatch pipeline.
export bool dispatch_command(GameObj& g, std::string_view command_line);

/// Validates command descriptor invariants (non-empty name, non-null handler,
/// valid scopes, min_args/max_args bounds and syntax consistency, and AP
/// amount consistency).
export bool validate_command_descriptor(const CommandDescriptor& desc,
                                        std::string* error = nullptr);

/// Retrieve the global command descriptor registry.
export const std::flat_map<std::string_view, const CommandDescriptor*>&
get_command_registry();

/// Look up a command descriptor by name or alias.
export const CommandDescriptor* find_command_descriptor(std::string_view name);

}  // namespace GB::commands
