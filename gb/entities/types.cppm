// SPDX-License-Identifier: Apache-2.0

/// \file types.cppm
/// \brief Standalone foundational strong ID types module.

export module types;

export import strong_id;
import std;

// Core ID types - these are foundational types used across all layers
export using commodnum_t = ID<"commod", std::int64_t>;
export using shipnum_t = ID<"ship", std::uint64_t>;
export using starnum_t = ID<"star", std::uint32_t>;
export using planetnum_t = ID<"planet", std::uint32_t>;
export using player_t = ID<"player">;
export using governor_t = ID<"governor">;
export using news_id_t = ID<"news", std::int64_t>;
export using telegram_id_t = ID<"telegram", std::int64_t>;

export using segments_t = std::int32_t;
export using turn_t = std::int32_t;  ///< Full update turn counter
export using ap_t =
    Bounded<"ap", std::int32_t, 0, 255>;  ///< Action points [0..255]
export using ap_delta_t =
    std::int32_t;  ///< Signed action point adjustment delta
export using planet_count_t =
    std::int32_t;  ///< Cardinality / tally of planets or star systems
export using resource_t = std::int64_t;
export using money_t = std::int64_t;
export using population_t = std::int64_t;
export using fuel_t = double;
export using victory_score_t =
    std::int64_t;  ///< 64-bit empire victory tally score

// Semantic domain metric types
export using armor_t =
    Bounded<"armor", std::int32_t, 0,
            100>;  ///< Armor defense rating absorbing combat damage [0..100]
export using speed_t =
    Bounded<"speed", std::int32_t, 0,
            9>;  ///< Bounded tactical engine speed throttle [0..9]
export using gun_count_t =
    Bounded<"gun_count", std::int32_t, 0,
            10000>;  ///< Number of gun mounts or battery salvo count [0..10000]
export using gun_caliber_t =
    std::int32_t;  ///< Gun battery caliber multiplier (0=none, 1=light,
                   ///< 2=medium, 3=heavy)
export using charge_t = Bounded<"charge", std::int32_t, 0,
                                1>;  ///< Hyperdrive charge accumulator [0..1]
export using bearing_t =
    Modular<"bearing", std::int32_t,
            360>;  ///< Course navigation heading angle in degrees [0..359]
export using compass_octant_t =
    Modular<"compass_octant", std::int32_t,
            8>;  ///< 8-way compass octant heading (0=N..7=NW)
export using hangar_t =
    Bounded<"hangar", std::int32_t, 0,
            10000>;  ///< Internal carried ship hangar space [0..10000]
export using ship_size_t = std::int32_t;  ///< Ship physical size / volume
export using CewStrength =
    Bounded<"cew_strength", std::int32_t, 0,
            10000>;  ///< Confined energy weapon emitter strength [0..10000]
export using CewRange =
    Bounded<"cew_range", std::int32_t, 0,
            10000>;  ///< Confined energy weapon optimal range [0..10000]
export using weapon_power_t =
    std::int32_t;  ///< Laser, salvo, or firing-strength weapon power setting
export using weapon_range_t =
    std::int32_t;  ///< Tactical weapon or mine proximity trigger range
export using hit_count_t =
    std::int32_t;  ///< Number of successful weapon hits or penetrations
export using sector_count_t =
    std::int32_t;  ///< Cardinality / tally of planetary sectors
export using temp_delta_t =
    std::int32_t;  ///< Thermal adjustment applied to planet temperature

// Race biological and societal metric types
export using iq_t = Bounded<"iq", std::int32_t, 0,
                            220>;  ///< Race intelligence rating [0..220]
export using fighters_t =
    Bounded<"fighters", std::int32_t, 0,
            20>;  ///< Race military combat capability rating [0..20]
export using sexes_t = Bounded<"sexes", std::int32_t, 1,
                               53>;  ///< Number of reproductive sexes [1..53]
export using birthrate_t = double;   ///< Natural reproduction rate multiplier
export using mass_t = double;        ///< Biological mass per colonist unit
export using metabolism_t = double;  ///< Resource and food consumption rate
export using adventurism_t =
    double;  ///< Planetary colonization expansion drive

namespace numeric_detail {

template <typename T>
concept NumericIntegral =
    std::integral<T> && requires(T v) { std::saturate_cast<T>(v); };

template <NumericIntegral To>
[[nodiscard]] constexpr bool exceeds_integral_max(double whole) noexcept {
  static_assert(std::numeric_limits<double>::is_iec559 &&
                std::numeric_limits<double>::radix == 2);
  constexpr auto max_d = static_cast<double>(std::numeric_limits<To>::max());
  // When To has more value bits than double (e.g. int64_t: 63 > 53),
  // static_cast<double>(max()) rounds up to 2^digits, which is outside To.
  if constexpr (std::numeric_limits<To>::digits >
                std::numeric_limits<double>::digits) {
    return whole >= max_d;
  } else {
    return whole > max_d;
  }
}

template <NumericIntegral To>
[[nodiscard]] constexpr To saturate_whole(double whole) noexcept {
  constexpr auto min_d = static_cast<double>(std::numeric_limits<To>::min());
  if (whole <= min_d) {
    return std::numeric_limits<To>::min();
  }
  if (exceeds_integral_max<To>(whole)) {
    return std::numeric_limits<To>::max();
  }
  return static_cast<To>(whole);
}

template <NumericIntegral To>
[[nodiscard]] constexpr To checked_whole(double whole) {
  constexpr auto min_d = static_cast<double>(std::numeric_limits<To>::min());
  if (whole < min_d || exceeds_integral_max<To>(whole)) {
    throw std::out_of_range("Floating-point value out of integer range");
  }
  return static_cast<To>(whole);
}

}  // namespace numeric_detail

/// \brief Truncates a floating-point value toward zero and saturates it into
/// `[min, max]` of `To`. Throws `std::invalid_argument` on NaN.
export template <numeric_detail::NumericIntegral To>
[[nodiscard]] constexpr To saturate_trunc(double value) {
  if (std::isnan(value)) {
    throw std::invalid_argument("Cannot convert NaN to integer");
  }
  return numeric_detail::saturate_whole<To>(std::trunc(value));
}

/// \brief Truncates a floating-point value toward zero into `To`, throwing
/// `std::invalid_argument` on NaN and `std::out_of_range` if out of bounds.
export template <numeric_detail::NumericIntegral To>
[[nodiscard]] constexpr To checked_trunc(double value) {
  if (std::isnan(value)) {
    throw std::invalid_argument("Cannot convert NaN to integer");
  }
  return numeric_detail::checked_whole<To>(std::trunc(value));
}

/// \brief Rounds a floating-point value to nearest (halfway away from zero) and
/// saturates it into `[min, max]` of `To`. Throws `std::invalid_argument` on
/// NaN.
export template <numeric_detail::NumericIntegral To>
[[nodiscard]] constexpr To saturate_round(double value) {
  if (std::isnan(value)) {
    throw std::invalid_argument("Cannot convert NaN to integer");
  }
  return numeric_detail::saturate_whole<To>(std::round(value));
}

/// \brief Rounds a floating-point value to nearest (halfway away from zero)
/// into `To`, throwing `std::invalid_argument` on NaN and `std::out_of_range`
/// if out of bounds.
export template <numeric_detail::NumericIntegral To>
[[nodiscard]] constexpr To checked_round(double value) {
  if (std::isnan(value)) {
    throw std::invalid_argument("Cannot convert NaN to integer");
  }
  return numeric_detail::checked_whole<To>(std::round(value));
}
