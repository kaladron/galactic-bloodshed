// SPDX-License-Identifier: Apache-2.0

/// \file doship_repair_test.cc
/// \brief Unit tests for do_repair() via doship(): damage and crew efficiency,
/// factory ship free repair, and resource consumption.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import gb.turn;
import test;
import std;

int main() {
  // Initialize in-memory database
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  std::println(std::cout, "=== Testing do_repair via doship() ===\n");

  // Create ServerState with 1 segment for REPAIR_RATE division
  {
    ServerState state{};
    state.segments = 1;

    JsonStore store(db);
    ServerStateRepository state_repo(store);
    state_repo.save(state);
  }

  // Create Race (owner)
  {
    Race race = make_test_race({.player = 1, .name = "TestRace"});

    JsonStore store(db);
    RaceRepository races(store);
    races.save(race);
  }

  // Basic repair scenario - ship with damage and crew
  {
    std::println(std::cout, "Ship with crew and damage, sufficient resources");

    auto ship_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                        .numbered(1)
                        .owned_by(1, 1)
                        .named("Scout1")
                        .with_damage(50)
                        .with_max_crew(20)
                        .with_crew(20, 0)
                        .with_max_resource(5000)
                        .with_resource(5000)
                        .with_build_cost(100)
                        .in_deep_space()
                        .build_in_memory();
    Ship& ship = *ship_ptr;

    {
      JsonStore store(db);
      ShipRepository ships(store);
      ships.save(ship);
    }

    const damage_t damage_before = ship.damage();
    const resource_t resources_before = ship.resource();

    TurnStats stats;
    doship(ship, TurnStepKind::Update, em, stats);

    {
      JsonStore store(db);
      ShipRepository ships(store);
      ships.save(ship);
    }

    em.clear_cache();
    const auto* saved_ship = em.peek_ship(ship.number());
    test::expect_ne(saved_ship, nullptr);

    std::println(std::cout, "  Damage:    {} -> {}", damage_before,
                 saved_ship->damage());
    std::println(std::cout, "  Resources: {} -> {}", resources_before,
                 saved_ship->resource());

    // maxrep = REPAIR_RATE(25) / 1 segment * (20/20 crew) = 25.0
    // cost = (int)(0.005 * 25.0 * shipcost) = 12
    // drep = 25 -> damage: 50 - 25 = 25
    test::expect_eq(saved_ship->damage(), 25);
    test::expect_eq(saved_ship->resource(), 4988);
    std::println(std::cout, "  ✓ Test passed\n");
  }

  // Ship with partial crew (proportionate repair rate)
  {
    std::println(std::cout, "Ship with partial crew (proportionate repair)");

    auto ship_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                        .numbered(2)
                        .owned_by(1, 1)
                        .named("Scout2")
                        .with_damage(75)
                        .with_max_crew(20)
                        .with_crew(1, 0)  // Minimal crew
                        .with_max_resource(5000)
                        .with_resource(5000)
                        .with_build_cost(100)
                        .in_deep_space()
                        .build_in_memory();
    Ship& ship = *ship_ptr;

    {
      JsonStore store(db);
      ShipRepository ships(store);
      ships.save(ship);
    }

    const damage_t damage_before = ship.damage();
    const resource_t resources_before = ship.resource();

    TurnStats stats;
    doship(ship, TurnStepKind::Update, em, stats);

    {
      JsonStore store(db);
      ShipRepository ships(store);
      ships.save(ship);
    }

    em.clear_cache();
    const auto* saved_ship = em.peek_ship(ship.number());
    test::expect_ne(saved_ship, nullptr);

    std::println(std::cout, "  Damage:    {} -> {}", damage_before,
                 saved_ship->damage());
    std::println(std::cout, "  Resources: {} -> {}", resources_before,
                 saved_ship->resource());

    // maxrep = REPAIR_RATE(25) / 1 segment * (1/20 crew) = 1.25
    // cost = (int)(0.005 * 1.25 * shipcost) = 0 (rounds down)
    // drep = (int)1.25 = 1 -> damage: 75 - 1 = 74
    // Resources unchanged because cost rounded to zero
    test::expect_eq(saved_ship->damage(), 74);
    test::expect_eq(saved_ship->resource(), 5000);
    std::println(std::cout, "  ✓ Test passed\n");
  }

  // Ship without damage (repair should not be triggered)
  {
    std::println(std::cout, "Ship with no damage");

    auto ship_ptr = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                        .numbered(3)
                        .owned_by(1, 1)
                        .named("Scout3")
                        .with_damage(0)  // No damage
                        .with_max_crew(20)
                        .with_crew(20, 0)
                        .with_max_resource(5000)
                        .with_resource(5000)
                        .with_build_cost(100)
                        .in_deep_space()
                        .build_in_memory();
    Ship& ship = *ship_ptr;

    {
      JsonStore store(db);
      ShipRepository ships(store);
      ships.save(ship);
    }

    const resource_t resources_before = ship.resource();

    TurnStats stats;
    doship(ship, TurnStepKind::Update, em, stats);

    {
      JsonStore store(db);
      ShipRepository ships(store);
      ships.save(ship);
    }

    em.clear_cache();
    const auto* saved_ship = em.peek_ship(ship.number());
    test::expect_ne(saved_ship, nullptr);

    std::println(std::cout, "  Damage:    0 -> {}", saved_ship->damage());
    std::println(std::cout, "  Resources: {} -> {}", resources_before,
                 saved_ship->resource());

    // No damage means do_repair is never called (guarded by ship.damage() check
    // in doship)
    test::expect_eq(saved_ship->damage(), 0);
    test::expect_eq(saved_ship->resource(), 5000);
    std::println(std::cout, "  ✓ Correctly no repair (no damage)\n");
  }

  // Factory type (has ABIL_REPAIR)
  {
    std::println(std::cout, "Factory ship (has ABIL_REPAIR ability)");

    auto ship_ptr = ShipFactory::create_from_template(
        ShipType::OTYPE_FACTORY, Recipient{player_t{1}, Race::leader_id});
    Ship& ship = *ship_ptr;
    ship.set_number(4);
    ship.set_name("Factory1");
    ship.power_on();
    ship.admin_override_damage(60);
    ship.set_max_resource(5000);
    ship.admin_override_resource(5000);
    ship.set_build_cost(1000);
    ship.launch_to_orbit(ScopeLevel::LEVEL_UNIV);

    {
      JsonStore store(db);
      ShipRepository ships(store);
      ships.save(ship);
    }

    const damage_t damage_before = ship.damage();
    const resource_t resources_before = ship.resource();

    TurnStats stats;
    doship(ship, TurnStepKind::Update, em, stats);

    {
      JsonStore store(db);
      ShipRepository ships(store);
      ships.save(ship);
    }

    em.clear_cache();
    const auto* saved_ship = em.peek_ship(ship.number());
    test::expect_ne(saved_ship, nullptr);

    std::println(std::cout, "  Damage:    {} -> {}", damage_before,
                 saved_ship->damage());
    std::println(std::cout, "  Resources: {} -> {}", resources_before,
                 saved_ship->resource());

    // ABIL_REPAIR path: cost=0, maxrep = REPAIR_RATE(25) / 1 = 25.0
    // drep = (int)25 = 25 -> damage: 60 - 25 = 35
    // No resources consumed (free repair for factories)
    test::expect_eq(saved_ship->damage(), 35);
    test::expect_eq(saved_ship->resource(), 5000);
    std::println(std::cout, "  ✓ Test passed\n");
  }

  std::println(std::cout, "=== All do_repair tests completed ===");
  return 0;
}
