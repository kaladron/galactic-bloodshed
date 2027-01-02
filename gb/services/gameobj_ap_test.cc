// SPDX-License-Identifier: Apache-2.0

/// \file gameobj_ap_test.cc
/// \brief Unit tests for GameObj star and universe action point deduction and
/// validation.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

namespace {

void test_deduct_ap_star() {
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2}));
  ctx.create_star("Sol", 1).with_ap(player_t{2}, 20).build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, player_t{2}, governor_t{1});

  // 1. Zero amount deduction succeeds without changing AP
  test::expect_true(g.deduct_ap(starnum_t{1}, 0));
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 20);

  // 2. Non-existent star or star 0 fails fast with EntityNotFoundError
  test::expect_throws<EntityNotFoundError>(
      [&]() { (void)g.deduct_ap(starnum_t{0}, 5); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { (void)g.deduct_ap(starnum_t{999}, 5); });

  // 3. Non-positive player ID (0) fails fast with std::out_of_range on the
  //    free AP helpers (GameObj itself cannot hold player <= 0).
  test::expect_throws<std::out_of_range>(
      [&]() { (void)check_ap(ctx.em, player_t{0}, false, starnum_t{1}, 5); });
  test::expect_throws<std::out_of_range>([&]() {
    (void)try_deduct_ap(ctx.em, player_t{0}, false, starnum_t{1}, 5);
  });

  // 4. Normal deduction
  test::expect_true(g.deduct_ap(starnum_t{1}, 5));
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 15);

  // 5. Insufficient AP fails and leaves AP unchanged, returning typed shortfall
  const auto star_err = g.try_deduct_ap(starnum_t{1}, 20);
  test::expect_false(star_err.has_value());
  test::expect_eq(star_err.error().pool, APPool::Star);
  test::expect_eq(star_err.error().required, 20);
  test::expect_false(g.deduct_ap(starnum_t{1}, 20));
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 15);

  // 6. Sequential and exact deduction
  test::expect_true(g.deduct_ap(starnum_t{1}, 10));
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 5);
  test::expect_true(g.deduct_ap(starnum_t{1}, 5));
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 0);
  test::expect_false(ctx.em.peek_star(1)->has_AP(player_t{2}));

  // 7. God mode bypasses AP check and leaves 0 AP intact
  g.set_god(true);
  test::expect_true(g.deduct_ap(starnum_t{1}, 50));
  test::expect_eq(ctx.em.peek_star(1)->AP(player_t{2}), 0);
}

void test_deduct_univ_ap() {
  TestContext ctx;
  ctx.em.create_race(make_test_race({.player = 2}));
  JsonStore store(ctx.db);
  UniverseRepository universe_repo(store);

  Universe u{};
  u.set_AP(2, 25);  // Player 2 has 25 Univ AP
  universe_repo.save(u);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, player_t{2}, governor_t{1});

  // 1. Zero amount deduction succeeds
  test::expect_true(g.deduct_univ_ap(0));
  test::expect_eq(ctx.em.peek_universe()->get_AP(2), 25);

  // 2. Non-positive player ID (0) fails fast with std::out_of_range on the
  //    free AP helpers (GameObj itself cannot hold player <= 0).
  test::expect_throws<std::out_of_range>(
      [&]() { (void)check_ap(ctx.em, player_t{0}, false, std::nullopt, 5); });
  test::expect_throws<std::out_of_range>([&]() {
    (void)try_deduct_ap(ctx.em, player_t{0}, false, std::nullopt, 5);
  });

  // 3. Normal deduction
  test::expect_true(g.deduct_univ_ap(10));
  test::expect_eq(ctx.em.peek_universe()->get_AP(2), 15);

  // 4. Insufficient AP fails and leaves Univ AP unchanged, returning shortfall
  const auto univ_err = g.try_deduct_ap(std::nullopt, 20);
  test::expect_false(univ_err.has_value());
  test::expect_eq(univ_err.error().pool, APPool::Universe);
  test::expect_eq(univ_err.error().required, 20);
  test::expect_false(g.deduct_univ_ap(20));
  test::expect_eq(ctx.em.peek_universe()->get_AP(2), 15);

  // 5. Exact deduction to zero
  test::expect_true(g.deduct_univ_ap(15));
  test::expect_eq(ctx.em.peek_universe()->get_AP(2), 0);

  // 6. God mode bypasses Univ AP deduction
  g.set_god(true);
  test::expect_true(g.deduct_univ_ap(50));
  test::expect_eq(ctx.em.peek_universe()->get_AP(2), 0);
}

void test_validate_commandable() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t owner = races.empire;
  const player_t foreign = races.newcomer;
  ctx.em.mutate_race(owner, [](Race& r) {
    r.appoint_governor(2);
    r.appoint_governor(3);
  });

  const auto ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                           .owned_by(owner, 2)
                           .named("Valkyrie")
                           .in_star_orbit(1)
                           .build();

  const std::string not_owner_msg =
      std::format("You don't own ship #{}.", ship_id);

  struct Case {
    std::string_view label;
    player_t player;
    governor_t governor;
    bool god;
    bool alive;
    bool active;
    std::optional<CommandableError> expected_error;
    std::string expected_output;
  };

  const std::array<Case, 9> cases{{
      {"assigned governor succeeds", owner, 2, false, true, true, std::nullopt,
       ""},
      {"race leader succeeds", owner, 1, false, true, true, std::nullopt, ""},
      {"wrong player fails NotOwner", foreign, 1, false, true, true,
       CommandableError::NotOwner, not_owner_msg},
      {"unauthorized governor fails NotAuthorizedGovernor", owner, 3, false,
       true, true, CommandableError::NotAuthorizedGovernor, not_owner_msg},
      {"foreign dead ship fails NotOwner without leaking ship name", foreign, 1,
       false, false, false, CommandableError::NotOwner, not_owner_msg},
      {"unauthorized dead ship fails NotAuthorizedGovernor", owner, 3, false,
       false, false, CommandableError::NotAuthorizedGovernor, not_owner_msg},
      {"owned dead ship fails ShipDead before ShipIrradiated", owner, 2, false,
       false, false, CommandableError::ShipDead, "has been destroyed."},
      {"owned irradiated ship fails ShipIrradiated", owner, 2, false, true,
       false, CommandableError::ShipIrradiated,
       "is irradiated 85% and inactive."},
      {"god mode bypasses ownership and governor authorization", foreign, 3,
       true, true, true, std::nullopt, ""},
  }};

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, owner);

  for (const auto& tc : cases) {
    auto s = TestShipBuilder(ShipType::STYPE_DESTROYER)
                 .numbered(ship_id)
                 .owned_by(owner, 2)
                 .named("Valkyrie")
                 .in_star_orbit(1)
                 .with_alive(tc.alive)
                 .with_active(tc.active)
                 .build_in_memory();
    if (!tc.active) {
      s->apply_radiation(85);
    }

    const auto res = validate_commandable(*s, tc.player, tc.governor, tc.god);
    g.set_player(tc.player);
    g.set_governor(tc.governor);
    g.set_god(tc.god);
    g.out.str("");

    if (!tc.expected_error.has_value()) {
      test::expect_true(res.has_value());
      test::expect_true(g.check_commandable(*s));
      test::expect_eq(g.out.str(), std::string{});
    } else {
      test::expect_false(res.has_value());
      test::expect_true(res.error() == *tc.expected_error);
      test::expect_false(g.check_commandable(*s));
      test::expect_contains(g.out.str(), tc.expected_output);
    }
  }
}

void test_orbital_frame_helpers() {
  constexpr PlanetId target_planet{starnum_t{4}, planetnum_t{2}};
  constexpr OrbitalFrame deep{DeepSpace{}};
  constexpr OrbitalFrame star{InStar{starnum_t{3}}};
  constexpr OrbitalFrame planet{OrbitingPlanet{target_planet}};

  static_assert(enclosing_star(deep) == std::nullopt);
  static_assert(enclosing_star(star) == starnum_t{3});
  static_assert(enclosing_star(planet) == starnum_t{4});
  static_assert(enclosing_planet(deep) == std::nullopt);
  static_assert(enclosing_planet(star) == std::nullopt);
  static_assert(enclosing_planet(planet) == target_planet);
  static_assert(frame_scope(deep) == ScopeLevel::LEVEL_UNIV);
  static_assert(frame_scope(star) == ScopeLevel::LEVEL_STAR);
  static_assert(frame_scope(planet) == ScopeLevel::LEVEL_PLAN);
  static_assert(unberthed_frame(Spaceborne{star}) == star);
  static_assert(unberthed_frame(Moored{deep, shipnum_t{7}}) == deep);
  static_assert(
      unberthed_frame(Landed{.planet = target_planet, .sector = {}}) == planet);
  static_assert(unberthed_frame(Berthed{shipnum_t{9}}) == std::nullopt);

  test::expect_eq(enclosing_star(deep), std::nullopt);
  test::expect_eq(enclosing_star(star), std::optional<starnum_t>{starnum_t{3}});
  test::expect_eq(enclosing_star(planet),
                  std::optional<starnum_t>{starnum_t{4}});
  test::expect_eq(enclosing_planet(deep), std::nullopt);
  test::expect_eq(enclosing_planet(star), std::nullopt);
  test::expect_eq(enclosing_planet(planet),
                  std::optional<PlanetId>{target_planet});
  test::expect_eq(frame_scope(deep), ScopeLevel::LEVEL_UNIV);
  test::expect_eq(frame_scope(star), ScopeLevel::LEVEL_STAR);
  test::expect_eq(frame_scope(planet), ScopeLevel::LEVEL_PLAN);
  test::expect_true(unberthed_frame(Spaceborne{star}) == star);
  test::expect_true(unberthed_frame(Moored{deep, shipnum_t{7}}) == deep);
  test::expect_true(
      unberthed_frame(Landed{.planet = target_planet, .sector = {}}) == planet);
  test::expect_false(unberthed_frame(Berthed{shipnum_t{9}}).has_value());
}

void test_find_and_resolve_active_player() {
  TestContext ctx;
  const auto races = ctx.with_races();

  ctx.em.mutate_race(races.nomad, [](Race& r) { r.set_dissolved(true); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);

  // find_player_by_name / get_player accept std::string_view directly
  const std::string_view emp_name = "Newcomers";
  const std::string_view emp_num = "2";
  test::expect_eq(ctx.em.find_player_by_name(emp_name),
                  std::optional<player_t>{races.newcomer});
  test::expect_eq(get_player(ctx.em, emp_num), races.newcomer);

  // Non-printing find_active_player
  g.out.str("");
  const auto by_name = g.find_active_player("Imperium");
  test::expect_true(by_name.has_value());
  test::expect_eq(*by_name, races.empire);
  test::expect_eq(g.out.str(), std::string{});

  const auto by_num = g.find_active_player("4");
  test::expect_true(by_num.has_value());
  test::expect_eq(*by_num, races.empire);
  test::expect_eq(g.out.str(), std::string{});

  for (const std::string_view bad : {"", "Unknown", "0", "-1", "999"}) {
    const auto missing = g.find_active_player(bad);
    test::expect_false(missing.has_value());
    test::expect_true(missing.error() == PlayerLookupError::NotFound);
    test::expect_eq(g.out.str(), std::string{});
  }

  for (const std::string_view dead : {"Nomads", "3"}) {
    const auto dissolved = g.find_active_player(dead);
    test::expect_false(dissolved.has_value());
    test::expect_true(dissolved.error() == PlayerLookupError::Dissolved);
    test::expect_eq(g.out.str(), std::string{});
  }

  // Printing resolve_active_player wrapper
  g.out.str("");
  test::expect_eq(g.resolve_active_player("Newcomers"),
                  std::optional<player_t>{races.newcomer});
  test::expect_eq(g.out.str(), std::string{});

  g.out.str("");
  test::expect_false(g.resolve_active_player("Missing").has_value());
  test::expect_contains(g.out.str(), "No such player.");

  g.out.str("");
  test::expect_false(g.resolve_active_player("Nomads").has_value());
  test::expect_contains(g.out.str(), "That player has dissolved.");
}

void test_race_accessor_and_reconcile() {
  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, governor_t{1});

  // g.race() and current_governor() stay valid across mutations and cache clear
  const std::string gov_name = g.current_governor().name;
  test::expect_eq(&g.race(), ctx.em.peek_race(races.empire));
  ctx.em.mutate_race(races.empire, [](Race& r) { r.set_tech(77.5); });
  ctx.em.clear_cache();
  test::expect_eq(&g.race(), ctx.em.peek_race(races.empire));
  test::expect_eq(g.race().tech(), 77.5);
  test::expect_eq(g.current_governor().name, gov_name);

  // Non-positive player IDs are rejected by the authenticated constructor and
  // set_player(), leaving an existing GameObj unchanged.
  for (const player_t bad_player : {player_t{0}, player_t{-1}}) {
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)GameObj(ctx.em, registry, bad_player); });
    test::expect_throws<std::invalid_argument>(
        [&]() { g.set_player(bad_player); });
    test::expect_eq(g.player(), races.empire);
  }
  const GameObj constructed(ctx.em, registry, races.empire, governor_t{1});
  test::expect_eq(constructed.player(), races.empire);
  test::expect_eq(constructed.governor(), governor_t{1});

  // Non-existent positive player IDs fail fast with EntityNotFoundError and
  // leave an existing GameObj (including emulation state) unchanged.
  test::expect_throws<EntityNotFoundError>(
      [&]() { (void)GameObj(ctx.em, registry, player_t{999}); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { g.set_player(player_t{999}); });
  test::expect_eq(g.player(), races.empire);

  GameObj deity_g(ctx.em, registry, races.deity, governor_t{1});
  deity_g.set_god(true);
  test::expect_eq(deity_g.emulated_deity(), std::nullopt);
  test::expect_eq(
      deity_g.actor(),
      (Actor{.player = races.deity, .governor = governor_t{1}, .god = true}));
  test::expect_eq(deity_g.scope_context().actor(), deity_g.actor());
  test::expect_true(deity_g.actor().is_leader());

  ctx.em.mutate_race(races.empire,
                     [](Race& r) { (void)r.appoint_governor(governor_t{2}); });
  deity_g.emulate(races.empire, governor_t{2});
  []<typename G = GameObj> {
    static_assert(!requires { typename G::EmulatedIdentity; });
  }();
  static_assert(std::same_as<decltype(deity_g.emulated_deity()),
                             std::optional<Recipient>>);
  test::expect_eq(deity_g.emulated_deity(),
                  (Recipient{races.deity, governor_t{1}}));
  test::expect_eq(
      deity_g.actor(),
      (Actor{.player = races.empire, .governor = governor_t{2}, .god = false}));
  test::expect_eq(deity_g.scope_context().actor(), deity_g.actor());
  test::expect_false(deity_g.actor().is_leader());
  test::expect_false(deity_g.actor().can_see(false));
  test::expect_throws<std::invalid_argument>(
      [&]() { deity_g.set_player(player_t{0}); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { deity_g.set_player(player_t{999}); });
  test::expect_true(deity_g.is_emulating());
  test::expect_eq(deity_g.real_player(), races.deity);
  test::expect_eq(deity_g.player(), races.empire);
  test::expect_eq(deity_g.end_emulation(), SessionStatus::EmulationRestored);
  test::expect_eq(
      deity_g.actor(),
      (Actor{.player = races.deity, .governor = governor_t{1}, .god = true}));
}

}  // namespace

int main() {
  static_assert(
      !std::is_constructible_v<GameObj, EntityManager&, SessionRegistry&>);
  static_assert(!std::is_copy_constructible_v<GameObj>);
  static_assert(!std::is_copy_assignable_v<GameObj>);
  static_assert(!std::is_move_constructible_v<GameObj>);
  static_assert(!std::is_move_assignable_v<GameObj>);
  static_assert(!std::is_copy_constructible_v<SessionRegistry>);
  static_assert(!std::is_copy_assignable_v<SessionRegistry>);
  static_assert(!std::is_move_constructible_v<SessionRegistry>);
  static_assert(!std::is_move_assignable_v<SessionRegistry>);
  static_assert(ScopeContext{}.governor == governor_t{0});
  static_assert(!ScopeContext{}.god);
  static_assert(!ScopeContext{.player = player_t{2}}.actor().is_leader());
  static_assert(ScopeContext{.player = player_t{2}, .governor = Race::leader_id}
                    .actor()
                    .is_leader());

  test_deduct_ap_star();
  test_deduct_univ_ap();
  test_validate_commandable();
  test_orbital_frame_helpers();
  test_find_and_resolve_active_player();
  test_race_accessor_and_reconcile();

  std::println(std::cout, "✓ gameobj_ap_test passed!");
  return 0;
}
