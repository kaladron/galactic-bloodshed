// SPDX-License-Identifier: Apache-2.0

/// \file name_test.cc
/// \brief Test name command database persistence and validation rules

import dallib;
import gb.entities;
import gb.services;
import test;
import commands;
import std;

void test_name_ship_persistence() {
  std::println(std::cout, "Test: name command - ship naming");

  TestContext ctx;
  const auto races = ctx.with_races();

  const auto ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                           .owned_by(races.empire, 1)
                           .named("Old Ship Name")
                           .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_ship(ship_id);

  std::println(std::cout, "  Testing: Rename ship to 'USS Enterprise'");
  {
    ctx.assert_dispatch_success(g, {"name", "ship", "USS", "Enterprise"});
    test::expect_contains(g.out.str(), "Name set.");
    std::println(std::cout, "    ✓ Output message correct");

    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_ship(ship_id);
    test::expect_ne(saved, nullptr);
    test::expect_eq(saved->name(), "USS Enterprise");
    std::println(std::cout, "    ✓ Database: ship name = '{}'", saved->name());
  }

  std::println(std::cout, "  ✅ Ship naming test passed!");
}

void test_name_race_persistence() {
  std::println(std::cout, "Test: name command - race naming");

  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_governor(1);  // Must be leader (governor 1)
  g.set_scope_univ();

  std::println(std::cout, "  Testing: Rename race to 'Klingons'");
  {
    ctx.assert_dispatch_success(g, {"name", "race", "Klingons"});

    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_race(races.empire);
    test::expect_ne(saved, nullptr);
    test::expect_eq(saved->name(), "Klingons");
    std::println(std::cout, "    ✓ Database: race name = '{}'", saved->name());
  }

  std::println(std::cout, "  ✅ Race naming test passed!");
}

void test_name_star_persistence() {
  std::println(std::cout, "Test: name command - star naming");

  TestContext ctx;
  ctx.with_galaxy();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_star(1);

  std::println(std::cout, "  Testing: Rename star to 'Alpha-Centauri'");
  {
    ctx.assert_dispatch_success(g, {"name", "star", "Alpha-Centauri"});

    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_star(1);
    test::expect_ne(saved, nullptr);
    test::expect_eq(saved->get_name(), "Alpha-Centauri");
    std::println(std::cout, "    ✓ Database: star name = '{}'",
                 saved->get_name());

    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "star", "Alpha", "Centauri"});
    test::expect_contains(g.out.str(),
                          "Spaces are not allowed in star, planet, or race "
                          "names.");
  }

  std::println(std::cout, "  ✅ Star naming test passed!");
}

void test_name_planet_persistence() {
  std::println(std::cout, "Test: name command - planet naming");

  TestContext ctx;
  ctx.with_galaxy();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_planet(1, 1);

  std::println(std::cout, "  Testing: Rename planet to 'New-Earth'");
  {
    ctx.assert_dispatch_success(g, {"name", "planet", "New-Earth"});

    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_star(1);
    test::expect_ne(saved, nullptr);
    test::expect_eq(saved->get_planet_name(1), "New-Earth");
    std::println(std::cout, "    ✓ Database: planet name = '{}'",
                 saved->get_planet_name(1));

    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "planet", "New", "Earth"});
    test::expect_contains(g.out.str(),
                          "Spaces are not allowed in star, planet, or race "
                          "names.");

    ctx.assert_dispatch_success(g, {"name", "planet", "Chi'ih-yu"});
    test::expect_eq(ctx.em.peek_star(1)->get_planet_name(1), "Chi'ih-yu");

    ctx.assert_dispatch_success(g, {"name", "planet", "Gil-galad"});
    test::expect_eq(ctx.em.peek_star(1)->get_planet_name(1), "Gil-galad");
  }

  std::println(std::cout, "  ✅ Planet naming test passed!");
}

void test_name_invalid_formats() {
  std::println(std::cout, "Test: name command - invalid input formats");

  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);

  // TEST: Less than 3 arguments
  {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "ship"});
  }

  // TEST: Empty string in argv[2] -> "Illegal name format."
  {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "ship", ""});
    test::expect_contains(g.out.str(), "Illegal name format.");
  }

  // TEST: First char of name not alphanumeric -> "Illegal name format."
  {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "ship", "!invalid"});
    test::expect_contains(g.out.str(), "Illegal name format.");
  }

  // TEST: Name containing slash or invalid special character -> "Illegal name
  // form."
  {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "race", "Val/halla"});
    test::expect_contains(g.out.str(), "Illegal name form.");

    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "race", "Bad_Name"});
    test::expect_contains(g.out.str(), "Illegal name form.");

    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "race", "Star", "Empire"});
    test::expect_contains(g.out.str(),
                          "Spaces are not allowed in star, planet, or race "
                          "names.");
  }

  // TEST: Leading hyphen rejected ("Illegal name format."), while internal
  // hyphens, apostrophes, periods, and exact 19-char boundary succeed.
  {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "race", "-HyphenStart"});
    test::expect_contains(g.out.str(), "Illegal name format.");

    g.set_governor(1);
    ctx.assert_dispatch_success(g, {"name", "race", "1234567890123456789"});
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "race", "12345678901234567890"});
    test::expect_contains(g.out.str(),
                          "Name too long (maximum 19 characters).");
  }

  // TEST: All spaces name (first character is space, fails isalnum) -> "Illegal
  // name format."
  {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "race", " ", " "});
    test::expect_contains(g.out.str(), "Illegal name format.");
  }

  std::println(std::cout, "  ✅ Invalid format validation test passed!");
}

void test_name_governor() {
  std::println(std::cout, "Test: name command - governor naming");

  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_governor(1);

  // TEST: Rename governor 1 to 'Grand Moff'
  {
    g.out.str("");
    ctx.assert_dispatch_success(g, {"name", "governor", "Grand", "Moff"});
    test::expect_contains(g.out.str(), "Name changed to `Grand Moff'.");

    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_race(races.empire);
    test::expect_ne(saved, nullptr);
    test::expect_eq(saved->leader().name, "Grand Moff");
  }

  std::println(std::cout, "  ✅ Governor naming test passed!");
}

void test_name_block() {
  std::println(std::cout,
               "Test: name command - block naming and authorization");

  TestContext ctx;
  const auto races = ctx.with_races();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);

  // TEST: Leader (governor 1) can rename alliance block
  {
    g.set_governor(1);
    g.out.str("");
    ctx.assert_dispatch_success(g, {"name", "block", "United", "Federation"});
    test::expect_contains(g.out.str(), "Done.");

    const auto* saved = ctx.em.peek_block(races.empire);
    test::expect_ne(saved, nullptr);
    test::expect_eq(saved->name(), "United Federation");
  }

  // TEST: Corrupted DB missing tbl_block row fails fast via
  // EntityNotFoundError (rolls back dispatch without masking corruption)
  {
    TestContext corrupt_ctx;
    const auto corrupt_races = corrupt_ctx.with_races();
    JsonStore store(corrupt_ctx.db);
    store.remove("tbl_block", corrupt_races.nomad);
    corrupt_ctx.em.clear_cache();
    GameObj corrupt_g(corrupt_ctx.em, registry);
    corrupt_ctx.setup_game_obj(corrupt_g, corrupt_races.nomad, 1);
    test::expect_throws<EntityNotFoundError>([&] {
      GB::commands::dispatch_command(corrupt_g, GB::commands::name_cmd,
                                     {"name", "block", "Missing", "Block"});
    });
  }

  // TEST: Non-leader governor (governor 2) is rejected
  {
    ctx.em.mutate_race(races.empire, [](Race& r) { r.appoint_governor(2); });
    g.set_governor(2);
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "block", "Rebel", "Alliance"});
    test::expect_contains(g.out.str(),
                          "Only the leader (Governor 1) may use this command.");
  }

  std::println(std::cout, "  ✅ Block naming test passed!");
}

void test_name_factory_class() {
  std::println(std::cout, "Test: name command - factory ship class naming");

  TestContext ctx;
  const auto races = ctx.with_races();

  const auto fac_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                          .owned_by(races.empire, 1)
                          .build();
  ctx.em.mutate_ship(fac_id, [](Ship& f) {
    f.power_off();
    f.as<FactoryShip>()->set_blueprint_class("Basic");
  });

  const auto non_fac_id = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                              .owned_by(races.empire, 1)
                              .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);

  // TEST: Name class at factory off-line -> success
  {
    g.set_scope_ship(fac_id);
    g.out.str("");
    ctx.assert_dispatch_success(g, {"name", "class", "Battleship"});
    test::expect_contains(g.out.str(), "Class set.");

    ctx.em.clear_cache();
    const auto* saved = ctx.em.peek_ship(fac_id);
    test::expect_ne(saved, nullptr);
    test::expect_eq(saved->as<FactoryShip>()->blueprint().shipclass,
                    "Battleship");
  }

  // TEST: Name class when factory is on-line -> error
  {
    ctx.em.mutate_ship(fac_id, [](Ship& f) { f.power_on(); });
    g.set_scope_ship(fac_id);
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "class", "Cruiser"});
    test::expect_contains(g.out.str(), "This factory is already on line.");
  }

  // TEST: Name class at non-factory ship -> error
  {
    g.set_scope_ship(non_fac_id);
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "class", "Destroyer"});
    test::expect_contains(g.out.str(), "You are not at a factory!");
  }

  // TEST: Name class when not at ship scope -> error
  {
    g.set_scope_univ();
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "class", "Destroyer"});
    test::expect_contains(
        g.out.str(), "You have to 'cs' to a factory to name the ship class.");
  }

  std::println(std::cout, "  ✅ Factory class naming test passed!");
}

void test_name_permissions_scope_and_json() {
  std::println(std::cout,
               "Test: name command - permissions, scope checks, and JSON");

  TestContext ctx;
  const auto races = ctx.with_races();

  const auto ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                           .owned_by(races.empire, 1)
                           .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, races.empire, 1);

  // TEST: Non-god naming star -> rejected
  {
    g.set_scope_star(1);
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "star", "Forbidden"});
    test::expect_contains(g.out.str(), "Only deity can use this command.");
  }

  // TEST: Naming star when not at star scope -> rejected
  {
    g.set_scope_univ();
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "star", "Forbidden"});
    test::expect_contains(g.out.str(),
                          "You have to 'cs' to a star to name it.");
  }

  // TEST: Non-god naming planet -> rejected
  {
    g.set_scope_planet(1, 1);
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "planet", "Forbidden"});
    test::expect_contains(g.out.str(), "Only deity can use this command.");
  }

  // TEST: Naming planet when not at planet scope -> rejected
  {
    g.set_scope_univ();
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "planet", "Forbidden"});
    test::expect_contains(g.out.str(),
                          "You have to 'cs' to a planet to name it.");
  }

  // TEST: Non-leader naming race -> rejected
  {
    ctx.em.mutate_race(races.empire, [](Race& r) { r.appoint_governor(2); });
    g.set_governor(2);
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "race", "Forbidden"});
    test::expect_contains(g.out.str(),
                          "Only the leader (Governor 1) may use this command.");
    g.set_governor(1);
  }

  // TEST: Naming ship when not at ship level -> wrong scope message
  {
    g.set_scope_univ();
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "ship", "Enterprise"});
    test::expect_contains(g.out.str(),
                          "You have to 'cs' to a ship to name it.");
  }

  // TEST: Unknown target -> "I don't know what you mean."
  {
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "sector", "Alpha"});
    test::expect_contains(g.out.str(), "I don't know what you mean.");
  }

  // TEST: Foreign/captured ship, unauthorized governor, and destroyed/missing
  // ship rejections (zero DB writes), plus deity override
  {
    const auto enemy_fac = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                               .owned_by(races.nomad, 1)
                               .named("EnemyHull")
                               .with_on(false)
                               .build();
    g.set_scope_ship(enemy_fac);
    const auto before_rejects = ctx.db.total_changes();
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "ship", "Hijacked"});
    test::expect_contains(g.out.str(), "You don't own ship #");
    g.set_scope_ship(enemy_fac);
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "class", "HijackedClass"});
    test::expect_contains(g.out.str(), "You don't own ship #");
    test::expect_eq(ctx.em.peek_ship(enemy_fac)->name(), "EnemyHull");

    // Unauthorized governor on own race's ship & destroyed/deleted ship ID
    g.set_scope_ship(ship_id);
    g.set_governor(2);
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "ship", "WrongGov"});
    test::expect_contains(g.out.str(), "You don't own ship #");
    test::expect_eq(ctx.db.total_changes(), before_rejects);
    g.set_governor(1);

    const auto ghost_ship = TestShipBuilder(ctx.em, ShipType::STYPE_POD)
                                .owned_by(races.empire, 1)
                                .in_planet_orbit(1, 1)
                                .build();
    g.set_scope_ship(ghost_ship);
    ctx.em.mutate_ship(ghost_ship, [&](Ship& s) { ctx.em.destroy_ship(s); });
    const auto before_ghost = ctx.db.total_changes();
    g.out.str("");
    ctx.assert_dispatch_rejected(g, {"name", "ship", "Ghost"});
    test::expect_contains(
        g.out.str(),
        std::format("Ship #{} no longer exists; scope reset", ghost_ship));
    test::expect_eq(ctx.db.total_changes(), before_ghost);

    // Deity can rename a foreign ship
    g.set_god(true);
    g.set_scope_ship(enemy_fac);
    g.out.str("");
    ctx.assert_dispatch_success(g, {"name", "ship", "DeityNamed"});
    test::expect_eq(ctx.em.peek_ship(enemy_fac)->name(), "DeityNamed");
    g.set_god(false);
  }

  // TEST: JSON mode output
  {
    g.set_ui_mode(UiMode::JSON);
    g.set_scope_ship(ship_id);
    g.out.str("");
    ctx.assert_dispatch_success(g, {"name", "ship", "Defiant"});
    test::expect_contains(g.out.str(), R"("type":"message")");
    test::expect_contains(g.out.str(), R"(Name set.)");
    test::expect_contains(g.out.str(), R"("type":"ship")");
    test::expect_contains(g.out.str(), R"("name":"Defiant")");
  }

  std::println(std::cout,
               "  ✅ Permissions, scope, and JSON mode test passed!");
}

int main() {
  test_name_ship_persistence();
  test_name_race_persistence();
  test_name_star_persistence();
  test_name_planet_persistence();
  test_name_invalid_formats();
  test_name_governor();
  test_name_block();
  test_name_factory_class();
  test_name_permissions_scope_and_json();

  std::println(std::cout, "\n✅ All name tests passed!");
  return 0;
}
