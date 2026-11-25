// SPDX-License-Identifier: Apache-2.0

/// \file transfer_test.cc
/// \brief Unit tests for transfer command between players on planets.

import dallib;
import gb.entities;
import gb.services;
import test;
import commands;
import std;

int main() {
  TestContext ctx;
  JsonStore store(ctx.db);

  // Create test races
  Race race1{};
  race1.Playernum = 1;
  race1.name = "Giver";
  race1.Guest = false;

  Race race2{};
  race2.Playernum = 2;
  race2.name = "Receiver";
  race2.Guest = false;

  RaceRepository races(store);
  races.save(race1);
  races.save(race2);

  // Create test star with APs
  star_struct ss{};
  ss.star_id = 1;
  ss.name = "TransferHub";
  ss.coordinates = {100.0, 200.0};
  ss.AP[player_t{1}] = 50;  // Give player 1 enough APs
  ss.pnames.emplace_back("TransferPlanet");
  Star star(ss);

  StarRepository stars_repo(store);
  stars_repo.save(star);

  // Create test planet with resources for player 1
  planet_struct ps{};
  ps.star_id = 1;
  ps.planet_order = 1;
  ps.type = PlanetType::EARTH;
  ps.dimensions = {10, 10};
  ps.info[player_t{1}].explored = true;
  ps.info[player_t{1}].numsectsowned = 5;
  ps.info[player_t{1}].resource = 1000;
  ps.info[player_t{1}].fuel = 500;
  ps.info[player_t{1}].destruct = 200;
  ps.info[player_t{1}].crystals = 50;
  ps.info[player_t{2}].explored = true;
  ps.info[player_t{2}].numsectsowned = 3;
  ps.info[player_t{2}].resource = 100;
  ps.info[player_t{2}].fuel = 50;
  ps.info[player_t{2}].destruct = 20;
  ps.info[player_t{2}].crystals = 5;
  Planet planet(ps);

  PlanetRepository planets_repo(store);
  planets_repo.save(planet);

  // Create GameObj for player 1
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g);

  // 1. Scope rejection at UNIV level
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "100"});
  test::expect_contains(g.out.str(), "Invalid scope for this command.");
  std::println(std::cout, "    ✓ Scope rejection at universe level verified");

  // 2. Scope rejection at STAR level
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "100"});
  test::expect_contains(g.out.str(), "Invalid scope for this command.");
  std::println(std::cout, "    ✓ Scope rejection at star level verified");

  // 3. Guest rejection
  ctx.em.mutate_race(1, [](Race& r) { r.Guest = true; });
  ctx.setup_game_obj(g);
  g.set_scope_planet(1, 1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "100"});
  test::expect_contains(g.out.str(), "Guest races cannot use this command.");
  std::println(std::cout, "    ✓ Guest rejection verified");

  // Restore non-guest race
  ctx.em.mutate_race(1, [](Race& r) { r.Guest = false; });
  ctx.setup_game_obj(g);
  g.set_scope_planet(1, 1);

  std::println(std::cout, "Transfer resources");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    int p1_resource_before = p_before->info(player_t{1}).resource;
    int p2_resource_before = p_before->info(player_t{2}).resource;

    ctx.assert_dispatch_success(g, {"transfer", "Receiver", "r", "100"}, 1);

    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->info(player_t{1}).resource,
                    p1_resource_before - 100);
    test::expect_eq(p_after->info(player_t{2}).resource,
                    p2_resource_before + 100);
    std::println(std::cout, "✓ Resources transferred");
  }

  std::println(std::cout, "Transfer fuel");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    int p1_fuel_before = p_before->info(player_t{1}).fuel;
    int p2_fuel_before = p_before->info(player_t{2}).fuel;

    ctx.assert_dispatch_success(g, {"transfer", "Receiver", "f", "75"}, 1);

    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->info(player_t{1}).fuel, p1_fuel_before - 75);
    test::expect_eq(p_after->info(player_t{2}).fuel, p2_fuel_before + 75);
    std::println(std::cout, "✓ Fuel transferred");
  }

  std::println(std::cout, "Transfer destruct");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    int p1_destruct_before = p_before->info(player_t{1}).destruct;
    int p2_destruct_before = p_before->info(player_t{2}).destruct;

    ctx.assert_dispatch_success(g, {"transfer", "Receiver", "d", "50"}, 1);

    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->info(player_t{1}).destruct,
                    p1_destruct_before - 50);
    test::expect_eq(p_after->info(player_t{2}).destruct,
                    p2_destruct_before + 50);
    std::println(std::cout, "✓ Destruct transferred");
  }

  std::println(std::cout, "Transfer crystals ('x' in ASCII and JSON mode)");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    int p1_crystals_before = p_before->info(player_t{1}).crystals;
    int p2_crystals_before = p_before->info(player_t{2}).crystals;

    ctx.assert_dispatch_success(g, {"transfer", "Receiver", "x", "10"}, 1);
    g.set_ui_mode(UiMode::JSON);
    g.out.str("");
    ctx.assert_dispatch_success(g, {"transfer", "Receiver", "x", "5"}, 1);
    test::expect_contains(g.out.str(), R"("type":"message")");
    test::expect_contains(
        g.out.str(), R"(5 crystal(s) transferred from player 1 to player #2)");
    test::expect_contains(g.out.str(), R"("type":"planet")");
    test::expect_contains(g.out.str(), R"("crystals":35)");
    test::expect_false(g.out.str().contains(R"("crystals":20)"));
    g.set_ui_mode(UiMode::ASCII);

    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->info(player_t{1}).crystals,
                    p1_crystals_before - 15);
    test::expect_eq(p_after->info(player_t{2}).crystals,
                    p2_crystals_before + 15);
    std::println(std::cout, "✓ Crystals transferred");
  }

  std::println(std::cout,
               "Cannot transfer more than available or invalid args");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    int p1_resource_before = p_before->info(player_t{1}).resource;
    int p2_resource_before = p_before->info(player_t{2}).resource;

    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "10000"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "f", "10000"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "d", "10000"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "x", "10000"});
    ctx.assert_dispatch_rejected(g, {"transfer", "NoSuchRace", "r", "10"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "", "10"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "rockets", "10"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "&", "5"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "z", "10"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "-10"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "0"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "abc"});
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "10abc"});

    // Subordinate governor without star control and enslaved planet rejected
    ctx.em.mutate_race(1, [](Race& r) { r.appoint_governor(2); });
    ctx.setup_game_obj(g, 1, 2);
    g.set_scope_planet(1, 1);
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "10"});
    test::expect_contains(g.out.str(), "not authorized");
    ctx.setup_game_obj(g, 1, 1);
    g.set_scope_planet(1, 1);
    ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(player_t{2}); });
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "10"});
    test::expect_contains(g.out.str(), "enslaved to player 2");
    ctx.em.mutate_planet(1, 1, [](Planet& p) { p.free_slaves(); });

    // Uncolonized sender fails cleanly without inserting a Colony entry
    Race race3{};
    race3.Playernum = 3;
    race3.name = "Nomad";
    races.save(race3);
    ctx.em.mutate_star(1, [](Star& s) { s.AP(3) = 10; });
    ctx.setup_game_obj(g, 3, 1);
    g.set_scope_planet(1, 1);
    ctx.assert_dispatch_rejected(g, {"transfer", "Receiver", "r", "10"});
    test::expect_false(ctx.em.peek_planet(1, 1)->has_colony(3));
    ctx.setup_game_obj(g, 1, 1);
    g.set_scope_planet(1, 1);

    // Should not have changed (command fails with error message)
    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->info(player_t{1}).resource, p1_resource_before);
    test::expect_eq(p_after->info(player_t{2}).resource, p2_resource_before);
    std::println(std::cout, "✓ Transfer prevented when insufficient resources");
  }

  std::println(std::cout, "All transfer tests passed!");
  return 0;
}
