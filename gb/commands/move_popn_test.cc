// SPDX-License-Identifier: Apache-2.0

/// \file move_popn_test.cc
/// \brief Unit tests for move and deploy commands

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

constexpr player_t p1 = 2;
constexpr player_t p2 = 3;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, p1);
  world.add_race("Klingons", 100.0, false, p2);

  // Set race fighters
  ctx.em.mutate_race(p1, [](Race& r) { r.set_fighters(10); });

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(p1);
    s.mark_inhabited_by(p1);
    s.set_AP(p1, 50);
  });

  // Setup sectormap and planet population
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{0, 0}).set_owner(0);
    smap.get(Coordinates{0, 0}).set_popn_exact(0);

    smap.get(Coordinates{5, 5}).set_owner(p1);
    smap.get(Coordinates{5, 5}).set_popn_exact(1000);
    smap.get(Coordinates{5, 5}).set_troops(500);
    smap.get(Coordinates{5, 5}).set_condition(SectorType::SEC_MOUNT);

    smap.get(Coordinates{5, 6}).set_owner(p1);
    smap.get(Coordinates{5, 6}).set_popn_exact(0);
    smap.get(Coordinates{5, 6}).set_troops(0);
    smap.get(Coordinates{5, 6}).set_condition(SectorType::SEC_LAND);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.mark_explored_by(p1);
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });
}

void test_move_popn_happy_paths() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  // 1. Test move command - 'k' moves south (y+1)
  ctx.assert_dispatch_success(g, {"move", "5,5", "k", "500"});

  // Verify population moved
  ctx.em.clear_cache();
  const auto* saved_smap = ctx.em.peek_sectormap(1, 1);
  test::expect_true(saved_smap != nullptr);

  const auto& source_sect = saved_smap->get(Coordinates{5, 5});
  test::expect_eq(source_sect.get_popn(), 500);

  const auto& dest_sect = saved_smap->get(Coordinates{5, 6});
  test::expect_eq(dest_sect.get_popn(), 500);

  // 2. Test move command in UiMode::JSON
  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"move", "5,5", "k", "200"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"(200 population moved.)");
  test::expect_contains(g.out.str(), R"("type":"sectors")");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("type":"star")");

  ctx.verify_universe_invariants();
}

void test_move_popn_insufficient_ap() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set Star AP to 0
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(p1, 0); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  ctx.assert_dispatch_rejected(g, {"move", "5,5", "k", "500"});
  test::expect_contains(g.out.str(), "action points");

  // Deity bypasses Star AP check even when AP is 0
  g.set_god(true);
  g.set_scope_planet(1, 1);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"move", "5,5", "k", "100"});
  test::expect_eq(ctx.em.peek_star(1)->AP(p1), 0u);

  ctx.verify_universe_invariants();
}

void test_move_popn_role_and_scope_rejections() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);

  // 1. Scope rejection (LEVEL_UNIV is not allowed for move/deploy)
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_univ();

  ctx.assert_dispatch_rejected(g, {"move", "5,5", "k", "500"});
  test::expect_contains(g.out.str(), "Invalid scope for this command.");

  // 2. Star control rejection (Star governed by Gov 1, tested by Gov 2)
  ctx.em.mutate_race(p1, [](Race& r) { r.appoint_governor(2); });
  ctx.em.mutate_star(1, [](Star& s) {
    s.set_governor(p1, 1);  // Star governed by Gov 1
  });
  ctx.setup_game_obj(g, p1, 2);  // Gov 2
  g.set_scope_planet(1, 1);

  ctx.assert_dispatch_rejected(g, {"move", "5,5", "k", "500"});
  test::expect_contains(g.out.str(), "not authorized");

  ctx.verify_universe_invariants();
}

void test_move_popn_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  // 1. Min args check (< 3 args) and max args check (> 4 args)
  ctx.assert_dispatch_rejected(g, {"move", "5,5"});
  test::expect_contains(g.out.str(),
                        "Syntax: move <from_sector> <path> [<amount>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"move", "5,5", "k", "10", "extra"});
  test::expect_contains(g.out.str(),
                        "Syntax: move <from_sector> <path> [<amount>]");

  // 2. Origin coordinates illegal
  ctx.assert_dispatch_rejected(g, {"move", "99,99", "k"});
  test::expect_contains(g.out.str(), "illegal");

  // 3. Bad value - more people than available in sector
  ctx.assert_dispatch_rejected(g, {"move", "5,5", "k", "99999"});
  test::expect_contains(g.out.str(), "Bad value");

  // 4. Bad value for military deployment
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"deploy", "5,5", "k", "99999"});
  test::expect_contains(g.out.str(), "troops in");

  // 5. Non-numeric and zero amount strings
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"move", "5,5", "k", "not_a_number"});
  test::expect_contains(g.out.str(), "Invalid amount: expected an integer.");
  test::expect_contains(g.out.str(),
                        "Syntax: move <from_sector> <path> [<amount>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"move", "5,5", "k", "0"});
  test::expect_contains(g.out.str(), "Bad value");

  // 6. Illegal coordinates (moving north from y=0 off grid edge)
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{5, 0}).set_owner(p1);
    smap.get(Coordinates{5, 0}).set_popn_exact(100);
  });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"move", "5,0", "j", "10"});
  test::expect_contains(g.out.str(), "Illegal coordinates");

  ctx.verify_universe_invariants();
}

void test_move_popn_assault_and_unowned() {
  TestContext ctx;
  setup_test_world(ctx);

  // Setup sectors: (5,5) owned by p1, (5,6) unowned (owner 0), (5,7) owned by
  // p2
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{5, 5}).set_owner(p1);
    smap.get(Coordinates{5, 5}).set_popn_exact(1000);
    smap.get(Coordinates{5, 5}).set_troops(500);

    smap.get(Coordinates{5, 6}).set_owner(0);
    smap.get(Coordinates{5, 6}).set_popn_exact(0);
    smap.get(Coordinates{5, 6}).set_troops(0);

    smap.get(Coordinates{5, 7}).set_owner(p2);
    smap.get(Coordinates{5, 7}).set_popn_exact(100);
    smap.get(Coordinates{5, 7}).set_troops(50);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  // 1. Move into unowned sector (owner == 0) -> does not trigger assault
  ctx.em.mutate_star(1, [](Star& s) { s.clear_all_ground_assaults(); });
  ctx.assert_dispatch_success(g, {"move", "5,5", "k", "100"});
  test::expect_eq(ctx.em.peek_star(1)->ground_assault_count(p1, p2), 0U);

  // 2. Move into enemy sector (owner == p2) -> triggers assault
  ctx.assert_dispatch_success(g, {"move", "5,6", "k", "50"});
  test::expect_ge(ctx.em.peek_star(1)->ground_assault_count(p1, p2), 1U);

  // Clean up
  ctx.em.mutate_star(1, [](Star& s) { s.clear_all_ground_assaults(); });
  ctx.verify_universe_invariants();
}

void test_move_popn_negative_and_default_counts() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  // 1. Move with default count (all 1000 civs)
  ctx.assert_dispatch_success(g, {"move", "5,5", "k"});
  test::expect_contains(g.out.str(), "1000 population moved");

  ctx.em.clear_cache();
  const auto* smap = ctx.em.peek_sectormap(1, 1);
  test::expect_eq(smap->get(Coordinates{5, 5}).get_popn(), 0);
  test::expect_eq(smap->get(Coordinates{5, 6}).get_popn(), 1000);

  // 2. Move with negative count: -200 moves all but 200 (1000 - 200 = 800) back
  g.out.str("");
  ctx.assert_dispatch_success(g, {"move", "5,6", "j", "-200"});
  test::expect_contains(g.out.str(), "800 population moved");

  ctx.em.clear_cache();
  smap = ctx.em.peek_sectormap(1, 1);
  test::expect_eq(smap->get(Coordinates{5, 6}).get_popn(), 200);
  test::expect_eq(smap->get(Coordinates{5, 5}).get_popn(), 800);

  // 3. Deploy with default count (all 500 troops)
  g.out.str("");
  ctx.assert_dispatch_success(g, {"deploy", "5,5", "k"});
  test::expect_contains(g.out.str(), "500 troops moved");

  // 4. Deploy with negative count: -100 moves all but 100 (500 - 100 = 400)
  g.out.str("");
  ctx.assert_dispatch_success(g, {"deploy", "5,6", "j", "-100"});
  test::expect_contains(g.out.str(), "400 troops moved");

  ctx.verify_universe_invariants();
}

void test_move_popn_multistep_path() {
  TestContext ctx;
  setup_test_world(ctx);

  // Setup intermediate sector (5,6) and destination (5,7)
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{5, 6}).set_owner(p1);
    smap.get(Coordinates{5, 6}).set_popn_exact(0);

    smap.get(Coordinates{5, 7}).set_owner(p1);
    smap.get(Coordinates{5, 7}).set_popn_exact(0);
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  // Multi-step move: 'kk' moves south twice (5,5 -> 5,6 -> 5,7)
  ctx.assert_dispatch_success(g, {"move", "5,5", "kk", "300"});

  ctx.em.clear_cache();
  const auto* smap = ctx.em.peek_sectormap(1, 1);
  test::expect_eq(smap->get(Coordinates{5, 5}).get_popn(), 700);
  test::expect_eq(smap->get(Coordinates{5, 7}).get_popn(), 300);

  ctx.verify_universe_invariants();
}

void test_move_popn_enslaved_and_origin_validations() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  // 1. Enslaved planet check
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(p2); });
  ctx.assert_dispatch_rejected(g, {"move", "5,5", "k", "100"});
  test::expect_contains(g.out.str(), "enslaved");

  // Restore slaved_to
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.free_slaves(); });

  // 2. Bad sector format
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"move", "bad_coords", "k", "100"});
  test::expect_contains(g.out.str(), "Bad format for sector");

  // 3. Unowned origin sector
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"move", "0,0", "k", "100"});
  test::expect_contains(g.out.str(), "don't own sector");

  // 4. Unknown direction terminates move
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"move", "5,5", "x", "100"});
  test::expect_contains(g.out.str(), "Finished");

  ctx.verify_universe_invariants();
}

void test_move_popn_assault_metamorph_and_wiped() {
  TestContext ctx;
  setup_test_world(ctx);

  // Configure attacker as Metamorph with absorb enabled
  ctx.em.mutate_race(p1, [](Race& r) {
    r.set_fighters(50);
    r.set_tech(100.0);
    r.set_morale(150);
    r.set_absorb(true);
    r.set_like(SectorType::SEC_LAND, 0.5);
  });

  // Configure defender with minimal defense
  ctx.em.mutate_race(p2, [](Race& r) {
    r.set_fighters(1);
    r.set_tech(10.0);
    r.set_morale(20);
    r.set_absorb(false);
    r.set_like(SectorType::SEC_LAND, 0.1);
  });

  // Setup sectors: (5,5) has 1000 civs p1, (5,6) has 10 civs p2
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{5, 5}).set_owner(p1);
    smap.get(Coordinates{5, 5}).set_popn_exact(1000);
    smap.get(Coordinates{5, 5}).set_troops(0);

    smap.get(Coordinates{5, 6}).set_owner(p2);
    smap.get(Coordinates{5, 6}).set_popn_exact(10);
    smap.get(Coordinates{5, 6}).set_troops(0);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  // Assault and conquer with metamorph attacker
  ctx.assert_dispatch_success(g, {"move", "5,5", "k", "500"});
  test::expect_contains(g.out.str(), "VICTORY");

  ctx.em.clear_cache();
  const auto* smap = ctx.em.peek_sectormap(1, 1);
  test::expect_true(smap != nullptr);
  test::expect_eq(smap->get(Coordinates{5, 6}).get_owner(), p1);
  ctx.verify_universe_invariants();

  // Now test defeat where attacker is killed to the last man
  // Setup strong defender at (5,7) with absorb
  ctx.em.mutate_race(p2, [](Race& r) {
    r.set_fighters(100);
    r.set_tech(200.0);
    r.set_morale(200);
    r.set_absorb(true);
    r.set_like(SectorType::SEC_LAND, 1.0);
  });

  ctx.em.mutate_sectormap(1, 1, [](SectorMap& sm) {
    sm.get(Coordinates{5, 7}).set_owner(p2);
    sm.get(Coordinates{5, 7}).set_popn_exact(1000);
    sm.get(Coordinates{5, 7}).set_troops(500);
  });

  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  g.out.str("");
  // Send 1 civilian to attack 1000 civ + 500 troops with max tech
  ctx.assert_dispatch_success(g, {"move", "5,6", "k", "1"});
  test::expect_contains(g.out.str(), "killed your party to the last man");

  // Defending AFV in mech_defend: 0 Star AP aborts BEFORE firing AFV ammo, and
  // with sufficient AP any AFV-slaughtered attackers are deducted from origin
  const auto afv_id =
      TestShipBuilder(ctx.em, ShipType::OTYPE_AFV)
          .owned_by(p2, 1)
          .landed_on(1, 1, {5, 7})
          .with_crew(1, 0)
          .with_guns(guntype_t::HEAVY, 4, ActiveBattery::PRIMARY)
          .with_retaliate(4)
          .with_destruct(10)
          .with_armor(20)
          .build();
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(p1, 0); });
  ctx.assert_dispatch_rejected(g, {"move", "5,6", "k", "50"});
  test::expect_eq(ctx.em.peek_ship(afv_id)->destruct(), 10);

  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(p1, 20); });
  const population_t before_planet_pop = ctx.em.peek_planet(1, 1)->popn();
  const population_t before_origin_pop =
      ctx.em.peek_sectormap(1, 1)->get({5, 6}).get_popn();
  ctx.assert_dispatch_success(g, {"move", "5,6", "k", "10"}, 4);
  test::expect_contains(g.out.str(), "Attack aborted");
  test::expect_eq(ctx.em.peek_sectormap(1, 1)->get({5, 6}).get_popn(),
                  before_origin_pop - 10);
  test::expect_eq(ctx.em.peek_planet(1, 1)->popn(), before_planet_pop - 10);

  ctx.verify_universe_invariants();
}

void test_move_popn_command_matrix() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(1, 1);

  TestCommandMatrix(ctx, "move")
      .with_valid_argv({"move", "5,5", "k", "10"})
      .with_invalid_argv({"move", "5,5"})
      .run_matrix(g);

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_move_popn_happy_paths();
  test_move_popn_insufficient_ap();
  test_move_popn_role_and_scope_rejections();
  test_move_popn_domain_errors();
  test_move_popn_assault_and_unowned();
  test_move_popn_negative_and_default_counts();
  test_move_popn_multistep_path();
  test_move_popn_enslaved_and_origin_validations();
  test_move_popn_assault_metamorph_and_wiped();
  test_move_popn_command_matrix();

  std::println(std::cout, "✓ move_popn_test passed!");
  return 0;
}
