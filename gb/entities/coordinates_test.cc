// SPDX-License-Identifier: Apache-2.0

/// \file coordinates_test.cc
/// \brief Unit tests for Coordinates struct, arithmetic, parsing, formatting,
/// and SectorMap integration.

import gb.entities;
import gb.services;
import test;
import std;

namespace {
// Floating-point comparison tolerance for trigonometry (std::atan2) and
// Euclidean distance calculations.
constexpr double floating_point_tolerance = 1e-5;

void expect_near(double actual, double expected,
                 double tolerance = floating_point_tolerance,
                 std::source_location loc = std::source_location::current()) {
  if (std::abs(actual - expected) > tolerance) {
    std::println(std::cerr,
                 "\n❌ [ASSERTION FAILED] {}:{}\n"
                 "    Expected ~: {}\n"
                 "    Actual:     {}\n"
                 "    Difference: {} (exceeds tolerance {})",
                 loc.file_name(), loc.line(), expected, actual,
                 std::abs(actual - expected), tolerance);
    test::expect_true(false, "Values not within tolerance", loc);
  }
}
}  // namespace

int main() {
  std::println(std::cout, "=== Testing Coordinates & API Integration ===");

  // Default constructor
  Coordinates c0{};
  test::expect_eq(c0.x, 0);
  test::expect_eq(c0.y, 0);

  // Parameter constructor
  Coordinates c1{5, 10};
  test::expect_eq(c1.x, 5);
  test::expect_eq(c1.y, 10);

  // Arithmetic operators
  Coordinates c2{2, 3};
  Coordinates c_sum = c1 + c2;
  test::expect_eq(c_sum.x, 7);
  test::expect_eq(c_sum.y, 13);

  Coordinates c_diff = c1 - c2;
  test::expect_eq(c_diff.x, 3);
  test::expect_eq(c_diff.y, 7);

  Coordinates c_compound{1, 1};
  c_compound += c2;
  test::expect_eq(c_compound.x, 3);
  test::expect_eq(c_compound.y, 4);

  c_compound -= c2;
  test::expect_eq(c_compound.x, 1);
  test::expect_eq(c_compound.y, 1);

  // Comparisons
  test::expect_eq(c1, Coordinates(5, 10));
  test::expect_ne(c1, c2);
  test::expect_lt(c2, c1);

  // Parsing valid strings
  auto p1 = test::require_value(Coordinates::parse("5,10"));
  test::expect_eq(p1.x, 5);
  test::expect_eq(p1.y, 10);

  auto p2 = test::require_value(Coordinates::parse("  12 , -34  "));
  test::expect_eq(p2.x, 12);
  test::expect_eq(p2.y, -34);

  auto p3 = test::require_value(Coordinates::parse("0,0"));
  test::expect_eq(p3.x, 0);
  test::expect_eq(p3.y, 0);

  // Parsing invalid strings
  test::expect_false(Coordinates::parse("").has_value());
  test::expect_false(Coordinates::parse("5").has_value());
  test::expect_false(Coordinates::parse("5,").has_value());
  test::expect_false(Coordinates::parse(",10").has_value());
  test::expect_false(Coordinates::parse("abc,10").has_value());
  test::expect_false(Coordinates::parse("5,xyz").has_value());
  test::expect_false(Coordinates::parse("5 10").has_value());

  // Formatting with std::format
  std::string formatted = std::format("{}", c1);
  test::expect_eq(formatted, "5,10");

  // --- Planet is_valid & wrap tests ---
  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, {10, 8}};

  test::expect_true(planet.is_valid({0, 0}));
  test::expect_true(planet.is_valid({9, 7}));
  test::expect_false(planet.is_valid({-1, 0}));
  test::expect_false(planet.is_valid({10, 5}));
  test::expect_false(planet.is_valid({5, 8}));

  // Toroidal wrapping test
  test::expect_eq(planet.wrap({10, 3}), Coordinates(0, 3));
  test::expect_eq(planet.wrap({-1, 3}), Coordinates(9, 3));
  test::expect_eq(planet.wrap({15, 3}), Coordinates(5, 3));

  // --- Sector & SectorMap tests ---
  SectorMap smap(planet);  // Initialize empty grid (10x8 = 80 sectors)
  test::expect_eq(smap.planet_id(), planet.id());
  test::expect_eq(smap.star_id(), planet.star_id());
  test::expect_eq(smap.planet_order(), planet.planet_order());
  test::expect_true(smap.in_bounds(Coordinates{5, 5}));
  test::expect_false(smap.in_bounds(Coordinates{10, 5}));

  Coordinates target_c{3, 4};
  auto& sect = smap.get(target_c);
  test::expect_eq(sect.coords(),
                  target_c);  // Initialized by SectorMap constructor

  // Setting and checking coords
  smap.set(target_c, make_test_sector({.coords = {3, 4}, .eff = 85}));

  const auto& const_smap = smap;
  const auto& fetched = const_smap.get(target_c);
  test::expect_eq(fetched.coords(), target_c);
  test::expect_eq(fetched.get_eff(), 85);

  // Range view: smap.coordinates()
  int coord_count = 0;
  for (Coordinates c : smap.coordinates()) {
    test::expect_true(smap.in_bounds(c));
    coord_count++;
  }
  test::expect_eq(coord_count, 80);

  // Range view: smap.indexed_sectors()
  int indexed_count = 0;
  for (auto [c, s] : smap.indexed_sectors()) {
    test::expect_true(smap.in_bounds(c));
    indexed_count++;
  }
  test::expect_eq(indexed_count, 80);

  // Out of bounds checking with descriptive error messages
  try {
    [[maybe_unused]] auto& out = smap.get(Coordinates{10, 5});
    test::expect_true(false);  // Should not reach
  } catch (const std::out_of_range& e) {
    test::expect_eq(
        std::string(e.what()),
        "SectorMap::get(10, 5) out of bounds for dimensions (10, 8)");
  }

  try {
    smap.set(Coordinates{-1, 0}, make_test_sector());
    test::expect_true(false);  // Should not reach
  } catch (const std::out_of_range& e) {
    test::expect_eq(
        std::string(e.what()),
        "SectorMap::set(-1, 0) out of bounds for dimensions (10, 8)");
  }

  // --- Ship land_coords tests ---
  auto ship = ShipFactory::create_from_template(
      ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
  ship->set_land_coords({7, 2});
  test::expect_eq(ship->land_coords(), Coordinates(7, 2));
  test::expect_eq(ship->land_coords().x, 7);
  test::expect_eq(ship->land_coords().y, 2);

  // --- SystemCoordinates tests ---
  std::println(std::cout, "--- Testing SystemCoordinates ---");
  {
    SystemCoordinates s0{};
    test::expect_eq(s0.x, 0.0);
    test::expect_eq(s0.y, 0.0);

    SystemCoordinates s1{10.5, -20.5};
    test::expect_eq(s1.x, 10.5);
    test::expect_eq(s1.y, -20.5);

    SystemCoordinates s2{2.5, 5.5};
    SystemCoordinates s_sum = s1 + s2;
    expect_near(s_sum.x, 13.0);
    expect_near(s_sum.y, -15.0);

    SystemCoordinates s_diff = s1 - s2;
    expect_near(s_diff.x, 8.0);
    expect_near(s_diff.y, -26.0);

    SystemCoordinates s_compound{1.0, 2.0};
    s_compound += s2;
    expect_near(s_compound.x, 3.5);
    expect_near(s_compound.y, 7.5);
    s_compound -= s2;
    expect_near(s_compound.x, 1.0);
    expect_near(s_compound.y, 2.0);

    // Unary negation
    SystemCoordinates s_neg = -s1;
    expect_near(s_neg.x, -10.5);
    expect_near(s_neg.y, 20.5);

    // Scalar multiplication and division
    SystemCoordinates s_mul = s2 * 2.0;
    expect_near(s_mul.x, 5.0);
    expect_near(s_mul.y, 11.0);

    SystemCoordinates s_mul_left = 2.0 * s2;
    expect_near(s_mul_left.x, 5.0);
    expect_near(s_mul_left.y, 11.0);

    SystemCoordinates s_div = s2 / 2.0;
    expect_near(s_div.x, 1.25);
    expect_near(s_div.y, 2.75);

    SystemCoordinates s_scale{4.0, 6.0};
    s_scale *= 0.5;
    expect_near(s_scale.x, 2.0);
    expect_near(s_scale.y, 3.0);
    s_scale /= 2.0;
    expect_near(s_scale.x, 1.0);
    expect_near(s_scale.y, 1.5);

    // Euclidean distance
    SystemCoordinates p_origin{0.0, 0.0};
    SystemCoordinates p_34{3.0, 4.0};
    expect_near(p_origin.distance_to(p_34), 5.0);
    expect_near(p_34.distance_to(p_origin), 5.0);

    // Bearing in radians
    expect_near(p_origin.bearing_to({10.0, 0.0}), 0.0);
    expect_near(p_origin.bearing_to({0.0, 10.0}), std::numbers::pi / 2.0);
    expect_near(p_origin.bearing_to({-10.0, 0.0}), std::numbers::pi);
    expect_near(p_origin.bearing_to({0.0, -10.0}), -std::numbers::pi / 2.0);

    // Comparisons
    test::expect_eq(s1, SystemCoordinates(10.5, -20.5));
    test::expect_ne(s1, s2);

    // Formatting
    test::expect_eq(std::format("{}", s1), "10.5,-20.5");
  }

  // --- UniverseCoordinates tests ---
  std::println(std::cout, "--- Testing UniverseCoordinates ---");
  {
    UniverseCoordinates u0{};
    test::expect_eq(u0.x, 0.0);
    test::expect_eq(u0.y, 0.0);

    UniverseCoordinates u1{1000.0, 2000.0};
    test::expect_eq(u1.x, 1000.0);
    test::expect_eq(u1.y, 2000.0);

    // Euclidean distance
    UniverseCoordinates u2{1600.0, 2800.0};
    expect_near(u1.distance_to(u2), 1000.0);
    expect_near(u2.distance_to(u1), 1000.0);

    // Bearing
    expect_near(u1.bearing_to({2000.0, 2000.0}), 0.0);
    expect_near(u1.bearing_to({1000.0, 3000.0}), std::numbers::pi / 2.0);

    // Comparisons
    test::expect_eq(u1, UniverseCoordinates(1000.0, 2000.0));
    test::expect_ne(u1, u2);

    // Formatting
    test::expect_eq(std::format("{}", u1), "1000,2000");
  }

  // --- Cross-frame arithmetic tests ---
  std::println(std::cout, "--- Testing Cross-Frame Operations ---");
  {
    UniverseCoordinates star_pos{5000.0, 10000.0};
    SystemCoordinates planet_offset{300.0, -400.0};

    // Adding system offset to universe coordinates yields universe coordinates
    UniverseCoordinates planet_abs = star_pos + planet_offset;
    expect_near(planet_abs.x, 5300.0);
    expect_near(planet_abs.y, 9600.0);

    // Commutative addition
    UniverseCoordinates planet_abs2 = planet_offset + star_pos;
    expect_near(planet_abs2.x, 5300.0);
    expect_near(planet_abs2.y, 9600.0);

    // Subtraction of system offset from universe position
    UniverseCoordinates star_sub = planet_abs - planet_offset;
    expect_near(star_sub.x, 5000.0);
    expect_near(star_sub.y, 10000.0);

    // Compound assignment
    UniverseCoordinates moving = star_pos;
    moving += planet_offset;
    expect_near(moving.x, 5300.0);
    expect_near(moving.y, 9600.0);
    moving -= planet_offset;
    expect_near(moving.x, 5000.0);
    expect_near(moving.y, 10000.0);

    // Difference of two UniverseCoordinates yields a SystemCoordinates
    // displacement vector
    SystemCoordinates displacement = planet_abs - star_pos;
    expect_near(displacement.x, 300.0);
    expect_near(displacement.y, -400.0);
    expect_near(displacement.distance_to({0.0, 0.0}), 500.0);

    // Static type assertions verifying affine frame discipline
    static_assert(std::is_same_v<decltype(star_pos + planet_offset),
                                 UniverseCoordinates>);
    static_assert(std::is_same_v<decltype(planet_offset + star_pos),
                                 UniverseCoordinates>);
    static_assert(std::is_same_v<decltype(star_pos - planet_offset),
                                 UniverseCoordinates>);
    static_assert(
        std::is_same_v<decltype(planet_abs - star_pos), SystemCoordinates>);
    static_assert(std::is_same_v<decltype(planet_offset + planet_offset),
                                 SystemCoordinates>);
    static_assert(std::is_same_v<decltype(planet_offset - planet_offset),
                                 SystemCoordinates>);
  }

  // --- Entity continuous coordinates tests ---
  std::println(std::cout, "--- Testing Entity Continuous Coordinates ---");
  {
    // Star continuous coordinates
    Star star{1, "", {1200.0, -3400.0}};
    test::expect_eq(star.coordinates(), UniverseCoordinates(1200.0, -3400.0));
    star.set_coordinates(UniverseCoordinates(2500.0, 5000.0));
    expect_near(star.coordinates().x, 2500.0);
    expect_near(star.coordinates().y, 5000.0);
    test::expect_eq(star.coordinates(), UniverseCoordinates(2500.0, 5000.0));

    // Planet in-system and absolute coordinates
    Planet test_planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10});
    test_planet.set_system_coordinates({150.0, -200.0});
    test::expect_eq(test_planet.system_coordinates(),
                    SystemCoordinates(150.0, -200.0));
    test_planet.set_system_coordinates(SystemCoordinates(300.0, 400.0));
    expect_near(test_planet.system_coordinates().x, 300.0);
    expect_near(test_planet.system_coordinates().y, 400.0);
    test::expect_eq(test_planet.system_coordinates(),
                    SystemCoordinates(300.0, 400.0));

    // Absolute coordinates via Star reference and UniverseCoordinates overload
    UniverseCoordinates expected_abs =
        star.coordinates() + test_planet.system_coordinates();
    test::expect_eq(test_planet.absolute_coordinates(star), expected_abs);
    test::expect_eq(test_planet.absolute_coordinates(star.coordinates()),
                    expected_abs);
    expect_near(test_planet.absolute_coordinates(star).x, 2800.0);
    expect_near(test_planet.absolute_coordinates(star).y, 5400.0);

    // Ship continuous coordinates
    auto sh = ShipFactory::create_from_template(
        ShipType::STYPE_SHUTTLE, Recipient{player_t{2}, Race::leader_id});
    sh->set_coordinates(UniverseCoordinates(2803.0, 5404.0));
    test::expect_eq(sh->coordinates(), UniverseCoordinates(2803.0, 5404.0));
    sh->set_coordinates(UniverseCoordinates(3000.0, 6000.0));
    test::expect_eq(sh->coordinates(), UniverseCoordinates(3000.0, 6000.0));

    // Proximity / distance calculations across entities
    sh->set_coordinates(UniverseCoordinates(2803.0, 5404.0));
    expect_near(
        sh->coordinates().distance_to(test_planet.absolute_coordinates(star)),
        5.0);
  }

  // --- Place resolution and formatting tests ---
  std::println(std::cout, "--- Testing Place Resolution & Formatting ---");
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    const player_t mortal = races.empire;
    const player_t foreign = races.newcomer;
    auto& registry = get_test_session_registry();
    GameObj g(ctx.em, registry, mortal, governor_t{1});
    ctx.setup_game_obj(g, mortal, 1);

    // 1. Direct constructors, Place factories, enclosing_star(), and
    // to_string(EntityManager&)
    Place p_univ = Place::universe();
    test::expect_false(p_univ.enclosing_star().has_value());
    test::expect_eq(p_univ.to_string(ctx.em), "/");
    Place p_star_3arg = Place::star(1);
    test::expect_eq(p_star_3arg.enclosing_star(), std::optional<starnum_t>{1});
    test::expect_eq(p_star_3arg.to_string(ctx.em), "/Sol");
    static_assert(noexcept(Place::planet(std::declval<PlanetId>())));
    Place p_plan_3arg = Place::planet(PlanetId{1, 1});
    test::expect_eq(p_plan_3arg.enclosing_star(), std::optional<starnum_t>{1});
    test::expect_eq(p_plan_3arg.to_string(ctx.em), "/Sol/Earth");
    Place p_ship_factory = Place::ship(1);
    test::expect_eq(p_ship_factory.level, ScopeLevel::LEVEL_SHIP);
    test::expect_throws<std::invalid_argument>(
        [&]() { test::expect_eq(Place::star(0).snum, 0); });
    test::expect_throws<std::invalid_argument>(
        [&]() { test::expect_eq(Place::planet(PlanetId{0, 1}).snum, 0); });
    test::expect_throws<std::invalid_argument>(
        [&]() { test::expect_eq(Place::planet(PlanetId{1, 0}).pnum, 0); });
    test::expect_throws<std::invalid_argument>(
        [&]() { test::expect_eq(Place::ship(0).shipno, 0); });

    // 2. Empty and ':' keep current scope; '-' resets to LEVEL_UNIV
    g.set_scope_planet(PlanetId{1, 1});
    auto p_empty = Place::resolve_visible(ctx.em, g.scope_context(), "");
    test::expect_true(p_empty.has_value());
    test::expect_eq(p_empty->level, ScopeLevel::LEVEL_PLAN);
    test::expect_eq(p_empty->to_string(ctx.em), "/Sol/Earth");

    auto p_colon = Place::resolve_visible(ctx.em, g.scope_context(), ":");
    test::expect_true(p_colon.has_value());
    test::expect_eq(p_colon->level, ScopeLevel::LEVEL_PLAN);

    auto p_dash = Place::resolve_visible(ctx.em, g.scope_context(), "-");
    test::expect_true(p_dash.has_value());
    test::expect_eq(p_dash->level, ScopeLevel::LEVEL_UNIV);
    test::expect_eq(p_dash->to_string(ctx.em), "/");

    // 3. Unix '.' (current scope) and '..' (parent scope) semantics
    auto p_stay_plan = Place::resolve_visible(ctx.em, g.scope_context(), ".");
    test::expect_true(p_stay_plan.has_value());
    test::expect_eq(p_stay_plan->level, ScopeLevel::LEVEL_PLAN);
    test::expect_eq(p_stay_plan->snum, 1);
    test::expect_eq(p_stay_plan->pnum, 1);

    auto p_up_to_star = Place::resolve_visible(ctx.em, g.scope_context(), "..");
    test::expect_true(p_up_to_star.has_value());
    test::expect_eq(p_up_to_star->level, ScopeLevel::LEVEL_STAR);
    test::expect_eq(p_up_to_star->snum, 1);
    test::expect_eq(p_up_to_star->pnum, 0);
    test::expect_eq(p_up_to_star->to_string(ctx.em), "/Sol");

    g.set_scope_star(1);
    auto p_dot_planet =
        Place::resolve_visible(ctx.em, g.scope_context(), "./Earth");
    test::expect_true(p_dot_planet.has_value());
    test::expect_eq(p_dot_planet->level, ScopeLevel::LEVEL_PLAN);
    test::expect_eq(p_dot_planet->snum, 1);
    test::expect_eq(p_dot_planet->pnum, 1);

    auto p_up_to_univ = Place::resolve_visible(ctx.em, g.scope_context(), "..");
    test::expect_true(p_up_to_univ.has_value());
    test::expect_eq(p_up_to_univ->level, ScopeLevel::LEVEL_UNIV);
    test::expect_eq(p_up_to_univ->snum, 0);
    test::expect_eq(p_up_to_univ->pnum, 0);

    auto p_three_dots =
        Place::resolve_visible(ctx.em, g.scope_context(), "...");
    test::expect_false(p_three_dots.has_value());

    g.set_scope_univ();
    auto p_dot_univ = Place::resolve_visible(ctx.em, g.scope_context(), ".");
    test::expect_true(p_dot_univ.has_value());
    test::expect_eq(p_dot_univ->level, ScopeLevel::LEVEL_UNIV);

    auto p_cant_go_higher =
        Place::resolve_visible(ctx.em, g.scope_context(), "..");
    test::expect_false(p_cant_go_higher.has_value());
    test::expect_contains(format_place_error(p_cant_go_higher.error()),
                          "Can't go higher");

    // 4. Ascending from LEVEL_SHIP (docked inside carrier & orbiting planet)
    const shipnum_t carrier_id =
        TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
            .owned_by(mortal, 1)
            .in_planet_orbit(1, 1, UniverseCoordinates{0.0, 0.0})
            .build();
    const shipnum_t fighter_id =
        TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
            .owned_by(mortal, 1)
            .in_planet_orbit(1, 1, UniverseCoordinates{0.0, 0.0})
            .build();
    ctx.em.mutate_ship(fighter_id,
                       [&](Ship& f) { f.dock_into_carrier(carrier_id); });

    g.set_scope_ship(fighter_id);
    auto p_stay_fighter =
        Place::resolve_visible(ctx.em, g.scope_context(), ".");
    test::expect_true(p_stay_fighter.has_value());
    test::expect_eq(p_stay_fighter->level, ScopeLevel::LEVEL_SHIP);
    test::expect_eq(p_stay_fighter->shipno, fighter_id);

    auto p_from_fighter =
        Place::resolve_visible(ctx.em, g.scope_context(), "..");
    test::expect_true(p_from_fighter.has_value());
    test::expect_eq(p_from_fighter->level, ScopeLevel::LEVEL_SHIP);
    test::expect_eq(p_from_fighter->shipno, carrier_id);
    test::expect_eq(p_from_fighter->snum, 1);
    test::expect_eq(p_from_fighter->pnum, 1);
    test::expect_eq(p_from_fighter->to_string(ctx.em),
                    std::format("#{}", carrier_id));

    g.set_scope_ship(carrier_id);
    auto p_from_carrier =
        Place::resolve_visible(ctx.em, g.scope_context(), "..");
    test::expect_true(p_from_carrier.has_value());
    test::expect_eq(p_from_carrier->level, ScopeLevel::LEVEL_PLAN);
    test::expect_eq(p_from_carrier->snum, 1);
    test::expect_eq(p_from_carrier->pnum, 1);
    test::expect_eq(p_from_carrier->shipno, 0);

    const shipnum_t missing_ship = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                                       .owned_by(mortal, 1)
                                       .in_star_orbit(1)
                                       .build();
    g.set_scope_ship(missing_ship);
    ctx.em.mutate_ship(missing_ship, [&](Ship& s) { ctx.em.destroy_ship(s); });
    auto p_missing_ship_dot =
        Place::resolve_visible(ctx.em, g.scope_context(), ".");
    test::expect_false(p_missing_ship_dot.has_value());
    test::expect_contains(format_place_error(p_missing_ship_dot.error()),
                          "Ship not found");

    auto p_missing_ship_parent =
        Place::resolve_visible(ctx.em, g.scope_context(), "..");
    test::expect_false(p_missing_ship_parent.has_value());
    test::expect_contains(format_place_error(p_missing_ship_parent.error()),
                          "Ship not found");

    // Ascending from LEVEL_SHIP rejects foreign carriers (unless
    // resolve_any_target or god) and unexplored planets/stars (unless
    // resolve_star_or_destination, resolve_any_target, or god)
    const shipnum_t foreign_carrier =
        TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
            .owned_by(foreign, 1)
            .in_star_orbit(1, UniverseCoordinates{0.0, 0.0})
            .build();
    ctx.em.mutate_ship(fighter_id,
                       [&](Ship& f) { f.dock_into_carrier(foreign_carrier); });
    g.set_scope_ship(fighter_id);
    auto p_foreign_parent =
        Place::resolve_visible(ctx.em, g.scope_context(), "..");
    test::expect_false(p_foreign_parent.has_value());
    test::expect_true(p_foreign_parent.error().kind ==
                      PlaceErrorKind::DontOwnShip);
    auto p_foreign_parent_dest =
        Place::resolve_star_or_destination(ctx.em, g.scope_context(), "..");
    test::expect_false(p_foreign_parent_dest.has_value());
    test::expect_true(p_foreign_parent_dest.error().kind ==
                      PlaceErrorKind::DontOwnShip);
    test::expect_true(
        Place::resolve_any_target(ctx.em, g.scope_context(), "..").has_value());

    ctx.em.mutate_ship(fighter_id,
                       [](Ship& f) { f.enter_planet_orbit(PlanetId{1, 1}); });
    ctx.em.mutate_planet(1, 1, [&](Planet& p) { p.clear_explored_by(mortal); });
    auto p_unexp_plan_up =
        Place::resolve_visible(ctx.em, g.scope_context(), "..");
    test::expect_false(p_unexp_plan_up.has_value());
    test::expect_true(p_unexp_plan_up.error().kind ==
                      PlaceErrorKind::PlanetUnexplored);
    ctx.em.mutate_planet(1, 1, [&](Planet& p) { p.mark_explored_by(mortal); });

    ctx.em.mutate_ship(fighter_id, [](Ship& f) { f.enter_star_orbit(1); });
    ctx.em.mutate_star(1, [&](Star& s) { s.clear_explored_by(mortal); });
    auto p_unexp_star_up =
        Place::resolve_visible(ctx.em, g.scope_context(), "..");
    test::expect_false(p_unexp_star_up.has_value());
    test::expect_true(p_unexp_star_up.error().kind ==
                      PlaceErrorKind::StarUnexplored);

    {
      const shipnum_t temp_dead =
          TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
              .owned_by(mortal, 1)
              .in_star_orbit(1)
              .build();
      auto defer = ctx.em.create_deferred_write_scope();
      g.set_scope_ship(temp_dead);
      ctx.em.mutate_ship(temp_dead, [&](Ship& f) { ctx.em.destroy_ship(f); });
      auto p_dead_colon =
          Place::resolve_visible(ctx.em, g.scope_context(), ":");
      test::expect_false(p_dead_colon.has_value());
      test::expect_true(p_dead_colon.error().kind ==
                        PlaceErrorKind::ShipNotFound);
      defer.commit();
    }
    ctx.em.mutate_ship(fighter_id,
                       [&](Ship& f) { f.dock_into_carrier(carrier_id); });
    ctx.em.mutate_star(1, [&](Star& s) { s.mark_explored_by(mortal); });

    // 5. Descending into unexplored vs explored stars & planets, and
    // non-null-terminated substr formatting on compound paths
    ctx.em.mutate_star(1, [&](Star& s) { s.clear_explored_by(mortal); });
    g.set_scope_univ();
    auto p_unexplored_star =
        Place::resolve_visible(ctx.em, g.scope_context(), "/Sol");
    test::expect_false(p_unexplored_star.has_value());
    test::expect_contains(format_place_error(p_unexplored_star.error()),
                          "You have not explored Sol yet.");

    auto p_unexplored_star_dest =
        Place::resolve_star_or_destination(ctx.em, g.scope_context(), "/Sol");
    test::expect_true(p_unexplored_star_dest.has_value());
    test::expect_eq(p_unexplored_star_dest->level, ScopeLevel::LEVEL_STAR);
    test::expect_eq(p_unexplored_star_dest->snum, 1);
    ctx.em.mutate_star(1, [&](Star& s) { s.mark_explored_by(mortal); });

    auto p_bad_compound_star = Place::resolve_visible(ctx.em, g.scope_context(),
                                                      "/BadStar/SomePlanet");
    test::expect_false(p_bad_compound_star.has_value());
    test::expect_contains(format_place_error(p_bad_compound_star.error()),
                          "No such star BadStar.");

    ctx.em.mutate_planet(1, 1, [&](Planet& p) { p.clear_explored_by(mortal); });
    auto p_unexplored_planet =
        Place::resolve_visible(ctx.em, g.scope_context(), "/Sol/Earth");
    test::expect_false(p_unexplored_planet.has_value());
    test::expect_contains(format_place_error(p_unexplored_planet.error()),
                          "You have not explored Earth yet.");
    auto p_unexplored_planet_dest = Place::resolve_star_or_destination(
        ctx.em, g.scope_context(), "/Sol/Earth");
    test::expect_true(p_unexplored_planet_dest.has_value());
    test::expect_eq(p_unexplored_planet_dest->level, ScopeLevel::LEVEL_PLAN);
    ctx.em.mutate_planet(1, 1, [&](Planet& p) { p.mark_explored_by(mortal); });

    auto p_bad_planet =
        Place::resolve_visible(ctx.em, g.scope_context(), "/Sol/Pluto");
    test::expect_false(p_bad_planet.has_value());
    test::expect_contains(format_place_error(p_bad_planet.error()),
                          "No such planet Pluto.");

    auto p_too_deep =
        Place::resolve_visible(ctx.em, g.scope_context(), "/Sol/Earth/Extra");
    test::expect_false(p_too_deep.has_value());
    test::expect_contains(format_place_error(p_too_deep.error()),
                          "Can't descend to Extra.");

    // 6. Ship reference resolution (#shipnum)
    auto p_valid_ship = Place::resolve_visible(ctx.em, g.scope_context(),
                                               std::format("#{}", carrier_id));
    test::expect_true(p_valid_ship.has_value());
    test::expect_eq(p_valid_ship->level, ScopeLevel::LEVEL_SHIP);
    test::expect_eq(p_valid_ship->shipno, carrier_id);

    auto p_bad_ship_syntax =
        Place::resolve_visible(ctx.em, g.scope_context(), "#abc");
    test::expect_false(p_bad_ship_syntax.has_value());
    test::expect_contains(format_place_error(p_bad_ship_syntax.error()),
                          "You don't own ship #abc.");

    auto p_nonexistent_ship =
        Place::resolve_visible(ctx.em, g.scope_context(), "#8888");
    test::expect_false(p_nonexistent_ship.has_value());

    const shipnum_t alien_ship_id =
        TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
            .owned_by(foreign, 1)
            .in_star_orbit(1, UniverseCoordinates{0.0, 0.0})
            .build();
    auto p_alien_ship = Place::resolve_visible(
        ctx.em, g.scope_context(), std::format("#{}", alien_ship_id));
    test::expect_false(p_alien_ship.has_value());

    auto p_alien_ship_dest = Place::resolve_star_or_destination(
        ctx.em, g.scope_context(), std::format("#{}", alien_ship_id));
    test::expect_false(p_alien_ship_dest.has_value());
    test::expect_true(p_alien_ship_dest.error().kind ==
                      PlaceErrorKind::DontOwnShip);

    auto p_alien_ship_any = Place::resolve_any_target(
        ctx.em, g.scope_context(), std::format("#{}", alien_ship_id));
    test::expect_true(p_alien_ship_any.has_value());
    test::expect_eq(p_alien_ship_any->shipno, alien_ship_id);

    // 7. Pure Place::resolve_visible() covering all PlaceErrorKind & MC/DC
    // conditions
    auto dead_handle = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                           .owned_by(mortal, 1)
                           .in_star_orbit(1, UniverseCoordinates{0.0, 0.0})
                           .build_handle();
    const shipnum_t dead_ship_id = dead_handle->number();
    ctx.em.destroy_ship(*dead_handle);

    ScopeContext scope_ctx{
        .player = mortal,
        .governor = 1,
        .god = false,
        .level = ScopeLevel::LEVEL_PLAN,
        .snum = 1,
        .pnum = 1,
        .shipno = 0,
    };

    // Relative compound path "../Earth" ascends to star then descends to planet
    auto rel_planet = Place::resolve_visible(ctx.em, scope_ctx, "../Earth");
    test::expect_true(rel_planet.has_value());
    test::expect_eq(rel_planet->level, ScopeLevel::LEVEL_PLAN);
    test::expect_eq(rel_planet->pnum, 1);

    // Killed ship fails DontOwnShip; alien ship succeeds when god == true
    auto dead_res = Place::resolve_visible(ctx.em, scope_ctx,
                                           std::format("#{}", dead_ship_id));
    test::expect_false(dead_res.has_value());
    test::expect_true(dead_res.error().kind == PlaceErrorKind::DontOwnShip);

    ScopeContext god_ctx = scope_ctx;
    god_ctx.god = true;
    auto god_alien_res = Place::resolve_visible(
        ctx.em, god_ctx, std::format("#{}", alien_ship_id));
    test::expect_true(god_alien_res.has_value());
    test::expect_eq(god_alien_res->shipno, alien_ship_id);

    // Unexplored star/planet succeeds when god == true under resolve_visible
    ctx.em.mutate_star(1, [&](Star& s) { s.clear_explored_by(mortal); });
    ctx.em.mutate_planet(1, 1, [&](Planet& p) { p.clear_explored_by(mortal); });
    auto god_unexp = Place::resolve_visible(ctx.em, god_ctx, "/Sol/Earth");
    test::expect_true(god_unexp.has_value());
    test::expect_eq(god_unexp->level, ScopeLevel::LEVEL_PLAN);
    ctx.em.mutate_star(1, [&](Star& s) { s.mark_explored_by(mortal); });
    ctx.em.mutate_planet(1, 1, [&](Planet& p) { p.mark_explored_by(mortal); });

    // Missing parent carrier when ascending ".." from docked ship returns
    // ShipNotFound instead of throwing EntityNotFoundError
    ctx.em.mutate_ship(fighter_id, [&](Ship& f) {
      f.dock_into_carrier(shipnum_t{7777});
      ScopeContext orphaned_fighter_ctx{
          .player = mortal,
          .governor = 1,
          .god = false,
          .level = ScopeLevel::LEVEL_SHIP,
          .snum = 1,
          .pnum = 1,
          .shipno = fighter_id,
      };
      auto orphan_up =
          Place::resolve_visible(ctx.em, orphaned_fighter_ctx, "..");
      test::expect_false(orphan_up.has_value());
      test::expect_true(orphan_up.error().kind == PlaceErrorKind::ShipNotFound);
      test::expect_eq(format_place_error(orphan_up.error()),
                      "Ship not found.\n");
      f.dock_into_carrier(carrier_id);
    });
  }

  // --- SectorMap::adjacent tests ---
  {
    Planet adj_planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 8}};
    SectorMap adj_smap(adj_planet);
    adj_smap.clear_dirty();

    // 1. Const adjacent iteration does not mark any sector dirty
    const auto& const_adj_smap = adj_smap;
    int count = 0;
    for (const Sector& s :
         const_adj_smap.adjacent(adj_planet, Coordinates{0, 3})) {
      [[maybe_unused]] auto c = s.coords();
      ++count;
    }
    test::expect_eq(count, 8);
    test::expect_eq(adj_smap.dirty_count(), 0);

    // 2. East-west seam wrapping at x = 0 (neighbors include x = 9 and x = 1)
    std::vector<Coordinates> wrapped_coords;
    for (const Sector& s :
         const_adj_smap.adjacent(adj_planet, Coordinates{0, 3})) {
      wrapped_coords.push_back(s.coords());
    }
    test::expect_true(std::ranges::contains(wrapped_coords, Coordinates{9, 3}));
    test::expect_true(std::ranges::contains(wrapped_coords, Coordinates{1, 3}));
    test::expect_true(std::ranges::contains(wrapped_coords, Coordinates{0, 2}));
    test::expect_true(std::ranges::contains(wrapped_coords, Coordinates{0, 4}));

    // 3. North pole (y = 0) and South pole (y = 7) have exactly 5 neighbors
    int north_pole_count = 0;
    for (const Sector& s :
         const_adj_smap.adjacent(adj_planet, Coordinates{0, 0})) {
      test::expect_ge(s.coords().y, 0);
      test::expect_le(s.coords().y, 1);
      ++north_pole_count;
    }
    test::expect_eq(north_pole_count, 5);

    int south_pole_count = 0;
    for (const Sector& s :
         const_adj_smap.adjacent(adj_planet, Coordinates{5, 7})) {
      test::expect_ge(s.coords().y, 6);
      test::expect_le(s.coords().y, 7);
      ++south_pole_count;
    }
    test::expect_eq(south_pole_count, 5);

    // 4. Mutable adjacent iteration marks dirty ONLY on dereference
    adj_smap.clear_dirty();
    test::expect_eq(adj_smap.dirty_count(), 0);

    auto adj_view = adj_smap.adjacent(adj_planet, Coordinates{5, 4});
    // Creating view did not dereference any sector
    test::expect_eq(adj_smap.dirty_count(), 0);

    // Dereference only the first neighbor
    auto it = adj_view.begin();
    if (it != adj_view.end()) {
      [[maybe_unused]] Sector& s = *it;
      test::expect_eq(adj_smap.dirty_count(), 1);
    }
  }

  // --- constexpr parse_int & string_to_shipnum ---
  {
    static_assert(parse_int("0") == 0);
    static_assert(parse_int("-42") == -42);
    static_assert(parse_int<std::uint8_t>("255") == 255);
    static_assert(!parse_int<std::uint8_t>("256").has_value());
    static_assert(!parse_int<std::uint8_t>("-1").has_value());
    static_assert(!parse_int("+5").has_value());
    static_assert(!parse_int(" 5").has_value());
    static_assert(!parse_int("5 ").has_value());
    static_assert(!parse_int("5abc").has_value());
    static_assert(!parse_int("").has_value());
    static_assert(!parse_int("-").has_value());
    static_assert(!parse_int("--1").has_value());
    static_assert(string_to_shipnum("##17") == shipnum_t{17});
    static_assert(!string_to_shipnum("#0").has_value());

    test::expect_eq(parse_int<std::int32_t>("-2147483648"),
                    std::numeric_limits<std::int32_t>::min());
    test::expect_eq(parse_int<std::int32_t>("2147483647"),
                    std::numeric_limits<std::int32_t>::max());
    test::expect_false(parse_int<std::int32_t>("2147483648").has_value());
    test::expect_false(parse_int<std::int32_t>("-2147483649").has_value());
  }

  // --- Scoped domain enums with fixed underlying type ---
  // Keep out-of-range values representable without UB so fail-fast validators
  // throw and terminate predictably instead of triggering undefined behavior.
  {
    static_assert(!std::is_convertible_v<PlanetType, int>);
    static_assert(!std::is_convertible_v<SectorType, int>);
    static_assert(!std::is_convertible_v<AtmosphereConditions, int>);
    static_assert(std::is_same_v<std::underlying_type_t<PlanetType>, int>);
    static_assert(std::is_same_v<std::underlying_type_t<SectorType>, int>);
    static_assert(
        std::is_same_v<std::underlying_type_t<AtmosphereConditions>, int>);
    static_assert(std::to_underlying(static_cast<PlanetType>(99)) == 99);
    static_assert(std::to_underlying(static_cast<PlanetType>(-1)) == -1);
    static_assert(std::to_underlying(static_cast<SectorType>(99)) == 99);
    static_assert(std::to_underlying(static_cast<SectorType>(-1)) == -1);
    static_assert(std::to_underlying(static_cast<AtmosphereConditions>(99)) ==
                  99);
    static_assert(std::to_underlying(static_cast<AtmosphereConditions>(-1)) ==
                  -1);

    const PlanetValues<int> pv{};
    test::expect_throws<std::out_of_range>(
        [&] { (void)pv[static_cast<PlanetType>(99)]; });
    test::expect_throws<std::out_of_range>(
        [&] { (void)pv[static_cast<PlanetType>(-1)]; });

    const SectorValues<int> sv{};
    test::expect_throws<std::out_of_range>(
        [&] { (void)sv[static_cast<SectorType>(99)]; });
    test::expect_throws<std::out_of_range>(
        [&] { (void)sv[static_cast<SectorType>(-1)]; });
  }

  // --- Recipient value type ---
  {
    static_assert(std::is_aggregate_v<Recipient>);
    constexpr Recipient empty{};
    static_assert(empty.player == player_t{0});
    static_assert(empty.governor == governor_t{0});
    constexpr Recipient p1_g1{.player = player_t{1}, .governor = governor_t{1}};
    constexpr Recipient p1_g2{.player = player_t{1}, .governor = governor_t{2}};
    constexpr Recipient p2_g1{.player = player_t{2}, .governor = governor_t{1}};
    static_assert(noexcept(p1_g1 <=> p1_g2));
    static_assert(p1_g1 == Recipient{player_t{1}, governor_t{1}});
    static_assert(p1_g1 != p1_g2);
    static_assert(p1_g1 < p1_g2);
    static_assert(p1_g2 < p2_g1);
    const std::flat_set<Recipient> unique{p2_g1, p1_g2, p1_g1, p1_g2};
    test::expect_eq(unique.size(), 3zu);
    test::expect_eq(*unique.begin(), p1_g1);
    test::expect_eq(*std::prev(unique.end()), p2_g1);
  }

  // --- Actor value type ---
  {
    static_assert(std::is_aggregate_v<Actor>);
    constexpr Actor empty{};
    static_assert(empty.player == player_t{0});
    static_assert(empty.governor == governor_t{0});
    static_assert(!empty.god);
    static_assert(!empty.is_leader());
    static_assert(empty.recipient() == Recipient{});

    constexpr Actor leader{
        .player = player_t{2}, .governor = leader_governor_id, .god = false};
    constexpr Actor subgov{
        .player = player_t{2}, .governor = governor_t{3}, .god = false};
    constexpr Actor deity{
        .player = player_t{1}, .governor = leader_governor_id, .god = true};

    static_assert(leader.is_leader());
    static_assert(!subgov.is_leader());
    static_assert(deity.is_leader());
    static_assert(subgov.recipient() == Recipient{player_t{2}, governor_t{3}});

    static_assert(!leader.can_see(false));
    static_assert(leader.can_see(true));
    static_assert(deity.can_see(false));
    static_assert(deity.can_see(true));

    static_assert(noexcept(leader <=> subgov));
    constexpr Actor leader_god{
        .player = player_t{2}, .governor = leader_governor_id, .god = true};
    static_assert(leader ==
                  Actor{player_t{2}, leader_governor_id, /*god=*/false});
    static_assert(leader < leader_god);
    static_assert(deity < leader);
    const std::flat_set<Actor> unique{leader_god, leader, deity, leader};
    test::expect_eq(unique.size(), 3zu);
    test::expect_eq(*unique.begin(), deity);
    test::expect_eq(*std::prev(unique.end()), leader_god);
  }

  std::println(std::cout, "✓ All Coordinates & API Integration tests passed!");
  return 0;
}
