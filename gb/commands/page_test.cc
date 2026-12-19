// SPDX-License-Identifier: Apache-2.0

/// \file page_test.cc
/// \brief Test page command functionality, alliance block paging, and scope
/// validations.

import gb.entities;
import gb.presentation;
import gb.services;
import test;
import commands;
import std;

namespace {

constexpr player_t p1 = 2;
constexpr player_t p2 = 3;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, p1);
  world.add_race("Klingons", 100.0, false, p2);

  ctx.em.mutate_race(p2,
                     [](Race& r) { r.appoint_governor(2, {.name = "Envoy"}); });
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(p1);
    s.mark_inhabited_by(p1);
    s.set_AP(p1, 5);
  });

  // Setup alliance block for p1
  ctx.em.mutate_block(p1, [](Block& b) {
    b.set_name("AlphaAlliance");
    b.invite(p1);
    b.invite(p2);
    b.pledge(p1);
    b.pledge(p2);
  });
}

void test_page_dispatch() {
  TestContext ctx;
  setup_test_world(ctx);

  RecordingSessionRegistry registry;
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_star(1);
  g.set_god(false);

  // 1. Page p2 (costs 1 AP) and specific governor 2 (costs 1 AP)
  ctx.assert_dispatch_success(g, {"page", "3"}, 1);
  test::expect_eq(g.out.str(), "Request sent.\n");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"page", "3", "2"}, 1);
  test::expect_eq(g.out.str(), "Request sent.\n");

  // 2. Page alliance block (costs 1 AP)
  g.out.str("");
  ctx.assert_dispatch_success(g, {"page", "block"}, 1);
  test::expect_eq(g.out.str(), "Paging alliance block.\nRequest sent.\n");

  // 3. Invalid governor arguments rejected without throwing or deducting AP
  for (const std::string_view bad_gov : {"abc", "0"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"page", "3", std::string{bad_gov}});
    test::expect_contains(g.out.str(),
                          "Invalid governor: expected a positive integer.");
    test::expect_contains(g.out.str(),
                          "Syntax: page <race|block> [<governor>]");
  }

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "3", "99"});
  test::expect_eq(g.out.str(), "No such governor.\n");

  // Extra arguments rejected without deducting AP
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "block", "2"});
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(g.out.str(), "Syntax: page <race|block> [<governor>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "3", "2", "extra"});
  test::expect_contains(g.out.str(), "Syntax: page <race|block> [<governor>]");
  test::expect_eq(ctx.em.peek_star(1)->AP(p1), 2);

  // 4. Scope, missing player, and dissolved player checks
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "3"});
  test::expect_contains(g.out.str(), "Invalid scope for this command.");

  g.set_scope_star(1);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "99"});
  test::expect_eq(g.out.str(), "No such player.\n");

  ctx.em.mutate_race(p2, [](Race& r) { r.set_dissolved(true); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "3"});
  test::expect_contains(g.out.str(), "That player has dissolved.");
  test::expect_false(g.out.str().contains("Syntax:"));
  ctx.em.mutate_race(p2, [](Race& r) { r.set_dissolved(false); });

  // 5. Paging a deity race costs 0 AP
  ctx.em.mutate_race(p2, [](Race& r) { r.set_role(RaceRole::God); });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"page", "3"}, 0);
  ctx.em.mutate_race(p2, [](Race& r) { r.set_role(RaceRole::Mortal); });

  // 6. Insufficient AP rejected cleanly without spurious "Paging alliance..."
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(p1, 0); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "block"});
  test::expect_eq(g.out.str(), "You don't have 1 action points there.\n");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "3"});
  test::expect_eq(g.out.str(), "You don't have 1 action points there.\n");

  // 7. Deity paging in JSON mode costs 0 AP
  g.set_god(true);
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"page", "3"}, 0);
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Request sent.\\n");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"page", "block"}, 0);
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(),
                        "Paging alliance block.\\nRequest sent.\\n");

  ctx.verify_universe_invariants();
}

void test_page_universe_scope_deity_messaging() {
  TestContext ctx;
  setup_test_world(ctx);

  RecordingSessionRegistry registry;
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_univ();
  g.set_god(false);

  // 1. Mortal paging another mortal at LEVEL_UNIV (costs 1 AP): rejected
  ctx.assert_dispatch_rejected(g, {"page", "3"});
  test::expect_eq(g.out.str(), "Invalid scope for this command.\n");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "block"});
  test::expect_eq(g.out.str(), "Invalid scope for this command.\n");

  // 2. Mortal paging a Deity from LEVEL_UNIV or deep-space LEVEL_SHIP
  // (alien.God == true, ap_cost == 0): succeeds and formats origin as
  // "universe"
  const shipnum_t deep_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                                  .owned_by(p1, 1)
                                  .in_deep_space()
                                  .build();
  ctx.assert_dispatch_success(g, {"cs", std::format("#{}", deep_ship)});
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"page", "3"});
  test::expect_eq(g.out.str(), "Invalid scope for this command.\n");

  ctx.em.mutate_race(p2, [](Race& r) { r.set_role(RaceRole::God); });
  registry.clear_notifications();
  g.out.str("");
  ctx.assert_dispatch_success(g, {"page", "3"}, 0);
  test::expect_contains(registry.messages_for(p2).at(0),
                        "page(s) you from the universe star system.");

  g.set_scope_univ();
  registry.clear_notifications();
  g.out.str("");
  ctx.assert_dispatch_success(g, {"page", "3"}, 0);
  test::expect_eq(g.out.str(), "Request sent.\n");
  auto msgs = registry.messages_for(p2);
  test::expect_eq(msgs.size(), 1u);
  test::expect_contains(msgs[0], "page(s) you from the universe star system.");

  // 3. Deity paging from LEVEL_UNIV (g.god() == true, snum == 0):
  // succeeds with 0 AP and formats origin as "universe"
  g.set_god(true);
  ctx.em.mutate_race(p2, [](Race& r) { r.set_role(RaceRole::Mortal); });

  // Deity pages mortal
  registry.clear_notifications();
  g.out.str("");
  ctx.assert_dispatch_success(g, {"page", "3"}, 0);
  test::expect_eq(g.out.str(), "Request sent.\n");
  msgs = registry.messages_for(p2);
  test::expect_eq(msgs.size(), 1u);
  test::expect_contains(msgs[0], "page(s) you from the universe star system.");

  // Deity pages alliance block
  registry.clear_notifications();
  g.out.str("");
  ctx.assert_dispatch_success(g, {"page", "block"}, 0);
  test::expect_eq(g.out.str(), "Paging alliance block.\nRequest sent.\n");
  msgs = registry.messages_for(p2);
  test::expect_eq(msgs.size(), 1u);
  test::expect_contains(msgs[0], "page(s) you from the universe star system.");

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_page_dispatch();
  test_page_universe_scope_deity_messaging();
  std::println(std::cout, "✓ page_test passed!");
  return 0;
}
