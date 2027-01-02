// SPDX-License-Identifier: Apache-2.0

/// \file shipfilter_test.cc
/// \brief Test ship filtering helper functions

import dallib;
import gb.entities;
import gb.services;
import test;
import std;

int main() {
  // Test parse_ship_selection
  {
    test::expect_eq(test::require_value(GB::parse_ship_selection("123")), 123);
    test::expect_eq(test::require_value(GB::parse_ship_selection("#456")), 456);
    test::expect_eq(test::require_value(GB::parse_ship_selection("##789")),
                    789);

    auto d = GB::parse_ship_selection("f");
    test::expect_false(d.has_value());

    auto e = GB::parse_ship_selection("*");
    test::expect_false(e.has_value());

    auto f = GB::parse_ship_selection("");
    test::expect_false(f.has_value());

    auto g = GB::parse_ship_selection("frd");
    test::expect_false(g.has_value());

    // Malformed, zero, high-bit, and out-of-range inputs must return nullopt
    // without throwing std::out_of_range or triggering signed-char UB
    test::expect_false(
        GB::parse_ship_selection("#99999999999999999999").has_value());
    test::expect_false(
        GB::parse_ship_selection("99999999999999999999").has_value());
    test::expect_false(GB::parse_ship_selection("#12abc").has_value());
    test::expect_false(GB::parse_ship_selection("12abc").has_value());
    test::expect_false(GB::parse_ship_selection("#0").has_value());
    test::expect_false(GB::parse_ship_selection("#").has_value());
    test::expect_false(GB::parse_ship_selection("\xff").has_value());
  }

  // Test is_ship_number_filter
  {
    test::expect_true(GB::is_ship_number_filter("#123"));
    test::expect_true(GB::is_ship_number_filter("#456"));
    test::expect_false(GB::is_ship_number_filter(
        "123"));  // Without '#', it's a ship type filter
    test::expect_false(GB::is_ship_number_filter("f"));
    test::expect_false(GB::is_ship_number_filter("*"));
    test::expect_false(GB::is_ship_number_filter(""));
    test::expect_false(GB::is_ship_number_filter("frd"));
  }

  // Test ship_matches_filter with actual ships
  {
    Database db(":memory:");
    initialize_schema(db);
    EntityManager em(db);

    // Create test ships
    auto pod_ptr = ShipFactory::create_from_template(
        ShipType::STYPE_POD, Recipient{player_t{2}, Race::leader_id});
    pod_ptr->set_number(1);
    const Ship& pod = *pod_ptr;

    auto destroyer_ptr = ShipFactory::create_from_template(
        ShipType::STYPE_DESTROYER, Recipient{player_t{2}, Race::leader_id});
    destroyer_ptr->set_number(2);
    const Ship& destroyer = *destroyer_ptr;

    auto fighter_ptr = ShipFactory::create_from_template(
        ShipType::STYPE_FIGHTER, Recipient{player_t{2}, Race::leader_id});
    fighter_ptr->set_number(3);
    const Ship& fighter = *fighter_ptr;

    // Test single ship type filter
    std::println(std::cout, "Testing pod: type={}, type_letter='{}'",
                 static_cast<int>(pod.type()), pod.type_letter());
    std::println(std::cout, "Filter 'p' matches pod: {}",
                 GB::ship_matches_filter("p", pod));
    test::expect_true(GB::ship_matches_filter("p", pod));
    test::expect_false(GB::ship_matches_filter("p", destroyer));
    test::expect_false(GB::ship_matches_filter("p", fighter));

    // Test multi-ship type filter (p=pod, d=destroyer)
    test::expect_true(GB::ship_matches_filter("pd", pod));
    test::expect_true(GB::ship_matches_filter("pd", destroyer));
    test::expect_false(GB::ship_matches_filter("pd", fighter));

    test::expect_true(GB::ship_matches_filter("fdp", pod));
    test::expect_true(GB::ship_matches_filter("fdp", destroyer));
    test::expect_true(GB::ship_matches_filter("fdp", fighter));

    // Test wildcard filter
    test::expect_true(GB::ship_matches_filter("*", pod));
    test::expect_true(GB::ship_matches_filter("*", destroyer));
    test::expect_true(GB::ship_matches_filter("*", fighter));

    // Test ship number filter - now checks if specific ship number matches
    test::expect_true(GB::ship_matches_filter("#1", pod));  // pod is ship #1
    test::expect_false(
        GB::ship_matches_filter("#1", destroyer));  // destroyer is ship #2
    test::expect_true(
        GB::ship_matches_filter("#2", destroyer));  // destroyer is ship #2
    test::expect_false(
        GB::ship_matches_filter("#123", pod));  // no ship #123 in this set

    // Numeric strings WITHOUT '#' are treated as ship type filters
    // They look for ships with type letters matching the digits
    test::expect_false(GB::ship_matches_filter(
        "123", pod));  // pod is 'p', not '1', '2', or '3'

    // Test empty filter
    test::expect_false(GB::ship_matches_filter("", pod));
    test::expect_false(GB::ship_matches_filter("", destroyer));
  }

  std::println(std::cout, "All shipfilter tests passed!");
  return 0;
}
