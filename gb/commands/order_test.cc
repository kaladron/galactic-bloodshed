// SPDX-License-Identifier: Apache-2.0

/// \file order_test.cc
/// \brief Unit tests for order command and ship standing orders

import commands;
import dallib;
import gb.entities;
import gb.mechanics;
import gb.presentation.navigation;
import gb.services;
import test;
import std;

namespace {

constexpr player_t fleet_player = 2;
constexpr player_t rival_player = 3;

void setup_test_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Commanders", 100.0, false, fleet_player);
  world.add_race("Rivals", 100.0, false, rival_player);
  ctx.with_populated_planet(1, 1, fleet_player, 1000, Coordinates{0, 0});
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(fleet_player);
    s.mark_inhabited_by(fleet_player);
    s.set_AP(fleet_player, 50);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.mark_explored_by(fleet_player);
    auto& col = p.ensure_colony(fleet_player);
    col.drain_stockpile();
    col.deposit(CommodType::RESOURCE, 5000);
  });
  ctx.em.mutate_star(2, [](Star& s) { s.mark_explored_by(fleet_player); });
  ctx.em.mutate_planet(2, 1,
                       [](Planet& p) { p.mark_explored_by(fleet_player); });

  // Ship 1: Fleet player Battleship (can bombard, has hyperdrive, lasers,
  // primary & secondary guns)
  auto s1 = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                .owned_by(fleet_player)
                .named("TestShip")
                .in_planet_orbit(1, 1)
                .with_guns(guntype_t::HEAVY, 4)
                .with_crew(100, 0)
                .with_speed(5)
                .with_max_speed(9)
                .with_fuel(200.0)
                .with_max_fuel(500.0)
                .with_mount(1)
                .with_crystals(1)
                .build_handle();
  s1->install_hyperdrive();
  s1->install_laser();
  s1->mount_crystal();
  s1->set_secondary_battery(2, guntype_t::LIGHT);
}

void test_order_happy_path() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, fleet_player, 1);
  g.set_scope_planet(1, 1);

  std::println(std::cout, "Set ship defense order");
  {
    ctx.assert_dispatch_success(g, {"order", "#1", "defense", "on"});
    ctx.em.clear_cache();
    const auto* saved_ship = ctx.em.peek_ship(1);
    test::expect_ne(saved_ship, nullptr);
    test::expect_true(saved_ship->protect().planet);
    test::expect_contains(g.out.str(), "/defense");
  }

  std::println(std::cout, "\nTest 2: Turn defense order off");
  {
    g.out.str("");
    ctx.assert_dispatch_success(g, {"order", "#1", "defense", "off"});
    ctx.em.clear_cache();
    const auto* saved_ship = ctx.em.peek_ship(1);
    test::expect_ne(saved_ship, nullptr);
    test::expect_false(saved_ship->protect().planet);
  }

  std::println(std::cout, "\nTest 3: Set navigation order");
  {
    g.out.str("");
    ctx.assert_dispatch_success(g, {"order", "#1", "navigate", "270", "4"});
    ctx.em.clear_cache();
    const auto* saved_ship = ctx.em.peek_ship(1);
    test::expect_true(saved_ship->navigate().on);
    test::expect_eq(saved_ship->navigate().bearing, bearing_t{270});
    test::expect_eq(saved_ship->navigate().turns, 4U);
    test::expect_contains(g.out.str(), "/nav 270 (4)");
  }

  std::println(std::cout, "\nTest 4: Turn navigation order off");
  {
    ctx.assert_dispatch_success(g, {"order", "#1", "navigate", "off"});
    ctx.em.clear_cache();
    const auto* saved_ship = ctx.em.peek_ship(1);
    test::expect_false(saved_ship->navigate().on);
  }

  std::println(std::cout, "\nTest 5: Set evasion order");
  {
    ctx.assert_dispatch_success(g, {"order", "#1", "evade", "on"});
    ctx.em.clear_cache();
    test::expect_true(ctx.em.peek_ship(1)->protect().evade);

    ctx.assert_dispatch_success(g, {"order", "#1", "evade", "off"});
    ctx.em.clear_cache();
    test::expect_false(ctx.em.peek_ship(1)->protect().evade);
  }

  std::println(std::cout, "\nTest 6: Set retaliation and bombard orders");
  {
    ctx.assert_dispatch_success(g, {"order", "#1", "retaliate", "on"});
    ctx.assert_dispatch_success(g, {"order", "#1", "bombard", "on"});
    ctx.em.clear_cache();
    test::expect_true(ctx.em.peek_ship(1)->protect().retaliate);
    test::expect_eq(ctx.em.peek_ship(1)->bombard(), 1);

    ctx.assert_dispatch_success(g, {"order", "#1", "retaliate", "off"});
    ctx.assert_dispatch_success(g, {"order", "#1", "bombard", "off"});
    ctx.em.clear_cache();
    test::expect_false(ctx.em.peek_ship(1)->protect().retaliate);
    test::expect_eq(ctx.em.peek_ship(1)->bombard(), 0);
  }

  std::println(std::cout, "\nTest 7: Display all orders to g.out");
  {
    g.out.str("");
    const auto before_changes = ctx.db.total_changes();
    ctx.assert_dispatch_success(g, {"order"});
    test::expect_eq(ctx.db.total_changes(), before_changes);
    test::expect_contains(g.out.str(), "TestShip");

    g.out.str("");
    ctx.assert_dispatch_success(g, {"order", "#1"});
    test::expect_eq(ctx.db.total_changes(), before_changes);
    test::expect_contains(g.out.str(), "TestShip");
  }
}

void test_order_combat_and_movement_options() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, fleet_player, 1);
  g.set_scope_planet(1, 1);

  // Speed, primary, secondary, salvo, laser, focus, merchant
  ctx.assert_dispatch_success(g, {"order", "#1", "speed", "7"});
  ctx.assert_dispatch_success(g, {"order", "#1", "primary", "3"});
  ctx.assert_dispatch_success(g, {"order", "#1", "salvo", "2"});
  ctx.assert_dispatch_success(g, {"order", "#1", "laser", "on", "5"});
  ctx.assert_dispatch_success(g, {"order", "#1", "focus", "on"});
  ctx.assert_dispatch_success(g, {"order", "#1", "merchant", "2"});

  ctx.em.clear_cache();
  const auto* s1 = ctx.em.peek_ship(1);
  test::expect_eq(s1->speed(), 7);
  test::expect_eq(s1->guns(), PRIMARY);
  test::expect_eq(s1->retaliate(), 2U);
  test::expect_eq(s1->fire_laser(), 5U);
  test::expect_eq(s1->focus(), 1);
  test::expect_eq(s1->merchant(), std::optional<int>{2});

  // Secondary battery without explicit gun count
  ctx.assert_dispatch_success(g, {"order", "#1", "secondary"});
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->guns(), SECONDARY);

  // Destination and hyperdrive jump
  ctx.assert_dispatch_success(g, {"order", "#1", "destination", "/Vega"});
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "jump", "on"});
  test::expect_contains(g.out.str(), "/jump ready");
  test::expect_contains(g.out.str(), "jump will cost");

  ctx.assert_dispatch_success(g, {"order", "#1", "jump", "off"});
  ctx.assert_dispatch_success(g, {"order", "#1", "laser", "off"});
  ctx.assert_dispatch_success(g, {"order", "#1", "focus", "off"});
  ctx.assert_dispatch_success(g, {"order", "#1", "merchant", "off"});

  // Protect another ship vs self-protect rejection
  const auto s2_id = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                         .owned_by(fleet_player)
                         .named("EscortTarget")
                         .in_planet_orbit(1, 1)
                         .with_crew(20, 0)
                         .with_speed(5)
                         .build();
  ctx.assert_dispatch_success(
      g, {"order", "#1", "protect", std::format("#{}", s2_id)});
  ctx.em.clear_cache();
  test::expect_true(ctx.em.peek_ship(1)->protect().on);
  test::expect_eq(ctx.em.peek_ship(1)->protect().ship, s2_id);

  // Follow ship destination, then redirect to a star or planet and verify
  // destshipno is cleared
  ctx.assert_dispatch_success(
      g, {"order", "#1", "destination", std::format("#{}", s2_id)});
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->whatdest(), ScopeLevel::LEVEL_SHIP);
  test::expect_eq(ctx.em.peek_ship(1)->destshipno(), s2_id);

  ctx.assert_dispatch_success(g, {"order", "#1", "destination", "/Sol/Earth"});
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->whatdest(), ScopeLevel::LEVEL_PLAN);
  test::expect_eq(ctx.em.peek_ship(1)->deststar(), starnum_t{1});
  test::expect_eq(ctx.em.peek_ship(1)->destpnum(), planetnum_t{1});
  test::expect_eq(ctx.em.peek_ship(1)->destshipno(), std::nullopt);

  // Enable jump toward /Vega, then switch destination to follow #2 and
  // verify jump is deactivated
  ctx.assert_dispatch_success(g, {"order", "#1", "destination", "/Vega"});
  ctx.assert_dispatch_success(g, {"order", "#1", "jump", "on"});
  test::expect_true(ctx.em.peek_ship(1)->hyper_drive().on);
  ctx.assert_dispatch_success(
      g, {"order", "#1", "destination", std::format("#{}", s2_id)});
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->whatdest(), ScopeLevel::LEVEL_SHIP);
  test::expect_eq(ctx.em.peek_ship(1)->destshipno(), s2_id);
  test::expect_false(ctx.em.peek_ship(1)->hyper_drive().on);

  ctx.assert_dispatch_success(g, {"order", "#1", "destination", "/Vega"});
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->whatdest(), ScopeLevel::LEVEL_STAR);
  test::expect_eq(ctx.em.peek_ship(1)->deststar(), starnum_t{2});
  test::expect_eq(ctx.em.peek_ship(1)->destpnum(), planetnum_t{0});
  test::expect_eq(ctx.em.peek_ship(1)->destshipno(), std::nullopt);

  // Enable jump toward /Vega, then clear destination ("-") and verify jump is
  // deactivated and display_orders does not look up star 0
  ctx.assert_dispatch_success(g, {"order", "#1", "jump", "on"});
  test::expect_true(ctx.em.peek_ship(1)->hyper_drive().on);
  ctx.assert_dispatch_success(g, {"order", "#1", "destination", "-"});
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->whatdest(), ScopeLevel::LEVEL_UNIV);
  test::expect_false(ctx.em.peek_ship(1)->hyper_drive().on);

  // Self-protect, nonexistent/dead, and invalid target ship rejection
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "protect", "#1"});
  test::expect_contains(g.out.str(), "You can't do that");
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "protect", "#9999"});
  test::expect_contains(g.out.str(), "No such ship.");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "protect", "bad"});
  test::expect_contains(g.out.str(), "Invalid target ship.");
  test::expect_eq(ctx.em.peek_ship(1)->protect().ship, s2_id);

  // Clear protect
  ctx.assert_dispatch_success(g, {"order", "#1", "protect"});
  ctx.em.clear_cache();
  test::expect_false(ctx.em.peek_ship(1)->protect().on);
  test::expect_eq(ctx.em.peek_ship(1)->protect().ship, std::nullopt);

  std::println(std::cout, "    ✓ Combat and movement options verified");
}

void test_order_specialty_ships() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, fleet_player, 1);
  g.set_scope_planet(1, 1);

  // 1. Missile orders (impact and scatter)
  const auto missile_id = TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
                              .owned_by(fleet_player)
                              .named("Tomahawk")
                              .in_planet_orbit(1, 1)
                              .targeting_planet(1, 1)
                              .build();

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", missile_id.value), "impact", "12,34"});
  ctx.em.clear_cache();
  const auto* missile = ctx.em.peek_ship(missile_id)->as<MissileShip>();
  test::expect_ne(missile, nullptr);
  test::expect_eq(missile->impact_coords(), (Coordinates{12, 34}));
  test::expect_false(missile->is_scatter());

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", missile_id.value), "scatter"});
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g,
      {"order", std::format("#{}", missile_id.value), "impact", "badcoords"});
  test::expect_contains(g.out.str(), "Usage: order <ship> impact <x>,<y>");
  test::expect_contains(g.out.str(), "Syntax: order ");
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"order", std::format("#{}", missile_id.value), "impact"});
  test::expect_contains(g.out.str(), "Usage: order <ship> impact <x>,<y>");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", missile_id.value), "evade", "on"});
  ctx.em.clear_cache();
  missile = ctx.em.peek_ship(missile_id)->as<MissileShip>();
  test::expect_ne(missile, nullptr);
  test::expect_true(missile->is_scatter());

  // 2. Mine orders (trigger radius, explosive, radiative, switch)
  const auto mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                           .owned_by(fleet_player)
                           .named("ProximityMine")
                           .in_planet_orbit(1, 1)
                           .with_on(false)
                           .build();

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mine_id.value), "trigger", "15"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mine_id.value), "radiative"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mine_id.value), "switch"});
  ctx.em.clear_cache();
  const auto* mine = ctx.em.peek_ship(mine_id)->as<MineShip>();
  test::expect_ne(mine, nullptr);
  test::expect_eq(mine->trigger_radius(), 15U);
  test::expect_true(mine->is_radiative());
  test::expect_eq(mine->on(), 1);

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mine_id.value), "explosive"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mine_id.value), "switch"});
  ctx.em.clear_cache();
  mine = ctx.em.peek_ship(mine_id)->as<MineShip>();
  test::expect_false(mine->is_radiative());
  test::expect_eq(mine->on(), 0);

  // 3. Transporter orders (target ship, self-target rejection, switch)
  const auto trans_id = TestShipBuilder(ctx.em, ShipType::OTYPE_TRANSDEV)
                            .owned_by(fleet_player)
                            .named("Transporter")
                            .landed_on(1, 1, {1, 1})
                            .build();

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", trans_id.value), "transport", "1"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", trans_id.value), "transport", "#1"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", trans_id.value), "switch"});
  ctx.em.clear_cache();
  const auto* trans = ctx.em.peek_ship(trans_id)->as<TransporterShip>();
  test::expect_eq(trans->target_ship(), shipnum_t{1});

  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"order", std::format("#{}", trans_id.value), "transport", "bad"});
  test::expect_contains(g.out.str(), "Invalid target ship.");
  ctx.em.clear_cache();
  test::expect_eq(
      ctx.em.peek_ship(trans_id)->as<TransporterShip>()->target_ship(),
      shipnum_t{1});

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", std::format("#{}", trans_id.value),
                                  "transport",
                                  std::format("#{}", trans_id.value)});
  test::expect_contains(g.out.str(), "cannot transport to itself");
  ctx.em.clear_cache();
  test::expect_eq(
      ctx.em.peek_ship(trans_id)->as<TransporterShip>()->target_ship(),
      std::nullopt);

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", trans_id.value), "transport", "#9999"});
  test::expect_contains(g.out.str(), "No such ship.");
  test::expect_eq(
      ctx.em.peek_ship(trans_id)->as<TransporterShip>()->target_ship(),
      std::nullopt);

  // Dead ship target inside DeferredWriteScope rejected for protect, transport,
  // and Deity destination/aim
  const auto dead_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                           .owned_by(fleet_player)
                           .in_planet_orbit(1, 1)
                           .build();
  const auto deity_cmd_ship = TestShipBuilder(ctx.em, ShipType::STYPE_BATTLE)
                                  .owned_by(1, 1)
                                  .in_planet_orbit(1, 1)
                                  .with_crew(100, 0)
                                  .with_speed(5)
                                  .build();
  {
    auto scope = ctx.em.create_deferred_write_scope();
    ctx.em.mutate_ship(dead_id, [](Ship& s) { s.mark_destroyed(); });
    g.out.str("");
    ctx.assert_dispatch_success(
        g, {"order", "#1", "protect", std::format("#{}", dead_id.value)});
    test::expect_contains(g.out.str(), "No such ship.");
    GameObj god_g(ctx.em, registry);
    ctx.setup_game_obj(god_g, 1, 1);
    god_g.set_scope_planet(1, 1);
    ctx.assert_dispatch_success(
        god_g, {"order", std::format("#{}", deity_cmd_ship.value),
                "destination", std::format("#{}", dead_id.value)});
    test::expect_contains(god_g.out.str(), "You don't own ship");
    scope.rollback();
  }

  // 4. Space Mirror aim & intensity, plus Telescope survey
  const auto mirror_id = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                             .owned_by(fleet_player)
                             .named("Helios")
                             .in_planet_orbit(1, 1)
                             .with_crew(10, 0)
                             .with_fuel(50.0)
                             .build();

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mirror_id.value), "aim", "/Sol/Earth"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mirror_id.value), "intensity", "85"});
  ctx.em.clear_cache();
  const auto* mirror = ctx.em.peek_ship(mirror_id)->as<SpaceMirrorShip>();
  test::expect_eq(mirror->intensity(), 85);
  test::expect_eq(mirror->aimed_level(), ScopeLevel::LEVEL_PLAN);
  test::expect_eq(mirror->aimed_star(), starnum_t{1});
  test::expect_eq(mirror->aimed_planet(), planetnum_t{1});
  test::expect_eq(mirror->aimed_ship(), std::nullopt);

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mirror_id.value), "aim", "#1"});
  ctx.em.clear_cache();
  const auto* mirror_ship_aim =
      ctx.em.peek_ship(mirror_id)->as<SpaceMirrorShip>();
  test::expect_eq(mirror_ship_aim->aimed_level(), ScopeLevel::LEVEL_SHIP);
  test::expect_eq(mirror_ship_aim->aimed_ship(), shipnum_t{1});
  test::expect_eq(mirror_ship_aim->aimed_star(), std::nullopt);
  test::expect_eq(mirror_ship_aim->aimed_planet(), std::nullopt);

  const auto tele_id = TestShipBuilder(ctx.em, ShipType::OTYPE_STELE)
                           .owned_by(fleet_player)
                           .named("Hubble")
                           .in_planet_orbit(1, 1)
                           .with_crew(2, 0)
                           .with_fuel(50.0)
                           .with_tech(200.0)
                           .build();
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", tele_id.value), "aim", "/Sol/Earth"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", tele_id.value), "aim", "/Sol"});
  // Aim telescope at ship and universe while in UNIV scope (snum == 0)
  g.set_scope_univ();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", tele_id.value), "aim", "#1"});
  test::expect_contains(g.out.str(), "You can't see anything of use there.");
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", tele_id.value), "aim", "/"});
  test::expect_contains(g.out.str(), "There is nothing out here to aim at.");
  g.set_scope_planet(1, 1);

  // 5. Terraformer move sequence (valid, cycling, truncation, invalid)
  const auto terra_id = TestShipBuilder(ctx.em, ShipType::OTYPE_TERRA)
                            .owned_by(fleet_player)
                            .named("TerraDev")
                            .in_planet_orbit(1, 1)
                            .with_crew(10, 0)
                            .build();

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", terra_id.value), "move", "1234c"});
  ctx.em.clear_cache();
  const auto* terra = ctx.em.peek_ship(terra_id)->as<TerraformerShip>();
  test::expect_eq(terra->shipclass(), "1234c");
  test::expect_eq(terra->index(), 0U);

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", terra_id.value), "move", "s"});
  ctx.em.clear_cache();
  test::expect_eq(
      ctx.em.peek_ship(terra_id)->as<TerraformerShip>()->shipclass(), "s");

  // Move truncation after 'c' and invalid move characters
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", terra_id.value), "move", "12c34"});
  test::expect_contains(g.out.str(), "should be the last character");

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", terra_id.value), "move", "c"});
  test::expect_contains(g.out.str(), "Cycling move orders can not be empty");

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", terra_id.value), "move", "12x"});
  test::expect_contains(g.out.str(), "is not a valid move direction");

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", terra_id.value), "move", "120"});
  test::expect_contains(g.out.str(), "is not a valid move direction");

  std::println(std::cout, "    ✓ Specialty ship orders verified");
}

void test_order_factory_activation_and_errors() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, fleet_player, 1);
  g.set_scope_planet(1, 1);

  // 1. Landed Factory on Earth (starts damaged at 75% like newly built
  // factories; can be turned off while offline and activated while damaged,
  // provided a blueprint has been designated via make)
  auto f1 = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                .owned_by(fleet_player)
                .named("PlanetFact")
                .landed_on(1, 1, {0, 0})
                .with_crew(5, 0)
                .with_damage(75)
                .with_on(false)
                .build_handle();
  const auto f1_id = f1->number();
  const std::string f1_arg = std::format("#{}", f1_id);
  f1.save();

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f1_arg, "on"});
  test::expect_contains(g.out.str(),
                        "No ship type specified. Use 'make' first.");
  test::expect_eq(ctx.em.peek_ship(f1_id)->on(), 0);

  ctx.em.mutate_ship(f1_id, [](Ship& s) {
    auto* fac = s.as<FactoryShip>();
    fac->set_blueprint_build_type(ShipType::STYPE_SHUTTLE);
    fac->set_blueprint_build_cost(50);
  });

  ctx.assert_dispatch_success(g, {"order", f1_arg, "off"});

  const auto initial_res = ctx.em.peek_planet(1, 1)
                               ->colony(fleet_player)
                               .commodity(CommodType::RESOURCE);
  const resource_t expected_plan_cost = PLAN_FACT_ON_COST * 50;
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    auto& col = p.ensure_colony(fleet_player);
    col.drain_stockpile();
    col.deposit(CommodType::RESOURCE, expected_plan_cost - 1);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f1_arg, "on"});
  test::expect_contains(g.out.str(),
                        std::format("You don't have {} resources on the planet",
                                    expected_plan_cost));
  test::expect_eq(ctx.em.peek_ship(f1_id)->on(), 0);

  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    auto& col = p.ensure_colony(fleet_player);
    col.drain_stockpile();
    col.deposit(CommodType::RESOURCE, initial_res);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f1_arg, "on"});
  test::expect_contains(
      g.out.str(), std::format("Factory activated at a cost of {} resources",
                               expected_plan_cost));
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(f1_id)->on(), 1);
  test::expect_eq(ctx.em.peek_planet(1, 1)
                      ->colony(fleet_player)
                      .commodity(CommodType::RESOURCE),
                  initial_res - expected_plan_cost);

  // Activating a landed factory on an uncolonized planet fails without
  // inserting an empty Colony record into SQLite.
  auto uncol_fact = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                        .owned_by(fleet_player)
                        .named("MarsFact")
                        .landed_on(1, 2, {0, 0})
                        .with_crew(5, 0)
                        .with_on(false)
                        .build_handle();
  auto* uncol_fac = uncol_fact->as<FactoryShip>();
  uncol_fac->set_blueprint_build_type(ShipType::STYPE_SHUTTLE);
  uncol_fac->set_blueprint_build_cost(50);
  const auto uncol_arg = std::format("#{}", uncol_fact->number());
  uncol_fact.save();
  g.set_scope_planet(1, 2);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", uncol_arg, "on"});
  test::expect_contains(g.out.str(),
                        std::format("You don't have {} resources on the planet",
                                    expected_plan_cost));
  test::expect_false(ctx.em.peek_planet(1, 2)->has_colony(fleet_player));
  g.set_scope_planet(1, 1);

  // Cannot turn off an online factory
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f1_arg, "off"});
  test::expect_contains(g.out.str(),
                        "You can't deactivate a factory once it's online");

  // 2. Factory inside a Habitat activated via order on
  auto hab = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                 .owned_by(fleet_player)
                 .named("AlphaHab")
                 .in_planet_orbit(1, 1)
                 .with_crew(50, 0)
                 .with_resource(500)
                 .with_max_hangar(200)
                 .with_hangar(20)
                 .build();

  auto f2 = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                .owned_by(fleet_player)
                .named("HabFact")
                .docked_to(hab, 1)
                .with_build_type(ShipType::STYPE_SHUTTLE)
                .with_crew(5, 0)
                .with_size(20)
                .with_on(false)
                .build_handle();
  f2->as<FactoryShip>()->set_blueprint_build_cost(20);
  const auto f2_id = f2->number();

  g.set_scope_ship(hab);
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", std::format("#{}", f2_id), "on"});
  test::expect_contains(g.out.str(), "Factory activated");
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(f2_id)->on(), 1);
  test::expect_eq(ctx.em.peek_ship(hab)->resource(),
                  500 - HAB_FACT_ON_COST * 20);

  // 3. Irradiated ship cannot be given orders
  const auto rad_id = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                          .owned_by(fleet_player)
                          .named("RadShip")
                          .in_planet_orbit(1, 1)
                          .with_active(false)
                          .with_radiation(75)
                          .build();
  g.set_scope_planet(1, 1);
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", rad_id), "evade", "on"});
  test::expect_contains(g.out.str(), "is irradiated");
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order"});
  test::expect_contains(g.out.str(), "RadShip");

  // 4. Crewless ship (non-robotic) cannot be given orders
  const auto ghost_id = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                            .owned_by(fleet_player)
                            .named("GhostShip")
                            .in_planet_orbit(1, 1)
                            .with_crew(0, 0)
                            .build();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", ghost_id), "evade", "on"});
  test::expect_contains(g.out.str(), "has no crew");

  // 5. Capability & validation rejection paths on a Factory
  ctx.assert_dispatch_success(g, {"order", f1_arg, "defense", "on"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "scatter"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "impact", "1,1"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "jump", "on"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "protect", "#1"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "switch"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "destination", "/Sol"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "bombard", "on"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "retaliate", "on"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "focus", "on"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "laser", "on", "5"});
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "merchant"});
  test::expect_contains(g.out.str(), "Bad route number");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "merchant", "0"});
  test::expect_contains(g.out.str(), "Bad route number");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "merchant", "99"});
  ctx.assert_dispatch_rejected(g, {"order", "#1", "merchant", "-1"});
  ctx.assert_dispatch_rejected(g, {"order", "#1", "merchant", "bad"});

  // Orbital-only hulls (!can_land()) reject merchant orders
  const auto carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                              .owned_by(fleet_player)
                              .in_planet_orbit(1, 1)
                              .with_crew(10, 0)
                              .build();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", carrier_id), "merchant", "1"});
  test::expect_contains(g.out.str(), "This ship is not equipped to land.");
  test::expect_eq(ctx.em.peek_ship(carrier_id)->merchant(), std::nullopt);
  ctx.assert_dispatch_success(g, {"order", f1_arg, "speed", "5"});
  ctx.assert_dispatch_rejected(g, {"order", "#1", "speed", "abc"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "salvo", "1"});
  ctx.assert_dispatch_rejected(g, {"order", "#1", "salvo", "abc"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "primary"});
  ctx.assert_dispatch_rejected(g, {"order", "#1", "primary", "abc"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "move", "12"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "trigger", "5"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "transport", "1"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "aim", "/Sol"});
  ctx.assert_dispatch_success(g, {"order", f1_arg, "evade", "on"});
  for (const char* bad_ship : {"bad", "2bad", "0"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"order", "#1", "protect", bad_ship});
    test::expect_contains(g.out.str(), "Invalid target ship.");
    test::expect_contains(g.out.str(), "Syntax: order ");
  }

  // Telescope aimed at ship (#1) and out-of-range star (/Vega)
  const auto tele_id = TestShipBuilder(ctx.em, ShipType::OTYPE_STELE)
                           .owned_by(fleet_player)
                           .in_planet_orbit(1, 1)
                           .with_crew(2, 0)
                           .with_fuel(50.0)
                           .with_tech(200.0)
                           .build();
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", tele_id), "aim", "#1"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", tele_id), "aim", "/Vega"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", tele_id), "aim", "/Vega/Vega Prime"});

  std::println(std::cout,
               "    ✓ Factory activation and error conditions verified");
}

void test_navigation_and_combat_order_mcdc_and_json() {
  static_assert(std::is_aggregate_v<ShipOrdersHeader>);
  static_assert(std::is_aggregate_v<ShipOrderStatus>);
  static_assert(std::is_aggregate_v<OrderError>);
  static_assert(std::is_aggregate_v<OrderUpdate>);

  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, fleet_player, 1);
  g.set_scope_planet(1, 1);

  // 1. Navigate with turns == 0, 'off', or omitted args disables navigation;
  // invalid bearing/turns reject cleanly without clearing an active course;
  // bearings >= 360 and negative bearings wrap modulo 360
  ctx.assert_dispatch_success(g, {"order", "#1", "navigate", "450", "3"});
  ctx.em.clear_cache();
  test::expect_true(ctx.em.peek_ship(1)->navigate().on);
  test::expect_eq(ctx.em.peek_ship(1)->navigate().bearing, bearing_t{90});
  test::expect_eq(ctx.em.peek_ship(1)->navigate().turns, 3U);

  ctx.assert_dispatch_success(g, {"order", "#1", "navigate", "-90", "2"});
  ctx.em.clear_cache();
  test::expect_true(ctx.em.peek_ship(1)->navigate().on);
  test::expect_eq(ctx.em.peek_ship(1)->navigate().bearing, bearing_t{270});
  test::expect_eq(ctx.em.peek_ship(1)->navigate().turns, 2U);

  for (const command_t& bad_nav : {
           command_t{"order", "#1", "navigate", "bad", "3"},
           command_t{"order", "#1", "navigate", "90", "bad"},
           command_t{"order", "#1", "navigate", "90"},
           command_t{"order", "#1", "navigate", "90", "-1"},
       }) {
    ctx.assert_dispatch_rejected(g, bad_nav);
    ctx.em.clear_cache();
    test::expect_true(ctx.em.peek_ship(1)->navigate().on);
    test::expect_eq(ctx.em.peek_ship(1)->navigate().turns, 2U);
  }

  ctx.assert_dispatch_success(g, {"order", "#1", "navigate", "90", "0"});
  ctx.em.clear_cache();
  test::expect_false(ctx.em.peek_ship(1)->navigate().on);
  test::expect_eq(ctx.em.peek_ship(1)->navigate().turns, 0U);

  ctx.assert_dispatch_success(g, {"order", "#1", "navigate", "90", "2"});
  test::expect_true(ctx.em.peek_ship(1)->navigate().on);
  ctx.assert_dispatch_success(g, {"order", "#1", "navigate"});
  ctx.em.clear_cache();
  test::expect_false(ctx.em.peek_ship(1)->navigate().on);

  // 1b. order_navigate rejects speed-0 structures, autonomous OTYPE_VN, and
  // docked ships, while permitting spaceborne OTYPE_TERRA navigation
  const auto port_id = TestShipBuilder(ctx.em, ShipType::OTYPE_PORT)
                           .owned_by(fleet_player, 1)
                           .in_planet_orbit(1, 1)
                           .with_crew(5, 0)
                           .build();
  const auto vn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_VN)
                         .owned_by(fleet_player, 1)
                         .in_planet_orbit(1, 1)
                         .build();
  const auto landed_cruiser_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(fleet_player, 1)
          .landed_on(1, 1, {1, 1})
          .with_crew(5, 0)
          .build();
  const auto terra_id = TestShipBuilder(ctx.em, ShipType::OTYPE_TERRA)
                            .owned_by(fleet_player, 1)
                            .in_planet_orbit(1, 1)
                            .with_crew(5, 0)
                            .build();

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", port_id), "navigate", "90", "3"});
  test::expect_contains(g.out.str(),
                        "That ship cannot be assigned those orders.");
  test::expect_false(ctx.em.peek_ship(port_id)->navigate().on);

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", vn_id), "navigate", "90", "3"});
  test::expect_contains(g.out.str(),
                        "That ship cannot be assigned those orders.");
  test::expect_false(ctx.em.peek_ship(vn_id)->navigate().on);

  g.out.str("");
  ctx.assert_dispatch_success(
      g,
      {"order", std::format("#{}", landed_cruiser_id), "navigate", "90", "3"});
  test::expect_contains(g.out.str(),
                        "That ship is docked; use undock or launch first.");
  test::expect_false(ctx.em.peek_ship(landed_cruiser_id)->navigate().on);

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", terra_id), "navigate", "180", "2"});
  test::expect_true(ctx.em.peek_ship(terra_id)->navigate().on);
  test::expect_eq(ctx.em.peek_ship(terra_id)->navigate().bearing,
                  bearing_t{180});
  test::expect_eq(ctx.em.peek_ship(terra_id)->navigate().turns, 2U);

  // 2. Destination edge cases: explored vs unexplored foreign system planet,
  // invalid place, out-of-range target ship, docked ship, missing arg
  ctx.assert_dispatch_success(
      g, {"order", "#1", "destination", "/Vega/Vega Prime"});
  ctx.em.mutate_star(2, [](Star& vega) { vega.clear_all_explored(); });
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", "#1", "destination", "/Vega/Vega Prime"});
  test::expect_contains(g.out.str(), "You haven't explored this system.");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "destination", "/NoSuchStar"});
  test::expect_contains(g.out.str(), "No such star");

  const auto far_enemy_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                .owned_by(rival_player, 1)
                                .in_star_orbit(2)
                                .with_crew(50, 0)
                                .build();
  ctx.em.mutate_ship(far_enemy_id,
                     [](Ship& s) { s.set_coordinates({999999.0, 999999.0}); });
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", "#1", "destination", std::format("#{}", far_enemy_id)});
  test::expect_contains(g.out.str(), "Warning: that ship is out of range.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "destination"});
  test::expect_contains(g.out.str(), "Missing destination.");
  test::expect_contains(g.out.str(), "Syntax: order ");

  // 3. Jump edge cases: no hyperdrive, destination not star/planet, unmounted
  // charging display, long-range mounted crystal jump (dist > distfac), and
  // insufficient max_fuel_capacity warning
  const auto no_hd_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                            .owned_by(fleet_player, 1)
                            .in_planet_orbit(1, 1)
                            .with_crew(5, 0)
                            .with_speed(3)
                            .build();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", no_hd_id), "jump", "on"});
  test::expect_contains(g.out.str(),
                        "This ship does not have hyper drive capability.");

  ctx.assert_dispatch_success(g, {"order", "#1", "destination", "-"});
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "jump", "on"});
  test::expect_contains(g.out.str(), "Destination must be star or planet.");

  ctx.em.mutate_ship(1, [](Ship& s) {
    s.set_coordinates({50000.0, 0.0});
    s.set_star_destination(2);
  });
  ctx.assert_dispatch_success(g, {"order", "#1", "jump"});

  ctx.em.mutate_ship(1, [](Ship& s) {
    s.dismount_crystal();
    s.discharge_hyperdrive();
    s.set_max_fuel(0.0);
    s.set_star_destination(2);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "jump", "on"});
  test::expect_contains(g.out.str(), "/jump charging 0");
  test::expect_contains(g.out.str(),
                        "Your ship cannot carry enough fuel to do this jump.");
  ctx.em.mutate_ship(1, [](Ship& s) {
    s.mount_crystal();
    s.set_max_fuel(500.0);
    s.disengage_hyperdrive();
  });

  // 4. Laser without crystal mounted, laser on without power arg, secondary
  // guns missing, speed/salvo missing arg, and OMCL bombard/retaliate no-op
  ctx.em.mutate_ship(1, [](Ship& s) { s.dismount_crystal(); });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "laser", "on", "5"});
  test::expect_contains(g.out.str(), "You do not have a crystal mounted.");
  ctx.em.mutate_ship(1, [](Ship& s) { s.mount_crystal(); });
  ctx.assert_dispatch_success(g, {"order", "#1", "laser", "on"});
  ctx.assert_dispatch_rejected(g, {"order", "#1", "laser", "on", "bad"});
  test::expect_contains(g.out.str(),
                        "Invalid laser strength: expected a positive integer.");
  test::expect_contains(g.out.str(), "Syntax: order ");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "laser"});
  test::expect_contains(g.out.str(), "Missing setting.");
  test::expect_contains(g.out.str(), "Syntax: order ");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "laser", "banana"});
  test::expect_contains(g.out.str(),
                        "Invalid setting: expected 'on' or 'off'.");
  test::expect_contains(g.out.str(), "Syntax: order ");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "laser", "off", "5"});
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(g.out.str(), "Syntax: order ");
  ctx.assert_dispatch_success(g, {"order", "#1", "focus"});
  ctx.assert_dispatch_success(g, {"order", "#1", "defense"});
  ctx.assert_dispatch_rejected(g, {"order", "#1", "evade"});
  test::expect_contains(g.out.str(),
                        "Missing setting: expected 'on' or 'off'.");
  test::expect_contains(g.out.str(), "Syntax: order ");
  for (const char* req : {"bombard", "retaliate"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"order", "#1", req});
    test::expect_contains(g.out.str(),
                          "Missing setting: expected 'on' or 'off'.");
    test::expect_contains(g.out.str(), "Syntax: order ");
  }
  for (const char* toggle : {"evade", "defense", "jump", "focus"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"order", "#1", toggle, "banana"});
    test::expect_contains(g.out.str(),
                          "Invalid setting: expected 'on' or 'off'.");
    test::expect_contains(g.out.str(), "Syntax: order ");
  }
  for (const command_t& extra : {
           command_t{"order", "#1", "defense", "on", "extra"},
           command_t{"order", "#1", "on", "extra"},
           command_t{"order", "#1", "scatter", "extra"},
       }) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, extra);
    test::expect_contains(g.out.str(), "Too many arguments.");
    test::expect_contains(g.out.str(), "Syntax: order ");
  }

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", no_hd_id), "secondary"});
  test::expect_contains(g.out.str(), "This ship does not have secondary guns.");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "speed"});
  test::expect_contains(g.out.str(),
                        "Specify a speed between 0 and 9 (or 'max').");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "speed", "-1"});
  test::expect_contains(g.out.str(),
                        "Specify a speed between 0 and 9 (or 'max').");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "salvo"});
  test::expect_contains(g.out.str(),
                        "Specify a nonnegative number of guns (or 'max').");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "salvo", "-5"});
  test::expect_contains(g.out.str(),
                        "Specify a nonnegative number of guns (or 'max').");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "primary", "-2"});
  test::expect_contains(g.out.str(),
                        "Specify a nonnegative number of guns (or 'max').");

  ctx.assert_dispatch_rejected(g, {"order", "#1", "laser", "on", "-5"});
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->fire_laser(), 0);

  const auto omcl_id = TestShipBuilder(ctx.em, ShipType::OTYPE_OMCL)
                           .owned_by(fleet_player, 1)
                           .in_planet_orbit(1, 1)
                           .with_crew(10, 0)
                           .build();
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", omcl_id), "bombard", "on"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", omcl_id), "retaliate", "on"});

  // 5. UiMode::JSON rendering of order query (zero DB writes)
  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  const auto json_before_changes = ctx.db.total_changes();
  ctx.assert_dispatch_success(g, {"order", "#1"});
  test::expect_eq(ctx.db.total_changes(), json_before_changes);
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), R"(TestShip)");
  test::expect_contains(g.out.str(), R"("type":"ship")");
  test::expect_contains(g.out.str(), R"("name":"TestShip")");
  g.set_ui_mode(UiMode::ASCII);

  std::println(std::cout,
               "    ✓ Navigation & combat order MC/DC and JSON verified");
}

void test_special_ship_order_mcdc_and_notices() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, fleet_player, 1);
  g.set_scope_planet(1, 1);

  // 1. SpaceMirrorShip preserves configured intensity across aim updates, and
  // tests fuel shortage, docked mirror rejection, missing/invalid aim arg,
  // OTYPE_GTELE / OTYPE_TRACT zero-fuel aiming, and intensity edge cases
  const auto mirror_id = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                             .owned_by(fleet_player, 1)
                             .named("MirrorTest")
                             .in_planet_orbit(1, 1)
                             .with_crew(10, 0)
                             .with_fuel(50.0)
                             .build();
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mirror_id), "intensity", "75"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mirror_id), "aim", "/Sol/Earth"});
  ctx.em.clear_cache();
  test::expect_eq(
      ctx.em.peek_ship(mirror_id)->as<SpaceMirrorShip>()->intensity(), 75);

  // Intensity rejects missing/invalid args and non-mirror ships without
  // overwriting the mirror's existing intensity
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"order", std::format("#{}", mirror_id), "intensity"});
  test::expect_contains(g.out.str(),
                        "Specify an intensity between 0 and 100.\n");
  ctx.em.clear_cache();
  test::expect_eq(
      ctx.em.peek_ship(mirror_id)->as<SpaceMirrorShip>()->intensity(), 75);
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"order", std::format("#{}", mirror_id), "intensity", "bad"});
  test::expect_contains(g.out.str(),
                        "Specify an intensity between 0 and 100.\n");
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "intensity", "50"});
  test::expect_contains(g.out.str(), "This ship is not a space mirror.\n");

  // Aim errors: missing arg, invalid place, docked mirror, insufficient fuel
  g.out.str("");
  ctx.assert_dispatch_rejected(g,
                               {"order", std::format("#{}", mirror_id), "aim"});
  test::expect_contains(g.out.str(), "Error in destination.");
  test::expect_contains(g.out.str(), "Syntax: order ");

  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mirror_id), "aim", "/NoSuchStar"});
  test::expect_contains(g.out.str(), "Error in destination.");

  ctx.em.mutate_ship(mirror_id,
                     [](Ship& s) { s.land_on_planet(1, 1, {0, 0}); });
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mirror_id), "aim", "/Sol"});
  test::expect_contains(g.out.str(), "docked; use undock or launch first.");

  ctx.em.mutate_ship(mirror_id, [](Ship& s) {
    s.enter_planet_orbit(1, 1);
    s.consume_fuel(s.fuel());
  });
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mirror_id), "aim", "/Sol"});
  test::expect_contains(g.out.str(), "Not enough maneuvering fuel");

  // Ground telescope (OTYPE_GTELE) and Tractor (OTYPE_TRACT) aim without fuel
  const auto gtele_id = TestShipBuilder(ctx.em, ShipType::OTYPE_GTELE)
                            .owned_by(fleet_player, 1)
                            .landed_on(1, 1, {0, 0})
                            .with_crew(2, 0)
                            .with_fuel(0.0)
                            .with_tech(200.0)
                            .build();
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", gtele_id), "aim", "/Sol/Earth"});

  const auto tract_id = TestShipBuilder(ctx.em, ShipType::OTYPE_TRACT)
                            .owned_by(fleet_player, 1)
                            .in_planet_orbit(1, 1)
                            .with_crew(5, 0)
                            .with_fuel(0.0)
                            .build();
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", tract_id), "aim", "#1"});

  // 2. Failed orders preserve ship.notified(), valid orders clear notified()=0
  ctx.em.mutate_ship(1, [](Ship& s) { s.set_notified(true); });
  ctx.assert_dispatch_success(g, {"order", "#1", "scatter"});
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->notified(), 1);
  ctx.assert_dispatch_success(g, {"order", "#1", "evade", "on"});
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->notified(), 0);

  // 3. OTYPE_GR (Gamma Ray Laser) explosive/radiative mode and display
  const auto gr_id = TestShipBuilder(ctx.em, ShipType::OTYPE_GR)
                         .owned_by(fleet_player, 1)
                         .landed_on(1, 1, {1, 1})
                         .with_crew(5, 0)
                         .build();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", gr_id), "radiative"});
  test::expect_contains(g.out.str(), "/radiate");
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", gr_id), "explosive"});
  test::expect_contains(g.out.str(), "/explode");

  // 4. Terraformer move sequence length truncation, default move, and cycling
  // display when index > 0
  const auto terra_id = TestShipBuilder(ctx.em, ShipType::OTYPE_TERRA)
                            .owned_by(fleet_player, 1)
                            .in_planet_orbit(1, 1)
                            .with_crew(10, 0)
                            .build();
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", std::format("#{}", terra_id), "move",
                                  "12345678912345678912"});
  test::expect_contains(g.out.str(), "These move orders have been truncated.");

  ctx.assert_dispatch_success(g,
                              {"order", std::format("#{}", terra_id), "move"});
  ctx.em.clear_cache();
  test::expect_eq(
      ctx.em.peek_ship(terra_id)->as<TerraformerShip>()->shipclass(), "5");

  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", terra_id), "move", "1234c"});
  ctx.em.mutate_ship(terra_id,
                     [](Ship& s) { s.as<TerraformerShip>()->set_index(2); });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", std::format("#{}", terra_id)});
  test::expect_contains(g.out.str(), "/move 34c12c");

  // 5. Switch & on/off edge cases: no switch, transported ship, transporter
  // toggle off, damaged ship activation, already active ship, and factory
  // habitat/planet resource/hangar errors
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "switch"});
  test::expect_contains(g.out.str(),
                        "That ship does not have an on/off setting.");
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "on"});
  test::expect_contains(g.out.str(),
                        "This ship does not have an on/off setting.");

  const auto trans_id = TestShipBuilder(ctx.em, ShipType::OTYPE_TRANSDEV)
                            .owned_by(fleet_player, 1)
                            .landed_on(1, 1, {2, 2})
                            .with_on(true)
                            .build();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", trans_id), "switch"});
  test::expect_contains(g.out.str(), "No longer receiving.");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", trans_id), "transport"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", trans_id), "evade", "on"});

  const auto mine_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                           .owned_by(fleet_player, 1)
                           .in_planet_orbit(1, 1)
                           .with_damage(20)
                           .with_on(false)
                           .build();
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", std::format("#{}", mine_id), "on"});
  test::expect_contains(g.out.str(), "Damaged ships cannot be activated.");
  g.out.str("");
  ctx.assert_dispatch_success(g,
                              {"order", std::format("#{}", mine_id), "switch"});
  test::expect_contains(g.out.str(), "Damaged ships cannot be activated.");
  test::expect_eq(ctx.em.peek_ship(mine_id)->on(), 0);

  ctx.em.mutate_ship(mine_id, [](Ship& s) { s.repair_damage(20); });
  ctx.assert_dispatch_success(g, {"order", std::format("#{}", mine_id), "on"});
  // Damaged active ship can still be toggled off via switch
  ctx.em.mutate_ship(mine_id, [](Ship& s) { s.admin_override_damage(10); });
  ctx.assert_dispatch_success(g,
                              {"order", std::format("#{}", mine_id), "switch"});
  test::expect_eq(ctx.em.peek_ship(mine_id)->on(), 0);
  ctx.em.mutate_ship(mine_id, [](Ship& s) { s.repair_damage(10); });
  ctx.assert_dispatch_success(g, {"order", std::format("#{}", mine_id), "on"});
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", std::format("#{}", mine_id), "on"});
  test::expect_contains(g.out.str(), "This ship is already activated.");
  ctx.assert_dispatch_success(g, {"order", std::format("#{}", mine_id), "off"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mine_id), "trigger"});
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", mine_id), "trigger", "0"});
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"order", std::format("#{}", mine_id), "trigger", "bad"});
  test::expect_contains(
      g.out.str(), "Invalid trigger radius: expected a non-negative integer.");
  test::expect_contains(g.out.str(), "Syntax: order ");
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"order", std::format("#{}", mine_id), "trigger", "-1"});
  test::expect_contains(
      g.out.str(), "Invalid trigger radius: expected a non-negative integer.");
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"order", std::format("#{}", mine_id), "trigger", "5", "extra"});
  test::expect_contains(g.out.str(), "Too many arguments.");
  test::expect_contains(g.out.str(), "Syntax: order ");

  // Transported mine cannot use switch
  ctx.em.mutate_ship(mine_id, [](Ship& s) { s.dock_into_carrier(1); });
  g.set_scope_ship(1);
  g.out.str("");
  ctx.assert_dispatch_success(g,
                              {"order", std::format("#{}", mine_id), "switch"});
  test::expect_contains(g.out.str(), "That ship is being transported.");

  // Factory activation errors: transported inside non-Habitat, Habitat lacking
  // resources, Habitat lacking hangar space, orbiting factory, planet lacking
  // resources
  auto f_err = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                   .owned_by(fleet_player, 1)
                   .docked_to(1, 1)
                   .with_build_type(ShipType::STYPE_SHUTTLE)
                   .with_crew(5, 0)
                   .with_size(1)
                   .with_on(false)
                   .build_handle();
  f_err->as<FactoryShip>()->set_blueprint_build_cost(50);
  f_err->as<FactoryShip>()->set_blueprint_max_hangar(100);
  const auto f_err_id = f_err->number();
  const std::string f_err_arg = std::format("#{}", f_err_id);

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "on"});
  test::expect_contains(g.out.str(),
                        "The factory is currently being transported.");

  const auto hab_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                          .owned_by(fleet_player, 1)
                          .in_planet_orbit(1, 1)
                          .with_crew(50, 0)
                          .with_resource(10)
                          .with_max_hangar(20)
                          .with_hangar(20)
                          .build();
  ctx.em.mutate_ship(f_err_id, [&](Ship& s) { s.dock_into_carrier(hab_id); });
  g.set_scope_ship(hab_id);

  // Ground-only (OTYPE_AFV) factory blueprint cannot be activated in a Habitat
  ctx.em.mutate_ship(f_err_id, [](Ship& s) {
    s.as<FactoryShip>()->configure_blueprint(ShipType::OTYPE_AFV);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "on"});
  test::expect_contains(g.out.str(),
                        "Ground-only units cannot be produced inside a "
                        "Habitat.");
  test::expect_false(ctx.em.peek_ship(f_err_id)->on());
  test::expect_eq(ctx.em.peek_ship(hab_id)->resource(), 10);

  // Non-factory ships (e.g. a berthed STYPE_HABITAT) cannot be activated
  // while transported inside a carrier's hangar
  const auto berthed_hab_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                                  .owned_by(fleet_player, 1)
                                  .docked_to(hab_id, 1)
                                  .with_crew(5, 0)
                                  .with_damage(0)
                                  .with_on(false)
                                  .build();
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", berthed_hab_id), "on"});
  test::expect_contains(g.out.str(), "That ship is being transported.");
  test::expect_false(ctx.em.peek_ship(berthed_hab_id)->on());
  ctx.em.mutate_ship(f_err_id, [](Ship& s) {
    s.as<FactoryShip>()->configure_blueprint(ShipType::STYPE_SHUTTLE);
    s.as<FactoryShip>()->set_blueprint_build_cost(50);
    s.as<FactoryShip>()->set_blueprint_max_hangar(100);
  });

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "on"});
  test::expect_contains(g.out.str(), "You don't have");

  ctx.em.mutate_ship(hab_id, [](Ship& s) { s.admin_override_resource(1000); });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "on"});
  test::expect_contains(g.out.str(), "Not enough hangar space free on Habitat");

  // Activating FactoryShip inside Habitat updates physical Factory & Habitat
  // mass, while blueprint drive/laser/guns never leak onto FactoryShip orders
  ctx.em.mutate_ship(hab_id, [](Ship& s) { s.admin_override_max_hangar(200); });
  const double fac_mass_before = ctx.em.peek_ship(f_err_id)->mass();
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "on"});
  test::expect_gt(ctx.em.peek_ship(f_err_id)->mass(), fac_mass_before);
  ctx.em.mutate_ship(f_err_id, [](Ship& s) {
    s.power_off();
    s.as<FactoryShip>()->configure_blueprint(ShipType::STYPE_BATTLE);
    s.as<FactoryShip>()->set_blueprint_build_cost(50);
  });

  g.set_scope_planet(1, 1);
  ctx.em.mutate_ship(f_err_id, [](Ship& s) { s.enter_planet_orbit(1, 1); });
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "jump"});
  test::expect_contains(g.out.str(), "does not have hyper drive capability");
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "laser", "on", "5"});
  test::expect_contains(g.out.str(), "not equipped with combat lasers");
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "primary"});
  test::expect_contains(g.out.str(), "does not have primary guns");
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "on"});
  test::expect_contains(g.out.str(), "You cannot activate the factory here.");

  ctx.em.mutate_ship(f_err_id, [](Ship& s) { s.land_on_planet(1, 1, {0, 0}); });
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    auto& col = p.ensure_colony(fleet_player);
    col.drain_stockpile();
    col.deposit(CommodType::RESOURCE, 500);
    p.enslave_to(rival_player);
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "on"});
  test::expect_contains(g.out.str(), "This planet is enslaved to player 3.");
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.free_slaves();
    p.ensure_colony(fleet_player).drain_stockpile();
  });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "on"});
  test::expect_contains(g.out.str(),
                        "resources on the planet to activate this factory");

  // 6. UiMode::JSON rendering of OrderUpdate notice
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.ensure_colony(fleet_player).deposit(CommodType::RESOURCE, 500);
  });
  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"order", f_err_arg, "on"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(),
                        R"(Factory activated at a cost of 100 resources.)");
  test::expect_contains(g.out.str(), R"("type":"ship")");
  test::expect_contains(g.out.str(), R"("type":"planet")");
  g.set_ui_mode(UiMode::ASCII);

  // 7. Trailing garbage on numeric/targeting orders and unknown subcommands
  // reject cleanly
  ctx.assert_dispatch_rejected(g, {"order", "#1", "speed", "3abc"});
  test::expect_contains(g.out.str(),
                        "Specify a speed between 0 and 9 (or 'max').");
  for (const command_t& extra : {
           command_t{"order", "#1", "speed", "5", "extra"},
           command_t{"order", "#1", "salvo", "2", "extra"},
           command_t{"order", "#1", "primary", "2", "extra"},
           command_t{"order", "#1", "intensity", "50", "extra"},
           command_t{"order", "#1", "laser", "on", "5", "extra"},
           command_t{"order", "#1", "impact", "1,1", "extra"},
           command_t{"order", "#1", "protect", "#1", "extra"},
           command_t{"order", "#1", "navigate", "90", "3", "extra"},
           command_t{"order", "#1", "navigate", "off", "extra"},
           command_t{"order", "#1", "destination", "/Sol", "extra"},
           command_t{"order", "#1", "merchant", "1", "extra"},
           command_t{"order", "#1", "merchant", "off", "extra"},
           command_t{"order", "#1", "move", "12", "extra"},
           command_t{"order", "#1", "transport", "#1", "extra"},
           command_t{"order", "#1", "aim", "/Sol", "extra"},
       }) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, extra);
    test::expect_contains(g.out.str(), "Too many arguments.");
    test::expect_contains(g.out.str(), "Syntax: order ");
  }
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "merchant", "1abc"});
  test::expect_contains(g.out.str(), "Bad route number");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "online"});
  test::expect_contains(g.out.str(), "Unknown order 'online'.");
  test::expect_contains(g.out.str(), "Syntax: order ");
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "designate", "1,1"});
  test::expect_contains(g.out.str(), "Unknown order 'designate'.");

  std::println(std::cout,
               "    ✓ Special ship order MC/DC and notices verified");
}

void test_order_speed_validation_clamping_and_max() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, fleet_player, 1);
  g.set_scope_planet(1, 1);

  // Shuttle template has max_speed == 4; Battleship (#1) has max_speed == 9.
  const auto shuttle_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                              .owned_by(fleet_player)
                              .named("Ferry")
                              .in_planet_orbit(1, 1)
                              .with_crew(5, 0)
                              .with_speed(2)
                              .build();
  const std::string shuttle_arg = std::format("#{}", shuttle_id);
  const auto factory_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                              .owned_by(fleet_player)
                              .landed_on(1, 1, {0, 0})
                              .with_crew(5, 0)
                              .build();

  // 1. Stationary ship rejects even 'max' with NoSpeedRating.
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", factory_id), "speed", "max"});
  test::expect_contains(g.out.str(), "This ship does not have a speed rating.");

  // 2. Out-of-range (> 9, < 0), uppercase, and non-keyword args hard-reject
  // without mutating speed or clearing notified().
  ctx.em.mutate_ship(shuttle_id, [](Ship& s) { s.set_notified(true); });
  for (const char* bad_arg :
       {"-1", "10", "11", "abc", "3abc", "MAX", "Max", "ma", "maximum"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"order", shuttle_arg, "speed", bad_arg});
    test::expect_contains(g.out.str(),
                          "Specify a speed between 0 and 9 (or 'max').\n");
    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_ship(shuttle_id);
    test::expect_eq(saved->speed(), speed_t{2});
    test::expect_eq(saved->notified(), 1);
  }

  // 3. Valid in-range speeds (0 and exact max_speed) emit no warning.
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", shuttle_arg, "speed", "0"});
  test::expect_not_contains(g.out.str(), "Warning:");
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->speed(), speed_t{0});
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->notified(), 0);

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", shuttle_arg, "speed", "4"});
  test::expect_not_contains(g.out.str(), "Warning:");
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->speed(), speed_t{4});

  // 4. Per-ship clamping (max_speed < requested <= 9) clamps and warns in
  // both ASCII and JSON modes.
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", shuttle_arg, "speed", "9"});
  test::expect_contains(g.out.str(),
                        "max speed is 4 (requested 9); speed set to 4.\n");
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->speed(), speed_t{4});

  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"order", shuttle_arg, "speed", "7"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(),
                        "max speed is 4 (requested 7); speed set to 4.");
  g.set_ui_mode(UiMode::ASCII);

  // 5. Exact lowercase 'max' reaches each hull's cap with zero warnings, while
  // mixed-fleet 'order * speed 9' still clamps the slower ship cleanly.
  ctx.em.mutate_ship(shuttle_id, [](Ship& s) { s.set_speed(speed_t{1}); });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", shuttle_arg, "speed", "max"});
  test::expect_not_contains(g.out.str(), "Warning:");
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->speed(), speed_t{4});

  ctx.em.mutate_ship(1, [](Ship& s) { s.set_speed(speed_t{1}); });
  ctx.em.mutate_ship(shuttle_id, [](Ship& s) { s.set_speed(speed_t{1}); });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "Bs", "speed", "max"});
  test::expect_not_contains(g.out.str(), "Warning:");
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->speed(), speed_t{9});
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->speed(), speed_t{4});

  ctx.em.mutate_ship(1, [](Ship& s) { s.set_speed(speed_t{1}); });
  ctx.em.mutate_ship(shuttle_id, [](Ship& s) { s.set_speed(speed_t{1}); });
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "Bs", "speed", "9"});
  test::expect_contains(g.out.str(),
                        "max speed is 4 (requested 9); speed set to 4.\n");
  test::expect_not_contains(g.out.str(), "TestShip max speed");
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->speed(), speed_t{9});
  test::expect_eq(ctx.em.peek_ship(shuttle_id)->speed(), speed_t{4});

  std::println(std::cout,
               "    ✓ Order speed validation, clamping, and 'max' verified");
}

void test_order_salvo_battery_and_intensity_validation() {
  TestContext ctx;
  setup_test_world(ctx);

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, fleet_player, 1);
  g.set_scope_planet(1, 1);

  // Battleship (#1): primary=4, secondary=2. Destroyer: primary=2.
  const auto dd_id = TestShipBuilder(ctx.em, ShipType::STYPE_DESTROYER)
                         .owned_by(fleet_player)
                         .named("Escort")
                         .in_planet_orbit(1, 1)
                         .with_crew(20, 0)
                         .with_guns(guntype_t::MEDIUM, 2)
                         .build();
  const auto disarmed_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                               .owned_by(fleet_player)
                               .named("Disarmed")
                               .in_planet_orbit(1, 1)
                               .with_crew(20, 0)
                               .with_guns(guntype_t::NONE, 0)
                               .build();
  const std::string disarmed_arg = std::format("#{}", disarmed_id);

  // 1. order salvo: excess clamps with warning (including active_guns == 0),
  // exact/zero/'max' emit no warning, mixed fleet clamps only smaller ship.
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "salvo", "10"});
  test::expect_contains(g.out.str(),
                        "max salvo is 4 (requested 10); salvo set to 4.\n");
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->retaliate(), 4);

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", disarmed_arg, "salvo", "3"});
  test::expect_contains(g.out.str(),
                        "max salvo is 0 (requested 3); salvo set to 0.\n");
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", disarmed_arg, "salvo", "0"});
  ctx.assert_dispatch_success(g, {"order", disarmed_arg, "salvo", "max"});
  test::expect_not_contains(g.out.str(), "Warning:");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "Bd", "salvo", "max"});
  test::expect_not_contains(g.out.str(), "Warning:");
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->retaliate(), 4);
  test::expect_eq(ctx.em.peek_ship(dd_id)->retaliate(), 2);

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"order", "#1", "salvo", "MAX"});
  test::expect_contains(g.out.str(),
                        "Specify a nonnegative number of guns (or 'max').\n");

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "Bd", "salvo", "4"});
  test::expect_contains(g.out.str(),
                        "max salvo is 2 (requested 4); salvo set to 2.\n");
  test::expect_not_contains(g.out.str(), "TestShip max salvo");

  // 2. order primary/secondary: implicit clamp when switching to smaller
  // battery, explicit clamp in JSON mode, 'max', and error preserves battery.
  ctx.assert_dispatch_success(g, {"order", "#1", "primary", "max"});
  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "secondary"});
  test::expect_contains(g.out.str(),
                        "max salvo is 2 (requested 4); salvo set to 2.\n");
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_ship(1)->guns(), SECONDARY);
  test::expect_eq(ctx.em.peek_ship(1)->retaliate(), 2);

  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(g, {"order", "#1", "secondary", "5"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(),
                        "max salvo is 2 (requested 5); salvo set to 2.");
  g.set_ui_mode(UiMode::ASCII);

  g.out.str("");
  ctx.assert_dispatch_success(g, {"order", "#1", "primary", "max"});
  test::expect_not_contains(g.out.str(), "Warning:");
  test::expect_eq(ctx.em.peek_ship(1)->guns(), PRIMARY);
  test::expect_eq(ctx.em.peek_ship(1)->retaliate(), 4);

  ctx.em.mutate_ship(1, [](Ship& s) { s.set_notified(true); });
  for (const char* bad : {"bad", "Max"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"order", "#1", "secondary", bad});
    test::expect_contains(g.out.str(),
                          "Specify a nonnegative number of guns (or 'max').\n");
    test::expect_eq(ctx.em.peek_ship(1)->guns(), PRIMARY);
    test::expect_eq(ctx.em.peek_ship(1)->notified(), 1);
  }

  // 3. order intensity: STYPE_MIRROR accepts 0..100, rejects out-of-range
  // without mutating state/notified(), and rejects telescopes & other hulls.
  const auto mirror_id = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                             .owned_by(fleet_player)
                             .in_planet_orbit(1, 1)
                             .with_crew(10, 0)
                             .build();
  const auto tele_id = TestShipBuilder(ctx.em, ShipType::OTYPE_STELE)
                           .owned_by(fleet_player)
                           .in_planet_orbit(1, 1)
                           .with_crew(2, 0)
                           .build();
  const std::string mirror_arg = std::format("#{}", mirror_id);

  ctx.assert_dispatch_success(g, {"order", mirror_arg, "intensity", "0"});
  test::expect_eq(
      ctx.em.peek_ship(mirror_id)->as<SpaceMirrorShip>()->intensity(), 0);
  ctx.assert_dispatch_success(g, {"order", mirror_arg, "intensity", "100"});
  ctx.em.clear_cache();
  test::expect_eq(
      ctx.em.peek_ship(mirror_id)->as<SpaceMirrorShip>()->intensity(), 100);

  ctx.em.mutate_ship(mirror_id, [](Ship& s) { s.set_notified(true); });
  for (const char* bad : {"-1", "101", "abc", "50x", "max"}) {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"order", mirror_arg, "intensity", bad});
    test::expect_contains(g.out.str(),
                          "Specify an intensity between 0 and 100.\n");
    ctx.em.clear_cache();
    test::expect_eq(
        ctx.em.peek_ship(mirror_id)->as<SpaceMirrorShip>()->intensity(), 100);
    test::expect_eq(ctx.em.peek_ship(mirror_id)->notified(), 1);
  }

  ctx.em.mutate_ship(tele_id, [](Ship& s) { s.set_notified(true); });
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"order", std::format("#{}", tele_id), "intensity", "50"});
  test::expect_contains(g.out.str(), "This ship is not a space mirror.\n");
  test::expect_eq(ctx.em.peek_ship(tele_id)->as<SpaceMirrorShip>()->intensity(),
                  0);
  test::expect_eq(ctx.em.peek_ship(tele_id)->notified(), 1);

  // Atmospheric canisters (Dust & Greenhouse) have no on/off switch.
  for (const ShipType can_type :
       {ShipType::OTYPE_CANIST, ShipType::OTYPE_GREEN}) {
    const auto can_id = TestShipBuilder(ctx.em, can_type)
                            .owned_by(fleet_player)
                            .landed_on(1, 1, {0, 0})
                            .build();
    g.out.str("");
    ctx.assert_dispatch_success(g, {"order", std::format("#{}", can_id), "on"});
    test::expect_contains(g.out.str(),
                          "This ship does not have an on/off setting.\n");
    test::expect_false(ctx.em.peek_ship(can_id)->on());
  }

  std::println(std::cout,
               "    ✓ Order salvo, battery, and intensity validation verified");
}

}  // namespace

int main() {
  test_order_happy_path();
  test_order_combat_and_movement_options();
  test_order_specialty_ships();
  test_order_factory_activation_and_errors();
  test_navigation_and_combat_order_mcdc_and_json();
  test_special_ship_order_mcdc_and_notices();
  test_order_speed_validation_clamping_and_max();
  test_order_salvo_battery_and_intensity_validation();
  std::println(std::cout, "\n✅ All order tests passed!");
  return 0;
}
