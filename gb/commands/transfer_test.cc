// SPDX-License-Identifier: Apache-2.0

/// \file transfer_test.cc
/// \brief Unit tests for transfer command between players on planets.

import gb.entities;
import gb.services;
import test;
import commands;
import std;

namespace {

void test_transfer_dead_drop_to_unexplored_race() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t sender_id = races.empire;
  const player_t recipient_id = races.newcomer;
  const std::string recipient_name =
      std::string(ctx.em.peek_race(recipient_id)->name());

  // Confirm recipient has neither explored Sol/Earth nor owns a colony record
  test::expect_false(ctx.em.peek_star(1)->is_explored_by(recipient_id));
  test::expect_false(ctx.em.peek_star(1)->is_inhabited_by(recipient_id));
  test::expect_false(ctx.em.peek_planet(1, 1)->has_colony(recipient_id));
  test::expect_false(ctx.em.peek_planet(1, 1)->is_explored_by(recipient_id));
  const resource_t sender_before =
      ctx.em.peek_planet(1, 1)->colony(sender_id).commodity(
          CommodType::RESOURCE);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, sender_id, governor_t{1});
  ctx.setup_game_obj(g, sender_id, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_success(
      g, std::format("transfer {} r 125", recipient_name), 1);

  ctx.em.clear_cache();
  const auto& star_after = *ctx.em.peek_star(1);
  const auto& planet_after = *ctx.em.peek_planet(1, 1);
  test::expect_eq(
      planet_after.colony(sender_id).commodity(CommodType::RESOURCE),
      sender_before - 125);
  test::expect_true(planet_after.has_colony(recipient_id));
  test::expect_false(planet_after.is_explored_by(recipient_id));
  test::expect_false(star_after.is_explored_by(recipient_id));
  test::expect_false(star_after.is_inhabited_by(recipient_id));

  const auto& drop = planet_after.colony(recipient_id);
  test::expect_false(drop.has_sectors());
  test::expect_eq(drop.sectors_owned(), 0);
  test::expect_eq(drop.commodity(CommodType::RESOURCE), 125);
  test::expect_false(ctx.em.get_telegrams(recipient_id, 1).empty());

  ctx.verify_universe_invariants();
  std::println(std::cout, "✓ Dead-drop transfer to unexplored race verified");
}

}  // namespace

int main() {
  TestContext ctx;

  // Create test races
  Race race1 = make_test_race({.player = 1, .name = "Giver"});

  Race race2 = make_test_race({.player = 2, .name = "Receiver"});

  ctx.em.create_race(race1);
  ctx.em.create_race(race2);

  // Create test star with APs
  Star star{1, "TransferHub", {100.0, 200.0}};
  star.set_AP(player_t{1}, 50);  // Give player 1 enough APs
  star.set_planet_name(1, "TransferPlanet");

  ctx.em.create_star(star);

  // Create test planet with resources for player 1
  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{10, 10}};
  planet.mark_explored_by(1);
  planet.admin_override_colony_demographics(1, {.numsectsowned = 5});
  planet.ensure_colony(1).deposit_stockpile(
      {.resources = 1000, .destruct = 200, .fuel = 500, .crystals = 50});
  planet.mark_explored_by(2);
  planet.admin_override_colony_demographics(2, {.numsectsowned = 3});
  planet.ensure_colony(2).deposit_stockpile(
      {.resources = 100, .destruct = 20, .fuel = 50, .crystals = 5});

  SectorMap smap(planet);
  ctx.em.create_planet(std::move(planet), std::move(smap));

  // Create GameObj for player 1
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{1});
  ctx.setup_game_obj(g, player_t{1});

  // 1. Scope rejection at UNIV level
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "transfer Receiver r 100");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");
  std::println(std::cout, "    ✓ Scope rejection at universe level verified");

  // 2. Scope rejection at STAR level
  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "transfer Receiver r 100");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");
  std::println(std::cout, "    ✓ Scope rejection at star level verified");

  // 3. Guest rejection
  ctx.em.mutate_race(1, [](Race& r) { r.set_role(RaceRole::Guest); });
  ctx.setup_game_obj(g, player_t{1});
  g.set_scope_planet(PlanetId{1, 1});
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "transfer Receiver r 100");
  test::expect_contains(g.out.str(), "Guest races cannot use this command.");
  std::println(std::cout, "    ✓ Guest rejection verified");

  // Restore non-guest race
  ctx.em.mutate_race(1, [](Race& r) { r.set_role(RaceRole::Mortal); });
  ctx.setup_game_obj(g, player_t{1});
  g.set_scope_planet(PlanetId{1, 1});

  std::println(std::cout, "Transfer resources");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    resource_t p1_resource_before =
        p_before->colony(1).commodity(CommodType::RESOURCE);
    resource_t p2_resource_before =
        p_before->colony(2).commodity(CommodType::RESOURCE);

    ctx.assert_dispatch_success(g, "transfer Receiver r 100", 1);

    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->colony(1).commodity(CommodType::RESOURCE),
                    p1_resource_before - 100);
    test::expect_eq(p_after->colony(2).commodity(CommodType::RESOURCE),
                    p2_resource_before + 100);
    std::println(std::cout, "✓ Resources transferred");
  }

  std::println(std::cout, "Transfer fuel");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    resource_t p1_fuel_before = p_before->colony(1).commodity(CommodType::FUEL);
    resource_t p2_fuel_before = p_before->colony(2).commodity(CommodType::FUEL);

    ctx.assert_dispatch_success(g, "transfer Receiver f 75", 1);

    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->colony(1).commodity(CommodType::FUEL),
                    p1_fuel_before - 75);
    test::expect_eq(p_after->colony(2).commodity(CommodType::FUEL),
                    p2_fuel_before + 75);
    std::println(std::cout, "✓ Fuel transferred");
  }

  std::println(std::cout, "Transfer destruct");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    resource_t p1_destruct_before =
        p_before->colony(1).commodity(CommodType::DESTRUCT);
    resource_t p2_destruct_before =
        p_before->colony(2).commodity(CommodType::DESTRUCT);

    ctx.assert_dispatch_success(g, "transfer Receiver d 50", 1);

    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->colony(1).commodity(CommodType::DESTRUCT),
                    p1_destruct_before - 50);
    test::expect_eq(p_after->colony(2).commodity(CommodType::DESTRUCT),
                    p2_destruct_before + 50);
    std::println(std::cout, "✓ Destruct transferred");
  }

  std::println(std::cout, "Transfer crystals ('x' in ASCII and JSON mode)");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    resource_t p1_crystals_before =
        p_before->colony(1).commodity(CommodType::CRYSTAL);
    resource_t p2_crystals_before =
        p_before->colony(2).commodity(CommodType::CRYSTAL);

    ctx.assert_dispatch_success(g, "transfer Receiver x 10", 1);
    g.set_ui_mode(UiMode::JSON);
    g.out.str("");
    ctx.assert_dispatch_success(g, "transfer Receiver x 5", 1);
    test::expect_contains(g.out.str(), R"("type":"message")");
    test::expect_contains(
        g.out.str(), R"(5 crystal(s) transferred from player 1 to player #2)");
    test::expect_contains(g.out.str(), R"("type":"planet")");
    test::expect_contains(g.out.str(), R"("crystals":35)");
    test::expect_false(g.out.str().contains(R"("crystals":20)"));
    g.set_ui_mode(UiMode::ASCII);

    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->colony(1).commodity(CommodType::CRYSTAL),
                    p1_crystals_before - 15);
    test::expect_eq(p_after->colony(2).commodity(CommodType::CRYSTAL),
                    p2_crystals_before + 15);
    std::println(std::cout, "✓ Crystals transferred");
  }

  std::println(std::cout,
               "Cannot transfer more than available or invalid args");
  {
    const auto* p_before = ctx.em.peek_planet(1, 1);
    resource_t p1_resource_before =
        p_before->colony(1).commodity(CommodType::RESOURCE);
    resource_t p2_resource_before =
        p_before->colony(2).commodity(CommodType::RESOURCE);

    ctx.assert_dispatch_rejected(g, "transfer Receiver r 10000");
    ctx.assert_dispatch_rejected(g, "transfer Receiver f 10000");
    ctx.assert_dispatch_rejected(g, "transfer Receiver d 10000");
    ctx.assert_dispatch_rejected(g, "transfer Receiver x 10000");
    ctx.assert_dispatch_rejected(g, "transfer NoSuchRace r 10");
    ctx.assert_dispatch_rejected(g, "transfer Receiver rockets 10");
    ctx.assert_dispatch_rejected(g, "transfer Receiver & 5");
    ctx.assert_dispatch_rejected(g, "transfer Receiver z 10");
    for (const std::string_view bad : {"-10", "0", "abc", "10abc"}) {
      g.out.str("");
      ctx.assert_dispatch_rejected(g,
                                   std::format("transfer Receiver r {}", bad));
      test::expect_contains(g.out.str(),
                            "Invalid amount: expected a positive integer.");
      test::expect_contains(g.out.str(),
                            "Syntax: transfer <player> <commodity> <amount>");
    }
    g.out.str("");
    ctx.assert_dispatch_rejected(g, "transfer Receiver r 10 extra");
    test::expect_contains(g.out.str(),
                          "Syntax: transfer <player> <commodity> <amount>");

    // Subordinate governor without star control and enslaved planet rejected
    ctx.em.mutate_race(1, [](Race& r) { r.appoint_governor(2); });
    ctx.setup_game_obj(g, 1, 2);
    g.set_scope_planet(PlanetId{1, 1});
    ctx.assert_dispatch_rejected(g, "transfer Receiver r 10");
    test::expect_contains(g.out.str(), "not authorized");
    ctx.setup_game_obj(g, 1, 1);
    g.set_scope_planet(PlanetId{1, 1});
    ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(player_t{2}); });
    ctx.assert_dispatch_rejected(g, "transfer Receiver r 10");
    test::expect_contains(g.out.str(), "enslaved to player 2");
    ctx.em.mutate_planet(1, 1, [](Planet& p) { p.free_slaves(); });

    // Uncolonized sender fails cleanly without inserting a Colony entry
    Race race3 = make_test_race({.player = 3, .name = "Nomad"});
    ctx.em.create_race(race3);
    ctx.em.mutate_star(1, [](Star& s) { s.set_AP(3, 10); });
    ctx.setup_game_obj(g, 3, 1);
    g.set_scope_planet(PlanetId{1, 1});
    ctx.assert_dispatch_rejected(g, "transfer Receiver r 10");
    test::expect_false(ctx.em.peek_planet(1, 1)->has_colony(3));
    ctx.setup_game_obj(g, 1, 1);
    g.set_scope_planet(PlanetId{1, 1});

    // Should not have changed (command fails with error message)
    ctx.em.clear_cache();
    const auto* p_after = ctx.em.peek_planet(1, 1);
    test::expect_eq(p_after->colony(1).commodity(CommodType::RESOURCE),
                    p1_resource_before);
    test::expect_eq(p_after->colony(2).commodity(CommodType::RESOURCE),
                    p2_resource_before);
    std::println(std::cout, "✓ Transfer prevented when insufficient resources");
  }

  test_transfer_dead_drop_to_unexplored_race();

  std::println(std::cout, "All transfer tests passed!");
  return 0;
}
