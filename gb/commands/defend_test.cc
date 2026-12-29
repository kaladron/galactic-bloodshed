// SPDX-License-Identifier: Apache-2.0

/// \file defend_test.cc
/// \brief Unit tests for defend command

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

constexpr player_t defender = 2;
constexpr player_t attacker = 3;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, defender);
  world.add_race("Klingons", 100.0, false, attacker);

  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(defender);
    s.mark_inhabited_by(defender);
    s.set_AP(defender, 50);
  });

  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& sect = smap.get(Coordinates{5, 5});
    sect.set_owner(defender);
    sect.set_popn_exact(1000);
    sect.set_troops(500);
    sect.set_condition(SectorType::SEC_MOUNT);

    auto& sect_enemy = smap.get(Coordinates{0, 0});
    sect_enemy.set_owner(attacker);
    sect_enemy.set_popn_exact(200);
    sect_enemy.set_condition(SectorType::SEC_LAND);
  });

  // Setup planet info and sectors for defender
  ctx.em.mutate_planet(1, 1, [&](Planet& planet) {
    planet.mark_explored_by(defender);
    planet.sync_demographics(*ctx.em.peek_sectormap(1, 1));
    planet.admin_override_colony_demographics(defender, {.guns = 50});
    auto& col = planet.ensure_colony(defender);
    col.drain_stockpile();
    col.deposit(CommodType::DESTRUCT, 100);
  });

  // Create first attacking enemy ship in planet orbit
  TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
      .owned_by(attacker, 1)
      .named("Factory")
      .in_planet_orbit(1, 1)
      .build();

  // Create second attacking enemy ship in planet orbit
  TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
      .owned_by(attacker, 1)
      .named("Cargo")
      .in_planet_orbit(1, 1)
      .build();
}

void test_defend_happy_path() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, defender, governor_t{1});
  ctx.setup_game_obj(g, defender, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Defend with explicit strength (1 star AP deducted)
  ctx.assert_dispatch_success(g, "defend 1 5,5 25", 1);

  ctx.em.clear_cache();
  const auto* saved_planet = ctx.em.peek_planet(1, 1);
  test::expect_ne(saved_planet, nullptr);
  test::expect_lt(
      saved_planet->colony(defender).commodity(CommodType::DESTRUCT), 100);
  std::println(std::cout, "    ✓ Defend with explicit strength succeeded");

  // 2. Defend with default strength (omitted 4th argument, 1 star AP deducted)
  g.out.str("");
  ctx.assert_dispatch_success(g, "defend 2 5,5", 1);
  test::expect_contains(g.out.str(), "Cargo");
  std::println(std::cout, "    ✓ Defend with default strength succeeded");

  // 3. Firing on destroyed (hard-deleted) ship 1 is rejected
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "defend 1 5,5 25");
  test::expect_contains(g.out.str(), "Ship not found.");
  std::println(std::cout,
               "    ✓ Defend rejected against already destroyed ship");

  // 4. Colony destruct > INT32_MAX must not wrap to <= 0 on 32-bit narrowing
  for (const resource_t huge_destruct :
       {static_cast<resource_t>(std::numeric_limits<weapon_power_t>::max()) + 1,
        resource_t{1} << 32}) {
    const auto target_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                               .owned_by(attacker, 1)
                               .in_planet_orbit(1, 1)
                               .with_armor(100)
                               .build();
    ctx.em.mutate_planet(1, 1, [&](Planet& p) {
      auto& col = p.ensure_colony(defender);
      col.drain_stockpile();
      col.deposit(CommodType::DESTRUCT, huge_destruct);
    });
    g.out.str("");
    ctx.assert_dispatch_success(
        g, std::format("defend #{} 5,5 10", target_id.value), 1);
    test::expect_eq(ctx.em.peek_planet(1, 1)->colony(defender).commodity(
                        CommodType::DESTRUCT),
                    huge_destruct - 10);
  }

  ctx.verify_universe_invariants();
}

void test_defend_retaliation_and_escort() {
  TestContext ctx;
  setup_test_world(ctx);

  // Target ship with guns, destruct, and self-retaliation enabled
  const shipnum_t target_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                  .owned_by(attacker, 1)
                                  .named("Attacker")
                                  .in_planet_orbit(1, 1)
                                  .with_guns(guntype_t::HEAVY, 10)
                                  .with_destruct(100)
                                  .with_armor(50)
                                  .build();

  ctx.em.mutate_ship(target_id, [](Ship& s) { s.set_auto_retaliate(true); });

  // Escort ship on planet protecting target_id
  const shipnum_t escort_id = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                                  .owned_by(attacker, 1)
                                  .named("Escort")
                                  .in_planet_orbit(1, 1)
                                  .with_guns(guntype_t::LIGHT, 5)
                                  .with_destruct(50)
                                  .build();

  ctx.em.mutate_ship(escort_id, [&](Ship& s) {
    test::expect_true(s.set_protect_ship(target_id));
  });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, defender, governor_t{1});
  ctx.setup_game_obj(g, defender, 1);
  g.set_scope_planet(PlanetId{1, 1});

  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("defend #{} 5,5 10", target_id.value));
  std::string out = g.out.str();
  test::expect_contains(out, "Attacker");

  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(
      g, std::format("defend #{} 5,5 10", target_id.value));
  test::expect_contains(g.out.str(), R"("type":"combat_event")");
  test::expect_contains(g.out.str(), R"("kind":"defend")");
  test::expect_contains(g.out.str(), R"("planet_shot":)");
  g.set_ui_mode(UiMode::ASCII);

  // Configure escort with a laser that burns out (tech = 2.0, fire_laser = 1)
  // and verify that the burnout is persisted to SQLite even though
  // shoot_ship_to_planet returns std::nullopt when strength drops to 0.
  ctx.em.mutate_ship(escort_id, [](Ship& s) {
    s.set_tech(2.0);
    s.install_laser();
    s.set_fire_laser(1);
    s.install_crystal_mount();
    s.mount_crystal();
    s.add_fuel(100.0);
  });
  bool escort_burned_out = false;
  for (int attempt = 0; attempt < 40 && !escort_burned_out; ++attempt) {
    ctx.em.mutate_star(1, [](Star& s) { s.set_AP(defender, 10); });
    ctx.em.mutate_planet(1, 1, [](Planet& p) {
      auto& col = p.ensure_colony(defender);
      col.drain_stockpile();
      col.deposit(CommodType::DESTRUCT, 100);
      p.admin_override_colony_demographics(defender, {.guns = 50});
    });
    ctx.em.mutate_ship(target_id, [](Ship& s) { s.repair_damage(100); });
    ctx.assert_dispatch_success(
        g, std::format("defend #{} 5,5 50", target_id.value));
    ctx.em.clear_cache();
    const auto* escort_reloaded = ctx.em.peek_ship(escort_id);
    if (escort_reloaded && !escort_reloaded->mounted()) {
      escort_burned_out = true;
      test::expect_eq(escort_reloaded->fire_laser(), 0u);
    }
  }
  test::expect_true(escort_burned_out);

  std::println(std::cout,
               "    ✓ Defend with target and escort retaliation verified");

  ctx.verify_universe_invariants();
}

void test_defend_target_scope_validations() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, defender, governor_t{1});
  ctx.setup_game_obj(g, defender, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Ship in star orbit (not planet orbit)
  const shipnum_t star_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                                  .owned_by(attacker, 1)
                                  .in_star_orbit(1)
                                  .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("defend #{} 5,5 10", star_ship.value));
  test::expect_contains(g.out.str(), "The ship is not in planet orbit.");

  // 2. Ship in orbit around different planet (Planet 2 instead of Planet 1, or
  // Star 2 Planet 1)
  const shipnum_t other_planet_ship =
      TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
          .owned_by(attacker, 1)
          .in_planet_orbit(1, 2)
          .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("defend #{} 5,5 10", other_planet_ship.value));
  test::expect_contains(g.out.str(),
                        "Target is not in orbit around this planet.");

  ctx.em.mutate_ship(other_planet_ship,
                     [](Ship& s) { s.enter_planet_orbit(PlanetId{2, 1}); });
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("defend #{} 5,5 10", other_planet_ship.value));
  test::expect_contains(g.out.str(),
                        "Target is not in orbit around this planet.");

  // 3. Ship is landed on planet
  const shipnum_t landed_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                                    .owned_by(attacker, 1)
                                    .landed_on(1, 1, Coordinates{0, 0})
                                    .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, std::format("defend #{} 5,5 10", landed_ship.value));
  test::expect_contains(g.out.str(), "Planet guns can't fire on landed ships.");

  // 4. Ship does not exist
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "defend #9999 5,5 10");
  test::expect_contains(g.out.str(), "Ship not found.");

  // 5. Armed target ship with protect.retaliate false vs true
  const shipnum_t armed_target = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                                     .owned_by(attacker, 1)
                                     .in_planet_orbit(1, 1)
                                     .with_size(1000)
                                     .with_guns(guntype_t::LIGHT, 5)
                                     .with_destruct(50)
                                     .with_crew(20, 10)
                                     .with_fuel(500.0)
                                     .build();
  ctx.em.mutate_ship(armed_target,
                     [](Ship& s) { s.set_auto_retaliate(false); });
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(defender, 10); });
  ctx.assert_dispatch_success(
      g, std::format("defend #{} 5,5 10", armed_target.value), 1);
  test::expect_eq(ctx.em.peek_ship(armed_target)->destruct(), 50);

  ctx.em.mutate_ship(armed_target, [](Ship& s) { s.set_auto_retaliate(true); });
  ctx.assert_dispatch_success(
      g, std::format("defend #{} 5,5 10", armed_target.value), 1);
  test::expect_lt(ctx.em.peek_ship(armed_target)->destruct(), 50);

  std::println(std::cout, "    ✓ Target ship validation rejections verified");
}

void test_defend_planetary_validations() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, defender, governor_t{1});
  ctx.setup_game_obj(g, defender, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Player owns no sectors
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(defender, {.numsectsowned = 0});
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "defend 1 5,5 10");
  test::expect_contains(g.out.str(), "You do not occupy any sectors here.");
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  // 2. Planet enslaved to another player
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.enslave_to(attacker); });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "defend 1 5,5 10");
  test::expect_contains(g.out.str(), "This planet is enslaved.");
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.free_slaves(); });

  // 3. Illegal sector coordinates (out of bounds)
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "defend 1 99,99 10");
  test::expect_contains(g.out.str(), "Illegal sector.");

  // 4. Sector not owned by player (enemy sector 0,0)
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "defend 1 0,0 10");
  test::expect_contains(g.out.str(), "Nice try.");

  // 5. Zero guns available
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_colony_demographics(defender, {.guns = 0});
  });
  g.out.str("");
  ctx.assert_dispatch_rejected(g, "defend 1 5,5 10");
  test::expect_contains(g.out.str(), "No attack - 0 guns");

  std::println(std::cout,
               "    ✓ Planetary defense condition rejections verified");
}

void test_defend_insufficient_ap() {
  TestContext ctx;
  setup_test_world(ctx);

  // Set AP to 0
  ctx.em.mutate_star(1, [](Star& s) { s.set_AP(defender, 0); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, defender, governor_t{1});
  ctx.setup_game_obj(g, defender, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_rejected(g, "defend 1 5,5 25");
  test::expect_contains(g.out.str(), "action points");

  ctx.verify_universe_invariants();
}

void test_defend_role_and_scope_rejections() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, defender, governor_t{1});

  // 1. Scope rejection (LEVEL_UNIV)
  ctx.setup_game_obj(g, defender, 1);
  g.set_scope_univ();
  ctx.assert_dispatch_rejected(g, "defend 1 5,5 25");
  test::expect_contains(g.out.str(), "Invalid scope for this command.");

  // 2. Star control rejection (Star governed by Gov 1, tested by Gov 2)
  ctx.em.mutate_race(defender, [](Race& r) { r.appoint_governor(2); });
  ctx.em.mutate_star(1, [](Star& s) {
    s.set_governor(defender, 1);  // Star governed by Gov 1
  });
  ctx.setup_game_obj(g, defender, 2);  // Defender, Gov 2
  g.set_scope_planet(PlanetId{1, 1});
  ctx.assert_dispatch_rejected(g, "defend 1 5,5 25");
  test::expect_contains(g.out.str(), "not authorized");

  ctx.verify_universe_invariants();
}

void test_defend_domain_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, defender, governor_t{1});
  ctx.setup_game_obj(g, defender, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Min args (< 3 args) and max args (> 4 args)
  ctx.assert_dispatch_rejected(g, "defend 1");
  test::expect_contains(g.out.str(),
                        "Syntax: defend <ship> <sector> [<strength>]");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, "defend 1 5,5 10 extra");
  test::expect_contains(g.out.str(),
                        "Syntax: defend <ship> <sector> [<strength>]");

  // 2. Bad ship number
  ctx.assert_dispatch_rejected(g, "defend abc 5,5");
  test::expect_contains(g.out.str(), "Bad ship number");

  // 3. Bad sector format and invalid strength arguments
  ctx.assert_dispatch_rejected(g, "defend 1 bad_coords");
  test::expect_contains(g.out.str(), "Bad format");

  for (const std::string_view bad_strength : {"abc", "0", "-5"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g,
                                 std::format("defend 1 5,5 {}", bad_strength));
    test::expect_contains(g.out.str(),
                          "Invalid strength: expected a positive integer.");
    test::expect_contains(g.out.str(),
                          "Syntax: defend <ship> <sector> [<strength>]");
  }

  // 4. Command matrix validation (roles, guests, governor, scopes)
  TestCommandMatrix(ctx, "defend")
      .with_valid_command("defend 1 5,5 10")
      .with_invalid_command("defend 9999 5,5 10")
      .with_expected_star_ap(1)
      .run_matrix(g);

  ctx.verify_universe_invariants();
}

}  // namespace

int main() {
  test_defend_happy_path();
  test_defend_retaliation_and_escort();
  test_defend_target_scope_validations();
  test_defend_planetary_validations();
  test_defend_insufficient_ap();
  test_defend_role_and_scope_rejections();
  test_defend_domain_errors();

  std::println(std::cout, "\n✅ All defend tests passed!");
  return 0;
}
