// SPDX-License-Identifier: Apache-2.0

/// \file arg_parser.cppm
/// \brief Module interface partition for command argument cursor and typed
/// scalar parsers.

export module commands:arg_parser;

import gb.entities;
import std;

namespace GB::commands {

/// \brief Zero-allocation cursor over a raw wire command line, tokenizing on
/// ASCII whitespace (`" \t\r\n\v\f"`).
///
/// Every token yielded by `peek()` / `next()` is guaranteed non-empty by
/// construction.
export class ArgCursor {
public:
  static constexpr std::string_view whitespace = " \t\r\n\v\f";

  constexpr explicit ArgCursor(std::string_view line
                               [[clang::lifetimebound]]) noexcept
      : rest_(trim_leading(line)) {}

  [[nodiscard]] constexpr bool exhausted() const noexcept {
    return rest_.empty();
  }

  [[nodiscard]] constexpr std::optional<std::string_view>
  peek() const noexcept {
    if (rest_.empty()) {
      return std::nullopt;
    }
    const std::size_t end = rest_.find_first_of(whitespace);
    std::string_view token = rest_;
    if (end != std::string_view::npos) {
      token.remove_suffix(token.size() - end);
    }
    return token;
  }

  [[nodiscard]] constexpr std::optional<std::string_view> next() noexcept {
    if (rest_.empty()) {
      return std::nullopt;
    }
    const std::size_t end = rest_.find_first_of(whitespace);
    std::string_view token = rest_;
    if (end == std::string_view::npos) {
      rest_ = {};
    } else {
      token.remove_suffix(token.size() - end);
      rest_.remove_prefix(end);
      rest_ = trim_leading(rest_);
    }
    return token;
  }

  [[nodiscard]] constexpr bool accept(std::string_view expected) noexcept {
    const auto tok = peek();
    if (!tok || *tok != expected) {
      return false;
    }
    std::ignore = next();
    return true;
  }

  /// Counts remaining tokens up to `limit` without mutating this cursor or
  /// allocating.
  [[nodiscard]] constexpr std::size_t
  count_up_to(std::size_t limit) const noexcept {
    ArgCursor probe = *this;
    std::size_t count = 0;
    while (count < limit && probe.next().has_value()) {
      ++count;
    }
    return count;
  }

  /// Returns true if at least `n` tokens remain.
  [[nodiscard]] constexpr bool has_at_least(std::size_t n) const noexcept {
    return count_up_to(n) >= n;
  }

  /// Consumes and returns the remaining text with leading and trailing ASCII
  /// whitespace trimmed while preserving internal whitespace verbatim.
  [[nodiscard]] constexpr std::string_view rest_text() noexcept {
    const std::string_view out = trim_trailing(rest_);
    rest_ = {};
    return out;
  }

private:
  [[nodiscard]] static constexpr std::string_view
  trim_leading(std::string_view sv) noexcept {
    const std::size_t first = sv.find_first_not_of(whitespace);
    if (first == std::string_view::npos) {
      return {};
    }
    sv.remove_prefix(first);
    return sv;
  }

  [[nodiscard]] static constexpr std::string_view
  trim_trailing(std::string_view sv) noexcept {
    const std::size_t last = sv.find_last_not_of(whitespace);
    if (last == std::string_view::npos) {
      return {};
    }
    sv.remove_suffix(sv.size() - last - 1);
    return sv;
  }

  std::string_view rest_;
};

/// \brief Strictly parses an integer percentage in `[0, 100]`.
export [[nodiscard]] constexpr std::optional<Percentage>
parse_percentage(std::string_view s) noexcept {
  if (const auto parsed = parse_int<int>(s)) {
    return Percentage::try_from(*parsed);
  }
  return std::nullopt;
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
