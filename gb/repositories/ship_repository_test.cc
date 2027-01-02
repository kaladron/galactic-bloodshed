// SPDX-License-Identifier: Apache-2.0

/// \file ship_repository_test.cc
/// \brief Unit tests for ShipRepository CRUD operations and SQLite JSON
/// persistence.

import dallib;
import gb.entities;
import gb.repositories;
import gb.services;
import test;
import std;

int main() {
  // Create in-memory database and initialize schema
  Database db(":memory:");
  initialize_schema(db);

  // Create JsonStore and ShipRepository
  JsonStore store(db);
  RaceRepository races(store);
  for (player_t p = 1; p <= 5; ++p) {
    races.save(make_test_race({.player = p}));
  }
  StarRepository stars(store);
  stars.save(Star{1, "Star1"});
  stars.save(Star{3, "Star3"});
  stars.save(Star{4, "Star4"});
  PlanetRepository planets(store);
  planets.save(Planet{PlanetId{1, 2}});
  planets.save(Planet{PlanetId{3, 2}});
  ShipRepository repo(store);

  // Create a test ship using ship_struct (POD, copyable)
  ship_struct test_data{};
  test_data.number = 1;
  test_data.owner = 2;
  test_data.governor = 1;
  test_data.name = "USS Enterprise";
  test_data.shipclass = "Cruiser";
  test_data.coordinates = UniverseCoordinates{100.5, 200.7};
  test_data.fuel = 5000.0;
  test_data.crew_mass = 350.0;
  test_data.carried_mass = 50.0;
  test_data.armor = 80;
  test_data.size = 1000;
  test_data.max_crew = 500;
  test_data.max_resource = 2000;
  test_data.max_destruct = 1000;
  test_data.max_fuel = 10000;
  test_data.max_speed = 9;
  test_data.build_type = ShipType::STYPE_CRUISER;
  test_data.build_cost = 50000;
  test_data.base_mass = 1200.0;
  test_data.tech = 25.5;
  test_data.complexity = 30;
  test_data.destruct = 500;
  test_data.resource = 1000;
  test_data.popn = 250;
  test_data.troops = 100;
  test_data.crystals = 50;
  test_data.damage = 0;
  test_data.rad = 35;
  test_data.type = ShipType::STYPE_CRUISER;
  test_data.speed = 5;
  test_data.active = true;
  test_data.alive = true;
  test_data.mode = false;
  test_data.bombard = false;
  test_data.mounted = false;
  test_data.hangar = 10;
  test_data.max_hangar = 20;
  test_data.guns = ActiveBattery::PRIMARY;
  test_data.primary_battery = GunBattery{6, guntype_t::HEAVY};
  test_data.secondary_battery = GunBattery{2, guntype_t::LIGHT};

  test_data.location = Spaceborne{
      .frame = DeepSpace{},
      .order = NavigateCourse{.bearing = bearing_t{270}, .turns = 3}};

  test_data.protect.planet = true;
  test_data.protect.retaliate = true;
  test_data.protect.evade = false;
  test_data.protect.ship = shipnum_t{1};

  test_data.hyper_drive.has = true;
  test_data.hyper_drive.on = false;
  test_data.hyper_drive.charge = HYPER_DRIVE_READY_CHARGE;

  test_data.retaliate = 5;

  // Wrap in polymorphic Ship for saving
  auto test_ship = ShipPersistence::from_struct(test_data);

  // Save ship
  std::println(std::cout, "Save ship...");
  bool saved = repo.save(*test_ship);
  test::expect_true(saved, "Failed to save ship");
  std::println(std::cout, "  ✓ Ship saved successfully");

  // Retrieve by ship number
  std::println(std::cout, "Retrieve ship by number...");
  auto retrieved = repo.find_ship(1);
  test::expect_ne(retrieved, nullptr, "Failed to retrieve ship");
  std::println(std::cout, "  ✓ Ship retrieved successfully");

  // Verify data integrity
  std::println(std::cout, "Verify data integrity...");
  test::expect_eq(retrieved->number(), test_ship->number());
  test::expect_eq(retrieved->owner(), test_ship->owner());
  test::expect_eq(retrieved->governor(), test_ship->governor());
  test::expect_eq(retrieved->name(), test_ship->name());
  test::expect_eq(retrieved->shipclass(), test_ship->shipclass());
  test::expect_eq(retrieved->coordinates(), test_ship->coordinates());
  test::expect_eq(retrieved->fuel(), test_ship->fuel());
  test::expect_eq(retrieved->crew_mass(), test_ship->crew_mass());
  test::expect_eq(retrieved->carried_mass(), test_ship->carried_mass());
  test::expect_eq(retrieved->mass(), test_ship->mass());
  test::expect_eq(retrieved->armor(), test_ship->armor());
  test::expect_eq(retrieved->size(), test_ship->size());
  test::expect_eq(retrieved->max_crew(), test_ship->max_crew());
  test::expect_eq(retrieved->tech(), test_ship->tech());
  test::expect_eq(retrieved->type(), test_ship->type());
  test::expect_eq(retrieved->active(), test_ship->active());
  test::expect_eq(retrieved->alive(), test_ship->alive());
  test::expect_eq(retrieved->hangar(), 10U);
  test::expect_eq(retrieved->max_hangar(), 20U);
  test::expect_eq(retrieved->guns(), ActiveBattery::PRIMARY);
  test::expect_false(retrieved->mode());
  test::expect_false(retrieved->bombard());
  test::expect_false(retrieved->mounted());
  test::expect_true(std::holds_alternative<Spaceborne>(retrieved->location()));
  test::expect_eq(retrieved->retaliate(), 5U);
  test::expect_eq(retrieved->primary_battery().count(), 6U);
  test::expect_eq(retrieved->primary_battery().caliber(), guntype_t::HEAVY);
  test::expect_eq(retrieved->secondary_battery().count(), 2U);
  test::expect_eq(retrieved->secondary_battery().caliber(), guntype_t::LIGHT);

  // Verify NavigateCourse and radiation_t integrity
  test::expect_eq(retrieved->navigation_course(),
                  (NavigateCourse{.bearing = bearing_t{270}, .turns = 3}));
  test::expect_eq(retrieved->rad(), 35);

  // Verify ProtectData integrity
  test::expect_true(retrieved->protect().planet);
  test::expect_true(retrieved->protect().retaliate);
  test::expect_false(retrieved->protect().evade);
  test::expect_eq(retrieved->protect().ship, shipnum_t{1});

  // Verify HyperDriveData and computed is_ready() integrity
  test::expect_true(retrieved->hyper_drive().has);
  test::expect_false(retrieved->hyper_drive().on);
  test::expect_eq(retrieved->hyper_drive().charge, HYPER_DRIVE_READY_CHARGE);
  test::expect_true(retrieved->hyper_drive().is_ready());

  // Engaging hyperdrive clears Spaceborne::order to none and round-trips
  const auto initial_ship_json =
      test::require_value(store.retrieve("tbl_ship", 1));
  test::expect_contains(
      initial_ship_json,
      R"("location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"course","bearing":270,"turns":3}})");
  test::expect_not_contains(initial_ship_json, R"("navigate":)");
  test::expect_not_contains(initial_ship_json, R"("destination":)");
  test::expect_true(retrieved->engage_hyperdrive());
  test::expect_true(repo.save(*retrieved));
  retrieved = repo.find_ship(1);
  test::expect_ne(retrieved, nullptr);
  test::expect_eq(retrieved->navigation_course(), std::nullopt);
  test::expect_true(retrieved->hyper_drive().on);
  const auto raw_ship_json = test::require_value(store.retrieve("tbl_ship", 1));
  test::expect_contains(
      raw_ship_json,
      R"("location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}})");
  test::expect_contains(
      raw_ship_json,
      R"("protect":{"planet":true,"retaliate":true,"evade":false,"ship":1})");

  std::println(std::cout, "  ✓ All fields match original");

  // Update ship
  std::println(std::cout, "Update ship...");
  retrieved->consume_fuel(2000.0);
  const auto dmg_res = retrieved->apply_damage(50);
  test::expect_eq(dmg_res.damage_applied, 50u);
  retrieved->set_coordinates(UniverseCoordinates{150.0, 200.7});
  saved = repo.save(*retrieved);
  test::expect_true(saved, "Failed to update ship");
  std::println(std::cout, "  ✓ Ship updated successfully");

  // Retrieve updated ship
  std::println(std::cout, "Retrieve updated ship...");
  auto updated = repo.find_ship(1);
  test::expect_ne(updated, nullptr, "Failed to retrieve updated ship");
  test::expect_eq(updated->fuel(), 3000.0);
  test::expect_eq(updated->damage(), 50);
  test::expect_eq(updated->coordinates(), UniverseCoordinates{150.0, 200.7});
  std::println(std::cout, "  ✓ Updated values verified");

  // Save multiple ships (use ship_struct which is copyable)
  std::println(std::cout, "Save multiple ships...");
  ship_struct ship2_data = test_data;  // Copy the POD struct
  ship2_data.number = 2;
  ship2_data.name = "USS Defiant";
  auto ship2 = ShipPersistence::from_struct(ship2_data);
  repo.save(*ship2);

  ship_struct ship3_data = test_data;  // Copy the POD struct
  ship3_data.number = 5;               // Gap at 3 and 4
  ship3_data.name = "USS Voyager";
  auto ship3 = ShipPersistence::from_struct(ship3_data);
  repo.save(*ship3);

  std::println(std::cout, "  ✓ Multiple ships saved");

  // Count all ships
  std::println(std::cout, "Count all ships...");
  shipnum_t count = repo.count_all_ships();
  test::expect_eq(count, 3, "Should have 3 ships");
  std::println(std::cout, "  ✓ Ship count correct: {}", count);

  // Next available ship number (monotonic high-water mark + 1)
  std::println(std::cout, "Next available ship number...");
  shipnum_t next_id = repo.next_ship_number();
  test::expect_eq(next_id, 6, "Should return 6 (max + 1)");
  std::println(std::cout, "  ✓ Next ship number is: {}", next_id);

  // Delete a ship
  std::println(std::cout, "Delete ship...");
  repo.delete_ship(2);
  auto deleted = repo.find_ship(2);
  test::expect_eq(deleted, nullptr, "Ship should be deleted");
  std::println(std::cout, "  ✓ Ship deleted successfully");

  // Count after deletion
  std::println(std::cout, "Count after deletion...");
  count = repo.count_all_ships();
  test::expect_eq(count, 2, "Should have 2 ships after deletion");
  std::println(std::cout, "  ✓ Ship count correct after deletion: {}", count);

  // Find non-existent ship
  std::println(std::cout, "Find non-existent ship...");
  auto not_found = repo.find_ship(999);
  test::expect_eq(not_found, nullptr, "Should not find non-existent ship");
  std::println(std::cout,
               "  ✓ Correctly returns nullptr for non-existent ship");

  // List ships
  std::println(std::cout, "List ships...");
  auto ship_ids = repo.list_ids();
  test::expect_eq(ship_ids.size(), 2);
  test::expect_eq(ship_ids[0], 1);
  test::expect_eq(ship_ids[1], 5);
  std::println(std::cout, "  ✓ list_ids returns active ship IDs in order");

  // Spatial and indexed queries
  std::println(std::cout, "Testing spatial and indexed queries...");
  {
    // Clear out earlier test ships
    repo.delete_ship(5);
    repo.delete_ship(1);

    // Setup test fleet:
    // Ship 1: Owner 1, Star 1, LEVEL_STAR, alive = true
    repo.save(*TestShipBuilder(ShipType::STYPE_CRUISER)
                   .numbered(1)
                   .owned_by(1)
                   .in_star_orbit(1)
                   .build_in_memory());

    // Ship 3: Owner 2, Star 1, Planet 2, LEVEL_PLAN, alive = true
    repo.save(*TestShipBuilder(ShipType::STYPE_CRUISER)
                   .numbered(3)
                   .owned_by(2)
                   .in_planet_orbit(1, 2)
                   .build_in_memory());

    // Ship 5: Owner 1, Berthed inside Ship 1's hangar, alive = true
    auto s5 = TestShipBuilder(ShipType::STYPE_FIGHTER)
                  .numbered(5)
                  .owned_by(1)
                  .in_deep_space()
                  .build_in_memory();
    s5->dock_into_carrier(1);
    repo.save(*s5);

    // Test find_in_star
    auto star1_alive = repo.find_in_star(starnum_t{1});
    test::expect_eq(star1_alive.size(), 1);
    test::expect_eq(star1_alive[0], 1);
    std::println(std::cout, "  ✓ find_in_star matches star-level ships");

    // Test find_on_planet
    auto planet2_alive =
        repo.find_on_planet(PlanetId{starnum_t{1}, planetnum_t{2}});
    test::expect_eq(planet2_alive.size(), 1);
    test::expect_eq(planet2_alive[0], 3);
    std::println(std::cout, "  ✓ find_on_planet matches planet-level ships");

    // Test find_in_hangar
    auto hangar_alive = repo.find_in_hangar(shipnum_t{1});
    test::expect_eq(hangar_alive.size(), 1);
    test::expect_eq(hangar_alive[0], 5);
    std::println(std::cout, "  ✓ find_in_hangar matches carrier docked ships");

    // Test find_by_owner
    auto p1_alive = repo.find_by_owner(player_t{1});
    test::expect_eq(p1_alive.size(), 2);
    test::expect_eq(p1_alive[0], 1);
    test::expect_eq(p1_alive[1], 5);
    std::println(std::cout, "  ✓ find_by_owner matches player ships");

    // Test find_alive
    auto all_alive = repo.find_alive();
    test::expect_eq(all_alive.size(), 3);
    test::expect_eq(all_alive[0], 1);
    test::expect_eq(all_alive[1], 3);
    test::expect_eq(all_alive[2], 5);
    std::println(std::cout, "  ✓ find_alive matches all alive ships");

    // 64-bit shipnum_t preservation across list_ids(), query_ids(), and
    // find_alive() without 32-bit truncation
    constexpr shipnum_t wide_ship_id{5'000'000'000ULL};
    auto s_wide = TestShipBuilder(ShipType::STYPE_POD)
                      .numbered(wide_ship_id)
                      .owned_by(1)
                      .in_deep_space()
                      .build_in_memory();
    test::expect_true(repo.save(*s_wide));
    test::expect_eq(repo.list_ids().back(),
                    static_cast<std::int64_t>(wide_ship_id.value));
    test::expect_eq(repo.find_alive().back(), wide_ship_id);
    repo.delete_ship(wide_ship_id);
  }

  // =========================================================================
  // Test ShipFactory, AutonomousShip, and Polymorphic Persistence
  // =========================================================================
  {
    std::println(std::cout,
                 "\nTest: ShipFactory & Polymorphic AutonomousShip Subclasses");

    // 1. Factory instantiation
    ship_struct vn_data{};
    vn_data.number = 100;
    vn_data.owner = 1;
    vn_data.type = ShipType::OTYPE_VN;
    auto vn_ship = ShipPersistence::from_struct(vn_data);
    test::expect_true(vn_ship != nullptr);
    test::expect_true(vn_ship->as<VonNeumannShip>() != nullptr);
    test::expect_true(vn_ship->as<AutonomousShip>() != nullptr);
    test::expect_true(vn_ship->as<BerserkerShip>() == nullptr);

    auto* vn = vn_ship->as<VonNeumannShip>();
    test::expect_eq(vn->progenitor(), player_t{1});
    test::expect_eq(vn->generation(), 1);
    test::expect_true(vn->is_busy());

    vn->set_busy(false);
    vn->set_target(player_t{4});
    test::expect_false(vn->is_busy());
    test::expect_eq(vn->target(), player_t{4});

    // 2. Berserker instantiation
    ship_struct bers_data{};
    bers_data.number = 101;
    bers_data.owner = 1;
    bers_data.type = ShipType::OTYPE_BERS;
    auto bers_ship = ShipPersistence::from_struct(bers_data);
    test::expect_true(bers_ship != nullptr);
    test::expect_true(bers_ship->as<BerserkerShip>() != nullptr);
    test::expect_true(bers_ship->as<AutonomousShip>() != nullptr);
    test::expect_true(bers_ship->as<VonNeumannShip>() == nullptr);

    // 3. Base ship instantiation
    ship_struct cruiser_data{};
    cruiser_data.number = 102;
    cruiser_data.owner = 2;
    cruiser_data.type = ShipType::STYPE_CRUISER;
    auto cruiser_ship = ShipPersistence::from_struct(cruiser_data);
    test::expect_true(cruiser_ship != nullptr);
    test::expect_true(cruiser_ship->as<AutonomousShip>() == nullptr);
    test::expect_true(cruiser_ship->as<VonNeumannShip>() == nullptr);
    test::expect_true(cruiser_ship->as<BerserkerShip>() == nullptr);

    // 4. Glaze serialization / deserialization roundtrip via repository
    bool vn_saved = repo.save(*vn_ship);
    test::expect_true(vn_saved);
    auto vn_json = test::require_value(store.retrieve("tbl_ship", 100));
    test::expect_contains(vn_json, "\"target_player\":4");

    auto deserialized = repo.find_ship(shipnum_t{100});
    test::expect_true(deserialized != nullptr);
    auto* des_vn = deserialized->as<VonNeumannShip>();
    test::expect_true(des_vn != nullptr);
    test::expect_eq(des_vn->target(), player_t{4});
    test::expect_false(des_vn->is_busy());
    test::expect_eq(des_vn->progenitor(), player_t{1});

    // Absent progenitor round-trips as std::nullopt rather than Player 1
    bers_ship->as<BerserkerShip>()->set_progenitor(std::nullopt);
    test::expect_true(repo.save(*bers_ship));
    auto des_bers = repo.find_ship(shipnum_t{101});
    test::expect_true(des_bers != nullptr);
    test::expect_eq(des_bers->as<BerserkerShip>()->progenitor(), std::nullopt);

    // Unowned autonomous ship round-trips with owner omitted in JSON
    auto auto_vn = ShipFactory::create_autonomous(ShipType::OTYPE_VN);
    auto_vn->set_number(shipnum_t{103});
    test::expect_true(repo.save(*auto_vn));
    const auto auto_json = test::require_value(store.retrieve("tbl_ship", 103));
    test::expect_not_contains(auto_json, R"("owner")");
    auto des_auto = repo.find_ship(shipnum_t{103});
    test::expect_true(des_auto != nullptr);
    test::expect_eq(des_auto->owner(), std::nullopt);
    test::expect_eq(des_auto->commander(), std::nullopt);
    std::println(
        std::cout,
        "  ✓ ShipPersistence hydrates and deserializes polymorphic subclasses");

    // 5. EntityManager polymorphic integration and monadic mutation
    EntityManager em(db);
    em.create_ship(ShipPersistence::from_struct(vn_data));
    auto em_auto_bers = em.create_autonomous_ship(ShipType::OTYPE_BERS);
    test::expect_eq(em_auto_bers->owner(), std::nullopt);
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)em.create_autonomous_ship(ShipType::STYPE_CRUISER); });

    // Mutate as VonNeumannShip
    bool mutated =
        em.mutate_as<VonNeumannShip>(shipnum_t{100}, [](VonNeumannShip& v) {
          v.set_busy(false);
          v.set_target(player_t{5});
        });
    test::expect_true(mutated);

    // Type mismatch rejection
    bool wrong_mutate =
        em.mutate_as<BerserkerShip>(shipnum_t{100}, [](BerserkerShip&) {});
    test::expect_false(wrong_mutate);

    // Peek as VonNeumannShip
    bool peeked =
        em.peek_as<VonNeumannShip>(shipnum_t{100}, [](const VonNeumannShip& v) {
          test::expect_false(v.is_busy());
          test::expect_eq(v.target(), player_t{5});
        });
    test::expect_true(peeked);

    // Clear cache to verify SQLite reload reconstructs polymorphic subclass
    em.clear_cache();

    const auto* reloaded = em.peek_ship(shipnum_t{100});
    test::expect_true(reloaded != nullptr);
    const auto* reloaded_vn = reloaded->as<VonNeumannShip>();
    test::expect_true(reloaded_vn != nullptr);
    test::expect_false(reloaded_vn->is_busy());
    test::expect_eq(reloaded_vn->target(), player_t{5});
    std::println(
        std::cout,
        "  ✓ EntityManager persists and reconstructs polymorphic ships");

    // 6. Test all specialty subclasses
    // SpaceMirrorShip
    ship_struct mirror_data{};
    mirror_data.number = 201;
    mirror_data.owner = 1;
    mirror_data.type = ShipType::STYPE_MIRROR;
    mirror_data.special =
        AimedAtData::at_planet(PlanetId{starnum_t{3}, planetnum_t{2}}, 85);
    auto mirror_ship = ShipPersistence::from_struct(mirror_data);
    test::expect_true(mirror_ship != nullptr);
    test::expect_true(repo.save(*mirror_ship));
    auto mirror_json = test::require_value(store.retrieve("tbl_ship", 201));
    test::expect_true(mirror_json.find("\"intensity\":85") != std::string::npos,
                      "AimedAtData::intensity must serialize as a JSON number");
    auto* mirror = mirror_ship->as<SpaceMirrorShip>();
    test::expect_true(mirror != nullptr);
    test::expect_eq(mirror->aimed_star(), starnum_t{3});
    test::expect_eq(mirror->aimed_planet(), planetnum_t{2});
    test::expect_eq(mirror->intensity(), 85);

    // SporePodShip
    ship_struct pod_data{};
    pod_data.number = 202;
    pod_data.owner = 1;
    pod_data.type = ShipType::STYPE_POD;
    pod_data.special = PodData{.decay = 10, .temperature = 25};
    auto pod_ship = ShipPersistence::from_struct(pod_data);
    test::expect_true(pod_ship != nullptr);
    auto* pod = pod_ship->as<SporePodShip>();
    test::expect_true(pod != nullptr);
    test::expect_eq(pod->decay(), 10);
    test::expect_eq(pod->temperature(), 25);

    // CanisterShip
    ship_struct canist_data{};
    canist_data.number = 203;
    canist_data.owner = 1;
    canist_data.type = ShipType::OTYPE_CANIST;
    auto canist_ship = ShipPersistence::from_struct(canist_data);
    test::expect_true(canist_ship != nullptr);
    auto* canist = canist_ship->as<CanisterShip>();
    test::expect_true(canist != nullptr);
    test::expect_eq(
        canist->atmospheric_effect_kind(),
        std::optional<AtmosphericEffectKind>{AtmosphericEffectKind::Dust});

    // MissileShip
    ship_struct missile_data{};
    missile_data.number = 204;
    missile_data.owner = 1;
    missile_data.type = ShipType::STYPE_MISSILE;
    missile_data.special = ImpactData{.coords = {12, 34}, .scatter = true};
    auto missile_ship = ShipPersistence::from_struct(missile_data);
    test::expect_true(missile_ship != nullptr);
    auto* missile = missile_ship->as<MissileShip>();
    test::expect_true(missile != nullptr);
    test::expect_eq(missile->impact_coords(), (Coordinates{12, 34}));
    test::expect_true(missile->is_scatter());

    // MineShip
    ship_struct mine_data{};
    mine_data.number = 205;
    mine_data.owner = 1;
    mine_data.type = ShipType::STYPE_MINE;
    mine_data.mode = true;
    mine_data.special = TriggerData{.radius = 50};
    auto mine_ship = ShipPersistence::from_struct(mine_data);
    test::expect_true(mine_ship != nullptr);
    auto* mine = mine_ship->as<MineShip>();
    test::expect_true(mine != nullptr);
    test::expect_eq(mine->trigger_radius(), 50);
    test::expect_true(mine->is_radiative());

    // TerraformerShip
    ship_struct terra_data{};
    terra_data.number = 206;
    terra_data.owner = 1;
    terra_data.type = ShipType::OTYPE_TERRA;
    terra_data.special = TerraformData{.index = 3};
    auto terra_ship = ShipPersistence::from_struct(terra_data);
    test::expect_true(terra_ship != nullptr);
    auto* terra = terra_ship->as<TerraformerShip>();
    test::expect_true(terra != nullptr);
    test::expect_eq(terra->index(), 3);

    // GroundPlowShip
    ship_struct plow_data{};
    plow_data.number = 207;
    plow_data.owner = 1;
    plow_data.type = ShipType::OTYPE_PLOW;
    plow_data.special = TerraformData{.index = 5};
    auto plow_ship = ShipPersistence::from_struct(plow_data);
    test::expect_true(plow_ship != nullptr);
    auto* plow = plow_ship->as<GroundPlowShip>();
    test::expect_true(plow != nullptr);
    test::expect_eq(plow->index(), 5);
    test::expect_true(plow_ship->as<TerraformerShip>() != nullptr);

    // TransporterShip (seed target ship #42 first)
    repo.save(*TestShipBuilder(ShipType::STYPE_SHUTTLE)
                   .numbered(42)
                   .owned_by(1)
                   .build_in_memory());

    ship_struct trans_data{};
    trans_data.number = 208;
    trans_data.owner = 1;
    trans_data.type = ShipType::OTYPE_TRANSDEV;
    trans_data.special = TransportData{.target_ship = 42};
    auto trans_ship = ShipPersistence::from_struct(trans_data);
    test::expect_true(trans_ship != nullptr);
    test::expect_true(repo.save(*trans_ship));
    auto trans_json = test::require_value(store.retrieve("tbl_ship", 208));
    test::expect_contains(trans_json, R"("special":{"kind":"transport")");
    test::expect_contains(trans_json, "\"target_ship\":42");
    auto* trans = trans_ship->as<TransporterShip>();
    test::expect_true(trans != nullptr);
    test::expect_eq(trans->target_ship(), shipnum_t{42});

    // ToxicWasteShip
    ship_struct waste_data{};
    waste_data.number = 209;
    waste_data.owner = 1;
    waste_data.type = ShipType::OTYPE_TOXWC;
    waste_data.special = WasteData{.toxic = 95};
    auto waste_ship = ShipPersistence::from_struct(waste_data);
    test::expect_true(waste_ship != nullptr);
    auto* waste = waste_ship->as<ToxicWasteShip>();
    test::expect_true(waste != nullptr);
    test::expect_eq(waste->toxic_level(), 95);

    // Standard ship (STYPE_CRUISER) serializes std::monostate as
    // "special":{"kind":"none"}
    ship_struct std_cruiser_data{};
    std_cruiser_data.number = 210;
    std_cruiser_data.owner = 1;
    std_cruiser_data.type = ShipType::STYPE_CRUISER;
    std_cruiser_data.build_type = ShipType::STYPE_CRUISER;
    auto std_cruiser = ShipPersistence::from_struct(std_cruiser_data);
    test::expect_true(std::holds_alternative<std::monostate>(
        ShipPersistence::to_struct(*std_cruiser).special));
    test::expect_true(repo.save(*std_cruiser));
    auto raw_json = test::require_value(store.retrieve("tbl_ship", 210));
    test::expect_contains(raw_json, R"("special":{"kind":"none"})");
    auto loaded_cruiser = repo.find_ship(210);
    test::expect_true(loaded_cruiser != nullptr);
    test::expect_true(std::holds_alternative<std::monostate>(
        ShipPersistence::to_struct(*loaded_cruiser).special));
    repo.delete_ship(210);

    // Untargeted TransporterShip omits target_ship without mis-decoding as
    // AimedAtData because SpecialData carries an explicit "kind" tag.
    ship_struct empty_trans_data{};
    empty_trans_data.number = 210;
    empty_trans_data.owner = 1;
    empty_trans_data.type = ShipType::OTYPE_TRANSDEV;
    empty_trans_data.special = TransportData{};
    auto empty_trans = ShipPersistence::from_struct(empty_trans_data);
    test::expect_true(repo.save(*empty_trans));
    auto empty_trans_json =
        test::require_value(store.retrieve("tbl_ship", 210));
    test::expect_contains(empty_trans_json,
                          R"("special":{"kind":"transport"})");
    auto loaded_empty_trans = repo.find_ship(210);
    test::expect_ne(loaded_empty_trans, nullptr);
    test::expect_ne(loaded_empty_trans->as<TransporterShip>(), nullptr);
    test::expect_eq(loaded_empty_trans->as<TransporterShip>()->target_ship(),
                    std::nullopt);
    repo.delete_ship(210);

    // FactoryShip + FactoryBlueprint Glaze schema roundtrip
    auto fac_ship = TestShipBuilder(ShipType::OTYPE_FACTORY)
                        .numbered(211)
                        .owned_by(1)
                        .with_on(true)
                        .build_in_memory();
    fac_ship->as<FactoryShip>()->configure_blueprint(ShipType::STYPE_INTCPT,
                                                     nullptr, "Dart");
    test::expect_true(repo.save(*fac_ship));
    auto fac_json = test::require_value(store.retrieve("tbl_ship", 211));
    test::expect_contains(fac_json, R"("special":{"kind":"factory")");
    test::expect_contains(fac_json, "\"shipclass\":\"Dart\"");
    test::expect_contains(fac_json, "\"has_hyperdrive\":true");

    // Verify explicit "kind" discriminator and full SQLite round-trip across
    // all 10 SpecialData variants
    const auto make_tagged = [&](ShipType type, SpecialData special) {
      ship_struct data{};
      data.number = 210;
      data.owner = 1;
      data.type = type;
      data.special = std::move(special);
      return ShipPersistence::from_struct(std::move(data));
    };
    for (const auto& [type, special, kind] :
         std::array<std::tuple<ShipType, SpecialData, std::string_view>, 10>{{
             {ShipType::STYPE_CRUISER, std::monostate{}, "none"},
             {ShipType::STYPE_MIRROR, AimedAtData{.intensity = 50}, "aimed_at"},
             {ShipType::OTYPE_VN, MindData{.progenitor = 1}, "mind"},
             {ShipType::STYPE_POD, PodData{.decay = 2}, "pod"},
             {ShipType::STYPE_MISSILE, ImpactData{.scatter = true}, "impact"},
             {ShipType::STYPE_MINE, TriggerData{.radius = 10}, "trigger"},
             {ShipType::OTYPE_TERRA, TerraformData{.index = 1}, "terraform"},
             {ShipType::OTYPE_TRANSDEV, TransportData{.target_ship = 42},
              "transport"},
             {ShipType::OTYPE_TOXWC, WasteData{.toxic = 15}, "waste"},
             {ShipType::OTYPE_FACTORY, FactoryBlueprint{}, "factory"},
         }}) {
      auto tagged_ship = make_tagged(type, special);
      const std::size_t expected_idx =
          ShipPersistence::to_struct(*tagged_ship).special.index();
      test::expect_true(repo.save(*tagged_ship));
      const auto tagged_json =
          test::require_value(store.retrieve("tbl_ship", 210));
      test::expect_contains(tagged_json,
                            std::format(R"("special":{{"kind":"{}")", kind));
      const auto reloaded_tagged = repo.find_ship(210);
      test::expect_ne(reloaded_tagged, nullptr);
      test::expect_eq(
          ShipPersistence::to_struct(*reloaded_tagged).special.index(),
          expected_idx);
      repo.delete_ship(210);
    }
    auto loaded_fac = repo.find_ship(211);
    test::expect_ne(loaded_fac, nullptr);
    test::expect_ne(loaded_fac->as<FactoryShip>(), nullptr);
    test::expect_eq(loaded_fac->as<FactoryShip>()->blueprint().build_type,
                    ShipType::STYPE_INTCPT);
    test::expect_eq(loaded_fac->as<FactoryShip>()->blueprint().shipclass,
                    "Dart");
    test::expect_eq(loaded_fac->effective_cost(), fac_ship->effective_cost());
    repo.delete_ship(211);

    std::println(std::cout,
                 "  ✓ All specialty ship subclasses instantiate and downcast");
  }

  // Test 10: SimulatedShip cannot be saved
  std::println(std::cout,
               "\nTest 10: SimulatedShip cannot be saved to database...");
  {
    auto base_ship = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                         .numbered(999)
                         .owned_by(2)
                         .build_in_memory();
    SimulatedShip sim{*base_ship};
    test::expect_true(sim.is_simulation());
    test::expect_throws<std::logic_error>([&]() { repo.save(sim); });
    std::println(std::cout, "  ✓ SimulatedShip rejection on save passed");
  }

  // Test 11: ShipFactory::create_from_template canonical construction
  std::println(
      std::cout,
      "\nTest 11: ShipFactory::create_from_template canonical construction...");
  {
    // 1. Standard cargo ship
    auto cargo = ShipFactory::create_from_template(
        ShipType::STYPE_CARGO, Recipient{player_t{2}, Race::leader_id});
    test::expect_true(cargo != nullptr);
    test::expect_eq(cargo->owner(), player_t{2});
    test::expect_eq(cargo->type(), ShipType::STYPE_CARGO);
    test::expect_eq(cargo->name(), "Cargo Ship");
    test::expect_true(cargo->alive());
    test::expect_true(cargo->active());
    test::expect_eq(cargo->max_crew(), 100);
    test::expect_eq(cargo->max_resource(), 1000);
    test::expect_eq(cargo->max_fuel(), 1000);
    test::expect_eq(cargo->max_destruct(), 1000);
    test::expect_true(cargo->size() > 0);
    test::expect_true(cargo->base_mass() > 0);
    test::expect_true(cargo->build_cost() > 0);

    // 2. Combat ship with primary and secondary batteries
    auto battle = ShipFactory::create_from_template(
        ShipType::STYPE_BATTLE, Recipient{player_t{1}, Race::leader_id});
    test::expect_true(battle != nullptr);
    test::expect_eq(battle->type(), ShipType::STYPE_BATTLE);
    test::expect_eq(battle->armor(), 7);
    test::expect_eq(battle->max_crew(), 30);
    test::expect_eq(battle->max_resource(), 235);
    test::expect_eq(battle->guns(), ActiveBattery::PRIMARY);
    test::expect_eq(battle->primary_battery().count(), 30);
    test::expect_eq(battle->secondary_battery().count(), 30);
    test::expect_eq(battle->secondary_battery().caliber(), guntype_t::MEDIUM);
    test::expect_eq(battle->retaliate(), 30);
    test::expect_true(ShipPersistence::to_struct(*battle).base_mass > 0.0);
    test::expect_eq(battle->complexity(),
                    ship_template(ShipType::STYPE_BATTLE).base_tech);

    // 3. Autonomous VN ship with progenitor
    auto vn = ShipFactory::create_from_template(
        ShipType::OTYPE_VN, Recipient{player_t{3}, Race::leader_id});
    test::expect_true(vn != nullptr);
    auto* vn_ptr = vn->as<VonNeumannShip>();
    test::expect_true(vn_ptr != nullptr);
    test::expect_eq(vn_ptr->owner(), player_t{3});
    test::expect_eq(vn_ptr->progenitor(), player_t{3});

    // 4. Toxic waste specialty ship
    auto tox = ShipFactory::create_from_template(
        ShipType::OTYPE_TOXWC, Recipient{player_t{1}, Race::leader_id});
    test::expect_true(tox != nullptr);
    test::expect_true(tox->as<ToxicWasteShip>() != nullptr);
    test::expect_eq(tox->speed(),
                    ship_template(ShipType::OTYPE_TOXWC).base_speed);
    test::expect_eq(tox->max_speed(),
                    ship_template(ShipType::OTYPE_TOXWC).base_speed);

    std::println(
        std::cout,
        "  ✓ ShipFactory::create_from_template canonical construction passed");
  }

  // Test 12: Tagged location/destination JSON round-trip and legacy omission
  std::println(
      std::cout,
      "\nTest 12: Tagged location/destination JSON round-trip and queries...");
  {
    auto deep_space = TestShipBuilder(ShipType::STYPE_EXPLORER)
                          .numbered(50)
                          .owned_by(1)
                          .in_deep_space()
                          .build_in_memory();
    test::expect_true(repo.save(*deep_space));

    auto raw_deep = test::require_value(store.retrieve("tbl_ship", 50));
    test::expect_contains(
        raw_deep,
        R"("location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"none"}})");
    for (std::string_view legacy_key :
         {R"("storbits":)", R"("pnumorbits":)", R"("whatorbits":)",
          R"("whatdest":)", R"("deststar":)", R"("destpnum":)",
          R"("destshipno":)", R"("dock_state":)", R"("destination":)",
          R"("navigate":)"}) {
      test::expect_false(raw_deep.contains(legacy_key));
    }

    auto loaded_deep = repo.find_ship(50);
    test::expect_ne(loaded_deep, nullptr);
    test::expect_true(loaded_deep->location() ==
                      ShipLocation{Spaceborne{DeepSpace{}}});
    test::expect_true(loaded_deep->destination() ==
                      ShipDestination{NoDestination{}});
    test::expect_eq(loaded_deep->orbited_star(), std::nullopt);
    test::expect_eq(loaded_deep->orbited_planet(), std::nullopt);

    auto star_orbiter = TestShipBuilder(ShipType::STYPE_EXPLORER)
                            .numbered(51)
                            .owned_by(1)
                            .in_star_orbit(3)
                            .build_in_memory();
    star_orbiter->set_star_destination(4);
    test::expect_true(repo.save(*star_orbiter));

    auto raw_star = test::require_value(store.retrieve("tbl_ship", 51));
    test::expect_contains(
        raw_star,
        R"("location":{"kind":"spaceborne","frame":{"kind":"in_star","star":3},"order":{"kind":"star","star":4}})");
    test::expect_false(raw_star.contains(R"("storbits":)"));
    test::expect_false(raw_star.contains(R"("pnumorbits":)"));

    auto loaded_star = repo.find_ship(51);
    test::expect_ne(loaded_star, nullptr);
    test::expect_eq(loaded_star->orbited_star(), std::optional<starnum_t>{3});
    test::expect_eq(loaded_star->orbited_planet(), std::nullopt);
    test::expect_true(loaded_star->destination() ==
                      ShipDestination{StarDestination{starnum_t{4}}});

    auto planet_orbiter = TestShipBuilder(ShipType::STYPE_EXPLORER)
                              .numbered(52)
                              .owned_by(1)
                              .in_planet_orbit(3, 2)
                              .targeting_planet(1, 2)
                              .build_in_memory();
    test::expect_true(repo.save(*planet_orbiter));
    auto raw_planet = test::require_value(store.retrieve("tbl_ship", 52));
    test::expect_contains(
        raw_planet,
        R"("location":{"kind":"spaceborne","frame":{"kind":"orbiting_planet","planet":{"star":3,"planet":2}},"order":{"kind":"planet","planet":{"star":1,"planet":2}}})");
    test::expect_false(raw_planet.contains(R"("storbits":)"));
    auto loaded_planet = repo.find_ship(52);
    test::expect_ne(loaded_planet, nullptr);
    test::expect_true(
        loaded_planet->location() ==
        ShipLocation{Spaceborne{
            .frame = OrbitingPlanet{PlanetId{starnum_t{3}, planetnum_t{2}}},
            .order =
                PlanetDestination{PlanetId{starnum_t{1}, planetnum_t{2}}}}});
    test::expect_true(loaded_planet->destination() ==
                      ShipDestination{PlanetDestination{
                          PlanetId{starnum_t{1}, planetnum_t{2}}}});

    auto chaser = TestShipBuilder(ShipType::STYPE_FIGHTER)
                      .numbered(53)
                      .owned_by(1)
                      .in_star_orbit(3)
                      .targeting_ship(51)
                      .build_in_memory();
    test::expect_true(repo.save(*chaser));
    auto raw_chaser = test::require_value(store.retrieve("tbl_ship", 53));
    test::expect_contains(
        raw_chaser,
        R"("location":{"kind":"spaceborne","frame":{"kind":"in_star","star":3},"order":{"kind":"ship","ship":51}})");
    test::expect_true(repo.find_ship(53)->destination() ==
                      ShipDestination{ShipTarget{51}});

    auto partner = TestShipBuilder(ShipType::STYPE_FIGHTER)
                       .numbered(54)
                       .owned_by(1)
                       .in_star_orbit(3)
                       .build_in_memory();
    test::expect_true(repo.save(*partner));
    chaser->moor_together(*partner);
    test::expect_true(repo.save(*chaser));
    test::expect_true(repo.save(*partner));
    auto raw_moored = test::require_value(store.retrieve("tbl_ship", 53));
    test::expect_contains(
        raw_moored,
        R"("location":{"kind":"moored","frame":{"kind":"in_star","star":3},"partner":54})");
    test::expect_not_contains(raw_moored, R"("order":)");
    test::expect_not_contains(raw_moored, R"("destination":)");
    test::expect_true(repo.find_ship(53)->location() ==
                      ShipLocation{Moored{InStar{starnum_t{3}}, 54}});

    auto lander = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                      .numbered(55)
                      .owned_by(1)
                      .landed_on(3, 2, {4, 5})
                      .build_in_memory();
    test::expect_true(repo.save(*lander));
    auto raw_landed = test::require_value(store.retrieve("tbl_ship", 55));
    test::expect_contains(
        raw_landed,
        R"("location":{"kind":"landed","planet":{"star":3,"planet":2},"sector":{"x":4,"y":5}})");
    test::expect_not_contains(raw_landed, R"("order":)");
    test::expect_not_contains(raw_landed, R"("destination":)");
    test::expect_false(raw_landed.contains(R"("storbits":)"));
    auto loaded_landed = repo.find_ship(55);
    test::expect_true(
        loaded_landed->location() ==
        ShipLocation{Landed{.planet = PlanetId{starnum_t{3}, planetnum_t{2}},
                            .sector = Coordinates{4, 5}}});
    test::expect_eq(loaded_landed->land_coords(), (Coordinates{4, 5}));

    auto berthed = TestShipBuilder(ShipType::STYPE_FIGHTER)
                       .numbered(56)
                       .owned_by(1)
                       .build_in_memory();
    berthed->dock_into_carrier(*star_orbiter);
    test::expect_true(repo.save(*berthed));
    auto raw_berthed = test::require_value(store.retrieve("tbl_ship", 56));
    test::expect_contains(raw_berthed,
                          R"("location":{"kind":"berthed","carrier":51})");
    test::expect_not_contains(raw_berthed, R"("order":)");
    test::expect_not_contains(raw_berthed, R"("destination":)");
    test::expect_false(raw_berthed.contains(R"("storbits":)"));
    test::expect_false(raw_berthed.contains(R"("pnumorbits":)"));
    auto loaded_berthed = repo.find_ship(56);
    test::expect_true(loaded_berthed->location() == ShipLocation{Berthed{51}});
    test::expect_eq(loaded_berthed->orbited_star(), std::nullopt);
    test::expect_eq(loaded_berthed->orbited_planet(), std::nullopt);

    // Nested berthed ship (57 -> 56 -> 51 at star 3) and deep-space berthed
    // ship (58 -> 50) exercise the WITH RECURSIVE CTE in find_in_star_system.
    auto nested_berthed = TestShipBuilder(ShipType::STYPE_POD)
                              .numbered(57)
                              .owned_by(1)
                              .build_in_memory();
    nested_berthed->dock_into_carrier(*berthed);
    test::expect_true(repo.save(*nested_berthed));

    auto deep_berthed = TestShipBuilder(ShipType::STYPE_POD)
                            .numbered(58)
                            .owned_by(1)
                            .build_in_memory();
    deep_berthed->dock_into_carrier(shipnum_t{50});
    test::expect_true(repo.save(*deep_berthed));

    // Separate carrier/moored/dest indexes and find_at_scope coverage
    test::expect_eq(repo.find_in_hangar(51), (std::vector<shipnum_t>{56}));
    test::expect_eq(repo.find_in_star(3), (std::vector<shipnum_t>{51, 53, 54}));
    test::expect_eq(repo.find_on_planet(PlanetId{3, 2}),
                    (std::vector<shipnum_t>{52, 55}));
    test::expect_eq(repo.find_in_star_system(3),
                    (std::vector<shipnum_t>{51, 52, 53, 54, 55, 56, 57}));
    test::expect_false(
        std::ranges::contains(repo.find_in_star_system(1), shipnum_t{56}));
    test::expect_false(
        std::ranges::contains(repo.find_in_star_system(1), shipnum_t{57}));
    test::expect_true(
        std::ranges::contains(repo.find_at_scope(ScopeLevel::LEVEL_UNIV), 50));
    test::expect_true(
        std::ranges::contains(repo.find_at_scope(ScopeLevel::LEVEL_STAR), 53));
    test::expect_true(
        std::ranges::contains(repo.find_at_scope(ScopeLevel::LEVEL_PLAN), 55));
    test::expect_true(
        std::ranges::contains(repo.find_at_scope(ScopeLevel::LEVEL_SHIP), 56));
    test::expect_true(repo.find_at_scope(static_cast<ScopeLevel>(99)).empty());
    std::println(std::cout,
                 "  ✓ Tagged location/destination JSON round-trip passed");

    // Corrupt crew_mass, carried_mass, and ShipType JSON rejection
    if (const auto valid_json = store.retrieve("tbl_ship", 51)) {
      auto corrupt_field = [&](std::string_view from, std::string_view to) {
        std::string bad_json = *valid_json;
        const auto pos = bad_json.find(from);
        test::expect_ne(pos, std::string::npos);
        bad_json.replace(pos, from.size(), to);
        test::expect_true(store.store("tbl_ship", 51, bad_json));
        test::expect_throws<std::invalid_argument>(
            [&]() { (void)repo.find_ship(51); });
      };
      corrupt_field(R"("crew_mass":0)", R"("crew_mass":-1.5)");
      corrupt_field(R"("carried_mass":0)", R"("carried_mass":-2.5)");
      const int explorer_raw = std::to_underlying(ShipType::STYPE_EXPLORER);
      const std::string explorer_type =
          std::format(R"("type":{})", explorer_raw);
      for (const std::string_view bad_type :
           {R"("type":99)", R"("type":46)", R"("type":-1)",
            R"("type":"bad")"}) {
        std::string bad_json = *valid_json;
        const auto pos = bad_json.find(explorer_type);
        test::expect_ne(pos, std::string::npos);
        bad_json.replace(pos, explorer_type.size(), bad_type);
        test::expect_throws<SqliteError>(
            [&]() { (void)store.store("tbl_ship", 51, bad_json); });
      }
      corrupt_field(std::format(R"("build_type":{})", explorer_raw),
                    R"("build_type":99)");
      test::expect_true(store.store("tbl_ship", 51, *valid_json));
      const ship_struct valid_data =
          ShipPersistence::to_struct(*repo.find_ship(51));
      for (const int raw_type : {-1, 99}) {
        ship_struct bad_data = valid_data;
        bad_data.type = static_cast<ShipType>(raw_type);
        test::expect_throws<std::invalid_argument>(
            [&]() { (void)ShipPersistence::from_struct(bad_data); });
      }

      auto unnumbered = ShipFactory::create_from_template(
          ShipType::STYPE_POD, Recipient{player_t{1}, Race::leader_id});
      test::expect_throws<std::logic_error>(
          [&]() { (void)repo.save(*unnumbered); });

      auto dead_ship = TestShipBuilder(ShipType::STYPE_POD)
                           .numbered(998)
                           .owned_by(player_t{1})
                           .build_in_memory();
      dead_ship->mark_destroyed();
      test::expect_throws<std::logic_error>(
          [&]() { (void)repo.save(*dead_ship); });

      // Non-canonical GunBattery JSON normalizes to empty on load
      std::string non_canon_json = *valid_json;
      const auto pbat = non_canon_json.find(R"("primary_battery":)");
      test::expect_ne(pbat, std::string::npos);
      const auto pbat_obj = non_canon_json.find('{', pbat);
      const auto pbat_end = non_canon_json.find('}', pbat_obj);
      non_canon_json.replace(pbat_obj, pbat_end - pbat_obj + 1,
                             R"({"count":4,"caliber":0})");
      const auto sbat = non_canon_json.find(R"("secondary_battery":)");
      test::expect_ne(sbat, std::string::npos);
      const auto sbat_obj = non_canon_json.find('{', sbat);
      const auto sbat_end = non_canon_json.find('}', sbat_obj);
      non_canon_json.replace(sbat_obj, sbat_end - sbat_obj + 1,
                             R"({"count":0,"caliber":3})");
      test::expect_true(store.store("tbl_ship", 51, non_canon_json));
      auto norm_ship = repo.find_ship(51);
      test::expect_ne(norm_ship, nullptr);
      test::expect_eq(norm_ship->primary_battery().count(), 0);
      test::expect_eq(norm_ship->primary_battery().caliber(), guntype_t::NONE);
      test::expect_eq(norm_ship->secondary_battery().count(), 0);
      test::expect_eq(norm_ship->secondary_battery().caliber(),
                      guntype_t::NONE);

      // Malformed GunBattery JSON type throws std::runtime_error on load
      std::string malformed_bat = *valid_json;
      const auto mbat = malformed_bat.find(R"("primary_battery":)");
      const auto mbat_obj = malformed_bat.find('{', mbat);
      const auto mbat_end = malformed_bat.find('}', mbat_obj);
      malformed_bat.replace(mbat_obj, mbat_end - mbat_obj + 1, "123");
      test::expect_true(store.store("tbl_ship", 51, malformed_bat));
      test::expect_throws<std::runtime_error>(
          [&]() { (void)repo.find_ship(51); });
      test::expect_true(store.store("tbl_ship", 51, *valid_json));

      // CewStrength, CewRange, charge_t, armor_t, hangar_t, and gun_count_t
      // round-trip at bounds and fail fast when out-of-range in stored JSON.
      {
        auto bounded_ship = repo.find_ship(51);
        test::expect_ne(bounded_ship, nullptr);
        bounded_ship->set_cew_strength(CewStrength::max());
        bounded_ship->set_cew_range(CewRange{1500});
        bounded_ship->install_hyperdrive();
        bounded_ship->charge_hyperdrive();
        bounded_ship->set_armor(armor_t::max());
        bounded_ship->admin_override_max_hangar(hangar_t::max());
        bounded_ship->admin_override_hangar(hangar_t{4200});
        bounded_ship->set_primary_battery(gun_count_t::max(), guntype_t::HEAVY);
        bounded_ship->set_active_battery(ActiveBattery::PRIMARY);
        bounded_ship->set_retaliate(gun_count_t{1234});
        test::expect_true(repo.save(*bounded_ship));
        const auto reloaded = repo.find_ship(51);
        test::expect_ne(reloaded, nullptr);
        test::expect_eq(reloaded->cew(), CewStrength::max());
        test::expect_eq(reloaded->cew_range(), CewRange{1500});
        test::expect_eq(reloaded->hyper_drive().charge,
                        HYPER_DRIVE_READY_CHARGE);
        test::expect_eq(reloaded->armor(), armor_t::max());
        test::expect_eq(reloaded->max_hangar(), hangar_t::max());
        test::expect_eq(reloaded->hangar(), hangar_t{4200});
        test::expect_eq(reloaded->primary_battery().count(),
                        gun_count_t::max());
        test::expect_eq(reloaded->retaliate(), gun_count_t{1234});

        const std::string bounded_json =
            test::require_value(store.retrieve("tbl_ship", 51));
        for (const auto& [needle, bad] :
             std::array<std::pair<std::string_view, std::string_view>, 12>{
                 {{R"("cew":10000)", R"("cew":10001)"},
                  {R"("cew_range":1500)", R"("cew_range":-1)"},
                  {R"("charge":1)", R"("charge":2)"},
                  {R"("armor":100)", R"("armor":101)"},
                  {R"("armor":100)", R"("armor":-1)"},
                  {R"("hangar":4200)", R"("hangar":10001)"},
                  {R"("hangar":4200)", R"("hangar":-1)"},
                  {R"("max_hangar":10000)", R"("max_hangar":10001)"},
                  {R"("count":10000)", R"("count":10001)"},
                  {R"("count":10000)", R"("count":-1)"},
                  {R"("retaliate":1234)", R"("retaliate":10001)"},
                  {R"("retaliate":1234)", R"("retaliate":-1)"}}}) {
          std::string mutated = bounded_json;
          const auto pos = mutated.find(needle);
          test::expect_ne(pos, std::string::npos);
          mutated.replace(pos, needle.size(), bad);
          test::expect_true(store.store("tbl_ship", 51, mutated));
          test::expect_throws<std::runtime_error>(
              [&]() { (void)repo.find_ship(51); });
        }
        test::expect_true(store.store("tbl_ship", 51, *valid_json));
      }

      // Invalid or omitted IDs in OrbitalFrame, FlightOrder, and ShipLocation
      // set Glaze ctx.error (surfaced as std::runtime_error, not
      // invalid_argument).
      {
        Database raw_db(":memory:");
        raw_db
            .prepare("CREATE TABLE tbl_ship(id INTEGER PRIMARY KEY, "
                     "data TEXT NOT NULL)")
            .execute();
        JsonStore raw_store(raw_db);
        ShipRepository raw_repo(raw_store);
        for (
            const std::string_view bad_loc : {
                R"({"location":{"kind":"spaceborne","frame":{"kind":"in_star","star":0},"order":{"kind":"none"}}})",
                R"({"location":{"kind":"spaceborne","frame":{"kind":"in_star"},"order":{"kind":"none"}}})",
                R"({"location":{"kind":"spaceborne","frame":{"kind":"orbiting_planet","planet":{"star":0,"planet":1}},"order":{"kind":"none"}}})",
                R"({"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"star","star":0}}})",
                R"({"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"star"}}})",
                R"({"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"planet","planet":{"star":1,"planet":0}}}})",
                R"({"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"ship","ship":0}}})",
                R"({"location":{"kind":"spaceborne","frame":{"kind":"deep_space"},"order":{"kind":"ship"}}})",
                R"({"location":{"kind":"moored","frame":{"kind":"deep_space"},"partner":0}})",
                R"({"location":{"kind":"moored","frame":{"kind":"deep_space"}}})",
                R"({"location":{"kind":"moored","frame":{"kind":"in_star","star":0},"partner":1}})",
                R"({"location":{"kind":"landed","planet":{"star":0,"planet":0},"sector":{"x":0,"y":0}}})",
                R"({"location":{"kind":"berthed","carrier":0}})",
                R"({"location":{"kind":"berthed"}})",
            }) {
          test::expect_true(
              raw_store.store("tbl_ship", 1, std::string{bad_loc}));
          test::expect_throws<std::runtime_error>(
              [&]() { (void)raw_repo.find_ship(1); });
        }
      }
    }
  }

  static_assert(!std::is_copy_constructible_v<ShipRepository>);
  static_assert(!std::is_copy_assignable_v<ShipRepository>);
  static_assert(std::is_move_constructible_v<ShipRepository>);
  static_assert(!std::is_move_assignable_v<ShipRepository>);
  static_assert(!std::is_copy_constructible_v<RaceRepository>);
  static_assert(!std::is_copy_assignable_v<RaceRepository>);
  static_assert(std::is_move_constructible_v<RaceRepository>);
  static_assert(!std::is_move_assignable_v<RaceRepository>);
  []<typename SR = ShipRepository> {
    static_assert(!requires(SR& a, SR&& b) { a = std::move(b); });
  }();

  std::println(std::cout, "\nAll ShipRepository tests passed!");
  return 0;
}
