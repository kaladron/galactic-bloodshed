// SPDX-License-Identifier: Apache-2.0

/// \file arg_parser_test.cc
/// \brief Unit tests for ArgCursor and typed command argument parsers.

import commands;
import gb.entities;
import test;
import std;

namespace {

using GB::commands::ArgCursor;
using GB::commands::parse_non_negative;
using GB::commands::parse_percentage;
using GB::commands::parse_positive;

consteval bool test_consteval_parsers_and_cursor() {
  if (parse_percentage("0") != Percentage{0} ||
      parse_percentage("100") != Percentage{100} ||
      parse_percentage("-1").has_value() ||
      parse_percentage("101").has_value() ||
      parse_percentage("abc").has_value()) {
    return false;
  }

  if (parse_positive<int>("42") != 42 || parse_positive<int>("0").has_value() ||
      parse_positive<int>("-1").has_value() ||
      parse_positive<std::int64_t>("9000000000") != 9'000'000'000LL ||
      parse_positive<std::uint32_t>("7") != 7U ||
      parse_positive<std::uint32_t>("0").has_value()) {
    return false;
  }

  if (parse_non_negative<int>("0") != 0 ||
      parse_non_negative<int>("-1").has_value() ||
      parse_non_negative<std::int64_t>("500") != 500LL ||
      parse_non_negative<std::int64_t>("-5").has_value()) {
    return false;
  }

  ArgCursor cursor{"  cmd\talpha  beta \r\n"};
  if (cursor.exhausted() || cursor.peek() != "cmd" || cursor.next() != "cmd" ||
      cursor.peek() != "alpha" || cursor.count_up_to(5) != 2 ||
      cursor.count_up_to(1) != 1 || !cursor.has_at_least(2) ||
      cursor.has_at_least(3)) {
    return false;
  }
  ArgCursor tail{cursor};
  if (!(tail.accept("alpha") && !tail.accept("nope") && tail.accept("beta") &&
        !tail.accept("beta") && !tail.next().has_value() &&
        !tail.peek().has_value() && tail.exhausted() &&
        tail.rest_text().empty())) {
    return false;
  }
  ArgCursor msg_cursor{"  hello   world \t \n"};
  return msg_cursor.rest_text() == "hello   world" && msg_cursor.exhausted();
}
static_assert(test_consteval_parsers_and_cursor());

void test_arg_cursor() {
  for (const std::string_view blank : {"", "   ", " \t\r\n\v\f"}) {
    ArgCursor empty_cursor{blank};
    test::expect_true(empty_cursor.exhausted());
    test::expect_eq(empty_cursor.count_up_to(3), std::size_t{0});
    test::expect_false(empty_cursor.has_at_least(1));
    test::expect_false(empty_cursor.peek().has_value());
    test::expect_false(empty_cursor.next().has_value());
    test::expect_true(empty_cursor.rest_text().empty());
  }

  ArgCursor args{"\torder   #12  speed\v5\f"};
  test::expect_false(args.exhausted());
  test::expect_eq(args.count_up_to(10), std::size_t{4});
  test::expect_eq(args.count_up_to(2), std::size_t{2});
  test::expect_true(args.has_at_least(4));
  test::expect_false(args.has_at_least(5));
  test::expect_eq(args.peek(), std::optional<std::string_view>{"order"});
  test::expect_eq(args.next(), std::optional<std::string_view>{"order"});
  test::expect_eq(args.peek(), std::optional<std::string_view>{"#12"});
  test::expect_eq(args.next(), std::optional<std::string_view>{"#12"});

  ArgCursor sub{args};
  test::expect_eq(sub.count_up_to(5), std::size_t{2});
  test::expect_false(sub.accept("beta"));
  test::expect_true(sub.accept("speed"));
  test::expect_eq(sub.count_up_to(5), std::size_t{1});
  test::expect_true(sub.accept("5"));
  test::expect_false(sub.accept("5"));
  test::expect_true(sub.exhausted());
  test::expect_false(sub.next().has_value());

  // rest_text() preserves internal spacing and trims leading & trailing ASCII
  // whitespace without allocating.
  ArgCursor prose{"send 2  Hello  world!\t \r\n"};
  test::expect_eq(prose.next(), std::optional<std::string_view>{"send"});
  test::expect_eq(prose.next(), std::optional<std::string_view>{"2"});
  test::expect_eq(prose.rest_text(), std::string_view{"Hello  world!"});
  test::expect_true(prose.exhausted());
  test::expect_true(prose.rest_text().empty());
}

void test_parse_percentage() {
  test::expect_eq(parse_percentage("0"), std::optional<Percentage>{0});
  test::expect_eq(parse_percentage("50"), std::optional<Percentage>{50});
  test::expect_eq(parse_percentage("100"), std::optional<Percentage>{100});

  for (const std::string_view bad : {"-1", "101", "", "abc", "50abc", "+50",
                                     " 50", "99999999999999999999"}) {
    test::expect_false(parse_percentage(bad).has_value());
  }
}

void test_parse_positive_and_non_negative() {
  test::expect_eq(parse_positive<int>("1"), std::optional<int>{1});
  test::expect_eq(parse_positive<int>("42"), std::optional<int>{42});
  test::expect_eq(parse_positive<int>("2147483647"),
                  std::optional<int>{std::numeric_limits<int>::max()});
  for (const std::string_view bad :
       {"", "abc", "1abc", "-1", "0", "2147483648"}) {
    test::expect_false(parse_positive<int>(bad).has_value());
  }

  test::expect_eq(parse_positive<std::int64_t>("1"),
                  std::optional<std::int64_t>{1});
  test::expect_eq(
      parse_positive<std::int64_t>("9223372036854775807"),
      std::optional<std::int64_t>{std::numeric_limits<std::int64_t>::max()});
  for (const std::string_view bad :
       {"", "abc", "-1", "0", "9223372036854775808"}) {
    test::expect_false(parse_positive<std::int64_t>(bad).has_value());
  }

  test::expect_eq(parse_positive<std::uint32_t>("1"),
                  std::optional<std::uint32_t>{1U});
  for (const std::string_view bad : {"", "abc", "-1", "0", "4294967296"}) {
    test::expect_false(parse_positive<std::uint32_t>(bad).has_value());
  }

  test::expect_eq(parse_non_negative<int>("0"), std::optional<int>{0});
  test::expect_eq(parse_non_negative<int>("7"), std::optional<int>{7});
  for (const std::string_view bad : {"", "abc", "-1", "2147483648"}) {
    test::expect_false(parse_non_negative<int>(bad).has_value());
  }

  test::expect_eq(parse_non_negative<std::int64_t>("0"),
                  std::optional<std::int64_t>{0});
  test::expect_eq(parse_non_negative<std::int64_t>("500"),
                  std::optional<std::int64_t>{500});
  for (const std::string_view bad : {"", "abc", "-1", "9223372036854775808"}) {
    test::expect_false(parse_non_negative<std::int64_t>(bad).has_value());
  }
}

}  // namespace

int main() {
  test_arg_cursor();
  test_parse_percentage();
  test_parse_positive_and_non_negative();

  std::println(std::cout, "✓ arg_parser_test passed!");
  return 0;
}
