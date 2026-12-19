// SPDX-License-Identifier: Apache-2.0

/// \file arg_parser.cppm
/// \brief Module interface partition for command argument cursor and typed
/// scalar parsers.

export module commands:arg_parser;

import gb.entities;
import std;

namespace GB::commands {

/// \brief Lightweight bounds-checked cursor over command argument tokens.
export class ArgCursor {
public:
  constexpr explicit ArgCursor(const command_t& argv [[clang::lifetimebound]],
                               std::size_t start_index = 1) noexcept
      : args_(argv), index_(std::min(start_index, argv.size())) {}

  constexpr explicit ArgCursor(std::span<const std::string> args) noexcept
      : args_(args) {}

  [[nodiscard]] constexpr bool exhausted() const noexcept {
    return index_ >= args_.size();
  }

  [[nodiscard]] constexpr std::size_t remaining() const noexcept {
    return args_.size() - index_;
  }

  [[nodiscard]] constexpr std::optional<std::string_view>
  peek() const noexcept {
    if (exhausted()) {
      return std::nullopt;
    }
    return std::string_view{args_[index_]};
  }

  [[nodiscard]] constexpr std::optional<std::string_view> next() noexcept {
    if (exhausted()) {
      return std::nullopt;
    }
    return std::string_view{args_[index_++]};
  }

  [[nodiscard]] constexpr bool accept(std::string_view expected) noexcept {
    if (exhausted() || args_[index_] != expected) {
      return false;
    }
    ++index_;
    return true;
  }

  [[nodiscard]] constexpr std::span<const std::string> rest() const noexcept {
    return args_.subspan(index_);
  }

private:
  std::span<const std::string> args_;
  std::size_t index_{0};
};

/// \brief Strictly parses an integer percentage in `[0, 100]`.
export [[nodiscard]] constexpr std::optional<Percentage>
parse_percentage(std::string_view s) noexcept {
  const auto parsed = parse_int<int>(s);
  if (!parsed || *parsed < 0 || *parsed > 100) {
    return std::nullopt;
  }
  return Percentage{*parsed};
}

/// \brief Strictly parses a strictly positive integer (`> 0`) of type `T`.
export template <std::integral T = int>
  requires(!std::same_as<std::remove_cv_t<T>, bool>)
[[nodiscard]] constexpr std::optional<T>
parse_positive(std::string_view s) noexcept {
  const auto parsed = parse_int<T>(s);
  if (!parsed || *parsed <= T{0}) {
    return std::nullopt;
  }
  return *parsed;
}

/// \brief Strictly parses a non-negative signed integer (`>= 0`) of type `T`.
export template <std::signed_integral T = int>
[[nodiscard]] constexpr std::optional<T>
parse_non_negative(std::string_view s) noexcept {
  const auto parsed = parse_int<T>(s);
  if (!parsed || *parsed < T{0}) {
    return std::nullopt;
  }
  return *parsed;
}

}  // namespace GB::commands
