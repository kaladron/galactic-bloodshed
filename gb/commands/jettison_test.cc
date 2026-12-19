// SPDX-License-Identifier: Apache-2.0

/// \file jettison_test.cc
/// \brief Unit tests for jettison command

import commands;
import dallib;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void setup_test_world(TestContext& ctx) {
  TestWorldBuilder(ctx)
      .add_race("Jettisoner")
      .add_star("JettisonStar", 10)
      .add_planet(1, PlanetType::EARTH);

  // Create a ship with cargo
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(1, 1)
      .named("CargoShip")
      .in_star_orbit(1)
      .with_fuel(100.0)
      .with_resource(50)
      .with_destruct(20)
      .with_crystals(5)
      .with_crew(10, 8)
      .build();
}

void test_jettison_happy_path() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_star(1);

  std::println(std::cout, "Jettison crystals");
  {
    const auto* s_before = ctx.em.peek_ship(1);
    test::expect_ne(s_before, nullptr);
    const resource_t initial_crystals = s_before->crystals();

    ctx.assert_dispatch_success(g, {"jettison", "#1", "x", "3"});

    const auto* s_after = ctx.em.peek_ship(1);
    test::expect_ne(s_after, nullptr);
    test::expect_eq(s_after->crystals(), initial_crystals - 3);
    std::println(std::cout, "✓ Crystals jettisoned");
  }

  std::println(std::cout, "Jettison crew");
  {
    const auto* s_before = ctx.em.peek_ship(1);
    test::expect_ne(s_before, nullptr);
    const population_t initial_popn = s_before->popn();
    double initial_mass = s_before->mass();

    ctx.assert_dispatch_success(g, {"jettison", "#1", "c", "5"});

    const auto* s_after = ctx.em.peek_ship(1);
    test::expect_ne(s_after, nullptr);
    test::expect_eq(s_after->popn(), initial_popn - 5);
    test::expect_eq(s_after->mass(), initial_mass - 5.0);
    std::println(std::cout, "✓ Crew jettisoned with mass reduction");
  }

  std::println(std::cout, "Jettison military");
  {
    const auto* s_before = ctx.em.peek_ship(1);
    test::expect_ne(s_before, nullptr);
    const population_t initial_troops = s_before->troops();
    double initial_mass = s_before->mass();

    ctx.assert_dispatch_success(g, {"jettison", "#1", "m", "4"});

    const auto* s_after = ctx.em.peek_ship(1);
    test::expect_ne(s_after, nullptr);
    test::expect_eq(s_after->troops(), initial_troops - 4);
    test::expect_eq(s_after->mass(), initial_mass - 4.0);
    std::println(std::cout, "✓ Military jettisoned with mass reduction");
  }

  std::println(std::cout, "Jettison destruct");
  {
    const auto* s_before = ctx.em.peek_ship(1);
    test::expect_ne(s_before, nullptr);
    const resource_t initial_destruct = s_before->destruct();

    ctx.assert_dispatch_success(g, {"jettison", "#1", "d", "10"});

    const auto* s_after = ctx.em.peek_ship(1);
    test::expect_ne(s_after, nullptr);
    test::expect_eq(s_after->destruct(), initial_destruct - 10);
    std::println(std::cout, "✓ Destruct jettisoned");
  }

  std::println(std::cout, "Jettison fuel");
  {
    const auto* s_before = ctx.em.peek_ship(1);
    test::expect_ne(s_before, nullptr);
    double initial_fuel = s_before->fuel();

    ctx.assert_dispatch_success(g, {"jettison", "#1", "f", "25"});

    const auto* s_after = ctx.em.peek_ship(1);
    test::expect_ne(s_after, nullptr);
    test::expect_eq(s_after->fuel(), initial_fuel - 25);
    std::println(std::cout, "✓ Fuel jettisoned");
  }

  std::println(std::cout, "Jettison resources");
  {
    const auto* s_before = ctx.em.peek_ship(1);
    test::expect_ne(s_before, nullptr);
    const resource_t initial_resource = s_before->resource();

    ctx.assert_dispatch_success(g, {"jettison", "#1", "r", "30"});

    const auto* s_after = ctx.em.peek_ship(1);
    test::expect_ne(s_after, nullptr);
    test::expect_eq(s_after->resource(), initial_resource - 30);
    std::println(std::cout, "✓ Resources jettisoned");
  }

  std::println(std::cout, "Jettison JSON mode");
  {
    g.set_ui_mode(UiMode::JSON);
    g.out.str("");
    ctx.assert_dispatch_success(g, {"jettison", "#1", "r", "5"});
    test::expect_contains(g.out.str(), R"("type":"message")");
    test::expect_contains(g.out.str(), R"("type":"ship")");
    test::expect_contains(g.out.str(), "resources jettisoned");
    g.set_ui_mode(UiMode::ASCII);
  }

  std::println(std::cout, "Jettison 64-bit cargo (> INT_MAX) and fuel bounds");
  {
    ctx.em.mutate_ship(1, [](Ship& s) {
      s.set_max_resource(5'000'000'000LL);
      s.admin_override_resource(4'000'000'000LL);
    });
    g.out.str("");
    ctx.assert_dispatch_success(g, {"jettison", "#1", "r", "3000000000"});
    test::expect_eq(ctx.em.peek_ship(1)->resource(), 1'000'000'000LL);
    test::expect_contains(g.out.str(), "3000000000 resources jettisoned");

    ctx.em.mutate_ship(1, [](Ship& s) {
      s.admin_override_max_fuel(1e25);
      s.admin_override_fuel(std::numeric_limits<double>::quiet_NaN());
      test::expect_false(jettison_ship_cargo(s, 'f', 0, 1.0).has_value());
      s.admin_override_fuel(0.0);
      test::expect_false(jettison_ship_cargo(s, 'f', 0, 1.0).has_value());
      s.admin_override_fuel(1e20);
      auto huge_fuel = jettison_ship_cargo(s, 'f', 0, 1.0);
      test::expect_true(huge_fuel.has_value());
      test::expect_eq(huge_fuel->amount,
                      std::numeric_limits<std::int64_t>::max());
      s.admin_override_max_fuel(200.0);
      s.admin_override_fuel(50.0);
    });
  }
}

void test_jettison_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_star(1);

  // 1. Min args check (< 3 args) and max args check (> 4 args)
  ctx.assert_dispatch_rejected(g, {"jettison"});
  test::expect_contains(g.out.str(),
                        "Syntax: jettison <ship> <commodity> [<amount>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"jettison", "#1", "r", "10", "extra"});
  test::expect_contains(g.out.str(),
                        "Syntax: jettison <ship> <commodity> [<amount>]");

  // 2. Unknown commodity
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"jettison", "#1", "z", "10"});
  test::expect_contains(g.out.str(), "No such commodity valid");

  // 3. Jettison when landed
  ctx.em.mutate_ship(1, [](Ship& s) { s.land_on_planet(1, 1); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"jettison", "#1", "r", "10"});
  test::expect_contains(g.out.str(), "Ship is landed, cannot jettison");

  // 4. Jettison when irradiated (!active())
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.enter_star_orbit(1);
    s.set_active(false);
  });
  ctx.assert_dispatch_rejected(g, {"jettison", "#1", "r", "10"});
  test::expect_contains(g.out.str(), "is irradiated and inactive.");

  // Restore active
  ctx.em.mutate_ship(1, [](Ship& s) { s.set_active(true); });

  // 5. Negative amount ("Nice try.") and exceeding available ("You can jettison
  // at most")
  ctx.assert_dispatch_rejected(g, {"jettison", "#1", "r", "-5"});
  test::expect_contains(g.out.str(), "Nice try.");

  ctx.assert_dispatch_rejected(g, {"jettison", "#1", "r", "999"});
  test::expect_contains(g.out.str(), "You can jettison at most 50");

  // 6. Non-numeric amount
  ctx.assert_dispatch_rejected(g, {"jettison", "#1", "r", "abc"});
  test::expect_contains(g.out.str(), "Invalid amount: expected an integer.");
  test::expect_contains(g.out.str(),
                        "Syntax: jettison <ship> <commodity> [<amount>]");

  // 7. Crewless boobytrapped pod: partial destruct jettison vs full destruct
  // jettison
  const auto ship2_id = TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
                            .owned_by(1, 1)
                            .in_star_orbit(1)
                            .with_destruct(10)
                            .with_crew(0, 0)
                            .build();
  ctx.em.mutate_ship(ship2_id, [](Ship& s) { s.set_max_crew(0); });

  ctx.assert_dispatch_success(
      g, {"jettison", std::format("#{}", ship2_id), "d", "4"});
  test::expect_contains(g.out.str(), "still boobytrapped.");

  ctx.assert_dispatch_success(g,
                              {"jettison", std::format("#{}", ship2_id), "d"});
  test::expect_contains(g.out.str(), "no longer boobytrapped.");

  // 8. Jettison when available amount is 0 (NothingToJettison)
  ctx.assert_dispatch_rejected(g,
                               {"jettison", std::format("#{}", ship2_id), "d"});

  // 9. Explicit unowned/non-existent ship reports diagnostic
  ctx.assert_dispatch_rejected(g, {"jettison", "#999", "r"});
  test::expect_contains(g.out.str(), "You don't own ship #999.");
}

}  // namespace

int main() {
  test_jettison_happy_path();
  test_jettison_domain_errors();

  std::println(std::cout, "All jettison tests passed!");
  return 0;
}
