// SPDX-License-Identifier: Apache-2.0

/// \file vn_test.cc
/// \brief Unit tests for select_victim_to_steal_from candidate priority
/// ordering.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import gb.turn;
import test;
import std;

int main() {
  // Fixed RNG seed for test determinism
  seed_rand(42);

  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  // =========================================================================
  // 1. select_victim_to_steal_from candidate priority ordering tests
  // =========================================================================
  {
    Planet planet{PlanetId{1, 1}};

    // Set up resources on planet colonies for various players
    planet.ensure_colony(2);
    planet.ensure_colony(3).deposit(CommodType::RESOURCE, 500);
    planet.ensure_colony(4).deposit(CommodType::RESOURCE, 1000);
    planet.ensure_colony(5);

    // 1. Order [2, 3, 4, 5] -> Should pick player 3 (first with resources > 0)
    std::vector<player_t> order1 = {player_t{2}, player_t{3}, player_t{4},
                                    player_t{5}};
    auto victim1 =
        test::require_value(planet.select_victim_to_steal_from(order1));
    test::expect_eq(victim1.value, 3);

    // 2. Order [4, 3, 2, 5] -> Should pick player 4
    std::vector<player_t> order2 = {player_t{4}, player_t{3}, player_t{2},
                                    player_t{5}};
    auto victim2 =
        test::require_value(planet.select_victim_to_steal_from(order2));
    test::expect_eq(victim2.value, 4);

    // 3. Order [2, 5] -> None have resources -> Should return std::nullopt
    std::vector<player_t> order3 = {player_t{2}, player_t{5}};
    auto victim3 = planet.select_victim_to_steal_from(order3);
    test::expect_false(victim3.has_value());

    // 4. Test shuffled_indices produces valid race IDs permutation
    auto rand_ids = shuffled_indices(2, 6);  // 2 to 5 inclusive
    test::expect_eq(rand_ids.size(), 4);
    std::set<int> seen(rand_ids.begin(), rand_ids.end());
    test::expect_eq(seen.size(), 4);
    test::expect_true(seen.contains(2) && seen.contains(3) &&
                      seen.contains(4) && seen.contains(5));

    std::println(std::cout, "✓ select_victim_to_steal_from unit tests passed");
  }

  JsonStore store(db);
  StarRepository star_repo(store);
  PlanetRepository planet_repo(store);
  RaceRepository race_repo(store);
  UniverseRepository universe_repo(store);

  race_repo.save(
      make_test_race({.player = 1, .name = "Deity", .role = RaceRole::God}));
  race_repo.save(make_test_race({.player = 2, .name = "Terran"}));
  race_repo.save(make_test_race({.player = 3, .name = "Martian"}));
  race_repo.save(make_test_race({.player = 4, .name = "Jovian"}));
  race_repo.save(make_test_race({.player = 5, .name = "VN Machine"}));

  // =========================================================================
  // 2. find_closest_stars tests (including Bug 1: Star 1 Orbit Search Fix)
  // =========================================================================
  {
    std::println(std::cout, "\nTest: find_closest_stars");

    // Setup 4 stars:
    // Star 1 at (0, 0)
    // Star 2 at (10, 0) -> dist to Star 1 is 10
    // Star 3 at (25, 0) -> dist to Star 1 is 25
    // Star 4 at (100, 0) -> dist to Star 1 is 100
    Universe udata{};
    universe_repo.save(udata);

    TestStarBuilder(em, db, "Star1", 1)
        .with_position(0.0, 0.0)
        .with_planet_names({"P1", "P2"})
        .build();
    TestStarBuilder(em, db, "Star2", 2)
        .with_position(10.0, 0.0)
        .with_planet_names({"P1", "P2"})
        .build();
    TestStarBuilder(em, db, "Star3", 3)
        .with_position(25.0, 0.0)
        .with_planet_names({"P1"})
        .build();
    TestStarBuilder(em, db, "Star4", 4)
        .with_position(100.0, 0.0)
        .with_planet_names({"P1"})
        .build();

    planet_repo.save(Planet{PlanetId{1, 1}});
    planet_repo.save(Planet{PlanetId{1, 2}});
    planet_repo.save(Planet{PlanetId{2, 1}});
    planet_repo.save(Planet{PlanetId{2, 2}});
    planet_repo.save(Planet{PlanetId{3, 1}});
    planet_repo.save(Planet{PlanetId{4, 1}});

    // Test search from Star 1: Closest is Star 2 (dist 10), second closest is
    // Star 3 (dist 25)
    auto res0 =
        find_closest_stars(em, starnum_t{1}, UniverseCoordinates{0.0, 0.0});
    test::expect_eq(res0.closest, starnum_t{2});
    test::expect_eq(res0.second_closest, starnum_t{3});

    // Test search from Star 2: Closest is Star 1 (dist 10), second closest is
    // Star 3 (dist 15)
    auto res1 =
        find_closest_stars(em, starnum_t{2}, UniverseCoordinates{10.0, 0.0});
    test::expect_eq(res1.closest, starnum_t{1});
    test::expect_eq(res1.second_closest, starnum_t{3});

    std::println(
        std::cout,
        "  ✓ find_closest_stars accurately finds nearest non-orbiting stars");
  }

  // =========================================================================
  // 3. select_berserker_destination tests (including Bug 2: Zero-Planet Guard)
  // =========================================================================
  {
    std::println(std::cout, "\nTest: select_berserker_destination");

    TurnStats stats{};
    stats.VN_brain.most_mad = player_t{2};

    em.mutate_universe([](Universe& u) {
      u.set_vn_target(2, VnTargetRecord(2, starnum_t{2}, starnum_t{2}));
      u.set_vn_target(3, VnTargetRecord(2, starnum_t{4}, starnum_t{4}));
    });

    auto bers_ship = TestShipBuilder(ShipType::OTYPE_BERS)
                         .numbered(200)
                         .owned_by(5)
                         .build_in_memory();
    bers_ship->install_hyperdrive();
    bers_ship->install_crystal_mount();
    bers_ship->mount_crystal();
    auto* bers = bers_ship->as<BerserkerShip>();
    test::expect_true(bers != nullptr);

    select_berserker_destination(em, *bers, stats);

    test::expect_true(bers->bombard());
    test::expect_eq(
        test::require_value(destination_planet(bers->destination())).star(),
        starnum_t{2});
    test::expect_eq(bers->target(), player_t{2});
    test::expect_true(bers->is_busy());
    test::expect_true(bers->hyper_drive().on);
    test::expect_eq(bers->hyper_drive().charge, HYPER_DRIVE_READY_CHARGE);

    // Test hitlist target routing when only primary_star is recorded
    em.mutate_universe([](Universe& u) {
      u.set_vn_target(3, VnTargetRecord(1, starnum_t{4}, std::nullopt));
    });
    stats.VN_brain.most_mad = player_t{3};
    for (int i = 0; i < 10; ++i) {
      select_berserker_destination(em, *bers, stats);
      test::expect_true(bers->destination() ==
                        ShipDestination{PlanetDestination{
                            PlanetId{starnum_t{4}, planetnum_t{1}}}});
    }

    // Test hitlist target routing when only secondary_star is recorded
    em.mutate_universe([](Universe& u) {
      u.set_vn_target(3, VnTargetRecord(1, std::nullopt, starnum_t{2}));
    });
    for (int i = 0; i < 10; ++i) {
      select_berserker_destination(em, *bers, stats);
      test::expect_eq(
          test::require_value(destination_planet(bers->destination())).star(),
          starnum_t{2});
    }

    // Test fallback to random valid star [1, num_stars] when offender only
    // killed VNs in deep space (both primary_star and secondary_star are
    // std::nullopt)
    em.mutate_universe([](Universe& u) {
      u.set_vn_target(3, VnTargetRecord(3, std::nullopt, std::nullopt));
    });
    select_berserker_destination(em, *bers, stats);
    const auto fallback_star =
        test::require_value(destination_star(bers->destination()));
    test::expect_ge(fallback_star, starnum_t{1});
    test::expect_le(fallback_star, em.num_stars());

    std::println(std::cout, "  ✓ select_berserker_destination targets hitlist");
  }

  // =========================================================================
  // 4. select_vn_destination tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: select_vn_destination");

    auto vn_ship = TestShipBuilder(ShipType::OTYPE_VN)
                       .numbered(201)
                       .owned_by(5)
                       .in_star_orbit(1, UniverseCoordinates{0.0, 0.0})
                       .build_in_memory();
    auto* vn = vn_ship->as<VonNeumannShip>();
    test::expect_true(vn != nullptr);

    // Case A: Star 2 has no live autonomous ship (marking Player 1 inhabited,
    // placing a non-autonomous ship, or placing a dead VN must not deter it) ->
    // routes to Star 2
    em.mutate_star(2, [](Star& s) { s.mark_inhabited_by(player_t{1}); });
    TestShipBuilder(em, ShipType::STYPE_SHUTTLE)
        .owned_by(2)
        .landed_on(2, 1, Coordinates{0, 0})
        .build();
    const auto dead_vn_id = TestShipBuilder(em, ShipType::OTYPE_VN)
                                .unowned()
                                .landed_on(2, 1, Coordinates{1, 1})
                                .build();
    em.mutate_ship(dead_vn_id, [&](Ship& s) { em.destroy_ship(s); });
    select_vn_destination(em, *vn);
    test::expect_eq(
        test::require_value(destination_planet(vn->destination())).star(),
        starnum_t{2});
    test::expect_true(vn->is_busy());
    test::expect_eq(vn->speed(), ship_template(ShipType::OTYPE_VN).base_speed);

    // Case B: Star 2 hosts a live unowned VN landed on a planet -> routes to
    // Star 3 (second closest)
    TestShipBuilder(em, ShipType::OTYPE_VN)
        .unowned()
        .landed_on(2, 1, Coordinates{2, 2})
        .build();

    select_vn_destination(em, *vn);
    test::expect_eq(
        test::require_value(destination_planet(vn->destination())).star(),
        starnum_t{3});
    test::expect_true(vn->is_busy());

    std::println(
        std::cout,
        "  ✓ select_vn_destination navigates to optimal uninhabited stars");
  }

  // =========================================================================
  // 5. mine_sector tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: mine_sector");

    auto vn_ship = TestShipBuilder(ShipType::OTYPE_VN)
                       .numbered(301)
                       .owned_by(5)
                       .with_max_resource(100)
                       .with_resource(0)
                       .with_max_fuel(100.0)
                       .with_fuel(0.0)
                       .build_in_memory();
    auto* vn = vn_ship->as<VonNeumannShip>();
    test::expect_true(vn != nullptr);

    Sector sector{};
    sector.set_resource(100);

    // Mine sector with 100 resource: takes 50%, yields 50
    resource_t yield = vn->mine_sector(sector);
    test::expect_eq(yield, 50);
    test::expect_eq(sector.get_resource(), 50);
    test::expect_eq(vn->resource(), 50);
    test::expect_eq(vn->fuel(), 50.0);

    // Mine depleted sector
    sector.set_resource(0);
    resource_t empty_yield = vn->mine_sector(sector);
    test::expect_eq(empty_yield, 0);
    test::expect_eq(vn->resource(), 50);

    // Berserker mining converts to destruct (5x) and fuel
    auto bers_ship = TestShipBuilder(ShipType::OTYPE_BERS)
                         .numbered(302)
                         .owned_by(5)
                         .with_max_destruct(500)
                         .with_destruct(0)
                         .with_max_fuel(1000.0)
                         .with_fuel(0.0)
                         .build_in_memory();
    auto* bers = bers_ship->as<BerserkerShip>();
    test::expect_true(bers != nullptr);

    sector.set_resource(200);
    resource_t bers_yield = bers->mine_sector(sector);
    test::expect_eq(bers_yield, 100);
    test::expect_eq(sector.get_resource(), 100);
    test::expect_eq(bers->destruct(), 500);  // 5 * 100
    test::expect_eq(bers->fuel(), 100.0);

    // Test 1-mineral sector extraction prevents infinite loop and depletes to 0
    sector.set_resource(1);
    resource_t one_yield = vn->mine_sector(sector);
    test::expect_eq(one_yield, 1);
    test::expect_eq(sector.get_resource(), 0);

    // Uncustomized template VN (max_resource = 20) accumulates mined resources
    // past the 20-unit manual cargo limit up to replication threshold
    auto tmpl_vn = ShipFactory::create_from_template(
        ShipType::OTYPE_VN, Recipient{player_t{5}, Race::leader_id});
    sector.set_resource(300);
    test::expect_eq(tmpl_vn->as<VonNeumannShip>()->mine_sector(sector), 150);
    test::expect_eq(tmpl_vn->resource(), 150);
    test::expect_true(std::abs(tmpl_vn->mass() - tmpl_vn->local_mass()) < 1e-6);

    std::println(std::cout,
                 "  ✓ mine_sector extracts resources and fuel correctly");
  }

  // =========================================================================
  // 6. roam_to_adjacent_sector tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: roam_to_adjacent_sector");

    Planet planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10});

    auto vn_ship = TestShipBuilder(ShipType::OTYPE_VN)
                       .numbered(303)
                       .owned_by(5)
                       .landed_on(1, 1, {5, 5})
                       .build_in_memory();
    auto* vn = vn_ship->as<VonNeumannShip>();
    test::expect_true(vn != nullptr);

    seed_rand(42);
    Coordinates new_c = vn->roam_to_adjacent_sector(planet);
    test::expect_true(std::abs(new_c.x - 5) <= 1 || new_c.x == 9 ||
                      new_c.x == 0);
    test::expect_true(std::abs(new_c.y - 5) <= 1);
    test::expect_eq(vn->land_coords(), new_c);

    // North pole clamping: at y == 0, the machine cannot move north (y < 0),
    // so y is always in [0, 1] and strictly adjacent to {0, 0}.
    vn->set_land_coords({0, 0});
    Coordinates north_polar_c = vn->roam_to_adjacent_sector(planet);
    test::expect_true(north_polar_c.y >= 0 && north_polar_c.y <= 1);
    test::expect_true(planet.is_adjacent({0, 0}, north_polar_c));

    // South pole clamping: at y == Maxy - 1 (y == 9), the machine cannot move
    // south (y >= 10), so y is always in [8, 9] and strictly adjacent to {5,
    // 9}.
    vn->set_land_coords({5, 9});
    Coordinates south_polar_c = vn->roam_to_adjacent_sector(planet);
    test::expect_true(south_polar_c.y >= 8 && south_polar_c.y <= 9);
    test::expect_true(planet.is_adjacent({5, 9}, south_polar_c));

    std::println(
        std::cout,
        "  ✓ roam_to_adjacent_sector wanders safely with polar clamping");
  }

  // =========================================================================
  // 7. steal_planetary_resources tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: steal_planetary_resources");

    // Add Player 2 colony with resources on Star 1, Planet 1
    em.mutate_planet(1, 1, [](Planet& p) {
      p.ensure_colony(2).deposit(CommodType::RESOURCE, 1000);
    });

    auto vn_ship = ShipFactory::create_from_template(
        ShipType::OTYPE_VN, Recipient{player_t{5}, Race::leader_id});
    vn_ship->enter_planet_orbit(PlanetId{1, 1});
    auto* vn = vn_ship->as<VonNeumannShip>();
    test::expect_true(vn != nullptr);
    test::expect_eq(vn->max_resource_capacity(), 20);

    const auto vn_cost = ship_template(ShipType::OTYPE_VN).build_cost;
    auto result = steal_planetary_resources(em, *vn);
    test::expect_eq(result.victim, player_t{2});
    test::expect_eq(result.amount, vn_cost);
    test::expect_eq(vn->resource(), vn_cost);

    const auto& planet_after = *em.peek_planet(1, 1);
    test::expect_eq(planet_after.colony(2).commodity(CommodType::RESOURCE),
                    1000 - vn_cost);

    // Berserker theft converts stolen resources into destruct and sends
    // identical theft telegram
    em.purge_all_telegrams();
    auto bers_steal_ship = TestShipBuilder(ShipType::OTYPE_BERS)
                               .numbered(305)
                               .owned_by(5, 1)
                               .in_planet_orbit(1, 1)
                               .with_max_destruct(500)
                               .with_destruct(0)
                               .build_in_memory();
    auto* bers_thief = bers_steal_ship->as<BerserkerShip>();
    auto bers_steal = steal_planetary_resources(em, *bers_thief);
    test::expect_eq(bers_steal.victim, player_t{2});
    test::expect_eq(bers_thief->destruct(), vn_cost);
    const auto owner_tele = em.get_telegrams(5, 1);
    test::expect_eq(owner_tele.size(), 1U);
    test::expect_contains(owner_tele[0].message, "resources stolen from [2]");

    // Fully armed Berserker (500/500 destruct) does not vaporize colony stock
    bers_thief->add_destruct(500);
    const auto p2_before =
        em.peek_planet(1, 1)->colony(2).commodity(CommodType::RESOURCE);
    auto full_bers_steal = steal_planetary_resources(em, *bers_thief);
    test::expect_eq(full_bers_steal.amount, 0);
    test::expect_eq(
        em.peek_planet(1, 1)->colony(2).commodity(CommodType::RESOURCE),
        p2_before);

    std::println(
        std::cout,
        "  ✓ steal_planetary_resources steals resources from alien colony");
  }

  // =========================================================================
  // 8. generate_vn_binary_name tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: generate_vn_binary_name");

    for (int i = 0; i < 50; ++i) {
      std::string name = AutonomousShip::generate_binary_name();
      test::expect_true(name.length() >= 3 && name.length() <= 10);
      for (char c : name) {
        test::expect_true(c == '0' || c == '1');
      }
    }

    std::println(std::cout,
                 "  ✓ generate_vn_binary_name generates valid binary names");
  }

  // =========================================================================
  // 9. construct_replicated_vn tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: construct_replicated_vn");

    Planet planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10});

    auto parent_ship = TestShipBuilder(ShipType::OTYPE_VN)
                           .numbered(401)
                           .owned_by(5)
                           .with_tech(500.0)
                           .with_armor(2)
                           .with_resource(250)
                           .with_fuel(60.0)
                           .with_special(MindData{
                               .progenitor = player_t{5},
                               .target_player = player_t{2},
                               .generation = 2,
                               .busy = true,
                               .tampered = false,
                               .who_killed = std::nullopt,
                           })
                           .build_in_memory();
    auto* parent = parent_ship->as<VonNeumannShip>();
    test::expect_true(parent != nullptr);

    const auto cost = ship_template(ShipType::OTYPE_VN).build_cost;
    shipnum_t child_num = construct_replicated_vn(em, *parent, planet);
    test::expect_true(child_num != 0);
    test::expect_eq(parent->resource(), 250 - cost);
    test::expect_eq(parent->fuel(), 30.0);

    const auto* child = em.peek_ship(child_num);
    test::expect_true(child != nullptr);
    test::expect_eq(child->orbited_planet_id(), std::optional{planet.id()});
    test::expect_eq(child->type(), ShipType::OTYPE_VN);
    test::expect_eq(child->tech(), 520.0);
    test::expect_eq(child->armor(), 3);
    test::expect_eq(child->fuel(), 30.0);
    test::expect_eq(child->owner(), std::nullopt);
    test::expect_eq(child->commander(), std::nullopt);
    test::expect_true(std::abs(child->mass() - child->local_mass()) < 1e-6);

    auto* child_vn = child->as<VonNeumannShip>();
    test::expect_true(child_vn != nullptr);
    test::expect_eq(child_vn->generation(), 3);
    test::expect_eq(child_vn->progenitor(), player_t{5});
    test::expect_eq(child_vn->target(), player_t{2});
    test::expect_false(child_vn->is_busy());
    test::expect_false(child_vn->name().empty());
    em.clear_cache();
    test::expect_eq(em.peek_ship(child_num)->owner(), std::nullopt);

    // Mortal-built generation-1 seed VN (owner = 2, progenitor = 2) replicates
    // into an unowned autonomous offspring while preserving the mortal
    // creator's progenitor lineage (progenitor = 2).
    auto mortal_seed_ship = TestShipBuilder(ShipType::OTYPE_VN)
                                .numbered(411)
                                .owned_by(2)
                                .with_tech(200.0)
                                .with_armor(1)
                                .with_resource(250)
                                .with_fuel(40.0)
                                .with_special(MindData{
                                    .progenitor = player_t{2},
                                    .target_player = player_t{3},
                                    .generation = 1,
                                    .busy = true,
                                    .tampered = false,
                                    .who_killed = std::nullopt,
                                })
                                .build_in_memory();
    auto* mortal_seed = mortal_seed_ship->as<VonNeumannShip>();
    test::expect_true(mortal_seed != nullptr);

    shipnum_t seed_child_num =
        construct_replicated_vn(em, *mortal_seed, planet);
    const auto* seed_child = em.peek_ship(seed_child_num);
    test::expect_true(seed_child != nullptr);
    test::expect_eq(seed_child->owner(), std::nullopt);
    test::expect_eq(seed_child->commander(), std::nullopt);
    auto* seed_child_vn = seed_child->as<VonNeumannShip>();
    test::expect_true(seed_child_vn != nullptr);
    test::expect_eq(seed_child_vn->progenitor(), player_t{2});
    test::expect_eq(seed_child_vn->generation(), 2);

    std::println(std::cout,
                 "  ✓ construct_replicated_vn inherits lineage and attributes");
  }

  // =========================================================================
  // 10. construct_replicated_berserker tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: construct_replicated_berserker");

    Planet planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10});

    auto parent_ship = TestShipBuilder(ShipType::OTYPE_VN)
                           .numbered(402)
                           .owned_by(2, 1)
                           .with_tech(500.0)
                           .with_armor(2)
                           .with_resource(500)
                           .with_fuel(40.0)
                           .with_special(MindData{
                               .progenitor = player_t{2},
                               .target_player = std::nullopt,
                               .generation = 2,
                               .busy = true,
                               .tampered = false,
                               .who_killed = std::nullopt,
                           })
                           .build_in_memory();
    auto* parent = parent_ship->as<VonNeumannShip>();
    test::expect_true(parent != nullptr);

    TurnStats bers_stats{};
    bers_stats.VN_brain.most_mad = player_t{3};

    const auto cost = ship_template(ShipType::OTYPE_BERS).build_cost;
    shipnum_t bers_num =
        construct_replicated_berserker(em, *parent, planet, bers_stats);
    test::expect_true(bers_num != 0);
    test::expect_eq(parent->resource(), 500 - cost);
    test::expect_eq(parent->fuel(), 20.0);

    const auto* bers = em.peek_ship(bers_num);
    test::expect_true(bers != nullptr);
    test::expect_eq(bers->owner(), std::nullopt);
    test::expect_eq(bers->commander(), std::nullopt);
    test::expect_eq(bers->orbited_planet_id(), std::optional{planet.id()});
    test::expect_eq(bers->type(), ShipType::OTYPE_BERS);
    test::expect_eq(bers->speed(),
                    ship_template(ShipType::OTYPE_BERS).base_speed);
    test::expect_eq(bers->tech(), 600.0);
    test::expect_eq(bers->armor(), 13);    // parent armor (2) + 11
    test::expect_eq(bers->fuel(), 200.0);  // 5 * 40
    test::expect_eq(bers->destruct(), 500);
    test::expect_true(bers->on());
    test::expect_eq(bers->name(), "3");
    test::expect_true(std::abs(bers->mass() - bers->local_mass()) < 1e-6);
    test::expect_true(bers->hyper_drive().has);
    test::expect_eq(bers->hyper_drive().charge, HYPER_DRIVE_READY_CHARGE);
    test::expect_false(bers->hyper_drive().on);
    test::expect_true(bers->mount());
    test::expect_true(bers->mounted());
    test::expect_eq(bers->build_cost(), ::cost(*bers));
    test::expect_true(std::abs(bers->complexity() - ::complexity(*bers)) <
                      1e-6);
    test::expect_eq(bers->bombard(), 1);

    auto* bers_ship = bers->as<BerserkerShip>();
    test::expect_true(bers_ship != nullptr);
    test::expect_eq(bers_ship->progenitor(), player_t{2});
    test::expect_eq(bers_ship->target(), player_t{3});
    test::expect_eq(bers_ship->generation(), 3);
    test::expect_false(bers_ship->is_busy());

    auto p2_telegrams = em.get_telegrams(player_t{2}, Race::leader_id);
    test::expect_false(p2_telegrams.empty());

    // Unowned parent VN also spawns an unowned Berserker without sending a
    // construction telegram to Player 1.
    em.purge_all_telegrams();
    auto wild_parent_ship = TestShipBuilder(ShipType::OTYPE_VN)
                                .numbered(403)
                                .unowned()
                                .with_resource(500)
                                .with_fuel(40.0)
                                .with_special(MindData{
                                    .progenitor = player_t{2},
                                    .generation = 3,
                                    .busy = true,
                                })
                                .build_in_memory();
    const shipnum_t wild_bers_num = construct_replicated_berserker(
        em, *wild_parent_ship->as<VonNeumannShip>(), planet, bers_stats);
    test::expect_eq(em.peek_ship(wild_bers_num)->owner(), std::nullopt);
    test::expect_false(em.has_telegrams(player_t{1}, Race::leader_id));

    std::println(
        std::cout,
        "  ✓ construct_replicated_berserker sets retaliatory aggression specs");
  }

  // =========================================================================
  // 11. replicate_machines tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: replicate_machines");

    Planet planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10});

    const auto vn_cost = ship_template(ShipType::OTYPE_VN).build_cost;
    auto parent_ship = TestShipBuilder(ShipType::OTYPE_VN)
                           .numbered(403)
                           .owned_by(5)
                           .with_tech(100.0)
                           .with_resource(2 * vn_cost)
                           .with_fuel(50.0)
                           .build_in_memory();
    auto* parent = parent_ship->as<VonNeumannShip>();
    test::expect_true(parent != nullptr);

    TurnStats calm_stats{};
    calm_stats.VN_brain.total_mad = 0;  // Builds VNs only

    int count = replicate_machines(em, *parent, planet, calm_stats);
    test::expect_eq(count, 2);
    test::expect_eq(parent->resource(), 0);

    // Test Berserker replication when total_mad > 100
    const auto bers_cost = ship_template(ShipType::OTYPE_BERS).build_cost;
    parent->accumulate_replication_resources(bers_cost);
    TurnStats enraged_stats{};
    enraged_stats.VN_brain.total_mad = 200;  // High anger triggers Berserkers
    enraged_stats.VN_brain.most_mad = player_t{4};

    int bers_count = replicate_machines(em, *parent, planet, enraged_stats);
    test::expect_eq(bers_count, 1);
    test::expect_eq(parent->resource(), 0);
    auto replicated_ships = em.ships_on_planet(planet.id());
    test::expect_false(replicated_ships.empty());
    const auto* newly_replicated = em.peek_ship(replicated_ships.back());
    test::expect_ne(newly_replicated, nullptr);
    test::expect_true(newly_replicated->type() == ShipType::OTYPE_BERS ||
                      newly_replicated->type() == ShipType::OTYPE_VN);

    std::println(std::cout,
                 "  ✓ replicate_machines constructs full batch of machines");
  }

  // =========================================================================
  // 12. try_launch_unassigned_vn tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: try_launch_unassigned_vn");

    auto vn_ship = TestShipBuilder(ShipType::OTYPE_VN)
                       .numbered(501)
                       .owned_by(5)
                       .landed_on(1, 1, {0, 0})
                       .with_max_fuel(100.0)
                       .with_fuel(50.0)  // Partial fuel
                       .with_special(MindData{
                           .progenitor = player_t{5},
                           .target_player = std::nullopt,
                           .generation = 1,
                           .busy = true,
                           .tampered = false,
                           .who_killed = std::nullopt,
                       })
                       .build_in_memory();
    auto* vn = vn_ship->as<VonNeumannShip>();
    test::expect_true(vn != nullptr);

    // Busy machine does not launch
    test::expect_false(try_launch_unassigned_vn(em, *vn));

    // Idle machine with partial fuel does not launch
    vn->set_busy(false);
    test::expect_false(try_launch_unassigned_vn(em, *vn));

    // Idle machine with full fuel launches
    vn->add_fuel(100.0);
    test::expect_true(try_launch_unassigned_vn(em, *vn));
    test::expect_false(std::holds_alternative<Landed>(vn->location()));
    test::expect_true(vn->destination() == ShipDestination{NoDestination{}});
    const PlanetId host_id = test::require_value(vn->orbited_planet_id());
    const auto& host_star = *em.peek_star(host_id.star());
    const auto& host_planet = *em.peek_planet(host_id);
    test::expect_true(vn->coordinates().distance_to(
                          host_planet.absolute_coordinates(host_star)) <= 15.0);

    std::println(
        std::cout,
        "  ✓ try_launch_unassigned_vn launches idle fueled probes into space");
  }

  // =========================================================================
  // 13. attempt_planet_landing tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: attempt_planet_landing");

    Planet gas_giant(PlanetId{1, 1}, PlanetType::GASGIANT, Coordinates{5, 5});
    Planet rocky_planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5});

    SectorMap empty_smap(rocky_planet);
    for (Sector& s : empty_smap) {
      s.set_resource(0);
    }

    SectorMap rich_smap(rocky_planet);
    for (Sector& s : rich_smap) {
      s.set_resource(100);
    }

    auto vn_ship = TestShipBuilder(ShipType::OTYPE_VN)
                       .numbered(502)
                       .owned_by(5)
                       .in_planet_orbit(1, 1)
                       .targeting_planet(1, 1)
                       .with_special(MindData{
                           .progenitor = player_t{5},
                           .target_player = std::nullopt,
                           .generation = 1,
                           .busy = true,
                           .tampered = false,
                           .who_killed = std::nullopt,
                       })
                       .build_in_memory();
    auto* vn = vn_ship->as<VonNeumannShip>();
    test::expect_true(vn != nullptr);

    // Cannot land on gas giant
    test::expect_false(attempt_planet_landing(em, *vn, gas_giant, rich_smap));
    test::expect_false(vn->is_busy());

    // Cannot land on depleted planet
    vn->set_busy(true);
    test::expect_false(
        attempt_planet_landing(em, *vn, rocky_planet, empty_smap));
    test::expect_false(vn->is_busy());

    // Successfully lands on rich rocky planet
    vn->set_busy(true);
    test::expect_true(attempt_planet_landing(em, *vn, rocky_planet, rich_smap));
    test::expect_true(std::holds_alternative<Landed>(vn->location()));
    test::expect_true(vn->is_busy());
    test::expect_eq(std::get<Landed>(vn->location()).planet,
                    (PlanetId{starnum_t{1}, planetnum_t{1}}));
    test::expect_true(vn->destination() == ShipDestination{NoDestination{}});
    const auto& landing_star =
        *em.peek_star(test::require_value(vn->orbited_star()));
    test::expect_eq(vn->coordinates(),
                    rocky_planet.absolute_coordinates(landing_star));

    std::println(
        std::cout,
        "  ✓ attempt_planet_landing lands on resource-bearing sectors");
  }

  // =========================================================================
  // 14. order_VN & order_berserker tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: order_VN & order_berserker");

    // Regular ship: no-op, does not crash or change orders
    auto cargo = TestShipBuilder(ShipType::STYPE_CARGO)
                     .numbered(601)
                     .owned_by(5)
                     .in_star_orbit(1)
                     .build_in_memory();
    TurnStats stats{};

    order_VN(em, *cargo);
    test::expect_true(cargo->destination() == ShipDestination{NoDestination{}});

    order_berserker(em, *cargo, stats);
    test::expect_true(cargo->destination() == ShipDestination{NoDestination{}});

    // Autonomous VN: sets destination and speed
    auto vn = TestShipBuilder(ShipType::OTYPE_VN)
                  .numbered(602)
                  .owned_by(5)
                  .in_star_orbit(1, UniverseCoordinates{0.0, 0.0})
                  .build_in_memory();

    order_VN(em, *vn);
    // Star 2 hosts a live autonomous VN from earlier tests, so VN routes to
    // Star 3
    test::expect_eq(
        test::require_value(destination_planet(vn->destination())).star(),
        starnum_t{3});
    test::expect_true(vn->as<AutonomousShip>()->is_busy());
    test::expect_eq(vn->speed(), ship_template(ShipType::OTYPE_VN).base_speed);

    // Autonomous Berserker: routes toward offending player
    stats.VN_brain.most_mad = player_t{2};
    auto bers = TestShipBuilder(ShipType::OTYPE_BERS)
                    .numbered(603)
                    .owned_by(5)
                    .in_star_orbit(1, UniverseCoordinates{0.0, 0.0})
                    .with_special(MindData{
                        .target_player = std::nullopt,
                        .generation = 1,
                        .busy = true,
                    })
                    .build_in_memory();
    bers->install_hyperdrive();
    bers->install_crystal_mount();
    bers->mount_crystal();

    order_berserker(em, *bers, stats);
    test::expect_eq(
        test::require_value(destination_planet(bers->destination())).star(),
        starnum_t{2});
    test::expect_true(bers->hyper_drive().on);
    test::expect_eq(bers->hyper_drive().charge, HYPER_DRIVE_READY_CHARGE);
    test::expect_true(bers->as<AutonomousShip>()->is_busy());

    std::println(std::cout,
                 "  ✓ order_VN and order_berserker assign autonomous orders");
  }

  // =========================================================================
  // 15. do_VN tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: do_VN");

    TurnStats stats{};

    // 1. Non-autonomous ship is not an AutonomousShip
    auto cargo = TestShipBuilder(ShipType::STYPE_CARGO)
                     .numbered(701)
                     .owned_by(5)
                     .build_in_memory();
    test::expect_true(cargo->as<AutonomousShip>() == nullptr);

    // 2. Newly launched, non-busy VN selects a destination and marks itself
    // busy
    auto unlanded_idle = TestShipBuilder(ShipType::OTYPE_VN)
                             .numbered(702)
                             .owned_by(5)
                             .in_star_orbit(1)
                             .with_special(MindData{.busy = false})
                             .build_in_memory();
    do_VN(em, *unlanded_idle->as<AutonomousShip>(), stats);
    test::expect_eq(
        test::require_value(destination_planet(unlanded_idle->destination()))
            .star(),
        starnum_t{3});
    test::expect_true(unlanded_idle->as<AutonomousShip>()->is_busy());

    // 3. In-flight, busy VN keeps its existing destination without re-rolling
    auto unlanded_busy = TestShipBuilder(ShipType::OTYPE_VN)
                             .numbered(703)
                             .owned_by(5)
                             .in_star_orbit(1)
                             .targeting_planet(4, 1)
                             .with_special(MindData{.busy = true})
                             .build_in_memory();
    do_VN(em, *unlanded_busy->as<AutonomousShip>(), stats);
    test::expect_true(unlanded_busy->destination() ==
                      ShipDestination{PlanetDestination{
                          PlanetId{starnum_t{4}, planetnum_t{1}}}});

    // 3b. Newly launched, non-busy Berserker orders destination & hyperdrive
    stats.VN_brain.most_mad = player_t{2};
    auto unlanded_bers = TestShipBuilder(ShipType::OTYPE_BERS)
                             .numbered(706)
                             .owned_by(5)
                             .in_star_orbit(1)
                             .with_special(MindData{.busy = false})
                             .build_in_memory();
    unlanded_bers->install_hyperdrive();
    unlanded_bers->install_crystal_mount();
    unlanded_bers->mount_crystal();
    do_VN(em, *unlanded_bers->as<AutonomousShip>(), stats);
    test::expect_eq(
        test::require_value(destination_planet(unlanded_bers->destination()))
            .star(),
        starnum_t{2});
    test::expect_true(unlanded_bers->as<AutonomousShip>()->is_busy());

    // 4. Landed, fully-fueled VN launches to space
    auto landed_fueled = TestShipBuilder(ShipType::OTYPE_VN)
                             .numbered(704)
                             .owned_by(5)
                             .landed_on(1, 1, {0, 0})
                             .with_fuel(100.0)
                             .with_special(MindData{.busy = false})
                             .build_in_memory();
    test::expect_true(
        std::holds_alternative<Landed>(landed_fueled->location()));
    do_VN(em, *landed_fueled->as<AutonomousShip>(), stats);
    test::expect_false(
        std::holds_alternative<Landed>(landed_fueled->location()));
    test::expect_true(landed_fueled->destination() ==
                      ShipDestination{NoDestination{}});

    // 5. Landed, underfueled VN steals planetary resources
    em.mutate_planet(1, 1, [](Planet& p) {
      p.ensure_colony(2).drain_stockpile();
      p.ensure_colony(2).deposit(CommodType::RESOURCE, 200);
    });
    auto landed_low_fuel =
        TestShipBuilder(ShipType::OTYPE_VN)
            .numbered(705)
            .owned_by(5)
            .landed_on(1, 1, {0, 0})
            .with_fuel(10.0)  // Underfueled (capacity is 100)
            .with_special(MindData{.busy = false})
            .build_in_memory();
    test::expect_true(
        std::holds_alternative<Landed>(landed_low_fuel->location()));
    do_VN(em, *landed_low_fuel->as<AutonomousShip>(), stats);
    test::expect_true(
        std::holds_alternative<Landed>(landed_low_fuel->location()));
    test::expect_true(landed_low_fuel->resource() > 0);

    std::println(std::cout, "  ✓ do_VN handles unlanded and landed lifecycles");
  }

  // =========================================================================
  // 16. planet_doVN tests
  // =========================================================================
  {
    std::println(std::cout, "\nTest: planet_doVN");

    TurnStats stats{};
    Planet planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5});
    SectorMap smap(planet);
    for (Sector& s : smap) {
      s.set_resource(0);
    }

    // 1. Non-autonomous ship is ignored
    auto cargo = TestShipBuilder(ShipType::STYPE_CARGO)
                     .numbered(801)
                     .owned_by(5)
                     .build_in_memory();
    planet_doVN(*cargo, planet, smap, em, stats);

    // 2. Unlanded VN attempts landing
    smap.get(Coordinates{2, 2}).set_resource(50);
    auto orbiting_vn = TestShipBuilder(ShipType::OTYPE_VN)
                           .numbered(802)
                           .owned_by(5)
                           .in_planet_orbit(1, 1)
                           .targeting_planet(1, 1)
                           .with_fuel(0.0)
                           .with_resource(0)
                           .with_special(MindData{.busy = true})
                           .build_in_memory();
    test::expect_false(std::holds_alternative<Landed>(orbiting_vn->location()));

    planet_doVN(*orbiting_vn, planet, smap, em, stats);
    test::expect_true(std::holds_alternative<Landed>(orbiting_vn->location()));
    test::expect_eq(orbiting_vn->land_coords(), (Coordinates{2, 2}));

    // 3. Landed busy VN on rich sector mines resources
    const auto initial_fuel = orbiting_vn->fuel();
    planet_doVN(*orbiting_vn, planet, smap, em, stats);
    test::expect_true(orbiting_vn->resource() > 0);
    test::expect_true(orbiting_vn->fuel() > initial_fuel);
    test::expect_true(smap.get(Coordinates{2, 2}).get_resource() < 50);

    // 4. Landed busy VN on depleted sector roams to adjacent sector
    smap.get(Coordinates{2, 2}).set_resource(0);
    Coordinates old_coords = orbiting_vn->land_coords();
    planet_doVN(*orbiting_vn, planet, smap, em, stats);
    test::expect_ne(orbiting_vn->land_coords(), old_coords);

    // 5. Newly replicated (busy = false, underfueled) VN offspring mines fuel
    // to full capacity, launches on do_VN, and picks a star destination
    auto offspring_vn = ShipFactory::create_from_template(
        ShipType::OTYPE_VN, Recipient{player_t{5}, Race::leader_id});
    offspring_vn->place_on_planet(PlanetId{1, 1}, Coordinates{1, 1});
    offspring_vn->as<VonNeumannShip>()->set_busy(false);
    offspring_vn->add_fuel(25.0);
    smap.get(Coordinates{1, 1}).set_resource(100);
    planet_doVN(*offspring_vn, planet, smap, em, stats);
    test::expect_true(offspring_vn->is_fully_fueled());
    do_VN(em, *offspring_vn->as<AutonomousShip>(), stats);
    test::expect_false(
        std::holds_alternative<Landed>(offspring_vn->location()));
    do_VN(em, *offspring_vn->as<AutonomousShip>(), stats);
    test::expect_true(offspring_vn->as<AutonomousShip>()->is_busy());
    test::expect_true(
        std::holds_alternative<PlanetDestination>(offspring_vn->destination()));

    // 6. Landed rearming Berserker mines until full fuel + destruct, then
    // clears busy so it can launch
    auto rearm_bers = ShipFactory::create_from_template(
        ShipType::OTYPE_BERS, Recipient{player_t{5}, Race::leader_id});
    rearm_bers->place_on_planet(PlanetId{1, 1}, Coordinates{3, 3});
    rearm_bers->as<BerserkerShip>()->set_busy(true);
    rearm_bers->add_fuel(950.0);
    rearm_bers->add_destruct(400);
    smap.get(Coordinates{3, 3}).set_resource(200);
    planet_doVN(*rearm_bers, planet, smap, em, stats);
    test::expect_true(rearm_bers->is_fully_fueled());
    test::expect_eq(rearm_bers->destruct(), 500);
    test::expect_false(rearm_bers->as<BerserkerShip>()->is_busy());

    std::println(
        std::cout,
        "  ✓ planet_doVN handles landing, mining, roaming, and replication");
  }

  // =========================================================================
  // 17. MC/DC branch coverage extensions
  // =========================================================================
  {
    std::println(std::cout, "\nTest: VN MC/DC branch extensions");

    // 1. find_closest_stars with num_stars() <= 1 returns current_star
    {
      TestContext single_ctx;
      TestWorldBuilder(single_ctx).add_star("Solo");
      auto single_res = find_closest_stars(single_ctx.em, starnum_t{1},
                                           UniverseCoordinates{5.0, 5.0});
      test::expect_eq(single_res.closest, starnum_t{1});
      test::expect_eq(single_res.second_closest, starnum_t{1});
    }

    // 2. select_berserker_destination without most_mad, hyperdrive, or mounted
    {
      TurnStats no_mad_stats{};
      auto bers_ship = TestShipBuilder(ShipType::OTYPE_BERS)
                           .numbered(901)
                           .owned_by(5)
                           .build_in_memory();
      bers_ship->install_hyperdrive();
      bers_ship->dismount_crystal();
      auto* bers = bers_ship->as<BerserkerShip>();
      select_berserker_destination(em, *bers, no_mad_stats);
      test::expect_eq(bers->target(), std::nullopt);
      test::expect_false(bers->hyper_drive().on);

      bers->destroy_hyperdrive();
      bers->install_crystal_mount();
      bers->mount_crystal();
      select_berserker_destination(em, *bers, no_mad_stats);
      test::expect_false(bers->hyper_drive().on);
    }

    // 3. select_vn_destination when both closest and second_closest already
    // host a live autonomous ship (Star 2 has a landed VN; add an unowned
    // Berserker in Star 3)
    {
      TestShipBuilder(em, ShipType::OTYPE_BERS)
          .unowned()
          .in_star_orbit(3, UniverseCoordinates{25.0, 0.0})
          .build();
      auto vn_ship = TestShipBuilder(ShipType::OTYPE_VN)
                         .numbered(902)
                         .owned_by(5)
                         .in_star_orbit(1, UniverseCoordinates{0.0, 0.0})
                         .build_in_memory();
      select_vn_destination(em, *vn_ship->as<VonNeumannShip>());
      const auto fallback_star =
          test::require_value(destination_star(vn_ship->destination()));
      test::expect_ge(fallback_star, starnum_t{1});
      test::expect_le(fallback_star, em.num_stars());
    }

    // 4. steal_planetary_resources with no victim and self-owner victim
    {
      em.mutate_planet(1, 1, [](Planet& p) {
        for (player_t pl = 1; pl <= 5; ++pl) {
          p.ensure_colony(pl).drain_stockpile();
        }
      });
      auto vn_ship = TestShipBuilder(ShipType::OTYPE_VN)
                         .numbered(903)
                         .owned_by(5, 1)
                         .in_planet_orbit(1, 1)
                         .with_max_resource(500)
                         .with_resource(0)
                         .build_in_memory();
      auto empty_steal =
          steal_planetary_resources(em, *vn_ship->as<AutonomousShip>());
      test::expect_eq(empty_steal.victim, player_t{0});
      test::expect_eq(empty_steal.amount, 0);

      em.purge_all_telegrams();
      // Player 1 (Deity) stockpiles are protected from VN theft
      em.mutate_planet(1, 1, [](Planet& p) {
        p.ensure_colony(1).deposit(CommodType::RESOURCE, 300);
      });
      auto skip_p1 =
          steal_planetary_resources(em, *vn_ship->as<AutonomousShip>());
      test::expect_eq(skip_p1.victim, player_t{0});
      test::expect_eq(skip_p1.amount, 0);
      test::expect_eq(
          em.peek_planet(1, 1)->colony(1).commodity(CommodType::RESOURCE), 300);

      // Mortal seed VN (owner = 2) stealing from Player 2 sends a single
      // telegram (f == ship.owner())
      vn_ship->set_commander(Recipient{player_t{2}, Race::leader_id});
      em.mutate_planet(1, 1, [](Planet& p) {
        p.ensure_colony(1).drain_stockpile();
        p.ensure_colony(2).drain_stockpile();
        p.ensure_colony(2).deposit(CommodType::RESOURCE, 300);
      });
      auto self_steal =
          steal_planetary_resources(em, *vn_ship->as<AutonomousShip>());
      test::expect_eq(self_steal.victim, player_t{2});
      test::expect_gt(self_steal.amount, 0);
      auto tele = em.get_telegrams(2, Race::leader_id);
      test::expect_eq(tele.size(), 1U);
      test::expect_contains(tele.back().message, "resources stolen from [2]");
    }

    // 5. replicate_machines coin flip, attempt_planet_landing, and planet_doVN
    {
      Planet planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5});
      SectorMap smap(planet);
      TurnStats stats{};
      auto vn_ship = TestShipBuilder(ShipType::OTYPE_VN)
                         .numbered(904)
                         .owned_by(5)
                         .in_planet_orbit(1, 1)
                         .targeting_planet(2, 1)
                         .with_resource(0)
                         .with_special(MindData{.busy = true})
                         .build_in_memory();
      auto* vn = vn_ship->as<VonNeumannShip>();
      test::expect_eq(replicate_machines(em, *vn, planet, stats), 0);
      test::expect_false(attempt_planet_landing(em, *vn, planet, smap));

      vn->set_busy(false);
      test::expect_false(attempt_planet_landing(em, *vn, planet, smap));

      vn->place_on_planet(PlanetId{1, 1}, {0, 0});
      vn->admin_override_fuel(vn->max_fuel_capacity());
      planet_doVN(*vn_ship, planet, smap, em, stats);  // !busy && full fuel
      vn->admin_override_fuel(0.0);
      planet_doVN(*vn_ship, planet, smap, em, stats);  // !busy && low fuel

      auto bers_landed = TestShipBuilder(ShipType::OTYPE_BERS)
                             .numbered(905)
                             .owned_by(5)
                             .landed_on(1, 1, {0, 0})
                             .with_max_destruct(500)
                             .with_destruct(0)
                             .with_max_fuel(100.0)
                             .with_fuel(0.0)
                             .with_special(MindData{.busy = false})
                             .build_in_memory();
      planet_doVN(*bers_landed, planet, smap, em, stats);  // !busy
      bers_landed->as<AutonomousShip>()->set_busy(true);
      bers_landed->admin_override_fuel(100.0);
      bers_landed->add_destruct(100);
      planet_doVN(*bers_landed, planet, smap, em,
                  stats);  // busy && full fuel && partial destruct
      bers_landed->add_destruct(400);
      planet_doVN(*bers_landed, planet, smap, em,
                  stats);  // busy && full fuel && full destruct -> clears busy
      test::expect_false(bers_landed->as<AutonomousShip>()->is_busy());

      stats.VN_brain.total_mad = 200;
      for (int i = 0; i < 20; ++i) {
        replicate_machines(em, *vn, planet, stats);
      }
    }

    // 6. Berthed and moored OTYPE_VN / OTYPE_BERS must not clear
    // carrier/moored attachment in do_VN() or wedge ancestor_carriers()
    {
      TurnStats stats{};
      const shipnum_t carrier_id = TestShipBuilder(em, ShipType::STYPE_HABITAT)
                                       .owned_by(5)
                                       .in_star_orbit(1)
                                       .with_max_hangar(200)
                                       .build();
      const shipnum_t berthed_vn_id = TestShipBuilder(em, ShipType::OTYPE_VN)
                                          .owned_by(5)
                                          .with_special(MindData{.busy = false})
                                          .build();
      em.mutate_ship(berthed_vn_id, [&](Ship& s) {
        s.dock_into_carrier(carrier_id);
        do_VN(em, *s.as<AutonomousShip>(), stats);
        test::expect_true(std::holds_alternative<Berthed>(s.location()));
        test::expect_true(s.location() == ShipLocation{Berthed{carrier_id}});
        test::expect_eq(s.carrier_id(), carrier_id);
        test::expect_true(s.destination() == ShipDestination{NoDestination{}});
        test::expect_false(s.as<AutonomousShip>()->is_busy());
      });
      const auto ancestors = em.ancestor_carriers(berthed_vn_id);
      test::expect_eq(ancestors.size(), 1U);
      test::expect_eq(ancestors[0], carrier_id);

      const shipnum_t moored_bers_id =
          TestShipBuilder(em, ShipType::OTYPE_BERS)
              .owned_by(5)
              .in_star_orbit(1)
              .with_special(MindData{.busy = false})
              .build();
      test::expect_true(em.moor_ships(moored_bers_id, carrier_id).has_value());
      em.mutate_ship(moored_bers_id, [&](Ship& s) {
        do_VN(em, *s.as<AutonomousShip>(), stats);
        test::expect_true(std::holds_alternative<Moored>(s.location()));
        test::expect_eq(s.moored_ship_id(), carrier_id);
        test::expect_true(s.destination() == ShipDestination{NoDestination{}});
        test::expect_false(s.as<AutonomousShip>()->is_busy());
      });
    }

    std::println(std::cout, "  ✓ VN MC/DC branch extensions passed");
  }

  std::println(std::cout,
               "\nAll VN navigation and turn tests passed successfully!");
  return 0;
}
