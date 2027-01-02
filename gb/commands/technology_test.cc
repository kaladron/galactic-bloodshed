// SPDX-License-Identifier: Apache-2.0

/// \file technology_test.cc
/// \brief Unit tests for technology command

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void setup_technology_world(TestContext& ctx, ap_t star_ap = 10) {
  TestWorldBuilder(ctx)
      .add_race("TestRace")
      .add_star("TestStar", star_ap)
      .add_planet(1, PlanetType::EARTH, "TestPlanet");
  ctx.em.mutate_planet(1, 1, [](Planet& planet) {
    planet.ensure_colony(2).set_tech_invest(100);
    planet.admin_override_colony_demographics(2, {.popn = 1000});
  });
}

// Test querying and setting planetary technology investment successfully
void test_technology_happy_paths() {
  TestContext ctx;
  setup_technology_world(ctx, 10);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Query current technology investment (0 AP, zero DB writes)
  const auto before_query = ctx.db.total_changes();
  ctx.assert_dispatch_success(g, "technology", 0);
  test::expect_eq(ctx.db.total_changes(), before_query);
  test::expect_contains(g.out.str(), "Current investment : 100");
  test::expect_contains(g.out.str(), "Technology production/update:");

  // 2. Set technology investment to 500 (costs 1 AP)
  g.out.str("");
  ctx.assert_dispatch_success(g, "technology 500", 1);
  test::expect_contains(g.out.str(), "New (ideal) tech production:");
  test::expect_eq(ctx.em.peek_planet(1, 1)->colony(2).tech_invest(), 500);

  // 3. Set 64-bit technology investment and verify UiMode::JSON envelope
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "technology 3000000000", 1);
  test::expect_eq(ctx.em.peek_planet(1, 1)->colony(2).tech_invest(),
                  3'000'000'000LL);
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "New (ideal) tech production:");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("tech_invest":3000000000)");

  // 4. Query technology investment in JSON mode (0 AP, zero DB writes)
  g.out.str("");
  const auto before_json_query = ctx.db.total_changes();
  ctx.assert_dispatch_success(g, "technology", 0);
  test::expect_eq(ctx.db.total_changes(), before_json_query);
  test::expect_contains(g.out.str(), R"("type":"planet")");
  test::expect_contains(g.out.str(), R"("tech_invest":3000000000)");
}

// Test technology command with insufficient AP
void test_technology_insufficient_ap() {
  TestContext ctx;
  setup_technology_world(ctx, 0);  // 0 AP (query succeeds, mutation needs 1)

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_success(g, "technology", 0);
  test::expect_contains(g.out.str(), "Current investment : 100");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "technology 500");
  test::expect_contains(g.out.str(), "You don't have 1 action points there.");
  test::expect_eq(ctx.em.peek_planet(1, 1)->colony(2).tech_invest(), 100);
}

// Test technology command role and scope rejections
void test_technology_role_and_scope_rejections() {
  TestContext ctx;
  setup_technology_world(ctx, 10);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{2});

  // 1. Star control rejection (Governor 2 on star assigned to Governor 1)
  ctx.setup_game_obj(g, 2, 2);
  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_rejected(g, "technology 200");
  test::expect_contains(g.out.str(),
                        "You are not authorized to do that in this system.");

  // 2. Scope rejection (ScopeLevel::LEVEL_UNIV)
  g.out.str("");
  ctx.setup_game_obj(g, 2, 1);
  g.set_scope_univ();
  ctx.assert_dispatch_rejected(g, "technology 200");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");
}

// Test technology command domain logic errors
void test_technology_domain_errors() {
  TestContext ctx;
  setup_technology_world(ctx, 10);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{2}, governor_t{1});
  ctx.setup_game_obj(g, 2, 1);
  g.set_scope_planet(PlanetId{1, 1});

  for (std::string bad : {"-100", "abc", "500abc"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, std::format("technology {}", bad));
    test::expect_contains(
        g.out.str(), "Invalid investment: expected a non-negative integer.");
    test::expect_contains(g.out.str(), "Syntax: technology [<investment>]");
  }
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "technology 500 extra");
  test::expect_contains(g.out.str(), "Syntax: technology [<investment>]");
  test::expect_eq(ctx.em.peek_planet(1, 1)->colony(2).tech_invest(), 100);
}

}  // namespace

int main() {
  test_technology_happy_paths();
  test_technology_insufficient_ap();
  test_technology_role_and_scope_rejections();
  test_technology_domain_errors();

  std::println(std::cout, "✓ technology_test passed!");
  return 0;
}
