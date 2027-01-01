// SPDX-License-Identifier: Apache-2.0

/// \file strong_id_test.cc
/// \brief Unit tests for strong ID type wrapper, formatting, and hashing
/// operations.

import gb.entities;
import test;
import std;

int main() {
  // Test basic construction
  player_t player1{1};
  player_t player2{2};

  test::expect_eq(player1.value, 1);
  test::expect_eq(player2.value, 2);

  // Test comparison
  test::expect_ne(player1, player2);
  test::expect_lt(player1, player2);
  test::expect_gt(player2, player1);

  // Test type safety - these types are distinct
  shipnum_t ship{42};
  starnum_t star{5};

  test::expect_eq(ship.value, 42);
  test::expect_eq(star.value, 5);

  // Test increment/decrement
  player_t p{10};
  ++p;
  test::expect_eq(p.value, 11);
  p++;
  test::expect_eq(p.value, 12);
  --p;
  test::expect_eq(p.value, 11);

  // Test dereferencing
  test::expect_eq(*p, 11);

  // Test formatting
  std::string output =
      std::format("Player: {}, Ship: {}, Star: {}\n", player1, ship, star);
  test::expect_false(output.empty());
  std::println(std::cout, "{}", output);

  // Test hash support (for use in unordered containers)
  std::unordered_map<player_t, std::string> player_names;
  player_names[player1] = "Alice";
  player_names[player2] = "Bob";

  test::expect_eq(player_names[player1], "Alice");
  test::expect_eq(player_names[player2], "Bob");

  // Test to_underlying and underlying_type_t
  static_assert(std::is_same_v<underlying_type_t<player_t>, int>);
  test::expect_eq(to_underlying(player1), 1);
  test::expect_eq(to_underlying(42), 42);

  // ---------------------------------------------------------------------------
  // Bounded<Tag, T, Min, Max> Tests
  // ---------------------------------------------------------------------------
  {
    using test_pct_t = Bounded<"test_pct", std::int32_t, 0, 100>;
    using signed_range_t = Bounded<"signed_range", std::int32_t, -50, 50>;
    using test_key_t = Bounded<"test_key", std::int32_t, 0, 100>;

    // Construction (fail-fast) and explicit clamping
    test_pct_t d_normal{50};
    test_pct_t d_underflow{0};
    test_pct_t d_negative = test_pct_t::clamped(-10);
    test_pct_t d_overflow = test_pct_t::clamped(150);

    test::expect_eq(d_normal.value(), 50);
    test::expect_eq(d_underflow.value(), 0);
    test::expect_eq(d_negative.value(), 0);
    test::expect_eq(d_overflow.value(), 100);
    test::expect_throws<std::out_of_range>([] { (void)test_pct_t{-10}; });
    test::expect_throws<std::out_of_range>([] { (void)test_pct_t{150}; });
    test::expect_eq(test_pct_t::min(), 0);
    test::expect_eq(test_pct_t::max(), 100);

    // Signed bounded test (including negative lower bound)
    signed_range_t s_normal{-25};
    signed_range_t s_below = signed_range_t::clamped(-80);
    signed_range_t s_over = signed_range_t::clamped(120);
    test::expect_eq(s_normal.value(), -25);
    test::expect_eq(s_below.value(), -50);
    test::expect_eq(s_over.value(), 50);
    test::expect_throws<std::out_of_range>([] { (void)signed_range_t{-80}; });
    test::expect_throws<std::out_of_range>([] { (void)signed_range_t{120}; });

    // Mutating arithmetic clamping
    test_pct_t d{90};
    d += 20;
    test::expect_eq(d.value(), 100);  // Clamped at 100
    d -= 150;
    test::expect_eq(d.value(), 0);  // Clamped at 0
    d += 10;
    d *= 5;
    test::expect_eq(d.value(), 50);
    d /= 2;
    test::expect_eq(d.value(), 25);

    // Increment / Decrement
    speed_t sp{8};
    ++sp;
    test::expect_eq(sp.value(), 9);
    ++sp;  // Saturated at Max (9)
    test::expect_eq(sp.value(), 9);
    --sp;
    test::expect_eq(sp.value(), 8);

    // Binary operators
    test_pct_t d2 = d + 30;
    test::expect_eq(d2.value(), 55);
    test_pct_t d3 = d - 100;
    test::expect_eq(d3.value(), 0);

    // Formatting & streaming
    std::string d_str = std::format("Bounded: {}", d2);
    test::expect_eq(d_str, "Bounded: 55");

    // Hash support
    std::unordered_map<test_key_t, std::string> key_map;
    test_key_t key{80};
    key_map[key] = "High";
    test::expect_eq(key_map[test_key_t{80}], "High");

    // Numeric limits
    test::expect_eq(std::numeric_limits<test_pct_t>::min().value(), 0);
    test::expect_eq(std::numeric_limits<test_pct_t>::max().value(), 100);

    // Bounded::values() range iteration
    static_assert(std::ranges::input_range<decltype(speed_t::values())>);
    static_assert(std::ranges::forward_range<decltype(speed_t::values())>);
    static_assert([]() constexpr {
      int count = 0;
      int expected = 0;
      for (const speed_t speed : speed_t::values()) {
        static_assert(std::same_as<decltype(speed), const speed_t>);
        if (speed.value() != expected++) return false;
        ++count;
      }
      return count == 10;
    }());

    std::vector<speed_t> speeds;
    for (const speed_t speed : speed_t::values()) {
      speeds.push_back(speed);
    }
    test::expect_eq(speeds.size(), 10);
    for (int i = 0; i <= 9; ++i) {
      test::expect_eq(speeds[i].value(), i);
    }

    // Edge case: Max == numeric_limits<uint8_t>::max() terminates without
    // overflow
    using u8max_t = Bounded<"u8max", std::uint8_t, 253, 255>;
    std::vector<std::uint8_t> u8_vals;
    for (const u8max_t val : u8max_t::values()) {
      u8_vals.push_back(val.value());
    }
    test::expect_eq(u8_vals.size(), 3);
    test::expect_eq(u8_vals[0], 253);
    test::expect_eq(u8_vals[1], 254);
    test::expect_eq(u8_vals[2], 255);
  }

  // ---------------------------------------------------------------------------
  // Modular<Tag, T, Mod> Tests (bearing_t & compass_octant_t)
  // ---------------------------------------------------------------------------
  {
    static_assert(
        std::same_as<bearing_t, Modular<"bearing", std::int32_t, 360>>);
    static_assert(std::same_as<compass_octant_t,
                               Modular<"compass_octant", std::int32_t, 8>>);
    static_assert(!std::same_as<bearing_t, compass_octant_t>);
    static_assert(!std::convertible_to<compass_octant_t, bearing_t>);
    static_assert(!std::convertible_to<bearing_t, compass_octant_t>);
    static_assert(std::same_as<radiation_t, Percentage>);

    // Construction wrapping (0..359)
    bearing_t b0{0};
    bearing_t b180{180};
    bearing_t b360{360};
    bearing_t b725{725};
    bearing_t b_neg{-10};
    bearing_t b_min{std::numeric_limits<std::int32_t>::min()};

    test::expect_eq(b0.value(), 0);
    test::expect_eq(b180.value(), 180);
    test::expect_eq(b360.value(), 0);     // 360 % 360 = 0
    test::expect_eq(b725.value(), 5);     // 725 % 360 = 5
    test::expect_eq(b_neg.value(), 350);  // (-10 + 360) % 360 = 350
    test::expect_eq(b_min.value(), 232);  // (-2147483648 mod 360) = 232
    test::expect_eq(bearing_t::modulus(), 360);

    // 8-way compass octant wrapping (0..7)
    test::expect_eq(compass_octant_t{0}, 0);
    test::expect_eq(compass_octant_t{8}, 0);
    test::expect_eq(compass_octant_t{-1}, 7);
    test::expect_eq(compass_octant_t{-9}, 7);
    test::expect_eq(compass_octant_t::modulus(), 8);

    // Mutating arithmetic wrapping
    bearing_t b{350};
    b += 20;
    test::expect_eq(b.value(), 10);  // (350 + 20) % 360 = 10
    b -= 30;
    test::expect_eq(b.value(), 340);  // (10 - 30 + 360) % 360 = 340

    // Increment / Decrement
    bearing_t b_edge{359};
    ++b_edge;
    test::expect_eq(b_edge.value(), 0);  // Wrapped from 359 to 0
    --b_edge;
    test::expect_eq(b_edge.value(), 359);  // Wrapped from 0 to 359

    // Formatting & streaming
    std::string b_str = std::format("Bearing: {} deg", b);
    test::expect_eq(b_str, "Bearing: 340 deg");

    // Hash support
    std::unordered_map<bearing_t, std::string> heading_map;
    heading_map[bearing_t{90}] = "East";
    test::expect_eq(heading_map[bearing_t{90}], "East");
  }

  // ---------------------------------------------------------------------------
  // Bounded & Modular Overflow, Default-Init, Comparison, and Factory Tests
  // ---------------------------------------------------------------------------
  {
    using i32_full_t = Bounded<"i32_full", std::int32_t,
                               std::numeric_limits<std::int32_t>::min(),
                               std::numeric_limits<std::int32_t>::max()>;
    using i64_full_t = Bounded<"i64_full", std::int64_t,
                               std::numeric_limits<std::int64_t>::min(),
                               std::numeric_limits<std::int64_t>::max()>;
    using u64_full_t = Bounded<"u64_full", std::uint64_t, 0,
                               std::numeric_limits<std::uint64_t>::max()>;
    using offset_t = Bounded<"offset", std::int32_t, -20, 40>;
    using wide_t = Bounded<"wide", std::int32_t, 0, 1000>;
    using unit_f_t = Bounded<"unit_f", float, 0.0f, 1.0f>;
    using full_f_t =
        Bounded<"full_f", float, -std::numeric_limits<float>::max(),
                std::numeric_limits<float>::max()>;

    // bool and character types are rejected as storage or operand types.
    constexpr auto can_try_from = []<typename U>() consteval {
      return requires(U v) { offset_t::try_from(v); };
    };
    constexpr auto can_clamped = []<typename U>() consteval {
      return requires(U v) { offset_t::clamped(v); };
    };
    static_assert(!can_try_from.template operator()<bool>());
    static_assert(!can_try_from.template operator()<char>());
    static_assert(!can_clamped.template operator()<bool>());
    static_assert(!can_clamped.template operator()<char>());
    static_assert(can_clamped.template operator()<std::int8_t>());
    static_assert(can_clamped.template operator()<double>());
    static_assert(noexcept(offset_t::clamped(1)));
    static_assert(!noexcept(offset_t::clamped(1.0)));
    static_assert(can_try_from.template operator()<std::int8_t>());
    static_assert(can_try_from.template operator()<double>());
    static_assert(!std::constructible_from<offset_t, bool>);
    static_assert(!std::constructible_from<offset_t, char>);
    static_assert(!std::convertible_to<speed_t, std::int32_t>);
    static_assert(!std::convertible_to<speed_t, bool>);
    static_assert(!std::convertible_to<speed_t, double>);
    static_assert(static_cast<std::int32_t>(speed_t{3}) == 3);
    []<typename B = offset_t, typename M = bearing_t>() consteval {
      static_assert(!requires(B b) { b.get(); });
      static_assert(!requires(M m) { m.get(); });
      static_assert(!requires(B b) { (void)b.value; });
      static_assert(!requires(M m) { (void)m.value; });
      static_assert(!requires(B b) { b.value_; });
      static_assert(!requires(M m) { m.value_; });
      static_assert(!requires { B::clamp_value(1); });
      static_assert(!requires(B b) { b == true; });
      static_assert(!requires(B b) { b + 'a'; });
    }();
    static_assert(std::numeric_limits<unit_f_t>::min().value() == 0.0f);
    static_assert(std::numeric_limits<unit_f_t>::max().value() == 1.0f);

    // to_underlying handles lvalue, const lvalue, and rvalue wrappers without
    // unwrapping unrelated .value() types like std::optional.
    speed_t mut_speed{4};
    const speed_t const_speed{5};
    bearing_t mut_bearing{90};
    const bearing_t const_bearing{180};
    test::expect_eq(to_underlying(mut_speed), 4);
    test::expect_eq(to_underlying(const_speed), 5);
    test::expect_eq(to_underlying(speed_t{6}), 6);
    test::expect_eq(to_underlying(mut_bearing), 90);
    test::expect_eq(to_underlying(const_bearing), 180);
    test::expect_eq(to_underlying(bearing_t{270}), 270);
    static_assert(std::same_as<decltype(to_underlying(std::optional<int>{42})),
                               std::optional<int>>);

    // Default construction initializes Bounded to Min and Modular to 0.
    test::expect_eq(offset_t{}.value(), -20);
    test::expect_eq(speed_t{}.value(), 0);
    test::expect_eq(bearing_t{}.value(), 0);

    // try_from(), clamped(), and as_double() across integral boundaries.
    constexpr auto i32_min = std::numeric_limits<std::int32_t>::min();
    constexpr auto i32_max = std::numeric_limits<std::int32_t>::max();
    constexpr auto i64_min = std::numeric_limits<std::int64_t>::min();
    constexpr auto i64_max = std::numeric_limits<std::int64_t>::max();
    constexpr auto u64_max = std::numeric_limits<std::uint64_t>::max();

    test::expect_false(offset_t::try_from(-21).has_value());
    test::expect_false(offset_t::try_from(41).has_value());
    test::expect_false(offset_t::try_from(u64_max).has_value());
    test::expect_false(offset_t::try_from(i64_min).has_value());
    const auto expect_some = [](const auto& opt, auto expected) {
      test::expect_true(opt.has_value());
      if (opt.has_value()) {
        test::expect_eq(opt->value(), expected);
      }
    };
    expect_some(offset_t::try_from(-20), -20);
    expect_some(offset_t::try_from(40u), 40);
    test::expect_eq(offset_t::clamped(i64_min).value(), -20);
    test::expect_eq(offset_t::clamped(u64_max).value(), 40);
    test::expect_eq(u64_full_t::clamped(-1).value(), 0u);
    test::expect_eq(u64_full_t::clamped(i64_min).value(), 0u);
    test::expect_false(u64_full_t::try_from(-1).has_value());
    test::expect_eq(offset_t{15}.as_double(), 15.0);
    test::expect_eq(bearing_t{270}.as_double(), 270.0);

    // Floating-point conversion: truncate toward zero, reject NaN, and handle
    // 2^63 / 2^64 rounding boundaries without cast-before-clamp UB.
    constexpr double nan_d = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf_d = std::numeric_limits<double>::infinity();
    test::expect_false(speed_t::try_from(nan_d).has_value());
    test::expect_false(speed_t::try_from(inf_d).has_value());
    test::expect_false(speed_t::try_from(-inf_d).has_value());
    test::expect_false(speed_t::try_from(-1.0).has_value());
    test::expect_false(speed_t::try_from(10.0).has_value());
    expect_some(speed_t::try_from(-0.9), 0);
    expect_some(speed_t::try_from(9.9), 9);
    test::expect_eq(speed_t::clamped(-inf_d).value(), 0);
    test::expect_eq(speed_t::clamped(inf_d).value(), 9);
    test::expect_eq(speed_t::clamped(1e300).value(), 9);
    test::expect_eq(speed_t::clamped(-1e300).value(), 0);
    test::expect_throws<std::invalid_argument>(
        [] { (void)speed_t::clamped(nan_d); });
    test::expect_throws<std::invalid_argument>([] { (void)speed_t{nan_d}; });
    test::expect_throws<std::out_of_range>([] { (void)speed_t{-1.0}; });
    test::expect_throws<std::out_of_range>([] { (void)speed_t{1e300}; });
    test::expect_throws<std::out_of_range>([] { (void)speed_t{99}; });
    test::expect_throws<std::out_of_range>([] { (void)i64_full_t{0x1p63}; });
    test::expect_throws<std::out_of_range>([] { (void)u64_full_t{0x1p64}; });
    test::expect_throws<std::out_of_range>([] { (void)full_f_t{1e300}; });
    test::expect_throws<std::invalid_argument>(
        [] { (void)unit_f_t{std::numeric_limits<float>::quiet_NaN()}; });

    test::expect_false(i64_full_t::try_from(0x1p63).has_value());
    test::expect_eq(i64_full_t::clamped(0x1p63).value(), i64_max);
    const double below_i64_cap = std::nextafter(0x1p63, 0.0);
    expect_some(i64_full_t::try_from(below_i64_cap),
                static_cast<std::int64_t>(below_i64_cap));
    expect_some(i64_full_t::try_from(-0x1p63), i64_min);
    test::expect_false(
        i64_full_t::try_from(std::nextafter(-0x1p63, -inf_d)).has_value());
    test::expect_eq(
        i64_full_t::clamped(std::nextafter(-0x1p63, -inf_d)).value(), i64_min);
    test::expect_false(u64_full_t::try_from(0x1p64).has_value());
    test::expect_eq(u64_full_t::clamped(0x1p64).value(), u64_max);

    // Floating-point Bounded storage guards double -> float overflow and NaN.
    test::expect_false(full_f_t::try_from(1e300).has_value());
    test::expect_eq(full_f_t::clamped(1e300).value(),
                    std::numeric_limits<float>::max());
    test::expect_false(unit_f_t::try_from(nan_d).has_value());
    test::expect_false(unit_f_t::try_from(2).has_value());
    test::expect_eq(unit_f_t::clamped(-5).value(), 0.0f);
    test::expect_eq(unit_f_t::clamped(5).value(), 1.0f);
    unit_f_t uf = unit_f_t::clamped(0.5f);
    uf += std::numeric_limits<float>::quiet_NaN();
    test::expect_eq(uf.value(), 0.5f);
    ++uf;
    test::expect_eq(uf.value(), 1.0f);
    --uf;
    test::expect_eq(uf.value(), 0.0f);

    // Signed saturating arithmetic and INT_MIN / -1 / divisor == 0.
    i32_full_t sat{i32_max};
    sat += 1;
    test::expect_eq(sat.value(), i32_max);
    sat *= 2;
    test::expect_eq(sat.value(), i32_max);
    sat = i32_full_t{i32_min};
    sat -= 1;
    test::expect_eq(sat.value(), i32_min);
    sat /= 0;
    test::expect_eq(sat.value(), i32_min);
    sat /= -1;
    test::expect_eq(sat.value(), i32_max);

    // Binary + / - with INT_MIN, wider integers, and symmetric U + Bounded.
    test::expect_eq((i64_full_t{0} - i64_min).value(), i64_max);
    test::expect_eq((i64_full_t{5} + i64_min).value(), i64_min + 5);
    test::expect_eq((i32_full_t{i32_min} + 3'000'000'000LL).value(),
                    852'516'352);
    test::expect_eq((speed_t{0} + (1LL << 32)).value(), 9);
    test::expect_eq((speed_t{9} - (1LL << 32)).value(), 0);
    test::expect_eq((100 + speed_t{5}).value(), 9);
    test::expect_eq((-2 + speed_t{5}).value(), 3);
    test::expect_eq((-100 + speed_t{5}).value(), 0);

    // Heterogeneous comparisons avoid narrowing and sign bugs.
    test::expect_false(wide_t{300} == std::int8_t{44});
    test::expect_true(wide_t{300} > std::int8_t{44});
    test::expect_false(offset_t{-1} ==
                       std::numeric_limits<std::uint32_t>::max());
    test::expect_true(offset_t{-1} < 0u);
    test::expect_true(wide_t{50} < u64_max);
    test::expect_true(i64_full_t{i64_max} < 0x1p63);
    test::expect_false(i64_full_t{i64_max} == 0x1p63);
    test::expect_true(i64_full_t{i64_max} > below_i64_cap);
    test::expect_true(speed_t{3} < 3.5);
    test::expect_false(speed_t{3} == 3.5);
    test::expect_true(speed_t{0} > -0.5);
    test::expect_false(speed_t{0} == nan_d);
    test::expect_false(unit_f_t::clamped(0.5f) == 0);
    test::expect_true(unit_f_t::clamped(0.5f) > 0);

    // Modular with Mod > max / 2, Mod == max, Mod == 1, and INT_MIN.
    using big_signed_mod_t = Modular<"big_s", std::int32_t, i32_max>;
    using big_unsigned_mod_t = Modular<"big_u", std::uint64_t, u64_max>;
    using trivial_mod_t = Modular<"mod1", std::int32_t, 1>;

    big_signed_mod_t ms{i32_max - 1};
    test::expect_eq(ms.value(), i32_max - 1);
    ++ms;
    test::expect_eq(ms.value(), 0);
    --ms;
    test::expect_eq(ms.value(), i32_max - 1);
    ms += i32_max - 1;
    test::expect_eq(ms.value(), i32_max - 2);
    ms = big_signed_mod_t{1};
    ms += i32_min;
    test::expect_eq(ms.value(), 0);
    ms -= i32_max - 1;
    test::expect_eq(ms.value(), 1);
    test::expect_eq(big_signed_mod_t{i32_min}.value(), i32_max - 1);

    big_unsigned_mod_t mu{u64_max - 1};
    mu += u64_max - 1;
    test::expect_eq(mu.value(), u64_max - 2);
    mu -= u64_max - 1;
    test::expect_eq(mu.value(), u64_max - 1);
    ++mu;
    test::expect_eq(mu.value(), 0u);

    trivial_mod_t m1{i32_min};
    test::expect_eq(m1.value(), 0);
    ++m1;
    test::expect_eq(m1.value(), 0);
    --m1;
    test::expect_eq(m1.value(), 0);
  }

  // ---------------------------------------------------------------------------
  // Compile-Time Dimensional & Enum-Index = delete("reason") Guardrails
  // ---------------------------------------------------------------------------
  []<typename Pct = Percentage, typename Temp = Temperature,
     typename PV = PlanetValues<int>, typename NV = NewsValues<int>,
     typename SV = SectorValues<int>, typename CV = ConditionValues> {
    // Percentage: scalar/mutating ops valid; dimensional ops between two
    // Percentages rejected.
    static_assert(requires(Pct a, Pct b) {
      a + 5;
      a - 5;
      a += 5;
      a -= 5;
      ++a;
      --a;
      a == b;
      a <=> b;
    });
    static_assert(!requires(Pct a, Pct b) { a + b; });
    static_assert(!requires(Pct a, Pct b) { a - b; });
    static_assert(!requires(Pct a, Pct b) { a * b; });
    static_assert(!requires(Pct a, Pct b) { a / b; });

    // Temperature: offset arithmetic & difference (`t1 - t2 -> temp_delta_t`)
    // valid; affine point +, *, / rejected.
    static_assert(requires(Temp a, Temp b, temp_delta_t delta) {
      { a - b } -> std::same_as<temp_delta_t>;
      { a + delta } -> std::same_as<Temperature>;
      { a - delta } -> std::same_as<Temperature>;
    });
    static_assert(!requires(Temp a, Temp b) { a + b; });
    static_assert(!requires(Temp a, Temp b) { a * b; });
    static_assert(!requires(Temp a, Temp b) { a / b; });

    // Enum-indexed tables: exact enum key required (mutable and const).
    static_assert(requires(PV& pv, const PV& cpv, PlanetType pt) {
      pv[pt];
      cpv[pt];
    });
    static_assert(!requires(PV& pv) { pv[0]; });
    static_assert(!requires(const PV& pv) { pv[0]; });
    static_assert(!requires(PV& pv, SectorType st) { pv[st]; });

    static_assert(requires(NV& nv, const NV& cnv, NewsType nt) {
      nv[nt];
      cnv[nt];
    });
    static_assert(!requires(NV& nv) { nv[0]; });
    static_assert(!requires(const NV& nv) { nv[0]; });
    static_assert(!requires(NV& nv, PlanetType pt) { nv[pt]; });

    static_assert(requires(SV& sv, const SV& csv, SectorType st) {
      sv[st];
      csv[st];
    });
    static_assert(!requires(SV& sv) { sv[0]; });
    static_assert(!requires(const SV& sv) { sv[0]; });
    static_assert(!requires(SV& sv, PlanetType pt) { sv[pt]; });

    static_assert(requires(CV& cv, const CV& ccv, AtmosphereConditions cond) {
      cv[cond];
      ccv[cond];
    });
    static_assert(!requires(CV& cv) { cv[0]; });
    static_assert(!requires(const CV& cv) { cv[0]; });
    static_assert(!requires(CV& cv, PlanetType pt) { cv[pt]; });
  }();

  std::println(std::cout, "All strong_id, bounded, and modular tests passed!");
  return 0;
}
