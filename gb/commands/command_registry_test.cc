// SPDX-License-Identifier: Apache-2.0

/// \file command_registry_test.cc
/// \brief Unit tests for command registry invariants and descriptor validation

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

bool dummy_handler(GB::commands::CommandArgs, GameObj&) {
  return true;
}

void test_live_registry_integrity() {
  const auto& registry = GB::commands::get_command_registry();
  std::set<std::string_view> seen_keys;

  for (const auto [key, desc_ptr] : registry) {
    test::expect_ne(desc_ptr, nullptr);
    const auto& desc = *desc_ptr;

    // 1. Validate descriptor invariants
    std::string error;
    bool valid = GB::commands::validate_command_descriptor(desc, &error);
    test::expect_true(valid, error);

    // 2. Key must match either primary name or an alias
    bool matches_name = (key == desc.name);
    bool matches_alias = false;
    for (const auto& alias : desc.aliases) {
      if (key == alias) {
        matches_alias = true;
        break;
      }
    }
    test::expect_true(matches_name || matches_alias,
                      "Key must match name or alias");

    // 3. No duplicate keys
    test::expect_false(seen_keys.contains(key),
                       "Duplicate key in command registry");
    seen_keys.insert(key);

    // 4. Lookup by key returns the exact same descriptor pointer
    test::expect_eq(GB::commands::find_command_descriptor(key), desc_ptr);
  }
  test::expect_ne(GB::commands::find_command_descriptor("treasury"), nullptr);
  test::expect_eq(GB::commands::find_command_descriptor("bid") != nullptr,
                  MARKET);
  test::expect_eq(GB::commands::find_command_descriptor("sell") != nullptr,
                  MARKET);
  test::expect_eq(GB::commands::find_command_descriptor("vote") != nullptr,
                  VOTING);
}

void test_find_command_descriptor_not_found() {
  test::expect_eq(GB::commands::find_command_descriptor("nonexistent_cmd_xyz"),
                  nullptr);
  test::expect_eq(GB::commands::find_command_descriptor("client_survey"),
                  nullptr);
  test::expect_eq(GB::commands::find_command_descriptor(""), nullptr);
}

void test_descriptor_validation_invariants() {
  // 1. Valid descriptor
  GB::commands::CommandDescriptor valid_desc{
      .name = "test_cmd",
      .roles = {.no_guests = true},
      .scopes = GB::commands::AllowedScopes::planet_only(),
      .ap = GB::commands::APCost::fixed_star(1),
      .min_args = 2,
      .syntax = "test_cmd <arg>",
      .description = "Test description",
      .handler = &dummy_handler,
  };
  std::string error;
  test::expect_true(
      GB::commands::validate_command_descriptor(valid_desc, &error));
  test::expect_true(error.empty());

  // 2. Empty name
  auto empty_name_desc = valid_desc;
  empty_name_desc.name = "";
  test::expect_false(
      GB::commands::validate_command_descriptor(empty_name_desc, &error));
  test::expect_contains(error, "must not be empty");

  // 3. Null handler
  auto null_handler_desc = valid_desc;
  null_handler_desc.handler = nullptr;
  test::expect_false(
      GB::commands::validate_command_descriptor(null_handler_desc, &error));
  test::expect_contains(error, "has null handler");

  // 4. Zero scopes
  auto zero_scopes_desc = valid_desc;
  zero_scopes_desc.scopes = {};
  test::expect_false(
      GB::commands::validate_command_descriptor(zero_scopes_desc, &error));
  test::expect_contains(error, "must allow at least one scope level");

  // 5. Missing syntax when min_args > 1
  auto missing_syntax_desc = valid_desc;
  missing_syntax_desc.min_args = 2;
  missing_syntax_desc.syntax = "";
  test::expect_false(
      GB::commands::validate_command_descriptor(missing_syntax_desc, &error));
  test::expect_contains(error, "requires arguments");
  test::expect_contains(error, "syntax string");

  // Syntax is optional when min_args <= 1 and max_args is unset
  auto single_arg_desc = valid_desc;
  single_arg_desc.min_args = 1;
  single_arg_desc.syntax = "";
  test::expect_true(
      GB::commands::validate_command_descriptor(single_arg_desc, &error));

  // 5b. max_args validation: valid range, max_args < min_args, and empty syntax
  auto bounded_desc = valid_desc;
  bounded_desc.max_args = 3;
  test::expect_true(
      GB::commands::validate_command_descriptor(bounded_desc, &error));

  auto inverted_bounds_desc = valid_desc;
  inverted_bounds_desc.max_args = 1;
  test::expect_false(
      GB::commands::validate_command_descriptor(inverted_bounds_desc, &error));
  test::expect_contains(error, "max_args (1) less than min_args (2)");
  test::expect_false(
      GB::commands::validate_command_descriptor(inverted_bounds_desc));

  auto max_without_syntax_desc = single_arg_desc;
  max_without_syntax_desc.max_args = 1;
  test::expect_false(GB::commands::validate_command_descriptor(
      max_without_syntax_desc, &error));
  test::expect_contains(error, "specifies max_args (1) but provides no syntax");
  test::expect_false(
      GB::commands::validate_command_descriptor(max_without_syntax_desc));

  // 6. Fixed AP with 0 amount
  auto zero_fixed_star_desc = valid_desc;
  zero_fixed_star_desc.ap = {GB::commands::APModel::FixedStar, 0};
  test::expect_false(
      GB::commands::validate_command_descriptor(zero_fixed_star_desc, &error));
  test::expect_contains(error, "fixed AP model but declares 0 AP cost");

  auto zero_fixed_univ_desc = valid_desc;
  zero_fixed_univ_desc.ap = {GB::commands::APModel::FixedUniv, 0};
  test::expect_false(
      GB::commands::validate_command_descriptor(zero_fixed_univ_desc, &error));
  test::expect_contains(error, "fixed AP model but declares 0 AP cost");

  // 7. Free / Dynamic AP with non-zero amount
  auto non_zero_free_desc = valid_desc;
  non_zero_free_desc.ap = {GB::commands::APModel::Free, 5};
  test::expect_false(
      GB::commands::validate_command_descriptor(non_zero_free_desc, &error));
  test::expect_contains(
      error, "Free or Dynamic AP model but declares non-zero amount");

  auto non_zero_dyn_desc = valid_desc;
  non_zero_dyn_desc.ap = {GB::commands::APModel::Dynamic, 5};
  test::expect_false(
      GB::commands::validate_command_descriptor(non_zero_dyn_desc, &error));
  test::expect_contains(
      error, "Free or Dynamic AP model but declares non-zero amount");
}

void test_command_spec_utilities() {
  using GB::commands::AllowedScopes;
  using GB::commands::APCost;
  using GB::commands::APModel;

  // 1. Test AllowedScopes presets and allows()
  auto any_scopes = AllowedScopes::any();
  test::expect_true(any_scopes.allows(ScopeLevel::LEVEL_UNIV));
  test::expect_true(any_scopes.allows(ScopeLevel::LEVEL_STAR));
  test::expect_true(any_scopes.allows(ScopeLevel::LEVEL_PLAN));
  test::expect_true(any_scopes.allows(ScopeLevel::LEVEL_SHIP));

  auto plan_or_ship = AllowedScopes::planet_or_ship();
  test::expect_false(plan_or_ship.allows(ScopeLevel::LEVEL_UNIV));
  test::expect_false(plan_or_ship.allows(ScopeLevel::LEVEL_STAR));
  test::expect_true(plan_or_ship.allows(ScopeLevel::LEVEL_PLAN));
  test::expect_true(plan_or_ship.allows(ScopeLevel::LEVEL_SHIP));

  auto plan_only = AllowedScopes::planet_only();
  test::expect_false(plan_only.allows(ScopeLevel::LEVEL_UNIV));
  test::expect_false(plan_only.allows(ScopeLevel::LEVEL_STAR));
  test::expect_true(plan_only.allows(ScopeLevel::LEVEL_PLAN));
  test::expect_false(plan_only.allows(ScopeLevel::LEVEL_SHIP));

  auto ship_only = AllowedScopes::ship_only();
  test::expect_false(ship_only.allows(ScopeLevel::LEVEL_UNIV));
  test::expect_false(ship_only.allows(ScopeLevel::LEVEL_STAR));
  test::expect_false(ship_only.allows(ScopeLevel::LEVEL_PLAN));
  test::expect_true(ship_only.allows(ScopeLevel::LEVEL_SHIP));

  auto star_only = AllowedScopes::star_only();
  test::expect_false(star_only.allows(ScopeLevel::LEVEL_UNIV));
  test::expect_true(star_only.allows(ScopeLevel::LEVEL_STAR));
  test::expect_false(star_only.allows(ScopeLevel::LEVEL_PLAN));
  test::expect_false(star_only.allows(ScopeLevel::LEVEL_SHIP));

  auto star_or_univ = AllowedScopes::star_or_univ();
  test::expect_true(star_or_univ.allows(ScopeLevel::LEVEL_UNIV));
  test::expect_true(star_or_univ.allows(ScopeLevel::LEVEL_STAR));
  test::expect_false(star_or_univ.allows(ScopeLevel::LEVEL_PLAN));
  test::expect_false(star_or_univ.allows(ScopeLevel::LEVEL_SHIP));

  auto non_univ = AllowedScopes::non_universe();
  test::expect_false(non_univ.allows(ScopeLevel::LEVEL_UNIV));
  test::expect_true(non_univ.allows(ScopeLevel::LEVEL_STAR));
  test::expect_true(non_univ.allows(ScopeLevel::LEVEL_PLAN));
  test::expect_true(non_univ.allows(ScopeLevel::LEVEL_SHIP));

  // 2. Test APCost helpers
  auto free_ap = APCost::free();
  test::expect_eq(free_ap.model, APModel::Free);
  test::expect_eq(free_ap.amount, 0);

  auto star_ap = APCost::fixed_star(5);
  test::expect_eq(star_ap.model, APModel::FixedStar);
  test::expect_eq(star_ap.amount, 5);

  auto univ_ap = APCost::fixed_univ(10);
  test::expect_eq(univ_ap.model, APModel::FixedUniv);
  test::expect_eq(univ_ap.amount, 10);
  test::expect_true(univ_ap.is_fixed());

  auto star_or_univ_ap = APCost::fixed_star_or_univ(3);
  test::expect_eq(star_or_univ_ap.model, APModel::FixedStarOrUniv);
  test::expect_eq(star_or_univ_ap.amount, 3);
  test::expect_true(star_or_univ_ap.is_fixed());

  auto dyn_ap = APCost::dynamic();
  test::expect_eq(dyn_ap.model, APModel::Dynamic);
  test::expect_eq(dyn_ap.amount, 0);
  test::expect_false(dyn_ap.is_fixed());

  // 3. StaticAliasList accepts named lvalue arrays and empty {}, rejecting
  //    braced initializer_lists, rvalue arrays, spans, and vectors.
  using GB::commands::CommandDescriptor;
  using GB::commands::StaticAliasList;
  static_assert(std::is_default_constructible_v<StaticAliasList>);
  static_assert(std::is_trivially_copyable_v<StaticAliasList>);
  static_assert(
      std::is_constructible_v<StaticAliasList, const std::string_view(&)[2]>);
  static_assert(
      std::is_constructible_v<StaticAliasList, std::string_view(&)[2]>);
  static_assert(
      std::is_constructible_v<StaticAliasList,
                              const std::array<std::string_view, 2>&>);
  static_assert(std::is_constructible_v<StaticAliasList,
                                        std::array<std::string_view, 2>&>);
  static_assert(
      !std::is_constructible_v<StaticAliasList,
                               std::initializer_list<std::string_view>>);
  static_assert(!std::is_convertible_v<std::initializer_list<std::string_view>,
                                       StaticAliasList>);
  static_assert(
      !std::is_constructible_v<StaticAliasList, const std::string_view(&&)[2]>);
  static_assert(
      !std::is_constructible_v<StaticAliasList, std::string_view(&&)[2]>);
  static_assert(!std::is_constructible_v<StaticAliasList,
                                         std::array<std::string_view, 2>&&>);
  static_assert(
      !std::is_constructible_v<StaticAliasList,
                               const std::array<std::string_view, 2>&&>);
  static_assert(!std::is_constructible_v<StaticAliasList,
                                         std::span<const std::string_view>>);
  static_assert(!std::is_constructible_v<StaticAliasList,
                                         const std::vector<std::string_view>&>);

  constexpr CommandDescriptor empty_desc{.name = "empty", .aliases = {}};
  static_assert(empty_desc.aliases.empty());
  static_assert(empty_desc.aliases.data() == nullptr);

  static constexpr std::string_view c_aliases[] = {"alpha", "beta"};
  static constexpr std::array<std::string_view, 1> std_aliases{"gamma"};
  constexpr CommandDescriptor c_desc{.name = "c", .aliases = c_aliases};
  constexpr CommandDescriptor std_desc{.name = "s", .aliases = std_aliases};
  static_assert(c_desc.aliases.size() == 2);
  static_assert(c_desc.aliases.as_span()[0] == "alpha");
  static_assert(c_desc.aliases.as_span()[1] == "beta");
  static_assert(std_desc.aliases.size() == 1);
  static_assert(*std_desc.aliases.begin() == "gamma");
  static_assert(std_desc.aliases.end() - std_desc.aliases.begin() == 1);
  test::expect_eq(c_desc.aliases.size(), 2u);
  test::expect_eq(std_desc.aliases.size(), 1u);
}

}  // namespace

int main() {
  test_live_registry_integrity();
  test_find_command_descriptor_not_found();
  test_descriptor_validation_invariants();
  test_command_spec_utilities();

  std::println(std::cout, "✓ command_registry_test passed!");
  return 0;
}
