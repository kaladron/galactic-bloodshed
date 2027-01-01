// SPDX-License-Identifier: Apache-2.0

/**
 * @file strong_id.ixx
 * @brief Zero-overhead strong type identifiers (C++ Module version).
 */

export module strong_id;

// We use the unified standard library module available in C++23/26
import std;

// -----------------------------------------------------------------------------
// 1. FixedString Helper
// -----------------------------------------------------------------------------

/**
 * @brief Helper struct to enable string literals as template parameters.
 * @tparam N The length of the string literal (automatically deduced).
 */
export template <unsigned N>
struct FixedString {
  char buf[N + 1]{};

  constexpr FixedString(char const* s) {
    for (unsigned i = 0; i != N; ++i)
      buf[i] = s[i];
  }
  constexpr bool operator==(const FixedString&) const = default;
};

/**
 * @brief Deduction guide to automatically deduce the size N.
 */
export template <unsigned N>
FixedString(char const (&)[N]) -> FixedString<N - 1>;

// -----------------------------------------------------------------------------
// 2. The Strong ID Class
// -----------------------------------------------------------------------------

/**
 * @brief A strongly-typed wrapper around an integral value.
 * @tparam Tag A unique string literal identifier (e.g., "player").
 * @tparam T The underlying storage type (defaults to `int`).
 */
export template <FixedString Tag, typename T = int>
  requires std::integral<T>
class ID {
public:
  using value_type = T;
  using difference_type = std::ptrdiff_t;

  T value;

  // TRIVIAL DEFAULT CONSTRUCTOR (Uninitialized/Garbage value)
  constexpr ID() = default;

  // VALUE CONSTRUCTOR (Not explicit, allows p = 5)
  constexpr ID(T v) : value(v) {}

  // CONVERSIONS
  [[nodiscard]] explicit constexpr operator T() const {
    return value;
  }
  [[nodiscard]] constexpr T operator*() const {
    return value;
  }

  // INCREMENT / DECREMENT
  constexpr ID& operator++() {
    ++value;
    return *this;
  }
  constexpr ID operator++(int) {
    ID temp = *this;
    ++value;
    return temp;
  }
  constexpr ID& operator--() {
    --value;
    return *this;
  }
  constexpr ID operator--(int) {
    ID temp = *this;
    --value;
    return temp;
  }

  // COMPARISONS
  [[nodiscard]] auto operator<=>(const ID&) const = default;
  [[nodiscard]] friend constexpr bool operator==(const ID&,
                                                 const ID&) = default;

  // ADL SWAP
  friend constexpr void swap(ID& lhs, ID& rhs) noexcept {
    T temp = lhs.value;
    lhs.value = rhs.value;
    rhs.value = temp;
  }

  // STREAM OUTPUT
  friend std::ostream& operator<<(std::ostream& os, const ID& id) {
    return os << id.value;
  }
};

export template <typename T>
struct underlying_type {
  using type = T;
};

export template <FixedString Tag, typename T>
struct underlying_type<ID<Tag, T>> {
  using type = T;
};

export template <typename T>
using underlying_type_t = typename underlying_type<T>::type;

namespace strong_id_detail {

template <typename T>
concept NumericIntegral =
    std::integral<T> && requires(T v) { std::saturate_cast<T>(v); };

template <typename T>
concept Numeric = NumericIntegral<T> || std::floating_point<T>;

template <NumericIntegral U>
[[nodiscard]] constexpr std::uintmax_t unsigned_magnitude(U v) noexcept {
  if constexpr (std::signed_integral<U>) {
    if (v < 0) {
      return static_cast<std::uintmax_t>(-(v + U{1})) + std::uintmax_t{1};
    }
  }
  return static_cast<std::uintmax_t>(v);
}

template <NumericIntegral To, std::floating_point From>
[[nodiscard]] constexpr bool exceeds_integral_max(From whole) noexcept {
  static_assert(std::numeric_limits<From>::is_iec559 &&
                std::numeric_limits<From>::radix == 2);
  constexpr auto max_f = static_cast<From>(std::numeric_limits<To>::max());
  // When To has more value bits than From (e.g. int64_t: 63 > 53 in double),
  // static_cast<From>(max()) rounds up to 2^digits, which is outside To.
  if constexpr (std::numeric_limits<To>::digits >
                std::numeric_limits<From>::digits) {
    return whole >= max_f;
  } else {
    return whole > max_f;
  }
}

template <NumericIntegral I, std::floating_point F>
[[nodiscard]] constexpr std::partial_ordering cmp_int_float(I a, F b) noexcept {
  if (std::isnan(b)) return std::partial_ordering::unordered;
  constexpr auto min_f = static_cast<F>(std::numeric_limits<I>::min());
  if (b < min_f) return std::partial_ordering::greater;
  if (exceeds_integral_max<I>(b)) return std::partial_ordering::less;
  const F whole = std::trunc(b);
  const auto bi = static_cast<I>(whole);
  if (a < bi) return std::partial_ordering::less;
  if (a > bi) return std::partial_ordering::greater;
  return F{0} <=> (b - whole);
}

template <Numeric T, Numeric U>
[[nodiscard]] constexpr auto cmp_numeric(T a, U b) noexcept {
  if constexpr (NumericIntegral<T> && NumericIntegral<U>) {
    if (std::cmp_less(a, b)) return std::strong_ordering::less;
    if (std::cmp_greater(a, b)) return std::strong_ordering::greater;
    return std::strong_ordering::equal;
  } else if constexpr (NumericIntegral<T> && std::floating_point<U>) {
    return cmp_int_float(a, b);
  } else if constexpr (std::floating_point<T> && NumericIntegral<U>) {
    return 0 <=> cmp_int_float(b, a);
  } else {
    return a <=> b;
  }
}

enum class BoundStatus {
  Below,
  InRange,
  Above,
  InvalidNaN
};

template <typename T>
struct ConvertedBound {
  BoundStatus status;
  T value{};
};

}  // namespace strong_id_detail

// -----------------------------------------------------------------------------
// 3. The Bounded Class
// -----------------------------------------------------------------------------

/**
 * @brief A strongly-typed wrapper guaranteeing numerical values stay within
 * [Min, Max].
 *
 * Direct construction fails fast (`std::out_of_range` outside `[Min, Max]`,
 * `std::invalid_argument` on `NaN`); `try_from()` returns `std::nullopt` and
 * `clamped()` saturates to `[Min, Max]` (still throwing `std::invalid_argument`
 * on `NaN`). Floating-point conversions into integral `Bounded` types truncate
 * toward zero.
 *
 * @tparam Tag A unique string literal identifier (e.g., "damage").
 * @tparam T The underlying numerical storage type (integral or floating-point).
 * @tparam Min Minimum bounded value.
 * @tparam Max Maximum bounded value.
 */
export template <FixedString Tag, typename T, T Min, T Max>
  requires strong_id_detail::Numeric<T>
class Bounded {
  static_assert(Min <= Max,
                "Bounded: Min must be less than or equal to Max (and not NaN)");

  struct UncheckedTag {};

  friend struct std::numeric_limits<Bounded>;

  T value_{Min};

  constexpr Bounded(UncheckedTag, T v) noexcept : value_(v) {}

  [[nodiscard]] static constexpr Bounded unchecked(T v) noexcept {
    return Bounded{UncheckedTag{}, v};
  }

  constexpr void assign_float(T next) noexcept
    requires std::floating_point<T>
  {
    if (!std::isnan(next)) {
      value_ = std::clamp(next, Min, Max);
    }
  }

  template <strong_id_detail::Numeric U>
  [[nodiscard]] static constexpr strong_id_detail::ConvertedBound<T>
  convert(U v) noexcept {
    using strong_id_detail::BoundStatus;
    if constexpr (std::floating_point<U>) {
      if (std::isnan(v)) return {BoundStatus::InvalidNaN};
    }
    if constexpr (strong_id_detail::NumericIntegral<T> &&
                  strong_id_detail::NumericIntegral<U>) {
      if (std::cmp_less(v, Min)) return {BoundStatus::Below};
      if (std::cmp_greater(v, Max)) return {BoundStatus::Above};
      return {BoundStatus::InRange, static_cast<T>(v)};
    } else if constexpr (strong_id_detail::NumericIntegral<T> &&
                         std::floating_point<U>) {
      const U whole = std::trunc(v);
      constexpr auto min_f = static_cast<U>(std::numeric_limits<T>::min());
      if (whole < min_f) return {BoundStatus::Below};
      if (strong_id_detail::exceeds_integral_max<T>(whole)) {
        return {BoundStatus::Above};
      }
      const auto raw = static_cast<T>(whole);
      if (raw < Min) return {BoundStatus::Below};
      if (raw > Max) return {BoundStatus::Above};
      return {BoundStatus::InRange, raw};
    } else if constexpr (std::floating_point<T> && std::floating_point<U>) {
      using C = std::common_type_t<T, U>;
      const auto cv = static_cast<C>(v);
      if (cv < static_cast<C>(Min)) return {BoundStatus::Below};
      if (cv > static_cast<C>(Max)) return {BoundStatus::Above};
      return {BoundStatus::InRange, static_cast<T>(cv)};
    } else {
      if (strong_id_detail::cmp_int_float(v, Min) < 0) {
        return {BoundStatus::Below};
      }
      if (strong_id_detail::cmp_int_float(v, Max) > 0) {
        return {BoundStatus::Above};
      }
      return {BoundStatus::InRange, static_cast<T>(v)};
    }
  }

  template <strong_id_detail::NumericIntegral U>
  [[nodiscard]] static constexpr T clamp_value(U v) noexcept {
    using strong_id_detail::BoundStatus;
    const auto converted = convert(v);
    switch (converted.status) {
      case BoundStatus::InRange:
        return converted.value;
      case BoundStatus::Below:
        return Min;
      case BoundStatus::Above:
        return Max;
      case BoundStatus::InvalidNaN:
        std::unreachable();
    }
    std::unreachable();
  }

  template <std::floating_point U>
  [[nodiscard]] static constexpr T clamp_value(U v) {
    using strong_id_detail::BoundStatus;
    const auto converted = convert(v);
    switch (converted.status) {
      case BoundStatus::InRange:
        return converted.value;
      case BoundStatus::Below:
        return Min;
      case BoundStatus::Above:
        return Max;
      case BoundStatus::InvalidNaN:
        throw std::invalid_argument("Bounded: value must not be NaN");
    }
    std::unreachable();
  }

  template <strong_id_detail::Numeric U>
  [[nodiscard]] static constexpr T checked_value(U v) {
    using strong_id_detail::BoundStatus;
    const auto converted = convert(v);
    switch (converted.status) {
      case BoundStatus::InRange:
        return converted.value;
      case BoundStatus::InvalidNaN:
        throw std::invalid_argument("Bounded: value must not be NaN");
      case BoundStatus::Below:
      case BoundStatus::Above:
        throw std::out_of_range("Bounded: value out of range");
    }
    std::unreachable();
  }

  static constexpr Bounded add_magnitude(Bounded lhs,
                                         std::uintmax_t mag) noexcept
    requires strong_id_detail::NumericIntegral<T>
  {
    const std::uintmax_t headroom = static_cast<std::uintmax_t>(Max) -
                                    static_cast<std::uintmax_t>(lhs.value_);
    if (mag >= headroom) return Bounded{UncheckedTag{}, Max};
    return Bounded{
        UncheckedTag{},
        static_cast<T>(static_cast<std::uintmax_t>(lhs.value_) + mag)};
  }

  static constexpr Bounded sub_magnitude(Bounded lhs,
                                         std::uintmax_t mag) noexcept
    requires strong_id_detail::NumericIntegral<T>
  {
    const std::uintmax_t room = static_cast<std::uintmax_t>(lhs.value_) -
                                static_cast<std::uintmax_t>(Min);
    if (mag >= room) return Bounded{UncheckedTag{}, Min};
    return Bounded{
        UncheckedTag{},
        static_cast<T>(static_cast<std::uintmax_t>(lhs.value_) - mag)};
  }

public:
  using value_type = T;
  using difference_type = std::ptrdiff_t;

  // DEFAULT CONSTRUCTOR (Initializes to Min)
  constexpr Bounded() noexcept = default;

  // FACTORIES
  template <strong_id_detail::Numeric U>
  [[nodiscard]] static constexpr std::optional<Bounded> try_from(U v) noexcept {
    const auto converted = convert(v);
    if (converted.status != strong_id_detail::BoundStatus::InRange) {
      return std::nullopt;
    }
    return Bounded{UncheckedTag{}, converted.value};
  }

  // Split integral/floating overloads instead of writing a concept-dependent
  // `noexcept(!std::floating_point<U>)`, which crashes Clang 22.1.8 ASTReader
  // when profiling FunctionProtoType across C++26 module BMIs.
  template <strong_id_detail::NumericIntegral U>
  [[nodiscard]] static constexpr Bounded clamped(U v) noexcept {
    return Bounded{UncheckedTag{}, clamp_value(v)};
  }

  template <std::floating_point U>
  [[nodiscard]] static constexpr Bounded clamped(U v) {
    return Bounded{UncheckedTag{}, clamp_value(v)};
  }

  // VALUE CONSTRUCTORS (Fail fast on out-of-range or NaN)
  template <strong_id_detail::NumericIntegral U>
  constexpr Bounded(U v) : value_(checked_value(v)) {}

  template <std::floating_point U>
    requires std::floating_point<T>
  constexpr Bounded(U v) : value_(checked_value(v)) {}

  template <std::floating_point U>
    requires strong_id_detail::NumericIntegral<T>
  constexpr explicit Bounded(U v) : value_(checked_value(v)) {}

  // CONVERSIONS & ACCESSORS
  [[nodiscard]] constexpr T value() const noexcept {
    return value_;
  }
  [[nodiscard]] constexpr double as_double() const noexcept {
    return static_cast<double>(value_);
  }
  [[nodiscard]] explicit constexpr operator T() const noexcept {
    return value_;
  }
  [[nodiscard]] constexpr T operator*() const noexcept {
    return value_;
  }
  [[nodiscard]] static constexpr T min() noexcept {
    return Min;
  }
  [[nodiscard]] static constexpr T max() noexcept {
    return Max;
  }

  struct ValueRange {
    struct Iterator {
      using iterator_concept = std::forward_iterator_tag;
      using iterator_category = std::forward_iterator_tag;
      using value_type = Bounded;
      using difference_type = std::ptrdiff_t;
      using pointer = void;
      using reference = Bounded;

      T current_{Min};
      bool done_{false};

      constexpr Iterator() = default;
      constexpr Iterator(T current, bool done) noexcept
          : current_(current), done_(done) {}

      [[nodiscard]] constexpr Bounded operator*() const noexcept {
        return Bounded{UncheckedTag{}, current_};
      }

      constexpr Iterator& operator++() noexcept {
        if (current_ == Max) {
          done_ = true;
        } else {
          ++current_;
        }
        return *this;
      }

      constexpr Iterator operator++(int) noexcept {
        Iterator temp = *this;
        ++(*this);
        return temp;
      }

      [[nodiscard]] constexpr bool
      operator==(const Iterator& other) const noexcept {
        if (done_ && other.done_) return true;
        return done_ == other.done_ && current_ == other.current_;
      }
    };

    [[nodiscard]] constexpr Iterator begin() const noexcept {
      return Iterator{Min, false};
    }

    [[nodiscard]] constexpr Iterator end() const noexcept {
      return Iterator{Max, true};
    }

    [[nodiscard]] static constexpr bool empty() noexcept {
      return false;
    }
  };

  [[nodiscard]] static constexpr ValueRange values() noexcept
    requires(std::integral<T>)
  {
    return ValueRange{};
  }

  // MUTATING ARITHMETIC (WITH AUTOMATIC BOUNDS CLAMPING & OVERFLOW SAFETY)
  constexpr Bounded& operator+=(T delta) noexcept {
    if constexpr (strong_id_detail::NumericIntegral<T>) {
      value_ = std::clamp(std::add_sat(value_, delta), Min, Max);
    } else {
      assign_float(static_cast<T>(value_ + delta));
    }
    return *this;
  }
  constexpr Bounded& operator-=(T delta) noexcept {
    if constexpr (strong_id_detail::NumericIntegral<T>) {
      value_ = std::clamp(std::sub_sat(value_, delta), Min, Max);
    } else {
      assign_float(static_cast<T>(value_ - delta));
    }
    return *this;
  }
  constexpr Bounded& operator*=(T factor) noexcept {
    if constexpr (strong_id_detail::NumericIntegral<T>) {
      value_ = std::clamp(std::mul_sat(value_, factor), Min, Max);
    } else {
      assign_float(static_cast<T>(value_ * factor));
    }
    return *this;
  }
  constexpr Bounded& operator/=(T divisor) noexcept {
    if (divisor == T{0}) {
      return *this;
    }
    if constexpr (strong_id_detail::NumericIntegral<T>) {
      value_ = std::clamp(std::div_sat(value_, divisor), Min, Max);
    } else {
      assign_float(static_cast<T>(value_ / divisor));
    }
    return *this;
  }

  // NON-MUTATING BINARY OPERATORS
  template <strong_id_detail::NumericIntegral U>
  friend constexpr Bounded operator+(Bounded lhs, U rhs) noexcept {
    if constexpr (strong_id_detail::NumericIntegral<T>) {
      const std::uintmax_t mag = strong_id_detail::unsigned_magnitude(rhs);
      if constexpr (std::signed_integral<U>) {
        if (rhs < 0) return sub_magnitude(lhs, mag);
      }
      return add_magnitude(lhs, mag);
    } else {
      lhs += static_cast<T>(rhs);
      return lhs;
    }
  }
  template <strong_id_detail::NumericIntegral U>
  friend constexpr Bounded operator+(U lhs, Bounded rhs) noexcept {
    return rhs + lhs;
  }
  template <strong_id_detail::NumericIntegral U>
  friend constexpr Bounded operator-(Bounded lhs, U rhs) noexcept {
    if constexpr (strong_id_detail::NumericIntegral<T>) {
      const std::uintmax_t mag = strong_id_detail::unsigned_magnitude(rhs);
      if constexpr (std::signed_integral<U>) {
        if (rhs < 0) return add_magnitude(lhs, mag);
      }
      return sub_magnitude(lhs, mag);
    } else {
      lhs -= static_cast<T>(rhs);
      return lhs;
    }
  }

  // INCREMENT / DECREMENT
  constexpr Bounded& operator++() noexcept {
    if constexpr (strong_id_detail::NumericIntegral<T>) {
      if (value_ < Max) {
        ++value_;
      }
    } else {
      *this += T{1};
    }
    return *this;
  }
  constexpr Bounded operator++(int) noexcept {
    Bounded temp = *this;
    ++(*this);
    return temp;
  }
  constexpr Bounded& operator--() noexcept {
    if constexpr (strong_id_detail::NumericIntegral<T>) {
      if (value_ > Min) {
        --value_;
      }
    } else {
      *this -= T{1};
    }
    return *this;
  }
  constexpr Bounded operator--(int) noexcept {
    Bounded temp = *this;
    --(*this);
    return temp;
  }

  // COMPARISONS
  [[nodiscard]] auto operator<=>(const Bounded&) const = default;
  [[nodiscard]] friend constexpr bool operator==(const Bounded&,
                                                 const Bounded&) = default;
  template <strong_id_detail::Numeric U>
  [[nodiscard]] friend constexpr auto operator<=>(const Bounded& b,
                                                  U v) noexcept {
    return strong_id_detail::cmp_numeric(b.value_, v);
  }
  template <strong_id_detail::Numeric U>
  [[nodiscard]] friend constexpr bool operator==(const Bounded& b,
                                                 U v) noexcept {
    return strong_id_detail::cmp_numeric(b.value_, v) == 0;
  }

  // ADL SWAP
  friend constexpr void swap(Bounded& lhs, Bounded& rhs) noexcept {
    std::swap(lhs.value_, rhs.value_);
  }

  // STREAM OUTPUT
  friend std::ostream& operator<<(std::ostream& os, const Bounded& b) {
    return os << b.value_;
  }
};

export template <FixedString Tag, typename T, T Min, T Max>
struct underlying_type<Bounded<Tag, T, Min, Max>> {
  using type = T;
};

// -----------------------------------------------------------------------------
// 4. The Modular Class
// -----------------------------------------------------------------------------

/**
 * @brief A strongly-typed wrapper guaranteeing numerical values wrap modulo
 * Mod.
 *
 * Automatically wraps into [0, Mod - 1] upon construction and arithmetic.
 * Useful for headings, angles, or cyclic states (e.g. 0..359 degrees).
 *
 * @tparam Tag A unique string literal identifier (e.g., "bearing").
 * @tparam T The underlying integral storage type.
 * @tparam Mod Modulo cycle modulus (must be strictly positive).
 */
export template <FixedString Tag, typename T, T Mod>
  requires strong_id_detail::NumericIntegral<T>
class Modular {
  static_assert(Mod > 0, "Modular: Mod must be strictly positive");

  T value_{0};

  static constexpr T normalize(T v) noexcept {
    if constexpr (std::unsigned_integral<T>) {
      return static_cast<T>(v % Mod);
    } else {
      const auto rem = static_cast<T>(v % Mod);
      return rem < T{0} ? static_cast<T>(rem + Mod) : rem;
    }
  }

public:
  using value_type = T;
  using difference_type = std::ptrdiff_t;

  // DEFAULT CONSTRUCTOR (Initializes to 0)
  constexpr Modular() noexcept = default;

  // VALUE CONSTRUCTOR
  constexpr explicit Modular(T v) noexcept : value_(normalize(v)) {}

  // CONVERSIONS & ACCESSORS
  [[nodiscard]] constexpr T value() const noexcept {
    return value_;
  }
  [[nodiscard]] constexpr double as_double() const noexcept {
    return static_cast<double>(value_);
  }
  [[nodiscard]] explicit constexpr operator T() const noexcept {
    return value_;
  }
  [[nodiscard]] constexpr T operator*() const noexcept {
    return value_;
  }
  [[nodiscard]] static constexpr T modulus() noexcept {
    return Mod;
  }

  // MUTATING ARITHMETIC (WITH AUTOMATIC MODULO WRAPPING & OVERFLOW SAFETY)
  constexpr Modular& operator+=(T delta) noexcept {
    const T d = normalize(delta);
    const auto gap = static_cast<T>(Mod - d);
    value_ = (value_ >= gap) ? static_cast<T>(value_ - gap)
                             : static_cast<T>(value_ + d);
    return *this;
  }
  constexpr Modular& operator-=(T delta) noexcept {
    const T d = normalize(delta);
    value_ = (value_ >= d) ? static_cast<T>(value_ - d)
                           : static_cast<T>(value_ + (Mod - d));
    return *this;
  }

  // NON-MUTATING BINARY OPERATORS
  friend constexpr Modular operator+(Modular lhs, T rhs) noexcept {
    lhs += rhs;
    return lhs;
  }
  friend constexpr Modular operator+(T lhs, Modular rhs) noexcept {
    rhs += lhs;
    return rhs;
  }
  friend constexpr Modular operator-(Modular lhs, T rhs) noexcept {
    lhs -= rhs;
    return lhs;
  }

  // INCREMENT / DECREMENT
  constexpr Modular& operator++() noexcept {
    if (value_ == static_cast<T>(Mod - T{1})) {
      value_ = T{0};
    } else {
      ++value_;
    }
    return *this;
  }
  constexpr Modular operator++(int) noexcept {
    Modular temp = *this;
    ++(*this);
    return temp;
  }
  constexpr Modular& operator--() noexcept {
    if (value_ == T{0}) {
      value_ = static_cast<T>(Mod - T{1});
    } else {
      --value_;
    }
    return *this;
  }
  constexpr Modular operator--(int) noexcept {
    Modular temp = *this;
    --(*this);
    return temp;
  }

  // COMPARISONS
  [[nodiscard]] auto operator<=>(const Modular&) const = default;
  [[nodiscard]] friend constexpr bool operator==(const Modular&,
                                                 const Modular&) = default;
  [[nodiscard]] friend constexpr auto operator<=>(const Modular& m,
                                                  T v) noexcept {
    return m.value_ <=> v;
  }
  [[nodiscard]] friend constexpr bool operator==(const Modular& m,
                                                 T v) noexcept {
    return m.value_ == v;
  }

  // ADL SWAP
  friend constexpr void swap(Modular& lhs, Modular& rhs) noexcept {
    std::swap(lhs.value_, rhs.value_);
  }

  // STREAM OUTPUT
  friend std::ostream& operator<<(std::ostream& os, const Modular& m) {
    return os << m.value_;
  }
};

export template <FixedString Tag, typename T, T Mod>
struct underlying_type<Modular<Tag, T, Mod>> {
  using type = T;
};

namespace strong_id_detail {

template <typename T>
inline constexpr bool has_value_method_v = false;

template <FixedString Tag, typename T, T Min, T Max>
inline constexpr bool has_value_method_v<Bounded<Tag, T, Min, Max>> = true;

template <FixedString Tag, typename T, T Mod>
inline constexpr bool has_value_method_v<Modular<Tag, T, Mod>> = true;

}  // namespace strong_id_detail

/**
 * @brief Extract the underlying value from a strong ID, Bounded, or Modular
 * wrapper (or return other values as-is).
 */
export template <typename T>
constexpr auto to_underlying(T&& v) noexcept {
  if constexpr (strong_id_detail::has_value_method_v<std::remove_cvref_t<T>>) {
    return v.value();
  } else if constexpr (requires { v.value; }) {
    return v.value;
  } else {
    return std::forward<T>(v);
  }
}

// -----------------------------------------------------------------------------
// 5. Standard Library Specializations
// -----------------------------------------------------------------------------
// Note: We do not 'export' namespace std, but these specializations become
// visible/reachable when this module is imported.

namespace std {

// Hash support for ID
template <FixedString Tag, typename T>
struct hash<ID<Tag, T>> {
  size_t operator()(const ID<Tag, T>& id) const noexcept {
    return std::hash<T>{}(id.value);
  }
};

// Formatter support for ID
template <FixedString Tag, typename T>
struct formatter<ID<Tag, T>> : formatter<T> {
  auto format(const ID<Tag, T>& id, auto& ctx) const {
    return formatter<T>::format(id.value, ctx);
  }
};

// Numeric Limits for ID
template <FixedString Tag, typename T>
struct numeric_limits<ID<Tag, T>> : public numeric_limits<T> {
  static constexpr ID<Tag, T> min() noexcept {
    return ID<Tag, T>(numeric_limits<T>::min());
  }
  static constexpr ID<Tag, T> max() noexcept {
    return ID<Tag, T>(numeric_limits<T>::max());
  }
  static constexpr ID<Tag, T> lowest() noexcept {
    return ID<Tag, T>(numeric_limits<T>::lowest());
  }
  static constexpr ID<Tag, T> epsilon() noexcept {
    return ID<Tag, T>(numeric_limits<T>::epsilon());
  }
  static constexpr ID<Tag, T> round_error() noexcept {
    return ID<Tag, T>(numeric_limits<T>::round_error());
  }
  static constexpr ID<Tag, T> infinity() noexcept {
    return ID<Tag, T>(numeric_limits<T>::infinity());
  }
  static constexpr ID<Tag, T> quiet_NaN() noexcept {
    return ID<Tag, T>(numeric_limits<T>::quiet_NaN());
  }
  static constexpr ID<Tag, T> signaling_NaN() noexcept {
    return ID<Tag, T>(numeric_limits<T>::signaling_NaN());
  }
  static constexpr ID<Tag, T> denorm_min() noexcept {
    return ID<Tag, T>(numeric_limits<T>::denorm_min());
  }
};

// Hash support for Bounded
template <FixedString Tag, typename T, T Min, T Max>
struct hash<Bounded<Tag, T, Min, Max>> {
  size_t operator()(const Bounded<Tag, T, Min, Max>& b) const noexcept {
    return std::hash<T>{}(b.value());
  }
};

// Formatter support for Bounded
template <FixedString Tag, typename T, T Min, T Max>
struct formatter<Bounded<Tag, T, Min, Max>> : formatter<T> {
  auto format(const Bounded<Tag, T, Min, Max>& b, auto& ctx) const {
    return formatter<T>::format(b.value(), ctx);
  }
};

// Numeric Limits for Bounded
template <FixedString Tag, typename T, T Min, T Max>
struct numeric_limits<Bounded<Tag, T, Min, Max>> : public numeric_limits<T> {
  static constexpr Bounded<Tag, T, Min, Max> min() noexcept {
    return Bounded<Tag, T, Min, Max>::unchecked(Min);
  }
  static constexpr Bounded<Tag, T, Min, Max> max() noexcept {
    return Bounded<Tag, T, Min, Max>::unchecked(Max);
  }
  static constexpr Bounded<Tag, T, Min, Max> lowest() noexcept {
    return Bounded<Tag, T, Min, Max>::unchecked(Min);
  }
};

// Hash support for Modular
template <FixedString Tag, typename T, T Mod>
struct hash<Modular<Tag, T, Mod>> {
  size_t operator()(const Modular<Tag, T, Mod>& m) const noexcept {
    return std::hash<T>{}(m.value());
  }
};

// Formatter support for Modular
template <FixedString Tag, typename T, T Mod>
struct formatter<Modular<Tag, T, Mod>> : formatter<T> {
  auto format(const Modular<Tag, T, Mod>& m, auto& ctx) const {
    return formatter<T>::format(m.value(), ctx);
  }
};

}  // namespace std

// -----------------------------------------------------------------------------
// 6. Compile-Time Verification
// -----------------------------------------------------------------------------
// Not exported, these check internal consistency during module compilation.

module :private;  // Optional: Hide implementation details if splitting file

namespace strong_id_traits_check {
using test_t = ID<"check">;
using test_bounded_t = Bounded<"check_bounded", std::uint32_t, 0, 100>;
using test_modular_t = Modular<"check_modular", std::uint32_t, 360>;

static_assert(std::regular<test_t>);
static_assert(std::is_trivially_copyable_v<test_t> &&
              std::is_trivially_default_constructible_v<test_t>);
static_assert(std::is_standard_layout_v<test_t>);
static_assert(sizeof(test_t) == sizeof(int));

static_assert(std::regular<test_bounded_t>);
static_assert(std::is_trivially_copyable_v<test_bounded_t>);
static_assert(std::is_standard_layout_v<test_bounded_t>);
static_assert(sizeof(test_bounded_t) == sizeof(std::uint32_t));
static_assert(test_bounded_t{}.value() == 0u);
static_assert(Bounded<"check_bounded_min", std::int32_t, 5, 10>{}.value() == 5);

static_assert(std::regular<test_modular_t>);
static_assert(std::is_trivially_copyable_v<test_modular_t>);
static_assert(std::is_standard_layout_v<test_modular_t>);
static_assert(sizeof(test_modular_t) == sizeof(std::uint32_t));
static_assert(test_modular_t{}.value() == 0u);
}  // namespace strong_id_traits_check
