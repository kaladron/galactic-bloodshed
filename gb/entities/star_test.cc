// SPDX-License-Identifier: Apache-2.0

/// \file star_test.cc
/// \brief Unit tests for Star class methods, planet name manipulation,
/// auto-resizing, and bounds checking.

import dallib;
import gb.entities;
import test;
import std;

int main() {
  // Direct Star constructor and primary-key validation
  std::println(std::cout, "Direct Star constructor and PK validation...");
  {
    Star named_star{3, "Sirius", {150.0, -250.0}};
    test::expect_eq(named_star.star_id(), starnum_t{3});
    test::expect_eq(named_star.get_name(), "Sirius");
    test::expect_eq(named_star.coordinates(),
                    UniverseCoordinates{150.0, -250.0});
    test::expect_eq(named_star.numplanets(), 0);

    // Constructing a Star with star_id == 0 or uninitialized star_struct throws
    test::expect_throws<std::invalid_argument>(
        []() { (void)Star{starnum_t{0}, "Invalid"}; });
    test::expect_throws<std::invalid_argument>([]() {
      (void)StarPersistence::from_struct(star_struct{.name = "MissingId"});
    });
    std::println(std::cout, "  ✓ Direct constructor and PK validation work");
  }

  // Basic star creation with vector of planet names
  std::println(std::cout, "Basic star creation with planet names...");
  {
    Star star{starnum_t{1}, "Sol"};
    star.set_planet_name(1, "Mercury");
    star.set_planet_name(2, "Venus");
    star.set_planet_name(3, "Earth");

    test::expect_eq(star.get_name(), "Sol");
    test::expect_eq(star.numplanets(), 3);
    test::expect_eq(star.get_planet_name(1), "Mercury");
    test::expect_eq(star.get_planet_name(2), "Venus");
    test::expect_eq(star.get_planet_name(3), "Earth");
    std::println(std::cout, "  ✓ Basic creation and access works");
  }

  // Bounds checking on get_planet_name (out of range throws exception)
  std::println(std::cout, "Bounds checking on get_planet_name...");
  {
    Star star{starnum_t{1}, "Test"};
    star.set_planet_name(1, "Planet1");
    star.set_planet_name(2, "Planet2");

    // Valid access
    test::expect_eq(star.get_planet_name(1), "Planet1");
    test::expect_eq(star.get_planet_name(2), "Planet2");

    // Out of bounds - should throw exception
    test::expect_throws<std::runtime_error>(
        [&]() { (void)star.get_planet_name(0); });
    test::expect_throws<std::runtime_error>(
        [&]() { (void)star.get_planet_name(3); });
    std::println(std::cout, "  ✓ Out of bounds access throws exception");
  }

  // planet_name_isset bounds checking (throws on out of bounds)
  std::println(std::cout, "planet_name_isset bounds checking...");
  {
    Star star{starnum_t{1}, "Test"};
    star.set_planet_name(1, "Planet1");
    star.set_planet_name(3, "Planet3");

    test::expect_true(star.planet_name_isset(1));   // Has name
    test::expect_false(star.planet_name_isset(2));  // Empty name
    test::expect_true(star.planet_name_isset(3));   // Has name

    // Out of bounds - should throw exception
    test::expect_throws<std::runtime_error>(
        [&]() { (void)star.planet_name_isset(0); });
    test::expect_throws<std::runtime_error>(
        [&]() { (void)star.planet_name_isset(99); });
    std::println(
        std::cout,
        "  ✓ planet_name_isset works correctly and throws on out of bounds");
  }

  // set_planet_name with auto-resize
  std::println(std::cout, "set_planet_name with auto-resize...");
  {
    Star star{1, "Test"};
    star.set_planet_name(1, "Planet1");
    test::expect_eq(star.numplanets(), 1);

    // Set planet at 1-based index 6 - should auto-resize vector to 6
    star.set_planet_name(6, "Jupiter");
    test::expect_eq(star.numplanets(), 6);

    // Check that intermediate planets exist but are empty
    test::expect_eq(star.get_planet_name(1), "Planet1");
    test::expect_eq(star.get_planet_name(2), "");
    test::expect_eq(star.get_planet_name(3), "");
    test::expect_eq(star.get_planet_name(4), "");
    test::expect_eq(star.get_planet_name(5), "");
    test::expect_eq(star.get_planet_name(6), "Jupiter");
    test::expect_throws<std::runtime_error>(
        [&]() { star.set_planet_name(0, "Invalid"); });
    std::println(std::cout, "  ✓ Auto-resize works correctly");
  }

  // Overwriting existing planet names
  std::println(std::cout, "Overwriting existing planet names...");
  {
    Star star{1, "Test"};
    star.set_planet_name(1, "OldName");
    test::expect_eq(star.get_planet_name(1), "OldName");

    star.set_planet_name(1, "NewName");
    test::expect_eq(star.get_planet_name(1), "NewName");
    test::expect_eq(star.numplanets(), 1);  // Size unchanged
    std::println(std::cout, "  ✓ Overwriting works correctly");
  }

  // Empty star (no planets, bounds checking throws)
  std::println(std::cout, "Empty star (no planets)...");
  {
    Star star{1, "EmptyStar"};
    test::expect_eq(star.numplanets(), 0);

    // Out of bounds access should throw
    test::expect_throws<std::runtime_error>(
        [&]() { (void)star.get_planet_name(1); });

    // planet_name_isset should also throw
    test::expect_throws<std::runtime_error>(
        [&]() { (void)star.planet_name_isset(1); });

    std::println(
        std::cout,
        "  ✓ Empty star works correctly with exception-based bounds checking");
  }

  // numplanets() reflects vector size
  std::println(std::cout, "numplanets() reflects vector size...");
  {
    Star star{1, "Test"};
    test::expect_eq(star.numplanets(), 0);

    // Construct from domain constructor and populate planet names
    Star star2{starnum_t{1}, "Test"};
    star2.set_planet_name(1, "P1");
    star2.set_planet_name(2, "P2");
    star2.set_planet_name(3, "P3");
    test::expect_eq(star2.numplanets(), 3);

    // Modify through Star interface
    star2.set_planet_name(4, "P4");
    test::expect_eq(star2.numplanets(), 4);
    std::println(std::cout, "  ✓ numplanets() correctly reflects vector size");
  }

  // Star::control tests
  std::println(std::cout, "Star::control administrative authorization...");
  {
    Star star{1, "SectorGovStar"};

    // Governor 1 (primary race leader) always has administrative control
    test::expect_true(star.control(1, 1));
    test::expect_true(star.control(2, 1));

    // Default governor is 1, so any subordinate governor query for non-assigned
    // player fails
    test::expect_false(star.control(1, 2));
    test::expect_false(star.control(1, 3));

    // Assign specific governor for player 1
    star.set_governor(1, 3);
    test::expect_true(star.control(1, 1));   // Primary leader still controls
    test::expect_true(star.control(1, 3));   // Assigned governor has control
    test::expect_false(star.control(1, 2));  // Other governors do not

    // Player 2's assignment is isolated
    star.set_governor(2, 4);
    test::expect_true(star.control(2, 4));
    test::expect_false(star.control(2, 3));
    test::expect_false(star.control(1, 4));
    std::println(std::cout, "  ✓ Star::control correctly authorizes governors");
  }

  // Exploration domain methods
  std::println(std::cout, "Star exploration domain methods...");
  {
    Star star{1, "Alpha"};

    test::expect_false(star.is_explored());
    test::expect_false(star.is_explored_by(player_t{1}));
    test::expect_false(star.is_explored_by(player_t{2}));

    star.mark_explored_by(player_t{1});
    test::expect_true(star.is_explored());
    test::expect_true(star.is_explored_by(player_t{1}));
    test::expect_false(star.is_explored_by(player_t{2}));

    star.mark_explored_by(player_t{2});
    test::expect_true(star.is_explored());
    test::expect_true(star.is_explored_by(player_t{1}));
    test::expect_true(star.is_explored_by(player_t{2}));

    star.clear_explored_by(player_t{1});
    test::expect_false(star.is_explored_by(player_t{1}));
    test::expect_true(star.is_explored_by(player_t{2}));
    test::expect_true(star.is_explored());

    star.clear_all_explored();
    test::expect_false(star.is_explored());
    test::expect_false(star.is_explored_by(player_t{2}));
    std::println(std::cout, "  ✓ Star exploration methods work as expected");
  }

  // Inhabitation domain methods
  std::println(std::cout, "Star inhabitation domain methods...");
  {
    Star star{1, "Beta"};

    test::expect_false(star.is_inhabited());
    test::expect_false(star.is_inhabited_by(player_t{1}));
    test::expect_false(star.is_inhabited_by(player_t{2}));

    star.mark_inhabited_by(player_t{1});
    test::expect_true(star.is_inhabited());
    test::expect_true(star.is_inhabited_by(player_t{1}));
    test::expect_false(star.is_inhabited_by(player_t{2}));

    star.mark_inhabited_by(player_t{2});
    test::expect_true(star.is_inhabited_by(player_t{2}));

    star.clear_inhabited_by(player_t{1});
    test::expect_false(star.is_inhabited_by(player_t{1}));
    test::expect_true(star.is_inhabited_by(player_t{2}));
    test::expect_true(star.is_inhabited());

    star.clear_all_inhabitants();
    test::expect_false(star.is_inhabited());
    test::expect_false(star.is_inhabited_by(player_t{2}));

    // Verify read-only std::flat_set<player_t> accessor
    star.mark_inhabited_by(player_t{3});
    test::expect_true(star.is_inhabited_by(player_t{3}));
    test::expect_true(star.inhabited().contains(player_t{3}));
    test::expect_eq(star.inhabited().size(), 1zu);

    std::println(std::cout, "  ✓ Star inhabitation methods work as expected");
  }

  // AP, governor, and ground_assaults sparse map tests
  std::println(
      std::cout,
      "Star AP, governor, and ground_assaults sparse map accessors...");
  {
    Star star{1, "Gamma"};
    const Star& cstar = star;

    // Read-only access on unpopulated star returns defaults without mutating
    static_assert(!std::is_reference_v<decltype(star.AP(player_t{1}))>);
    test::expect_eq(star.AP(player_t{1}), 0);
    test::expect_eq(cstar.AP(player_t{1}), 0);
    test::expect_false(cstar.has_AP(player_t{1}));
    test::expect_false(cstar.has_any_AP());
    test::expect_eq(star.governor(player_t{1}), Race::leader_id);
    test::expect_eq(cstar.governor(player_t{1}), Race::leader_id);
    test::expect_eq(cstar.ground_assault_count(player_t{1}, player_t{2}), 0u);
    test::expect_true(StarPersistence::to_struct(cstar).AP.empty());
    test::expect_true(StarPersistence::to_struct(cstar).governor.empty());
    test::expect_true(
        StarPersistence::to_struct(cstar).ground_assaults.empty());

    star.set_AP(player_t{1}, 42);
    star.set_AP(player_t{2}, 99);
    test::expect_true(cstar.has_any_AP());
    test::expect_true(cstar.has_AP(player_t{1}));
    test::expect_eq(cstar.AP(player_t{1}), 42);
    test::expect_eq(cstar.AP(player_t{2}), 99);

    // Zero set_AP prunes sparse entries; out-of-range values fail fast
    star.set_AP(player_t{1}, 0);
    test::expect_false(cstar.has_AP(player_t{1}));
    test::expect_eq(cstar.AP(player_t{1}), 0);
    test::expect_throws<std::out_of_range>(
        [&]() { star.set_AP(player_t{2}, -10); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.set_AP(player_t{2}, 256); });
    star.set_AP(player_t{2}, 0);
    test::expect_false(cstar.has_AP(player_t{2}));
    test::expect_false(cstar.has_any_AP());

    // add_AP saturates at LIMIT_APs and floors/prunes at 0 (including
    // INT32_MIN)
    star.add_AP(player_t{1}, 50);
    test::expect_eq(cstar.AP(player_t{1}), 50);
    star.add_AP(player_t{1}, std::numeric_limits<ap_delta_t>::max());
    test::expect_eq(cstar.AP(player_t{1}), LIMIT_APs);
    star.add_AP(player_t{1}, std::numeric_limits<ap_delta_t>::min());
    test::expect_false(cstar.has_AP(player_t{1}));

    // add_AP_capped respects default LIMIT_APs, custom cap, saturation, and
    // zero pruning
    star.add_AP_capped(player_t{3}, 100);
    test::expect_eq(cstar.AP(player_t{3}), 100);
    star.add_AP_capped(player_t{3}, 100, 150);
    test::expect_eq(cstar.AP(player_t{3}), 150);
    star.add_AP_capped(player_t{3}, std::numeric_limits<ap_delta_t>::max(),
                       LIMIT_APs);
    test::expect_eq(cstar.AP(player_t{3}), LIMIT_APs);
    star.add_AP_capped(player_t{3}, -500);
    test::expect_false(cstar.has_AP(player_t{3}));

    // deduct_AP clamps at 0 and prunes sparse entries without underflow
    star.set_AP(player_t{4}, 30);
    star.deduct_AP(player_t{4}, 10);
    test::expect_eq(cstar.AP(player_t{4}), 20);
    star.deduct_AP(player_t{4}, 20);
    test::expect_false(cstar.has_AP(player_t{4}));
    star.deduct_AP(player_t{4}, LIMIT_APs);
    test::expect_false(cstar.has_AP(player_t{4}));
    test::expect_throws<std::out_of_range>(
        [&]() { star.deduct_AP(player_t{4}, -1); });

    static_assert(!std::convertible_to<ap_t, std::int32_t>);
    static_assert(!std::convertible_to<ap_t, iq_t>);
    static_assert(std::same_as<ap_delta_t, std::int32_t>);
    static_assert(noexcept(ap_t{}) && ap_t{}.value() == 0);
    static_assert(!ap_t::try_from(-1).has_value() && ap_t::try_from(0) == 0 &&
                  ap_t::try_from(LIMIT_APs.value()) == LIMIT_APs &&
                  !ap_t::try_from(LIMIT_APs.value() + 1).has_value());
    static_assert(ap_t::clamped(-5) == 0 && ap_t::clamped(500) == LIMIT_APs);

    test::expect_eq(cstar.recipient_for(player_t{1}),
                    (Recipient{player_t{1}, Race::leader_id}));
    star.set_governor(player_t{1}, 3);
    test::expect_eq(cstar.governor(player_t{1}), 3);
    test::expect_eq(cstar.recipient_for(player_t{1}),
                    (Recipient{player_t{1}, governor_t{3}}));
    test::expect_eq(StarPersistence::to_struct(cstar).governor.size(), 1zu);

    // Resetting governor to Race::leader_id erases the sparse entry
    star.set_governor(player_t{1}, Race::leader_id);
    test::expect_eq(cstar.governor(player_t{1}), Race::leader_id);
    test::expect_eq(cstar.recipient_for(player_t{1}),
                    (Recipient{player_t{1}, Race::leader_id}));
    test::expect_true(StarPersistence::to_struct(cstar).governor.empty());

    // Ground assaults: ignore count == 0, saturate UINT32_MAX, prune empty map
    star.record_ground_assault(player_t{1}, player_t{2}, 0);
    test::expect_true(
        StarPersistence::to_struct(cstar).ground_assaults.empty());
    star.record_ground_assault(player_t{1}, player_t{2}, 2);
    star.record_ground_assault(player_t{1}, player_t{3},
                               std::numeric_limits<std::uint32_t>::max());
    star.record_ground_assault(player_t{1}, player_t{3}, 5);
    test::expect_eq(cstar.ground_assault_count(player_t{1}, player_t{2}), 2u);
    test::expect_eq(cstar.ground_assault_count(player_t{1}, player_t{3}),
                    std::numeric_limits<std::uint32_t>::max());
    star.clear_ground_assaults(player_t{1}, player_t{2});
    test::expect_eq(cstar.ground_assault_count(player_t{1}, player_t{2}), 0u);
    test::expect_eq(StarPersistence::to_struct(cstar).ground_assaults.size(),
                    1zu);
    star.clear_ground_assaults(player_t{1}, player_t{3});
    test::expect_true(
        StarPersistence::to_struct(cstar).ground_assaults.empty());
    star.clear_ground_assaults(player_t{1}, player_t{2});
    star.record_ground_assault(player_t{2}, player_t{1}, 1);
    star.clear_all_ground_assaults();
    test::expect_true(
        StarPersistence::to_struct(cstar).ground_assaults.empty());

    // Bounds checking throws std::out_of_range on player_t < 1 or gov < 1
    test::expect_throws<std::out_of_range>(
        [&]() { (void)star.AP(player_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)cstar.AP(player_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)cstar.has_AP(player_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.set_AP(player_t{0}, 5); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.add_AP(player_t{0}, 5); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.add_AP_capped(player_t{0}, 5); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.deduct_AP(player_t{0}, 5); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)star.governor(player_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)star.recipient_for(player_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.set_governor(player_t{0}, 2); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.set_governor(player_t{1}, governor_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)cstar.control(player_t{0}, governor_t{1}); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)cstar.control(player_t{1}, governor_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.mark_explored_by(player_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.mark_inhabited_by(player_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.record_ground_assault(player_t{0}, player_t{1}); });
    test::expect_throws<std::out_of_range>(
        [&]() { (void)cstar.ground_assault_count(player_t{1}, player_t{0}); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.clear_ground_assaults(player_t{0}, player_t{1}); });
    test::expect_throws<std::out_of_range>(
        [&]() { star.clear_ground_assaults(player_t{1}, player_t{0}); });
    std::println(std::cout,
                 "  ✓ Star AP, governor, and ground_assaults verified");
  }

  // get_random_planet_index tests
  std::println(std::cout, "Star get_random_planet_index tests...");
  {
    // Case 0: Empty star (0 planets) returns sentinel 0
    Star star0{1, "Void"};
    test::expect_eq(star0.get_random_planet_index(), planetnum_t{0});

    // Case 1: Single planet system always returns index 1
    Star star1{starnum_t{1}, "Solo"};
    star1.set_planet_name(1, "SingleWorld");
    test::expect_eq(star1.get_random_planet_index(), planetnum_t{1});

    // Case 2: Multi-planet system returns a valid index in range [1,
    // numplanets]
    Star star3{starnum_t{1}, "Trio"};
    star3.set_planet_name(1, "World1");
    star3.set_planet_name(2, "World2");
    star3.set_planet_name(3, "World3");
    for (int i = 0; i < 20; ++i) {
      planetnum_t p = star3.get_random_planet_index();
      test::expect_true(p >= 1 && p <= star3.numplanets());
    }

    std::println(std::cout, "  ✓ get_random_planet_index verified (bounds)");
  }

  // coordinates, validated setters, and stability/nova mutators
  std::println(
      std::cout,
      "Star coordinates, validated setters, and stability/nova mutators...");
  {
    static_assert(std::is_aggregate_v<star_struct>);
    static_assert(!std::is_aggregate_v<Star>);
    static_assert(!std::is_default_constructible_v<Star>);
    static_assert(!std::constructible_from<Star, star_struct>);
    static_assert(![]<typename T = Star> { return requires { T{}; }; }());
    static_assert(std::constructible_from<Star, starnum_t, std::string_view,
                                          UniverseCoordinates>);
    static_assert(![]<typename T>() {
      return requires(const T& s) { s.get_struct(); } ||
             requires(const T& s) { s.to_struct(); } ||
             requires { &T::validate_player_id; } ||
             requires { &T::validate_governor_id; } ||
             requires { &T::validate_coordinates; } ||
             requires { &T::validate_stability; } ||
             requires { &T::validate_nova_stage; } ||
             requires { &T::validate_temperature; } ||
             requires { &T::validate_gravity; };
    }.template operator()<Star>());
    Star star{1, "", {450.0, -850.0}};
    static_assert(
        std::is_const_v<std::remove_reference_t<decltype(star.explored())>>);
    static_assert(
        std::is_const_v<std::remove_reference_t<decltype(star.inhabited())>>);
    static_assert(!std::is_reference_v<decltype(star.coordinates())>);
    static_assert(!std::is_reference_v<decltype(star.stability())>);
    static_assert(!std::is_reference_v<decltype(star.nova_stage())>);
    static_assert(!std::is_reference_v<decltype(star.temperature())>);
    static_assert(!std::is_reference_v<decltype(star.gravity())>);

    test::expect_eq(star.coordinates(), UniverseCoordinates(450.0, -850.0));
    star.set_coordinates(UniverseCoordinates(-100.0, 200.0));
    test::expect_eq(star.coordinates().x, -100.0);
    test::expect_eq(star.coordinates().y, 200.0);
    test::expect_eq(star.coordinates(), UniverseCoordinates(-100.0, 200.0));

    // Reject non-finite coordinates on direct constructor and setter
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)Star{1, "BadX", {nan, 0.0}}; });
    test::expect_throws<std::invalid_argument>(
        [&]() { star.set_coordinates({0.0, inf}); });
    test::expect_throws<std::invalid_argument>(
        [&]() { star.set_coordinates({-inf, 0.0}); });

    // Validated scalar setters reject out-of-range / non-finite values
    star.set_stability(0);
    star.set_stability(100);
    test::expect_eq(star.stability(), 100);
    test::expect_throws<std::invalid_argument>(
        [&]() { star.set_stability(-1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { star.set_stability(101); });

    star.set_nova_stage(0);
    star.set_nova_stage(15);
    test::expect_eq(star.nova_stage(), 15);
    test::expect_throws<std::invalid_argument>(
        [&]() { star.set_nova_stage(-1); });

    star.set_temperature(0);
    star.set_temperature(120);
    test::expect_eq(star.temperature(), 120);
    test::expect_throws<std::invalid_argument>(
        [&]() { star.set_temperature(-1); });

    star.set_gravity(0.0);
    star.set_gravity(2.5);
    test::expect_eq(star.gravity(), 2.5);
    test::expect_throws<std::invalid_argument>(
        [&]() { star.set_gravity(-0.1); });
    test::expect_throws<std::invalid_argument>(
        [&]() { star.set_gravity(nan); });
    test::expect_throws<std::invalid_argument>(
        [&]() { star.set_gravity(inf); });

    // destabilize(): rejects negative delta, no-op on 0 or active nova, clamps
    // at 100 with saturation
    star.set_nova_stage(0);
    star.set_stability(50);
    test::expect_throws<std::invalid_argument>([&]() { star.destabilize(-1); });
    star.destabilize(0);
    test::expect_eq(star.stability(), 50);
    star.destabilize(10);
    test::expect_eq(star.stability(), 60);
    star.destabilize(std::numeric_limits<int>::max());
    test::expect_eq(star.stability(), 100);
    star.set_nova_stage(2);
    star.set_stability(50);
    star.destabilize(10);
    test::expect_eq(star.stability(), 50);

    // update_stability(): nova end, mid-nova, low-stability floor, mid-range
    // drift, and nova start transition
    star.set_nova_stage(TERMINAL_NOVA_STAGE + 1);
    test::expect_true(star.update_stability() == NovaEvent::Ended);
    test::expect_eq(star.nova_stage(), 0);
    test::expect_eq(star.stability(), 20);

    star.set_nova_stage(3);
    test::expect_true(star.update_stability() == NovaEvent::None);
    test::expect_eq(star.nova_stage(), 4);

    star.set_nova_stage(0);
    star.set_stability(0);
    test::expect_true(star.update_stability() == NovaEvent::None);
    test::expect_ge(star.stability(), 0);

    star.set_stability(50);
    test::expect_true(star.update_stability() == NovaEvent::None);
    test::expect_true(star.stability() >= 49 && star.stability() <= 53);

    bool nova_started = false;
    for (int i = 0; i < 64 && !nova_started; ++i) {
      star.set_nova_stage(0);
      star.set_stability(100);
      if (star.update_stability() == NovaEvent::Started) {
        nova_started = true;
        test::expect_eq(star.nova_stage(), 1);
        test::expect_eq(star.stability(), 100);
      }
    }
    test::expect_true(nova_started);

    std::println(std::cout, "  ✓ coordinates, setters, destabilize(), and "
                            "update_stability() verified");
  }

  // StarPersistence hydration validation and sparse pruning
  std::println(std::cout, "StarPersistence hydration validation...");
  {
    const auto expect_bad = [](auto mutator) {
      star_struct bad{.name = "Bad", .star_id = 1};
      mutator(bad);
      test::expect_throws<std::invalid_argument>(
          [&]() { (void)StarPersistence::from_struct(bad); });
    };
    const double nan = std::numeric_limits<double>::quiet_NaN();
    expect_bad([&](star_struct& s) { s.coordinates = {nan, 0.0}; });
    expect_bad([](star_struct& s) { s.stability = -1; });
    expect_bad([](star_struct& s) { s.stability = 101; });
    expect_bad([](star_struct& s) { s.nova_stage = -1; });
    expect_bad([](star_struct& s) { s.temperature = -1; });
    expect_bad([](star_struct& s) { s.gravity = -0.5; });
    expect_bad([&](star_struct& s) { s.gravity = nan; });
    expect_bad([](star_struct& s) { s.governor[player_t{0}] = governor_t{1}; });
    expect_bad([](star_struct& s) { s.governor[player_t{1}] = governor_t{0}; });
    expect_bad([](star_struct& s) { s.AP[player_t{0}] = 10; });
    test::expect_throws<std::out_of_range>([]() { (void)ap_t{-5}; });
    test::expect_throws<std::out_of_range>([]() { (void)ap_t{256}; });
    expect_bad([](star_struct& s) { s.explored.insert(player_t{0}); });
    expect_bad([](star_struct& s) { s.inhabited.insert(player_t{0}); });
    expect_bad([](star_struct& s) {
      s.ground_assaults[player_t{0}][player_t{1}] = 1;
    });
    expect_bad([](star_struct& s) {
      s.ground_assaults[player_t{1}][player_t{0}] = 1;
    });

    // Sparse default entries are pruned on hydration
    star_struct sparse{.name = "Sparse", .star_id = 1};
    sparse.governor[player_t{1}] = Race::leader_id;
    sparse.governor[player_t{2}] = governor_t{3};
    sparse.AP[player_t{1}] = 0;
    sparse.AP[player_t{2}] = 40;
    sparse.ground_assaults[player_t{1}][player_t{2}] = 0;
    sparse.ground_assaults[player_t{2}][player_t{1}] = 3;
    Star hydrated = StarPersistence::from_struct(sparse);
    const star_struct& out = StarPersistence::to_struct(hydrated);
    test::expect_false(out.governor.contains(player_t{1}));
    test::expect_eq(hydrated.governor(player_t{2}), governor_t{3});
    test::expect_false(hydrated.has_AP(player_t{1}));
    test::expect_eq(hydrated.AP(player_t{2}), 40);
    test::expect_false(out.ground_assaults.contains(player_t{1}));
    test::expect_eq(hydrated.ground_assault_count(player_t{2}, player_t{1}),
                    3u);
    test::expect_eq(StarPersistence::from_struct(out), hydrated);
    std::println(std::cout,
                 "  ✓ Star hydration validation and pruning verified");
  }

  std::println(std::cout, "\n✓ All Star class tests passed!");
  return 0;
}
