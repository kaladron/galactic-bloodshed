// SPDX-License-Identifier: Apache-2.0

/// \file declare_test.cc
/// \brief Test declare command functionality, diplomatic states, and role
/// validation.

import dallib;
import gb.entities;
import gb.presentation;
import gb.services;
import test;
import commands;
import std;

namespace {

void test_declare_dispatch() {
  std::println(std::cout,
               "Test: declare command dispatch and diplomatic states");
  TestContext ctx;
  const auto races = ctx.with_races();
  ctx.em.mutate_universe([&](Universe& u) { u.set_AP(races.empire, 50); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_univ();

  // 1. Declare alliance without modifier (default 30)
  ctx.assert_dispatch_success(g, {"declare", "3", "alliance"});
  const auto* saved_race1 = ctx.em.peek_race(races.empire);
  const auto* saved_race2 = ctx.em.peek_race(races.nomad);
  test::expect_ne(saved_race1, nullptr);
  test::expect_ne(saved_race2, nullptr);
  test::expect_true(saved_race1->is_allied_with(races.nomad));
  test::expect_false(saved_race1->is_at_war_with(races.nomad));
  test::expect_ge(saved_race2->translation_for(races.empire), 30);
  std::println(std::cout, "    ✓ Alliance declared and translation updated");

  // 2. Declare alliance with explicit modifier (50, 30, 100) and reject
  // non-numeric / out-of-range (< 30 or > 100) modifiers without spending AP
  ctx.assert_dispatch_success(g, {"declare", "3", "alliance", "50"});
  saved_race2 = ctx.em.peek_race(races.nomad);
  test::expect_ge(saved_race2->translation_for(races.empire), 50);

  const ap_t ap_before_bad = ctx.em.peek_universe()->get_AP(races.empire);
  for (std::string_view bad : {"invalid", "29", "-5", "101"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(
        g, {"declare", "3", "alliance", std::string(bad)});
    test::expect_contains(
        g.out.str(),
        "Alliance translation modifier must be an integer between 30 and 100.");
  }
  test::expect_eq(ctx.em.peek_universe()->get_AP(races.empire), ap_before_bad);

  ctx.assert_dispatch_success(g, {"declare", "3", "alliance", "30"});
  ctx.assert_dispatch_success(g, {"declare", "3", "alliance", "100"});
  std::println(std::cout,
               "    ✓ Alliance declared with explicit translation modifier");

  // 3. Declare war
  ctx.assert_dispatch_success(g, {"declare", "3", "war"});
  saved_race1 = ctx.em.peek_race(races.empire);
  test::expect_true(saved_race1->is_at_war_with(races.nomad));
  test::expect_false(saved_race1->is_allied_with(races.nomad));
  std::println(std::cout, "    ✓ War declared successfully");

  // 4. Declare neutrality
  ctx.assert_dispatch_success(g, {"declare", "3", "neutrality"});
  saved_race1 = ctx.em.peek_race(races.empire);
  test::expect_false(saved_race1->is_at_war_with(races.nomad));
  test::expect_false(saved_race1->is_allied_with(races.nomad));
  std::println(std::cout, "    ✓ Neutrality declared successfully");

  // 5. Declare in UiMode::JSON
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"declare", "3", "alliance", "40"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Good for you.");
  test::expect_contains(g.out.str(), R"("type":"race")");
  g.set_ui_mode(UiMode::ASCII);

  // 6. Direct renderer coverage for rare_quip and
  // all_war_declaration_news_variants
  GB::presentation::DeclareResult vm{
      .declarer_id = races.empire,
      .declarer_name = "Federation",
      .target_id = races.nomad,
      .target_name = "Klingons",
      .relation = GB::presentation::DiplomaticRelation::Alliance,
      .rare_quip = true,
  };
  test::expect_contains(GB::presentation::render_declare_result(vm), "marry");
  vm.rare_quip = false;
  test::expect_contains(GB::presentation::render_declare_result(vm),
                        "Good for you.");

  vm.relation = GB::presentation::DiplomaticRelation::War;
  vm.rare_quip = true;
  test::expect_contains(GB::presentation::render_declare_result(vm),
                        "reproductive glands");
  vm.rare_quip = false;
  test::expect_contains(GB::presentation::render_declare_result(vm),
                        "Give 'em hell!");
  for (auto variant : GB::presentation::all_war_declaration_news_variants) {
    vm.news_variant = variant;
    test::expect_contains(GB::presentation::render_declare_declaration_news(vm),
                          "WAR");
  }

  // 7. Self-declaration rejection
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"declare", "4", "war"});
  test::expect_contains(g.out.str(), "You cannot declare against yourself.");
  std::println(std::cout, "    ✓ Self-declaration rejected cleanly");

  // 8. Invalid target player
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"declare", "99", "war"});
  test::expect_contains(g.out.str(), "No such player.");
  std::println(std::cout, "    ✓ Invalid player rejection verified");

  // 9. Unrecognized relation status and modal extra-arg rejections
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"declare", "3", "bogus"});
  test::expect_contains(g.out.str(), "I don't understand.");

  const ap_t ap_before_extra = ctx.em.peek_universe()->get_AP(races.empire);
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"declare", "3", "war", "50"});
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(g.out.str(), "Syntax: declare ");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"declare", "3", "neutrality", "50"});
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(g.out.str(), "Syntax: declare ");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"declare", "3", "alliance", "50", "extra"});
  test::expect_contains(
      g.out.str(),
      "Syntax: declare <race> <alliance|neutral|war> [<modifier>]");
  test::expect_eq(ctx.em.peek_universe()->get_AP(races.empire),
                  ap_before_extra);
  std::println(std::cout, "    ✓ Unrecognized relation status rejected");

  // 10. Command matrix validation (roles, guests, governor, scopes)
  TestCommandMatrix(ctx, "declare")
      .with_valid_argv({"declare", "3", "war"})
      .with_invalid_argv({"declare", "99", "war"})
      .with_expected_univ_ap(1)
      .run_matrix(g);

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_declare_dispatch();
  std::println(std::cout, "\n✅ All declare tests passed!");
  return 0;
}
