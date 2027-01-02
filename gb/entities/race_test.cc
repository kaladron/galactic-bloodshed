// SPDX-License-Identifier: Apache-2.0

/// \file race_test.cc
/// \brief Unit tests for Race and block entity member functions and diplomatic
/// bitmaps.

import gb.entities;
import test;
import std;

// Compile-time invariants for pure-aggregate structs & encapsulated wrappers
static_assert(std::is_aggregate_v<power_struct>);
static_assert(std::is_aggregate_v<block_struct>);
static_assert(!std::constructible_from<Power, power_struct>);
static_assert(std::constructible_from<Power, player_t>);
static_assert(!std::constructible_from<Block, block_struct>);
static_assert(std::constructible_from<Block, player_t>);
static_assert(std::constructible_from<Block, player_t, std::string_view>);
template <typename T>
concept has_raw_struct_getter = requires(const T& v) { v.get_struct(); } ||
                                requires(const T& v) { v.to_struct(); };
static_assert(!has_raw_struct_getter<Power>);
static_assert(!has_raw_struct_getter<Block>);

static_assert(!std::is_reference_v<decltype(std::declval<Power&>().troops())>);
static_assert(!std::is_reference_v<decltype(std::declval<Power&>().popn())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Power&>().resource())>);
static_assert(!std::is_reference_v<decltype(std::declval<Power&>().fuel())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Power&>().destruct())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Power&>().ships_owned())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Power&>().planets_owned())>);
static_assert(!std::is_reference_v<decltype(std::declval<Power&>().money())>);

static_assert(
    std::is_const_v<
        std::remove_reference_t<decltype(std::declval<Block&>().name())>>);
static_assert(
    std::is_const_v<
        std::remove_reference_t<decltype(std::declval<Block&>().motto())>>);
static_assert(
    std::is_const_v<
        std::remove_reference_t<decltype(std::declval<Block&>().invited())>>);
static_assert(
    std::is_const_v<
        std::remove_reference_t<decltype(std::declval<Block&>().pledged())>>);
static_assert(!std::is_reference_v<decltype(std::declval<Block&>().members())>);
static_assert(!std::is_reference_v<decltype(std::declval<Block&>().popn())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Block&>().resource())>);
static_assert(!std::is_reference_v<decltype(std::declval<Block&>().fuel())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Block&>().destruct())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Block&>().ships_owned())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Block&>().systems_owned())>);
static_assert(!std::is_reference_v<decltype(std::declval<Block&>().VPs())>);
static_assert(!std::is_reference_v<decltype(std::declval<Block&>().money())>);

static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().default_level())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().default_star())>);
static_assert(!std::is_reference_v<
              decltype(std::declval<Race::gov&>().default_planet())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().income())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().maintain())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().cost_tech())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().cost_market())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().profit_market())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().total_income())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().total_costs())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<Race::gov&>().money())>);
static_assert(!std::is_reference_v<
              decltype(std::declval<const Race&>().total_treasury())>);
static_assert(std::is_const_v<std::remove_reference_t<
                  decltype(std::declval<const Race&>().translations())>>);
static_assert(std::is_const_v<std::remove_reference_t<
                  decltype(std::declval<const Race&>().allied_players())>>);
static_assert(std::is_const_v<std::remove_reference_t<
                  decltype(std::declval<const Race&>().at_war_players())>>);
static_assert(!std::is_reference_v<
              decltype(std::declval<const Race&>().controlled_planets())>);
static_assert(!std::is_reference_v<
              decltype(std::declval<const Race&>().victory_turns())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().turn())>);
static_assert(!std::is_reference_v<
              decltype(std::declval<const Race&>().victory_score())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().votes())>);
static_assert(!std::is_reference_v<
              decltype(std::declval<const Race&>().planet_points())>);
static_assert(std::is_const_v<std::remove_reference_t<
                  decltype(std::declval<const Race&>().discoveries())>>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().dissolved())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().metamorph())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().gov_ship())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().role())>);
static_assert(!std::is_reference_v<
              decltype(std::declval<const Race&>().is_deity_race())>);
static_assert([]<typename R = Race>() {
  return !requires(const R& r) { r.god(); };
}());
static_assert(Race::leader_id == leader_governor_id);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().guest())>);
static_assert(std::is_const_v<std::remove_reference_t<
                  decltype(std::declval<const Race&>().password())>>);
static_assert(
    std::is_const_v<
        std::remove_reference_t<decltype(std::declval<const Race&>().info())>>);
static_assert(std::is_const_v<std::remove_reference_t<
                  decltype(std::declval<const Race&>().motto())>>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().absorb())>);
static_assert(!std::is_reference_v<
              decltype(std::declval<const Race&>().collective_iq())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().pods())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().fighters())>);
static_assert(!std::is_reference_v<decltype(std::declval<const Race&>().iq())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().iq_limit())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().number_sexes())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().fertilize())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().likesbest())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().adventurism())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().birthrate())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().mass())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().metabolism())>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().temp())>);
static_assert(std::is_const_v<std::remove_reference_t<
                  decltype(std::declval<const Race&>().conditions())>>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().conditions(
        AtmosphereConditions::OXYGEN))>);
static_assert(std::is_const_v<std::remove_reference_t<
                  decltype(std::declval<const Race&>().likes())>>);
static_assert(!std::is_reference_v<
              decltype(std::declval<const Race&>().sector_compatibility(
                  SectorType::SEC_LAND))>);
static_assert(
    !std::is_reference_v<decltype(std::declval<const Race&>().player_id())>);
static_assert(
    std::is_const_v<
        std::remove_reference_t<decltype(std::declval<const Race&>().name())>>);
static_assert(std::is_aggregate_v<race_gov_struct>);
static_assert(std::is_aggregate_v<race_struct>);

int main() {
  std::println(std::cout, "Running Race entity unit tests...\n");

  // Race player_id validation and conflict checks
  std::println(std::cout, "Race player_id invariants...");
  {
    Race race{};
    test::expect_eq(race.player_id(), player_t{0});
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_player_id(player_t{0}); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_player_id(player_t{-1}); });
    test::expect_eq(race.player_id(), player_t{0});

    race.set_player_id(player_t{1});
    test::expect_eq(race.player_id(), player_t{1});

    race.declare_alliance_with(player_t{2});
    race.declare_war_on(player_t{3});
    race.set_translation(player_t{4}, 50);
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_player_id(player_t{2}); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_player_id(player_t{3}); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_player_id(player_t{4}); });
    test::expect_eq(race.player_id(), player_t{1});
    std::println(std::cout, "  ✓ Race player_id invariants verified");
  }

  // Race name accessor and mutator
  std::println(std::cout, "Race name() and set_name()...");
  {
    Race race{};
    test::expect_true(race.name().empty());
    race.set_name("Terrans");
    test::expect_eq(race.name(), "Terrans");
    race.set_name("United Terrans");
    test::expect_eq(race.name(), "United Terrans");
    race.set_name("");
    test::expect_true(race.name().empty());
    std::println(std::cout, "  ✓ Race name accessors verified");
  }

  // Race alliance methods
  std::println(std::cout, "Race diplomatic alliance methods...");
  {
    Race race{};
    race.set_player_id(2);

    test::expect_false(race.is_allied_with(player_t{3}));
    test::expect_false(race.is_allied_with(player_t{4}));

    race.declare_alliance_with(player_t{3});
    test::expect_true(race.is_allied_with(player_t{3}));
    test::expect_false(race.is_allied_with(player_t{4}));

    race.declare_alliance_with(player_t{4});
    test::expect_true(race.is_allied_with(player_t{3}));
    test::expect_true(race.is_allied_with(player_t{4}));

    race.rescind_alliance_with(player_t{3});
    test::expect_false(race.is_allied_with(player_t{3}));
    test::expect_true(race.is_allied_with(player_t{4}));
    std::println(std::cout, "  ✓ Race alliance methods work as expected");
  }

  // Race war methods
  std::println(std::cout, "Race diplomatic war methods...");
  {
    Race race{};
    race.set_player_id(2);

    test::expect_false(race.is_at_war_with(player_t{3}));
    test::expect_false(race.is_at_war_with(player_t{5}));

    race.declare_war_on(player_t{3});
    test::expect_true(race.is_at_war_with(player_t{3}));
    test::expect_false(race.is_at_war_with(player_t{5}));

    race.declare_war_on(player_t{5});
    test::expect_true(race.is_at_war_with(player_t{3}));
    test::expect_true(race.is_at_war_with(player_t{5}));

    race.make_peace_with(player_t{3});
    test::expect_false(race.is_at_war_with(player_t{3}));
    test::expect_true(race.is_at_war_with(player_t{5}));

    // Mutual exclusivity, self/zero validation, and persistence checks
    race.declare_alliance_with(player_t{5});
    test::expect_true(race.is_allied_with(player_t{5}));
    test::expect_false(race.is_at_war_with(player_t{5}));
    race.declare_war_on(player_t{5});
    test::expect_true(race.is_at_war_with(player_t{5}));
    test::expect_false(race.is_allied_with(player_t{5}));

    test::expect_throws<std::invalid_argument>(
        [&]() { race.declare_alliance_with(player_t{0}); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.declare_alliance_with(player_t{2}); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.declare_war_on(player_t{0}); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.declare_war_on(player_t{2}); });
    test::expect_throws<std::invalid_argument>([&]() {
      RacePersistence::restore_diplomacy(race, {player_t{3}}, {player_t{3}});
    });
    test::expect_throws<std::invalid_argument>(
        [&]() { RacePersistence::restore_diplomacy(race, {}, {player_t{2}}); });

    RacePersistence::restore_diplomacy(race, {player_t{4}}, {player_t{3}});
    test::expect_true(race.is_at_war_with(player_t{4}));
    test::expect_true(race.is_allied_with(player_t{3}));
    race.clear_diplomacy();
    test::expect_true(race.at_war_players().empty());
    test::expect_true(race.allied_players().empty());
    std::println(std::cout, "  ✓ Race war methods work as expected");
  }

  // block invitation and pledge methods
  std::println(std::cout, "block invitation and pledge methods...");
  {
    Block b{player_t{2}, "Federation"};

    test::expect_false(b.is_invited(player_t{3}));
    test::expect_false(b.is_pledged(player_t{3}));
    test::expect_false(b.is_member(player_t{3}));

    b.invite(player_t{3});
    test::expect_true(b.is_invited(player_t{3}));
    test::expect_false(b.is_pledged(player_t{3}));
    test::expect_false(b.is_member(player_t{3}));

    b.pledge(player_t{3});
    test::expect_true(b.is_invited(player_t{3}));
    test::expect_true(b.is_pledged(player_t{3}));
    test::expect_true(b.is_member(player_t{3}));
    test::expect_true(b.active_members().contains(player_t{3}));
    test::expect_eq(b.active_members().size(), 1zu);

    b.uninvite(player_t{3});
    test::expect_false(b.is_invited(player_t{3}));
    test::expect_true(b.is_pledged(player_t{3}));
    test::expect_false(b.is_member(player_t{3}));
    test::expect_true(b.active_members().empty());

    b.unpledge(player_t{3});
    test::expect_false(b.is_pledged(player_t{3}));
    test::expect_false(b.is_member(player_t{3}));
    test::expect_true(b.active_members().empty());
    std::println(std::cout, "  ✓ block invitation, pledge, and membership "
                            "methods work as expected");
  }

  // Race translate sparse map tests
  std::println(std::cout, "Race translate sparse map accessors...");
  {
    Race race{};
    race.set_player_id(2);
    test::expect_eq(race.translation_for(player_t{4}), 0);
    test::expect_true(race.translations().empty());

    race.set_translation(player_t{3}, 75);

    test::expect_eq(race.translation_for(player_t{2}), 100);
    test::expect_eq(race.translation_for(player_t{3}), 75);
    test::expect_false(race.translations().contains(player_t{2}));

    // Lookup directly by Race object
    Race race3{};
    race3.set_player_id(3);
    test::expect_eq(race.translation_for(race3), 75);

    // increase_translation increments and clamps to [0, 100]
    race.increase_translation(player_t{3}, 15);
    test::expect_eq(race.translation_for(player_t{3}), 90);
    race.increase_translation(player_t{3}, 25);
    test::expect_eq(race.translation_for(player_t{3}), 100);
    race.increase_translation(player_t{4}, 5);
    test::expect_eq(race.translation_for(player_t{4}), 5);
    race.clear_translation(player_t{4});
    test::expect_eq(race.translation_for(player_t{4}), 0);

    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_translation(player_t{0}, 50); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_translation(player_t{2}, 100); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.increase_translation(player_t{2}, 5); });
    test::expect_throws<std::invalid_argument>([&]() {
      RacePersistence::restore_translations(race, {{player_t{2}, 100}});
    });
    RacePersistence::restore_translations(race, {{player_t{5}, 40}});
    test::expect_eq(race.translation_for(player_t{5}), 40);
    std::println(std::cout, "  ✓ Race translate accessors verified");
  }

  // Race adjust_morale domain method tests
  std::println(std::cout, "Race adjust_morale domain method...");
  {
    static_assert(
        !std::is_reference_v<decltype(std::declval<const Race&>().morale())>);

    Race winner{};
    winner.set_player_id(2);
    winner.set_morale(100);

    Race loser{};
    loser.set_player_id(3);
    loser.set_morale(50);

    winner.adjust_morale(loser, 25);
    test::expect_eq(winner.morale(), 125);
    test::expect_eq(loser.morale(), 25);

    // Self-victory must be a no-op so morale is not corrupted
    winner.adjust_morale(winner, 25);
    test::expect_eq(winner.morale(), 125);

    // Single-race saturating adjust_morale handles positive, negative, and
    // limit-saturating deltas cleanly
    winner.adjust_morale(-200);
    test::expect_eq(winner.morale(), -75);

    constexpr long kMax = std::numeric_limits<long>::max();
    constexpr long kMin = std::numeric_limits<long>::min();
    winner.set_morale(kMax - 5);
    winner.adjust_morale(20);
    test::expect_eq(winner.morale(), kMax);

    winner.set_morale(kMin + 5);
    winner.adjust_morale(-20);
    test::expect_eq(winner.morale(), kMin);
    std::println(std::cout, "  ✓ Race::adjust_morale works as expected");
  }

  // Race turn, victory, vote, and planet tally invariants
  std::println(std::cout, "Race turn and victory invariants...");
  {
    Race race{};
    race.set_player_id(2);

    race.record_controlled_planet();
    test::expect_eq(race.controlled_planets(), 1);
    race.set_controlled_planets(3);
    test::expect_eq(race.controlled_planets(), 3);
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_controlled_planets(-1); });

    race.add_planet_points(15);
    test::expect_eq(race.planet_points(), 15);
    race.set_planet_points(40);
    test::expect_eq(race.planet_points(), 40);
    race.add_planet_points(250);
    test::expect_eq(race.planet_points(), LIMIT_APs);
    test::expect_throws<std::out_of_range>(
        [&]() { race.add_planet_points(-1); });
    test::expect_throws<std::out_of_range>(
        [&]() { race.add_planet_points(256); });
    test::expect_throws<std::out_of_range>(
        [&]() { race.set_planet_points(-1); });
    test::expect_throws<std::out_of_range>(
        [&]() { race.set_planet_points(256); });

    race.increment_turn();
    test::expect_eq(race.turn(), 1);
    race.set_turn(5);
    test::expect_eq(race.turn(), 5);
    test::expect_throws<std::invalid_argument>([&]() { race.set_turn(-1); });

    race.set_victory_score(250);
    test::expect_eq(race.victory_score(), 250);
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_victory_score(-1); });

    race.set_victory_turns(1);
    race.update_victory_progress(3);
    test::expect_eq(race.victory_turns(), 2);
    race.update_victory_progress(4);
    test::expect_eq(race.victory_turns(), 0);
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_victory_turns(-1); });

    race.set_vote(true);
    test::expect_true(race.votes());
    race.reset_turn_accounting();
    test::expect_eq(race.controlled_planets(), 0);
    test::expect_eq(race.planet_points(), 0);
    test::expect_false(race.votes());

    test::expect_throws<std::invalid_argument>([&]() {
      RacePersistence::restore_turn_state(race, -1, 0, 0, 0, false, 0);
    });
    test::expect_throws<std::invalid_argument>([&]() {
      RacePersistence::restore_turn_state(race, 0, -1, 0, 0, false, 0);
    });
    test::expect_throws<std::invalid_argument>([&]() {
      RacePersistence::restore_turn_state(race, 0, 0, -1, 0, false, 0);
    });
    test::expect_throws<std::invalid_argument>([&]() {
      RacePersistence::restore_turn_state(race, 0, 0, 0, -1, false, 0);
    });
    test::expect_throws<std::out_of_range>([&]() {
      RacePersistence::restore_turn_state(race, 0, 0, 0, 0, false, -1);
    });
    test::expect_throws<std::out_of_range>([&]() {
      RacePersistence::restore_turn_state(race, 0, 0, 0, 0, false, 256);
    });
    RacePersistence::restore_turn_state(race, 2, 1, 7, 900, true, 30);
    test::expect_eq(race.controlled_planets(), 2);
    test::expect_eq(race.victory_turns(), 1);
    test::expect_eq(race.turn(), 7);
    test::expect_eq(race.victory_score(), 900);
    test::expect_true(race.votes());
    test::expect_eq(race.planet_points(), 30);
    std::println(std::cout, "  ✓ Race turn and victory invariants verified");
  }

  // Race discovery and tech invariants + advance_turn
  std::println(std::cout, "Race tech and discovery invariants...");
  {
    static_assert(
        !std::is_reference_v<decltype(std::declval<const Race&>().tech())>);

    Race race{};
    race.set_player_id(2);
    race.set_tech(0.0);
    test::expect_eq(race.tech(), 0.0);
    test::expect_true(race.unlock_eligible_discoveries().empty());
    test::expect_false(race.discoveries().hyperdrive);

    race.set_tech(TECH_HYPER_DRIVE);
    test::expect_eq(race.tech(), TECH_HYPER_DRIVE);
    const auto first_unlocks = race.unlock_eligible_discoveries();
    test::expect_true(race.discoveries().hyperdrive);
    test::expect_gt(first_unlocks.size(), 0zu);
    // Re-running without further tech gain is idempotent
    test::expect_true(race.unlock_eligible_discoveries().empty());

    race.add_tech(10.0);
    test::expect_eq(race.tech(), TECH_HYPER_DRIVE + 10.0);
    race.adjust_tech(-25.0);
    test::expect_eq(race.tech(), TECH_HYPER_DRIVE - 15.0);
    race.adjust_tech(-1000.0);
    test::expect_eq(race.tech(), 0.0);

    constexpr double kMax = std::numeric_limits<double>::max();
    constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
    constexpr double kInf = std::numeric_limits<double>::infinity();
    race.set_tech(kMax);
    race.add_tech(kMax);
    test::expect_eq(race.tech(), kMax);
    race.adjust_tech(kMax);
    test::expect_eq(race.tech(), kMax);

    test::expect_throws<std::invalid_argument>([&]() { race.set_tech(-0.1); });
    test::expect_throws<std::invalid_argument>([&]() { race.set_tech(kNaN); });
    test::expect_throws<std::invalid_argument>([&]() { race.set_tech(kInf); });
    test::expect_throws<std::invalid_argument>([&]() { race.add_tech(-0.1); });
    test::expect_throws<std::invalid_argument>([&]() { race.add_tech(kNaN); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.adjust_tech(kNaN); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.adjust_tech(-kInf); });

    // advance_turn covers IQ == 0 and IQ > 0 branches, discovery unlock, and
    // maintenance deduction
    Race turn_race{};
    turn_race.set_player_id(2);
    turn_race.set_iq(0);
    turn_race.set_tech(10.0);
    turn_race.set_morale(5);
    const auto idle_msgs = turn_race.advance_turn(1000, 2);
    test::expect_true(idle_msgs.empty());
    test::expect_eq(turn_race.tech(), 10.0);
    test::expect_eq(turn_race.morale(), 7);
    test::expect_eq(turn_race.turn(), 1);

    turn_race.set_iq(100);
    turn_race.set_discovery(&TechDiscoveries::crystal);
    turn_race.set_tech(TECH_HYPER_DRIVE - 0.5);
    turn_race.leader().set_money(100);
    turn_race.leader().record_maintenance(40);
    const auto unlock_msgs = turn_race.advance_turn(5000, 1);
    test::expect_eq(turn_race.tech(), TECH_HYPER_DRIVE + 0.5);
    test::expect_true(turn_race.discoveries().hyperdrive);
    test::expect_eq(unlock_msgs.size(), 1zu);
    test::expect_eq(turn_race.turn(), 2);
    test::expect_eq(turn_race.leader().money(), 60);

    race.set_discovery(&TechDiscoveries::cloak);
    test::expect_true(race.discoveries().cloak);
    race.set_discovery(&TechDiscoveries::cloak, false);
    test::expect_false(race.discoveries().cloak);
    race.set_discoveries({.laser = true, .crystal = true});
    test::expect_true(race.discoveries().laser);
    test::expect_true(race.discoveries().crystal);
    test::expect_false(race.discoveries().hyperdrive);
    std::println(std::cout, "  ✓ Race tech and discovery invariants verified");
  }

  // Race status flags and government center invariants
  std::println(std::cout, "Race dissolved, metamorph, and gov_ship...");
  {
    Race race{};
    test::expect_false(race.dissolved());
    test::expect_false(race.metamorph());
    test::expect_true(race.is_active_mortal());
    test::expect_eq(race.gov_ship(), std::nullopt);
    test::expect_false(race.has_government_center());

    race.set_dissolved(true);
    test::expect_true(race.dissolved());
    test::expect_false(race.is_active_mortal());
    race.set_dissolved(false);
    test::expect_true(race.is_active_mortal());

    test::expect_eq(race.role(), RaceRole::Mortal);
    test::expect_false(race.is_deity_race());
    test::expect_false(race.guest());
    race.set_role(RaceRole::God);
    test::expect_eq(race.role(), RaceRole::God);
    test::expect_true(race.is_deity_race());
    test::expect_false(race.guest());
    test::expect_false(race.is_active_mortal());
    test::expect_eq(race.translation_for(player_t{2}), Percentage{100});
    race.set_role(RaceRole::Guest);
    test::expect_eq(race.role(), RaceRole::Guest);
    test::expect_false(race.is_deity_race());
    test::expect_true(race.guest());
    test::expect_false(race.is_active_mortal());
    test::expect_eq(race.translation_for(player_t{2}), Percentage{0});
    race.set_role(RaceRole::Mortal);
    test::expect_eq(race.role(), RaceRole::Mortal);
    test::expect_true(race.is_active_mortal());

    race.set_metamorph(true);
    test::expect_true(race.metamorph());
    race.set_metamorph(false);
    test::expect_false(race.metamorph());

    race.set_gov_ship(shipnum_t{42});
    test::expect_eq(race.gov_ship(), std::optional<shipnum_t>{shipnum_t{42}});
    test::expect_true(race.has_government_center());
    race.set_gov_ship(std::nullopt);
    test::expect_eq(race.gov_ship(), std::nullopt);
    test::expect_false(race.has_government_center());
    race.set_gov_ship(shipnum_t{1});
    test::expect_eq(race.gov_ship(), std::optional<shipnum_t>{shipnum_t{1}});
    race.clear_gov_ship();
    test::expect_eq(race.gov_ship(), std::nullopt);

    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_gov_ship(shipnum_t{0}); });
    test::expect_eq(race.gov_ship(), std::nullopt);
    race.set_gov_ship(shipnum_t{7});
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_gov_ship(shipnum_t{0}); });
    test::expect_eq(race.gov_ship(), std::optional<shipnum_t>{shipnum_t{7}});

    // Password, profile text, and trait flags
    test::expect_eq(race.password(), "");
    test::expect_eq(race.info(), "");
    test::expect_eq(race.motto(), "");
    test::expect_false(race.absorb());
    test::expect_false(race.collective_iq());
    test::expect_false(race.pods());

    race.set_password("secret42");
    test::expect_eq(race.password(), "secret42");
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_password(""); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_password("bad pass"); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_password("bad\tpass"); });
    test::expect_eq(race.password(), "secret42");

    race.set_info("Peaceful explorers");
    test::expect_eq(race.info(), "Peaceful explorers");
    race.set_motto("Ad astra");
    test::expect_eq(race.motto(), "Ad astra");

    race.set_absorb(true);
    test::expect_true(race.absorb());
    race.set_absorb(false);
    test::expect_false(race.absorb());

    race.set_collective_iq(true);
    test::expect_true(race.collective_iq());
    race.set_collective_iq(false);
    test::expect_false(race.collective_iq());

    race.set_pods(true);
    test::expect_true(race.pods());
    race.set_pods(false);
    test::expect_false(race.pods());
    std::println(
        std::cout,
        "  ✓ Race dissolved, metamorph, and gov_ship invariants verified");
  }

  // Race sector compatibility, toleration, and combat factor domain methods
  std::println(std::cout, "Race sector_compatibility, tolerates_sector, and "
                          "sector_combat_factor...");
  {
    Race race{};
    test::expect_eq(race.likes(), SectorCompatibilities{});
    race.set_like(SectorType::SEC_LAND, 1.0);
    race.set_like(SectorType::SEC_FOREST, 0.75);
    race.set_like(SectorType::SEC_SEA, 0.0);

    Sector land_sect = make_test_sector({.condition = SectorType::SEC_LAND});
    Sector forest_sect =
        make_test_sector({.condition = SectorType::SEC_FOREST});
    Sector sea_sect = make_test_sector({.condition = SectorType::SEC_SEA});
    Sector wasted_sect =
        make_test_sector({.condition = SectorType::SEC_WASTED});
    constexpr auto invalid_sector_type = static_cast<SectorType>(99);
    test::expect_throws<std::invalid_argument>(
        []() { (void)make_test_sector({.condition = invalid_sector_type}); });

    test::expect_eq(race.sector_compatibility(SectorType::SEC_LAND), 1.0);
    test::expect_eq(race.sector_compatibility(land_sect), 1.0);
    test::expect_eq(race.sector_compatibility(forest_sect), 0.75);
    test::expect_eq(race.sector_compatibility(sea_sect), 0.0);
    test::expect_eq(race.sector_compatibility(wasted_sect), 0.0);
    test::expect_throws<std::out_of_range>(
        [&]() { (void)race.sector_compatibility(invalid_sector_type); });

    test::expect_true(race.tolerates_sector(SectorType::SEC_LAND));
    test::expect_true(race.tolerates_sector(land_sect));
    test::expect_true(race.tolerates_sector(forest_sect));
    test::expect_false(race.tolerates_sector(sea_sect));
    test::expect_false(race.tolerates_sector(wasted_sect));
    test::expect_throws<std::out_of_range>(
        [&]() { (void)race.tolerates_sector(invalid_sector_type); });

    test::expect_eq(race.sector_combat_factor(land_sect), 2.0);
    test::expect_eq(race.sector_combat_factor(forest_sect), 1.75);
    test::expect_eq(race.sector_combat_factor(sea_sect), 1.0);

    // Sector compatibility mutator validation and strong exception guarantee
    constexpr double nan_compat = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf_compat = std::numeric_limits<double>::infinity();
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_like(SectorType::SEC_LAND, -0.01); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_like(SectorType::SEC_LAND, 1.01); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_like(SectorType::SEC_LAND, nan_compat); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_like(SectorType::SEC_LAND, inf_compat); });
    test::expect_throws<std::out_of_range>(
        [&]() { race.set_like(static_cast<SectorType>(99), 0.5); });
    test::expect_eq(race.sector_compatibility(SectorType::SEC_LAND), 1.0);

    const SectorCompatibilities valid_likes{
        .sea = 0.25, .land = 1.0, .mount = 0.5, .plated = 0.75};
    race.set_likes(valid_likes);
    test::expect_eq(race.likes(), valid_likes);
    SectorCompatibilities bad_likes = valid_likes;
    bad_likes.desert = 1.2;
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_likes(bad_likes); });
    bad_likes = valid_likes;
    bad_likes.wasted = -0.1;
    test::expect_throws<std::invalid_argument>(
        [&]() { race.set_likes(bad_likes); });
    test::expect_eq(race.likes(), valid_likes);
    // Biological and cognitive trait mutators enforce domain bounds
    Race trait_race{};
    test::expect_eq(trait_race.iq(), 0);
    test::expect_eq(trait_race.fighters(), 0);
    trait_race.set_fighters(12);
    test::expect_eq(trait_race.fighters(), 12);
    test::expect_throws<std::out_of_range>(
        [&]() { trait_race.set_fighters(-1); });
    test::expect_throws<std::out_of_range>(
        [&]() { trait_race.set_fighters(21); });
    test::expect_eq(trait_race.iq_limit(), 0);
    test::expect_eq(trait_race.number_sexes(), 1);
    test::expect_eq(trait_race.fertilize(), fertilize_t{0});
    test::expect_eq(trait_race.likesbest(), SectorType::SEC_LAND);

    trait_race.set_iq(140);
    trait_race.set_iq_limit(200);
    trait_race.set_number_sexes(3);
    trait_race.set_fertilize(fertilize_t{42});
    trait_race.set_likesbest(SectorType::SEC_FOREST);
    test::expect_eq(trait_race.iq(), 140);
    test::expect_eq(trait_race.iq_limit(), 200);
    test::expect_eq(trait_race.number_sexes(), 3);
    test::expect_eq(trait_race.fertilize(), fertilize_t{42});
    test::expect_eq(trait_race.likesbest(), SectorType::SEC_FOREST);

    // Collective IQ updates iq() only when collective_iq() is enabled
    trait_race.update_collective_intelligence(50000);
    test::expect_eq(trait_race.iq(), 140);
    trait_race.set_collective_iq(true);
    trait_race.update_collective_intelligence(50000);
    test::expect_gt(trait_race.iq(), 0);
    test::expect_le(trait_race.iq(), trait_race.iq_limit());

    trait_race.update_collective_intelligence(0);
    test::expect_eq(trait_race.iq(), 0);
    trait_race.set_iq_limit(220);
    trait_race.update_collective_intelligence(
        std::numeric_limits<population_t>::max());
    test::expect_eq(trait_race.iq(), 219);

    test::expect_throws<std::out_of_range>([&]() { trait_race.set_iq(-1); });
    test::expect_throws<std::out_of_range>([&]() { trait_race.set_iq(221); });
    test::expect_throws<std::out_of_range>(
        [&]() { trait_race.set_iq_limit(-1); });
    test::expect_throws<std::out_of_range>(
        [&]() { trait_race.set_iq_limit(221); });
    test::expect_throws<std::out_of_range>(
        [&]() { trait_race.set_number_sexes(0); });
    test::expect_throws<std::out_of_range>(
        [&]() { trait_race.set_number_sexes(-2); });
    test::expect_throws<std::out_of_range>(
        [&]() { trait_race.set_number_sexes(54); });

    static_assert(!std::convertible_to<iq_t, fighters_t>);
    static_assert(!std::convertible_to<iq_t, sexes_t>);
    static_assert(!std::convertible_to<fighters_t, sexes_t>);
    static_assert(!std::convertible_to<iq_t, std::int32_t>);
    static_assert(!std::convertible_to<fighters_t, std::int32_t>);
    static_assert(!std::convertible_to<sexes_t, std::int32_t>);
    static_assert(noexcept(iq_t{}) && iq_t{}.value() == 0);
    static_assert(noexcept(fighters_t{}) && fighters_t{}.value() == 0);
    static_assert(noexcept(sexes_t{}) && sexes_t{}.value() == 1);
    static_assert(noexcept(std::declval<Race&>().set_iq(iq_t{})));
    static_assert(noexcept(std::declval<Race&>().set_iq_limit(iq_t{})));
    static_assert(noexcept(std::declval<Race&>().set_fighters(fighters_t{})));
    static_assert(noexcept(std::declval<Race&>().set_number_sexes(sexes_t{})));
    static_assert(!iq_t::try_from(-1).has_value() && iq_t::try_from(0) == 0 &&
                  iq_t::try_from(220) == 220 &&
                  !iq_t::try_from(221).has_value());
    static_assert(iq_t::clamped(-5) == 0 && iq_t::clamped(500) == 220);
    static_assert(!fighters_t::try_from(-1).has_value() &&
                  fighters_t::try_from(0) == 0 &&
                  fighters_t::try_from(20) == 20 &&
                  !fighters_t::try_from(21).has_value());
    static_assert(fighters_t::clamped(-5) == 0 &&
                  fighters_t::clamped(80) == 20);
    static_assert(!sexes_t::try_from(0).has_value() &&
                  sexes_t::try_from(1) == 1 && sexes_t::try_from(53) == 53 &&
                  !sexes_t::try_from(54).has_value());
    static_assert(sexes_t::clamped(0) == 1 && sexes_t::clamped(99) == 53);
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_likesbest(SectorType::SEC_WASTED); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_likesbest(static_cast<SectorType>(99)); });

    // Metabolic and demographic traits reject negative and non-finite inputs
    test::expect_eq(trait_race.adventurism(), 0.0);
    test::expect_eq(trait_race.birthrate(), 0.0);
    test::expect_eq(trait_race.mass(), 0.0);
    test::expect_eq(trait_race.metabolism(), 0.0);
    trait_race.set_adventurism(0.65);
    trait_race.set_birthrate(0.8);
    trait_race.set_mass(1.25);
    trait_race.set_metabolism(2.5);
    test::expect_eq(trait_race.adventurism(), 0.65);
    test::expect_eq(trait_race.birthrate(), 0.8);
    test::expect_eq(trait_race.mass(), 1.25);
    test::expect_eq(trait_race.metabolism(), 2.5);

    constexpr double nan_val = std::numeric_limits<double>::quiet_NaN();
    constexpr double inf_val = std::numeric_limits<double>::infinity();
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_adventurism(-0.01); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_adventurism(nan_val); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_adventurism(inf_val); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_birthrate(-0.01); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_birthrate(nan_val); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_birthrate(inf_val); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_mass(-0.01); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_mass(nan_val); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_mass(inf_val); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_metabolism(-0.01); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_metabolism(nan_val); });
    test::expect_throws<std::invalid_argument>(
        [&]() { trait_race.set_metabolism(-inf_val); });

    // Preferred temperature and atmospheric gas conditions
    test::expect_eq(trait_race.temp(), 0);
    for (AtmosphereConditions cond : all_atmosphere_conditions) {
      test::expect_eq(trait_race.conditions(cond), 0);
    }
    trait_race.set_temp(25);
    test::expect_eq(trait_race.temp(), 25);
    test::expect_throws<std::out_of_range>([&] { trait_race.set_temp(-500); });
    trait_race.set_temp(Temperature::clamped(-500));
    test::expect_eq(trait_race.temp(), Temperature::ABSOLUTE_ZERO_CELSIUS);

    trait_race.set_condition(AtmosphereConditions::OXYGEN, 21);
    test::expect_eq(trait_race.conditions(AtmosphereConditions::OXYGEN), 21);
    test::expect_throws<std::out_of_range>(
        [&] { trait_race.set_condition(AtmosphereConditions::METHANE, -10); });
    trait_race.set_condition(AtmosphereConditions::METHANE,
                             Percentage::clamped(-10));
    test::expect_eq(trait_race.conditions(AtmosphereConditions::METHANE), 0);
    test::expect_throws<std::out_of_range>(
        [&] { trait_race.set_condition(AtmosphereConditions::CO2, 150); });
    trait_race.set_condition(AtmosphereConditions::CO2,
                             Percentage::clamped(150));
    test::expect_eq(trait_race.conditions(AtmosphereConditions::CO2), 100);

    const ConditionValues target_conditions{
        .methane = 40, .oxygen = 25, .other = 35};
    trait_race.set_conditions(target_conditions);
    test::expect_eq(trait_race.conditions(), target_conditions);
    test::expect_eq(trait_race.conditions(AtmosphereConditions::METHANE), 40);
    test::expect_eq(trait_race.conditions(AtmosphereConditions::OXYGEN), 25);
    test::expect_eq(trait_race.conditions(AtmosphereConditions::OTHER), 35);

    std::println(std::cout,
                 "  ✓ Race sector compatibility and combat methods verified");
  }

  // Race governor encapsulation methods
  std::println(std::cout,
               "Race leader(), governor(), has_governor(), appoint_governor(), "
               "revoke_governor(), deduct_all_maintenance()...");
  {
    Race race{};
    race.set_player_id(2);
    race.init_leader(PlanetId{starnum_t{3}, planetnum_t{2}}, "leadpass");

    // Default scope mutators reject <= 0 and zero child coordinates
    Race deity_race{};
    deity_race.set_player_id(1);
    deity_race.init_deity_leader("dpass");
    test::expect_eq(deity_race.leader().default_level(),
                    ScopeLevel::LEVEL_UNIV);
    test::expect_eq(deity_race.leader().default_star(), starnum_t{0});
    test::expect_eq(deity_race.leader().default_planet(), planetnum_t{0});
    test::expect_eq(deity_race.leader().homesystem, starnum_t{0});
    test::expect_eq(deity_race.leader().homeplanetnum, planetnum_t{0});
    static_assert(noexcept(std::declval<Race::gov&>().set_default_scope_planet(
        std::declval<PlanetId>())));
    deity_race.leader().set_default_scope_planet(PlanetId{2, 4});
    deity_race.leader().set_default_scope_star(5);
    test::expect_eq(deity_race.leader().default_level(),
                    ScopeLevel::LEVEL_STAR);
    test::expect_eq(deity_race.leader().default_star(), starnum_t{5});
    test::expect_eq(deity_race.leader().default_planet(), planetnum_t{0});
    test::expect_throws<std::invalid_argument>(
        [&]() { deity_race.leader().set_default_scope_star(0); });
    test::expect_throws<std::invalid_argument>([&]() {
      deity_race.leader().set_default_scope_planet(PlanetId{0, 1});
    });
    test::expect_throws<std::invalid_argument>([&]() {
      deity_race.leader().set_default_scope_planet(PlanetId{1, 0});
    });

    // Default constructor / init_leader activates leader (Governor 1)
    test::expect_eq(Race::leader_id, governor_t{1});
    test::expect_true(Race::is_leader(Race::leader_id));
    test::expect_false(Race::is_leader(governor_t{2}));
    test::expect_true(race.has_governor(Race::leader_id));
    test::expect_false(race.has_governor(governor_t{0}));
    test::expect_false(race.has_governor(governor_t{2}));
    test::expect_false(race.has_governor(governor_t{99}));

    // leader() and governor(leader_id) reference the same record
    race.leader().name = "Supreme Leader";
    race.leader().set_money(5000);
    race.leader().record_maintenance(500);
    test::expect_eq(race.governor(Race::leader_id).name, "Supreme Leader");
    test::expect_eq(race.governor(Race::leader_id).money(), 5000);

    // Treasury invariants: reject < 0, saturate on credit/total, adjust &
    // transfer
    test::expect_throws<std::invalid_argument>(
        [&]() { race.leader().set_money(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.leader().credit_money(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)race.leader().try_spend_money(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { RacePersistence::restore_gov_money(race.leader(), -1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)race.appoint_governor(2, {.money = -1}); });
    test::expect_false(race.leader().try_spend_money(5001));
    test::expect_eq(race.leader().money(), 5000);
    race.leader().adjust_money(200);
    test::expect_eq(race.leader().money(), 5200);
    race.leader().adjust_money(-99999);
    test::expect_eq(race.leader().money(), 0);
    race.leader().set_money(5000);
    race.deduct_maintenance(Race::leader_id, -10);
    test::expect_eq(race.leader().money(), 5000);

    // Ledger accumulators reject < 0, saturate on overflow, and reset cleanly
    test::expect_throws<std::invalid_argument>(
        [&]() { race.leader().record_tax_income(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.leader().record_maintenance(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.leader().record_tech_cost(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.leader().record_market_cost(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { race.leader().record_market_profit(-1); });
    race.leader().record_tax_income(120);
    race.leader().record_market_profit(30);
    race.leader().record_tech_cost(40);
    race.leader().record_market_cost(10);
    test::expect_eq(race.leader().total_income(), 150);
    test::expect_eq(race.leader().total_costs(), 550);
    test::expect_throws<std::invalid_argument>([&]() {
      RacePersistence::restore_gov_ledgers(race.leader(), -1, 0, 0, 0, 0);
    });

    // appoint_governor() activates slot and inherits leader's home/default
    // scope while applying designated initializer overrides
    auto& gov2 = race.appoint_governor(
        2, {.name = "Viceroy", .password = "vpass", .money = 2000});
    gov2.record_maintenance(300);
    test::expect_true(race.has_governor(governor_t{2}));
    test::expect_eq(gov2.name, "Viceroy");
    test::expect_eq(gov2.password, "vpass");
    test::expect_eq(gov2.money(), 2000);
    test::expect_eq(race.total_treasury(), 7000);
    test::expect_eq(gov2.transfer_money_to(gov2, 100), 0);
    test::expect_eq(gov2.default_level(), ScopeLevel::LEVEL_PLAN);
    test::expect_eq(gov2.homesystem, starnum_t{3});
    test::expect_eq(gov2.default_star(), starnum_t{3});
    test::expect_eq(gov2.homeplanetnum, planetnum_t{2});
    test::expect_eq(gov2.default_planet(), planetnum_t{2});
    test::expect_eq(gov2.toggle.highlight, player_t{2});
    test::expect_true(gov2.toggle.inverse);

    // Auto-assigned appoint_governor() assigns the next available ID (3)
    const governor_t auto_id =
        race.appoint_governor({.name = "AutoGov", .password = "apass"});
    test::expect_eq(auto_id, governor_t{3});
    test::expect_true(race.has_governor(governor_t{3}));
    test::expect_eq(race.governor(3).name, "AutoGov");
    race.revoke_governor(3);
    test::expect_false(race.has_governor(governor_t{3}));

    const Race& const_race = race;
    test::expect_eq(const_race.leader().name, "Supreme Leader");
    test::expect_eq(const_race.governor(2).name, "Viceroy");

    // active_governors() yields only active governors (1 and 2)
    int active_count = 0;
    for (auto [gov_id, gov] : const_race.active_governors()) {
      test::expect_ge(gov_id.value, 1);
      ++active_count;
    }
    test::expect_eq(active_count, 2);

    // deduct_all_maintenance() subtracts maintain from money for all governors
    race.deduct_all_maintenance();
    test::expect_eq(race.leader().money(), 4500);
    test::expect_eq(race.governor(2).money(), 1700);

    // revoke_governor() transfers treasury to target and removes revoked entry
    const money_t transferred = race.revoke_governor(2, Race::leader_id);
    test::expect_eq(transferred, 1700);
    test::expect_eq(race.leader().money(), 6200);
    test::expect_false(race.has_governor(governor_t{2}));
    test::expect_throws<std::out_of_range>([&]() { (void)race.governor(2); });

    // Invalid appointments and revocations throw appropriate exceptions
    test::expect_throws<std::out_of_range>(
        [&]() { (void)race.appoint_governor(0); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)race.appoint_governor(MAX_GOVERNOR_ID + 1); });
    test::expect_throws<std::out_of_range>([&]() {
      (void)race.appoint_governor(
          std::numeric_limits<governor_t::value_type>::max());
    });
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)race.appoint_governor(Race::leader_id); });
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)race.revoke_governor(Race::leader_id); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)race.governor(governor_t{99}); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)const_race.governor(governor_t{99}); });

    // RacePersistence::restore_governors guarantees leader_id and rejects ID<1
    Race restored{};
    RacePersistence::restore_governors(restored, {});
    test::expect_true(restored.has_governor(Race::leader_id));
    std::flat_map<governor_t, Race::gov> bad_govs;
    bad_govs[governor_t{0}] = Race::gov{};
    test::expect_throws<std::out_of_range>([&]() {
      RacePersistence::restore_governors(restored, std::move(bad_govs));
    });

    // Auto-assignment avoids INT_MAX overflow on legacy persisted IDs, reuses
    // lowest unused ID >= 2, and enforces MAX_GOVERNORS without blocking
    // updates to an already-appointed slot
    Race capped{};
    std::flat_map<governor_t, Race::gov> legacy_govs;
    legacy_govs[Race::leader_id] = Race::gov{};
    legacy_govs[governor_t{2}] = Race::gov{};
    legacy_govs[governor_t{2}].name = "KeepGov2";
    legacy_govs[governor_t{
        std::numeric_limits<governor_t::value_type>::max()}] = Race::gov{};
    RacePersistence::restore_governors(capped, std::move(legacy_govs));
    test::expect_eq(capped.appoint_governor(), governor_t{3});
    test::expect_eq(capped.governor(2).name, "KeepGov2");
    capped.revoke_governor(2);
    test::expect_eq(capped.appoint_governor(), governor_t{2});
    while (capped.active_governors().size() < MAX_GOVERNORS) {
      (void)capped.appoint_governor();
    }
    test::expect_false(capped.next_available_governor_id().has_value());
    test::expect_throws<std::out_of_range>(
        [&]() { (void)capped.appoint_governor(); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)capped.appoint_governor(MAX_GOVERNOR_ID); });
    capped.appoint_governor(2, {.name = "ReplacedGov2"});
    test::expect_eq(capped.governor(2).name, "ReplacedGov2");
    test::expect_eq(capped.active_governors().size(), MAX_GOVERNORS);
    std::println(std::cout, "  ✓ Race governor encapsulation methods verified");
  }

  // RacePersistence::to_struct and from_struct round-trips & validation
  std::println(std::cout, "RacePersistence to_struct/from_struct...");
  {
    Race source{};
    source.set_player_id(player_t{2});
    source.set_name("Vulcans");
    source.set_password("logic");
    source.set_info("Vulcan High Command");
    source.set_motto("IDIC");
    source.set_absorb(true);
    source.set_collective_iq(true);
    source.set_pods(true);
    source.set_fighters(12);
    source.set_iq(180);
    source.set_iq_limit(220);
    source.set_number_sexes(2);
    source.set_fertilize(45);
    source.set_adventurism(0.25);
    source.set_birthrate(0.12);
    source.set_mass(1.3);
    source.set_metabolism(1.1);
    source.set_temp(28);
    source.set_condition(AtmosphereConditions::OXYGEN, 30);
    source.set_like(SectorType::SEC_LAND, 0.9);
    source.set_likesbest(SectorType::SEC_MOUNT);
    source.set_role(RaceRole::God);
    source.set_dissolved(true);
    source.set_metamorph(true);
    source.set_gov_ship(shipnum_t{77});
    source.set_morale(450);
    source.set_tech(88.5);
    source.set_discoveries({.hyperdrive = true, .crystal = true});
    source.set_controlled_planets(3);
    source.set_victory_turns(1);
    source.set_turn(14);
    source.set_victory_score(999);
    source.set_vote(true);
    source.set_planet_points(55);
    source.declare_alliance_with(player_t{4});
    source.declare_war_on(player_t{5});
    source.set_translation(player_t{4}, 80);
    source.leader().name = "T'Pau";
    source.leader().password = "tpaupw";
    source.leader().homesystem = starnum_t{3};
    source.leader().homeplanetnum = planetnum_t{2};
    source.leader().set_default_scope_planet(
        PlanetId{starnum_t{3}, planetnum_t{2}});
    source.leader().set_money(1234);
    source.leader().record_tax_income(200);
    source.leader().record_maintenance(50);
    source.leader().record_tech_cost(30);
    source.leader().record_market_cost(20);
    source.leader().record_market_profit(40);
    (void)source.appoint_governor(
        governor_t{2}, {.name = "Sarek", .password = "sarekpw", .money = 500});

    const race_struct raw = RacePersistence::to_struct(source);
    test::expect_eq(raw.Playernum, player_t{2});
    test::expect_eq(raw.name, "Vulcans");
    test::expect_true(raw.God);
    test::expect_false(raw.Guest);
    test::expect_eq(raw.governor.size(), std::size_t{2});

    const Race restored = RacePersistence::from_struct(raw);
    test::expect_eq(RacePersistence::to_struct(restored), raw);

    // Guest role and empty governor leader fallback
    race_struct guest_raw{
        .Playernum = player_t{3},
        .name = "Visitors",
        .password = "guestpw",
        .Guest = true,
    };
    const Race guest = RacePersistence::from_struct(guest_raw);
    test::expect_true(guest.guest());
    test::expect_false(guest.is_deity_race());
    test::expect_true(guest.has_governor(Race::leader_id));

    // Mortal role (both God and Guest false)
    race_struct mortal_raw{
        .Playernum = player_t{4},
        .name = "Terrans",
        .password = "mortalpw",
    };
    const Race mortal = RacePersistence::from_struct(mortal_raw);
    test::expect_eq(mortal.role(), RaceRole::Mortal);

    // Reject conflicting God + Guest, missing password, and Playernum < 1
    race_struct conflict_raw = mortal_raw;
    conflict_raw.God = true;
    conflict_raw.Guest = true;
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)RacePersistence::from_struct(conflict_raw); });

    race_struct bad_pw_raw = mortal_raw;
    bad_pw_raw.password.clear();
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)RacePersistence::from_struct(bad_pw_raw); });

    race_struct bad_id_raw = mortal_raw;
    bad_id_raw.Playernum = player_t{0};
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)RacePersistence::from_struct(bad_id_raw); });
    std::println(
        std::cout,
        "  ✓ RacePersistence to_struct/from_struct invariants verified");
  }

  // Power and Block encapsulation, synchronization, and hydration checks
  std::println(std::cout, "Power and Block invariants and hydration...");
  {
    Power p{player_t{3}};
    p.set_troops(42);
    p.set_popn(200);
    p.set_resource(30);
    p.set_fuel(40);
    p.set_destruct(50);
    p.set_ships_owned(7);
    p.set_planets_owned(3);
    p.set_money(500);
    p.set_id(2);
    test::expect_eq(p.id(), player_t{2});
    test::expect_eq(p.troops(), 42);
    test::expect_eq(p.popn(), 200);
    test::expect_eq(p.resource(), 30);
    test::expect_eq(p.fuel(), 40);
    test::expect_eq(p.destruct(), 50);
    test::expect_eq(p.ships_owned(), 7U);
    test::expect_eq(p.planets_owned(), 3);
    test::expect_eq(p.money(), 500);

    // Accumulators saturate at numeric_limits::max() and reject negative deltas
    p.add_troops(8);
    p.add_popn(50);
    p.add_resource(10);
    p.add_fuel(15);
    p.add_destruct(20);
    p.increment_ships_owned(2);
    p.increment_planets_owned(2);
    test::expect_eq(p.troops(), 50);
    test::expect_eq(p.popn(), 250);
    test::expect_eq(p.resource(), 40);
    test::expect_eq(p.fuel(), 55);
    test::expect_eq(p.destruct(), 70);
    test::expect_eq(p.ships_owned(), 9U);
    test::expect_eq(p.planets_owned(), 5);

    p.set_popn(std::numeric_limits<population_t>::max() - 1);
    p.add_popn(10);
    test::expect_eq(p.popn(), std::numeric_limits<population_t>::max());

    test::expect_throws<std::invalid_argument>(
        []() { (void)Power{player_t{0}}; });
    test::expect_throws<std::invalid_argument>([&]() { p.set_id(0); });
    test::expect_throws<std::invalid_argument>([&]() { p.set_troops(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.add_troops(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.set_popn(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.add_popn(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.set_resource(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.add_resource(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.set_fuel(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.add_fuel(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.set_destruct(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.add_destruct(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { p.set_planets_owned(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { p.increment_planets_owned(-1); });
    test::expect_throws<std::invalid_argument>([&]() { p.set_money(-1); });
    test::expect_throws<std::invalid_argument>(
        []() { (void)PowerPersistence::from_struct(power_struct{.id = 0}); });
    test::expect_throws<std::invalid_argument>([]() {
      (void)PowerPersistence::from_struct(power_struct{.id = 2, .troops = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)PowerPersistence::from_struct(power_struct{.id = 2, .popn = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)PowerPersistence::from_struct(
          power_struct{.id = 2, .resource = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)PowerPersistence::from_struct(power_struct{.id = 2, .fuel = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)PowerPersistence::from_struct(
          power_struct{.id = 2, .destruct = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)PowerPersistence::from_struct(
          power_struct{.id = 2, .planets_owned = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)PowerPersistence::from_struct(power_struct{.id = 2, .money = -1});
    });
    static_assert(!std::is_default_constructible_v<Power>);
    static_assert(!std::is_default_constructible_v<Block>);
    []<typename P = Power, typename B = Block> {
      static_assert(!requires { P{}; });
      static_assert(!requires { B{}; });
    }();
    const power_struct round_p = PowerPersistence::to_struct(p);
    test::expect_eq(round_p.id, player_t{2});
    test::expect_eq(PowerPersistence::from_struct(round_p), p);

    Block b{player_t{3}, "Coalition"};
    test::expect_eq(b.members(), 0U);
    test::expect_throws<std::invalid_argument>(
        []() { (void)Block{player_t{0}, "Invalid"}; });
    test::expect_throws<std::invalid_argument>([&]() { b.invite(0); });
    test::expect_throws<std::invalid_argument>([&]() { b.pledge(0); });
    test::expect_throws<std::invalid_argument>([&]() { b.add_member(0); });
    test::expect_throws<std::invalid_argument>([&]() { b.set_Playernum(0); });
    test::expect_throws<std::invalid_argument>(
        [&]() { b.set_systems_owned(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { b.increment_systems_owned(-1); });

    b.invite(2);
    test::expect_eq(b.members(), 0U);
    b.pledge(2);
    test::expect_eq(b.members(), 1U);
    b.add_member(3);
    test::expect_eq(b.members(), 2U);
    b.uninvite(2);
    test::expect_eq(b.members(), 1U);
    b.unpledge(3);
    test::expect_eq(b.members(), 0U);
    b.add_member(2);
    test::expect_eq(b.members(), 1U);
    b.clear_power_stats();
    test::expect_eq(b.members(), 1U);
    b.accumulate_member_power(make_test_power(
        player_t{2}, {.popn = std::numeric_limits<population_t>::max(),
                      .resource = 10,
                      .fuel = 20,
                      .destruct = 30,
                      .ships_owned = 4,
                      .money = 50}));
    b.accumulate_member_power(make_test_power(player_t{3}, {.popn = 1}));
    test::expect_eq(b.popn(), std::numeric_limits<population_t>::max());
    test::expect_eq(b.resource(), 10);
    b.clear_membership();
    test::expect_eq(b.members(), 0U);
    test::expect_true(b.invited().empty());
    test::expect_true(b.pledged().empty());

    b.set_Playernum(2);
    b.set_name("Renamed");
    b.set_motto("New motto");
    b.set_systems_owned(4);
    test::expect_eq(b.VPs(), 40);
    b.increment_systems_owned();
    test::expect_eq(b.systems_owned(), 5);
    test::expect_eq(b.VPs(), 50);
    const block_struct round_b = BlockPersistence::to_struct(b);
    test::expect_eq(round_b.Playernum, player_t{2});
    test::expect_eq(round_b.name, "Renamed");
    test::expect_eq(round_b.systems_owned, 5);
    test::expect_eq(round_b.VPs, 50);
    test::expect_eq(BlockPersistence::from_struct(round_b), b);

    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(block_struct{.Playernum = 0});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(
          block_struct{.Playernum = 2, .invited = {player_t{0}}});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(
          block_struct{.Playernum = 2, .pledged = {player_t{0}}});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(
          block_struct{.Playernum = 2, .popn = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(
          block_struct{.Playernum = 2, .resource = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(
          block_struct{.Playernum = 2, .fuel = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(
          block_struct{.Playernum = 2, .destruct = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(
          block_struct{.Playernum = 2, .systems_owned = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(
          block_struct{.Playernum = 2, .VPs = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(
          block_struct{.Playernum = 2, .money = -1});
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(block_struct{
          .Playernum = 2,
          .invited = {player_t{2}},
          .pledged = {player_t{2}},
          .members = 0,
      });
    });
    test::expect_throws<std::invalid_argument>([]() {
      (void)BlockPersistence::from_struct(block_struct{
          .Playernum = 2,
          .systems_owned = 3,
          .VPs = 25,
      });
    });
    std::println(std::cout, "  ✓ Power and Block invariants verified");
  }

  std::println(std::cout, "\n✓ All Race entity tests passed!");
  return 0;
}
