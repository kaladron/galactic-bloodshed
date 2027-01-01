// SPDX-License-Identifier: Apache-2.0

/// \file doturn_test.cc
/// \brief Unit tests for full turn simulation execution, star stability repair,
/// and segment vs update turn execution.

import dallib;
import gb.creator;
import gb.entities;
import gb.log;
import gb.mechanics;
import gb.repositories;
import gb.services;
import gb.turn;
import test;
import std;

namespace {

Race createTestRace(player_t playernum = player_t{1}) {
  Race race = make_test_race({
      .player = playernum,
      .metabolism = 1.0,
      .birthrate = 0.1,
      .adventurism = 0.5,
      .number_sexes = 2,
      .fertilize = 10,
      .likesbest = SectorType::SEC_LAND,
  });
  for (SectorType st : all_sector_types) {
    race.set_like(st, 0.8);
  }
  race.set_like(SectorType::SEC_PLATED, 1.0);
  return race;
}

Star createTestStar(starnum_t id = 1) {
  Star star{id, "TestStar"};
  star.set_stability(50);
  star.set_nova_stage(0);
  star.set_temperature(100);
  star.set_gravity(100.0);
  star.set_planet_name(1, "TestPlanet");
  return star;
}

Planet createTestPlanet(starnum_t star_id = 1, planetnum_t pnum = 1) {
  Planet planet(PlanetId{star_id, pnum}, PlanetType::EARTH, Coordinates{5, 5});
  planet.set_system_coordinates({1000.0, 1000.0});
  planet.free_slaves();
  planet.set_toxic(0);
  planet.set_rtemp(50);
  planet.set_temp(50);
  for (player_t p : all_players()) {
    auto& col = planet.ensure_colony(p);
    col.set_tax(10);
    col.set_mob_set(0);
    col.drain_stockpile();
    col.set_autorep(0);
  }
  return planet;
}

void test_fix_stability() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);

  Star star = createTestStar();
  star.set_stability(99);

  fix_stability(em, star);
  test::expect_true(star.nova_stage() == 1 || star.stability() <= 100);

  star.set_nova_stage(15);
  fix_stability(em, star);
  test::expect_eq(star.nova_stage(), 0);
  test::expect_eq(star.stability(), 20);
}

void test_do_turn_segment_vs_update() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  ServerState state{};
  state.segments = 2;
  ServerStateRepository state_repo(store);
  state_repo.save(state);

  Universe u{};
  UniverseRepository univ_repo(store);
  univ_repo.save(u);

  Race race = createTestRace(player_t{1});
  race.set_tech(10.0);
  race.set_turn(1);
  em.create_race(race);
  em.mutate_block(1, [](Block& b) {
    b.invite(1);
    b.pledge(1);
    b.set_systems_owned(
        99);  // Should be reset to 0 and recounted to 1 on update
  });

  Star star = createTestStar(1);
  StarRepository stars(store);
  stars.save(star);

  Planet planet = createTestPlanet(1, 1);
  planet.admin_override_colony_demographics(1, {.numsectsowned = 25});
  planet.mark_explored_by(1);
  PlanetRepository planets(store);
  planets.save(planet);

  SectorMap initial_smap(planet);
  for (int y = 0; y < 5; y++) {
    for (int x = 0; x < 5; x++) {
      auto& s = initial_smap.get(Coordinates{x, y});
      s.set_coords({x, y});
      s.set_owner(1);
      s.set_popn_exact(100);
      s.set_efficiency_bounded(50);
      s.set_fert(50);
      s.set_resource(10);
      s.set_condition(SectorType::SEC_LAND);
    }
  }
  SectorRepository sectors(store);
  sectors.save_map(initial_smap);

  NullSessionRegistry session_registry;

  // 1. Run a segment turn (TurnStepKind::Segment)
  do_turn(em, session_registry, TurnStepKind::Segment);

  const auto* race_after_segment = em.peek_race(player_t{1});
  test::expect_ne(race_after_segment, nullptr);
  test::expect_eq(race_after_segment->turn(), 1);

  // 2. Run a full update turn (TurnStepKind::Update)
  do_turn(em, session_registry, TurnStepKind::Update);

  const auto* race_after_update = em.peek_race(player_t{1});
  test::expect_ne(race_after_update, nullptr);
  test::expect_eq(race_after_update->turn(), 2);

  // Verify block systems_owned was zeroed before star counting, recounted to 1,
  // converted to 10 VPs, and aggregated current-turn power stats
  const auto* block_after_update = em.peek_block(1);
  test::expect_ne(block_after_update, nullptr);
  test::expect_eq(block_after_update->systems_owned(), 1U);
  test::expect_eq(block_after_update->VPs(), 10U);
  test::expect_gt(block_after_update->popn(), 0U);
}

void test_do_turn_market_and_maintenance() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Universe u{};
  UniverseRepository univ_repo(store);
  univ_repo.save(u);

  Race race1 = createTestRace(player_t{1});
  race1.leader().set_money(1000);
  Race race2 = createTestRace(player_t{2});
  race2.leader().set_money(2000);
  em.create_race(race1);
  em.create_race(race2);

  Star star1 = createTestStar(starnum_t{1});
  Star star2 = createTestStar(starnum_t{2});
  StarRepository star_repo(store);
  star_repo.save(star1);
  star_repo.save(star2);

  Planet planet1 = createTestPlanet(starnum_t{1}, planetnum_t{1});
  Planet planet2 = createTestPlanet(starnum_t{2}, planetnum_t{1});
  PlanetRepository planet_repo(store);
  planet_repo.save(planet1);
  planet_repo.save(planet2);

  SectorMap smap1(planet1);
  SectorMap smap2(planet2);
  SectorRepository sector_repo(store);
  sector_repo.save_map(smap1);
  sector_repo.save_map(smap2);

  // Post a commodity lot: Seller 1, Bidder 2
  Commod commod{1,   player_t{1},       governor_t{1}, CommodType::RESOURCE,
                100, PlanetTarget{1, 1}};
  commod.place_bid(
      MarketBid{player_t{2}, governor_t{1}, 500, PlanetTarget{2, 1}});
  CommodRepository commod_repo(store);
  commod_repo.save(commod);

  NullSessionRegistry session_registry;

  // Run update turn
  do_turn(em, session_registry, TurnStepKind::Update);

  // First turn delivered lot
  const auto* c1 = em.peek_commod(1);
  test::expect_ne(c1, nullptr);
  test::expect_true(c1->deliver());

  // Second turn processes trade
  do_turn(em, session_registry, TurnStepKind::Update);

  // Commod lot should be deleted after successful purchase
  test::expect_throws<EntityNotFoundError>([&]() { em.peek_commod(1); });

  // Seller 1 gained money
  const auto* seller = em.peek_race(player_t{1});
  test::expect_gt(seller->leader().money(), 1000);

  // Bidder 2 received resources on planet2
  const auto& p2_after = *em.peek_planet(starnum_t{2}, planetnum_t{1});
  test::expect_eq(p2_after.colony(2).commodity(CommodType::RESOURCE), 100);
}

void test_do_turn_victory_scores_and_discoveries() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Universe u{};
  UniverseRepository univ_repo(store);
  univ_repo.save(u);

  Race race = createTestRace(player_t{1});
  race.set_tech(49.5);  // Just below TECH_HYPER_DRIVE (50.0)
  race.set_iq(100);     // Will gain +1.0 tech during turn
  race.leader().set_money(500000);
  em.create_race(race);

  Star star = createTestStar(starnum_t{1});
  StarRepository star_repo(store);
  star_repo.save(star);

  Planet planet = createTestPlanet(starnum_t{1}, planetnum_t{1});
  planet.admin_override_colony_demographics(1, {.numsectsowned = 5});
  auto& col = planet.ensure_colony(1);
  col.set_explored(true);
  col.deposit(CommodType::RESOURCE, 100000);
  PlanetRepository planet_repo(store);
  planet_repo.save(planet);

  SectorMap smap(planet);
  SectorRepository sector_repo(store);
  sector_repo.save_map(smap);

  NullSessionRegistry session_registry;

  // Run full update turn
  do_turn(em, session_registry, TurnStepKind::Update);

  const auto* race_after = em.peek_race(player_t{1});
  test::expect_ne(race_after, nullptr);
  // Tech increased
  test::expect_ge(race_after->tech(), 20.0);
  // Discovered Hyperdrive
  test::expect_true(race_after->discoveries().hyperdrive);
  // Victory score calculated
  test::expect_gt(race_after->victory_score(), 0);
}

void test_do_turn_victory_scores_with_derelict_and_multiple_players() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Universe u{};
  UniverseRepository univ_repo(store);
  univ_repo.save(u);

  Race race1 = createTestRace(player_t{1});
  race1.set_morale(100);
  race1.leader().set_money(1000);
  race1.appoint_governor(2, {.money = 500});
  em.create_race(race1);

  Race race2 = createTestRace(player_t{2});
  race2.set_morale(100);
  race2.leader().set_money(2000);
  em.create_race(race2);

  Star star = createTestStar(starnum_t{1});
  StarRepository star_repo(store);
  star_repo.save(star);

  Planet planet = createTestPlanet(starnum_t{1}, planetnum_t{1});
  planet.admin_override_colony_demographics(1, {.numsectsowned = 10});
  auto& col1 = planet.ensure_colony(1);
  col1.set_explored(true);
  col1.deposit(CommodType::RESOURCE, 50000);
  planet.admin_override_colony_demographics(2, {.numsectsowned = 5});
  auto& col2 = planet.ensure_colony(2);
  col2.set_explored(true);
  col2.deposit(CommodType::RESOURCE, 50000);
  PlanetRepository planet_repo(store);
  planet_repo.save(planet);

  SectorMap smap(planet);
  SectorRepository sector_repo(store);
  sector_repo.save_map(smap);

  ShipRepository ship_repo(store);

  // Player 1 ship
  ship_repo.save(*TestShipBuilder(ShipType::STYPE_SHUTTLE)
                      .numbered(1)
                      .owned_by(1)
                      .with_tech(10.0)
                      .with_size(10)
                      .with_max_resource(100)
                      .with_resource(100)
                      .build_in_memory());

  NullSessionRegistry session_registry;

  // Run full update turn
  do_turn(em, session_registry, TurnStepKind::Update);

  const auto* r1_after = em.peek_race(player_t{1});
  const auto* r2_after = em.peek_race(player_t{2});
  test::expect_ne(r1_after, nullptr);
  test::expect_ne(r2_after, nullptr);
  test::expect_gt(r1_after->victory_score(), 0);
  test::expect_gt(r2_after->victory_score(), 0);
}

void test_planet_deposit_commodity() {
  Planet planet(PlanetId{1, 1}, PlanetType::EARTH, Coordinates{5, 5});
  const player_t p{1};

  planet.deposit_commodity(CommodType::RESOURCE, 150, p);
  test::expect_eq(planet.colony(p).commodity(CommodType::RESOURCE), 150);

  planet.deposit_commodity(CommodType::FUEL, 80, p);
  test::expect_eq(planet.colony(p).commodity(CommodType::FUEL), 80);

  planet.deposit_commodity(CommodType::DESTRUCT, 45, p);
  test::expect_eq(planet.colony(p).commodity(CommodType::DESTRUCT), 45);

  planet.deposit_commodity(CommodType::CRYSTAL, 10, p);
  test::expect_eq(planet.colony(p).commodity(CommodType::CRYSTAL), 10);
}

void test_process_market_transactions_isolated() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race1 = createTestRace(player_t{1});
  race1.leader().set_money(500);
  Race race2 = createTestRace(player_t{2});
  race2.leader().set_money(1000);
  RaceRepository race_repo(store);
  race_repo.save(race1);
  race_repo.save(race2);

  Star star1 = createTestStar(starnum_t{1});
  Star star2 = createTestStar(starnum_t{2});
  star2.set_coordinates({50000.0, 0.0});
  StarRepository star_repo(store);
  star_repo.save(star1);
  star_repo.save(star2);

  Planet planet1 = createTestPlanet(starnum_t{1}, planetnum_t{1});
  Planet planet2 = createTestPlanet(starnum_t{2}, planetnum_t{1});
  PlanetRepository planet_repo(store);
  planet_repo.save(planet1);
  planet_repo.save(planet2);

  CommodRepository commod_repo(store);

  // 1. Undelivered lot: delivery flag is updated to true on first pass
  Commod lot1{1,  player_t{1},       governor_t{1}, CommodType::FUEL,
              50, PlanetTarget{1, 1}};
  lot1.place_bid(
      MarketBid{player_t{2}, governor_t{1}, 200, PlanetTarget{2, 1}});
  commod_repo.save(lot1);

  process_market_transactions(em);
  const auto* lot1_after = em.peek_commod(1);
  test::expect_ne(lot1_after, nullptr);
  test::expect_true(lot1_after->deliver());

  // 2. Insufficient buyer funds: bid exceeds money -> bid is cleared
  lot1_after = nullptr;
  em.mutate_commod(1, [](Commod& c) {
    // Bidder only has 1000
    c.place_bid(
        MarketBid{player_t{2}, governor_t{1}, 5000, PlanetTarget{2, 1}});
  });

  process_market_transactions(em);
  const auto* lot1_cleared = em.peek_commod(1);
  test::expect_ne(lot1_cleared, nullptr);
  test::expect_eq(lot1_cleared->bid(), 0);
  test::expect_false(lot1_cleared->active_bid().has_value());

  // 3. Unbid deliverable lot stays on market untouched while valid bid settles
  Commod unbid_lot{2,  player_t{1},       governor_t{1}, CommodType::RESOURCE,
                   25, PlanetTarget{1, 1}};
  unbid_lot.mark_ready_for_delivery();
  commod_repo.save(unbid_lot);

  em.mutate_commod(1, [](Commod& c) {
    c.place_bid(MarketBid{player_t{2}, governor_t{1}, 300, PlanetTarget{2, 1}});
  });

  process_market_transactions(em);

  // Lot 1 deleted; unbid lot 2 remains intact
  test::expect_throws<EntityNotFoundError>([&]() { em.peek_commod(1); });
  test::expect_false(em.peek_commod(2)->has_bid());

  // Seller received payment
  const auto* seller = em.peek_race(player_t{1});
  test::expect_eq(seller->leader().money(), 800);  // 500 + 300

  // Buyer charged bid + freight, and received fuel on destination planet
  const auto* buyer = em.peek_race(player_t{2});
  test::expect_lt(buyer->leader().money(), 700);  // 1000 - 300 - shipping_cost
  const auto& dest_planet = *em.peek_planet(starnum_t{2}, planetnum_t{1});
  test::expect_eq(dest_planet.colony(2).commodity(CommodType::FUEL), 50);

  // 4. 64-bit saturation on seller money/profit_market and buyer cost_market
  constexpr money_t max_money = std::numeric_limits<money_t>::max();
  em.mutate_race(player_t{1}, [](Race& r) {
    r.leader().set_money(max_money - 10);
    r.leader().record_market_profit(max_money - 10);
  });
  em.mutate_race(player_t{2}, [](Race& r) {
    r.leader().set_money(max_money);
    r.leader().record_market_cost(max_money - 10);
  });
  em.mutate_commod(2, [](Commod& c) {
    c.place_bid(
        MarketBid{player_t{2}, governor_t{1}, 1000, PlanetTarget{2, 1}});
  });
  process_market_transactions(em);
  test::expect_eq(em.peek_race(player_t{1})->leader().money(), max_money);
  test::expect_eq(em.peek_race(player_t{1})->leader().profit_market(),
                  max_money);
  test::expect_eq(em.peek_race(player_t{2})->leader().cost_market(), max_money);
}

void test_compute_governed_status() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{1});
  RaceRepository race_repo(store);
  race_repo.save(race);

  Star star = createTestStar(starnum_t{1});
  StarRepository star_repo(store);
  star_repo.save(star);

  Planet planet = createTestPlanet(starnum_t{1}, planetnum_t{1});
  PlanetRepository planet_repo(store);
  planet_repo.save(planet);

  // Case 1: No Gov_ship
  race.clear_gov_ship();
  test::expect_false(compute_governed_status(race, em));

  // Case 2: Ship exists and is alive but undocked
  ShipRepository ship_repo(store);
  ship_repo.save(*TestShipBuilder(ShipType::OTYPE_GOV)
                      .numbered(1)
                      .owned_by(1)
                      .in_planet_orbit(1, 1)
                      .build_in_memory());
  race.set_gov_ship(1);
  test::expect_false(compute_governed_status(race, em));

  // Case 4: Ship alive and docked at planet
  em.mutate_ship(1, [](Ship& s) { s.place_on_planet(PlanetId{1, 1}, {0, 0}); });
  test::expect_true(compute_governed_status(race, em));

  // Case 5: Ship docked at habitat orbiting planet or star
  ship_repo.save(*TestShipBuilder(ShipType::STYPE_HABITAT)
                      .numbered(2)
                      .owned_by(1)
                      .in_planet_orbit(1, 1)
                      .build_in_memory());

  em.mutate_ship(1, [](Ship& s) { s.dock_into_carrier(2); });
  test::expect_true(compute_governed_status(race, em));
}

void test_action_points_computation_and_distribution() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{1});
  race.set_planet_points(50);
  RaceRepository race_repo(store);
  race_repo.save(race);

  Star star = createTestStar(starnum_t{1});
  StarRepository star_repo(store);
  star_repo.save(star);

  Planet planet = createTestPlanet(starnum_t{1}, planetnum_t{1});
  PlanetRepository planet_repo(store);
  planet_repo.save(planet);

  // 1. Ungoverned race: APs reduced by 20x (clamped only after dividing by 20)
  ap_t ungoverned_ap = compute_star_action_points(10, 10000, race, em);
  test::expect_ge(ungoverned_ap, 0);
  const ap_t ungoverned_huge =
      compute_star_action_points(3000, 10000, race, em);
  test::expect_ge(ungoverned_huge, 15);

  // 2. Setup governed ship
  ShipRepository ship_repo(store);
  ship_repo.save(*TestShipBuilder(ShipType::OTYPE_GOV)
                      .numbered(1)
                      .owned_by(1)
                      .landed_on(1, 1, Coordinates{0, 0})
                      .build_in_memory());
  race.set_gov_ship(1);

  ap_t governed_ap = compute_star_action_points(10, 10000, race, em);
  test::expect_gt(governed_ap, ungoverned_ap);
  test::expect_eq(compute_star_action_points(3000, 10000, race, em), LIMIT_APs);

  // 3. Universe Action Point Distribution
  Universe u{};
  u.set_AP(1, 100);
  UniverseRepository univ_repo(store);
  univ_repo.save(u);

  race_repo.save(race);

  distribute_universe_action_points(em);

  const auto* u_after = em.peek_universe();
  test::expect_ne(u_after, nullptr);
  test::expect_eq(u_after->get_AP(1), 150);  // 100 + 50
}

void test_output_ground_attacks() {
  seed_rand(42);
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race1 = createTestRace(player_t{1});
  Race race2 = createTestRace(player_t{2});
  RaceRepository race_repo(store);
  race_repo.save(race1);
  race_repo.save(race2);

  Star star = createTestStar(starnum_t{1});
  StarRepository star_repo(store);
  star_repo.save(star);

  Universe u{};
  UniverseRepository univ_repo(store);
  univ_repo.save(u);

  em.mutate_star(1, [](Star& s) { s.record_ground_assault(1, 2, 3); });
  test::expect_eq(em.peek_star(1)->ground_assault_count(1, 2), 3U);

  output_ground_attacks(em);

  test::expect_eq(em.peek_star(1)->ground_assault_count(1, 2), 0U);
}

void test_race_turn_accounting_and_maintenance() {
  Race race = createTestRace(player_t{1});
  race.set_controlled_planets(5);
  race.set_planet_points(20);
  race.leader().record_maintenance(100);
  race.leader().record_tax_income(50);
  race.leader().record_market_cost(30);
  race.leader().record_market_profit(40);
  race.leader().record_tech_cost(10);
  race.leader().set_money(500);
  race.set_morale(80);

  // 1. Reset turn accounting
  race.reset_turn_accounting();
  test::expect_eq(race.controlled_planets(), 0);
  test::expect_eq(race.planet_points(), 0);
  test::expect_eq(race.leader().maintain(), 0);
  test::expect_eq(race.leader().income(), 0);
  test::expect_eq(race.leader().cost_market(), 0);
  test::expect_eq(race.leader().profit_market(), 0);
  test::expect_eq(race.leader().cost_tech(), 0);

  // 2. Deduct maintenance with sufficient funds
  race.leader().set_money(500);
  race.deduct_maintenance(Race::leader_id, 200);
  test::expect_eq(race.leader().money(), 300);
  test::expect_eq(race.morale(), 80);

  // 3. Deduct maintenance with deficit: deducts remaining money and subtracts
  // 1 morale per 10 deficit across unbounded signed morale
  race.deduct_maintenance(Race::leader_id,
                          500);  // Deficit of 200 -> penalty of 20
  test::expect_eq(race.leader().money(), 0);
  test::expect_eq(race.morale(), 60);

  // Large deficit lowers morale below 0 without artificial [0, 100] clamping
  race.deduct_maintenance(Race::leader_id,
                          10000);  // Deficit of 10000 -> penalty of 1000
  test::expect_eq(race.morale(), -940);

  // High morale (> 100), negative morale, > 10 * INT_MAX deficits, and extreme
  // 64-bit deficits behave monotonically and saturate at LONG_MIN
  race.set_morale(5000);
  race.deduct_maintenance(Race::leader_id, 20);
  test::expect_eq(race.morale(), 4998);
  race.set_morale(-200);
  race.deduct_maintenance(Race::leader_id, 20);
  test::expect_eq(race.morale(), -202);
  race.deduct_maintenance(Race::leader_id, 30'000'000'000LL);
  test::expect_eq(race.morale(), -3'000'000'202L);
  race.set_morale(std::numeric_limits<decltype(race.morale())>::min() + 50);
  race.deduct_maintenance(Race::leader_id, std::numeric_limits<money_t>::max());
  test::expect_eq(race.morale(),
                  std::numeric_limits<decltype(race.morale())>::min());

  // 4. Collective Intelligence IQ scaling
  race.set_collective_iq(true);
  race.set_iq_limit(200);
  race.update_collective_intelligence(50000);
  test::expect_gt(race.iq(), 0);
  test::expect_le(race.iq(), race.iq_limit());
}

void test_update_von_neumann_target() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race1 = createTestRace(player_t{1});
  Race race2 = createTestRace(player_t{2});
  RaceRepository race_repo(store);
  race_repo.save(race1);
  race_repo.save(race2);

  Universe u{};
  UniverseRepository univ_repo(store);
  univ_repo.save(u);

  // When no VN machines have been destroyed, most_mad remains std::nullopt
  TurnStats stats{};
  update_von_neumann_target(em, stats);
  test::expect_eq(stats.VN_brain.total_mad, 0U);
  test::expect_eq(stats.VN_brain.most_mad, std::nullopt);

  em.mutate_universe([](Universe& univ) {
    univ.set_vn_hits(1, 10);
    univ.set_vn_hits(2, 25);
  });
  update_von_neumann_target(em, stats);

  test::expect_eq(stats.VN_brain.total_mad, 35U);
  test::expect_eq(stats.VN_brain.most_mad, player_t{2});
}

void test_check_technological_discoveries() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race = createTestRace(player_t{1});
  race.set_tech(
      160.0);  // Qualifies for HYPERDRIVE (50), LASER (100), CEW (150)
  RaceRepository race_repo(store);
  race_repo.save(race);

  check_technological_discoveries(em, race);

  test::expect_true(race.discoveries().hyperdrive);
  test::expect_true(race.discoveries().laser);
  test::expect_true(race.discoveries().cew);
  test::expect_true(race.discoveries().vn);
  test::expect_true(race.discoveries().crystal);
  test::expect_false(race.discoveries().avpm);  // TECH_AVPM = 250
  test::expect_false(
      race.discoveries().tractor_beam);  // TECH_TRACTOR_BEAM = 999
}

void test_calculate_victory_scores_isolated() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race1 = createTestRace(player_t{1});
  race1.set_morale(100);
  race1.leader().set_money(1000);
  RaceRepository race_repo(store);
  race_repo.save(race1);

  Universe u{};
  UniverseRepository univ_repo(store);
  univ_repo.save(u);

  Star star = createTestStar(starnum_t{1});
  StarRepository star_repo(store);
  star_repo.save(star);

  Planet planet = createTestPlanet(starnum_t{1}, planetnum_t{1});
  planet.admin_override_colony_demographics(1, {.numsectsowned = 10});
  auto& col = planet.ensure_colony(1);
  col.set_explored(true);
  col.deposit_stockpile({.resources = 100, .fuel = 50});
  PlanetRepository planet_repo(store);
  planet_repo.save(planet);

  calculate_victory_scores(em);

  const auto* race_after = em.peek_race(player_t{1});
  test::expect_ne(race_after, nullptr);
  test::expect_gt(race_after->victory_score(), 0UL);
}

void test_do_update_voting_reset_and_scheduling() {
  Database db(":memory:");
  initialize_schema(db);
  EntityManager em(db);
  JsonStore store(db);

  Race race1 = createTestRace(player_t{1});
  race1.set_vote(true);  // Voted 'go'
  Race race2 = createTestRace(player_t{2});
  race2.set_vote(true);  // Voted 'go'
  em.create_race(race1);
  em.create_race(race2);

  Universe u{};
  UniverseRepository univ_repo(store);
  univ_repo.save(u);

  ServerState sstate{};
  sstate.segments = 1;
  sstate.update_time_minutes = 60;
  ServerStateRepository state_repo(store);
  state_repo.save(sstate);

  auto& registry = get_test_session_registry();

  // Execute full turn update
  do_update(em, registry, TurnTrigger::Forced);

  // Verify that all races have their votes reset to false (wait) and persisted
  const auto* r1 = em.peek_race(player_t{1});
  const auto* r2 = em.peek_race(player_t{2});
  test::expect_ne(r1, nullptr);
  test::expect_ne(r2, nullptr);
  test::expect_false(r1->votes());
  test::expect_false(r2->votes());

  // Verify ServerState schedule lines updated
  const auto* updated_state = em.peek_server_state();
  test::expect_ne(updated_state, nullptr);
  test::expect_gt(updated_state->nupdates_done, 0U);
  test::expect_false(updated_state->update_line().empty());
}

void test_handle_victory_disabled() {
  TestContext ctx;
  const auto races = ctx.with_races();

  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.set_victory_turns(VICTORY_UPDATES + 1);
  });

  // Victory disabled (false) -> no game over, empty result, no telegrams
  auto result = handle_victory(ctx.em, false);
  test::expect_false(result.game_over);
  test::expect_true(result.big_winners.empty());
  test::expect_true(result.lesser_winners.empty());
  test::expect_false(ctx.em.has_telegrams(races.empire, Race::leader_id));
}

void test_handle_victory_single_winner() {
  TestContext ctx;
  const auto races = ctx.with_races();

  ctx.em.mutate_race(races.newcomer, [](Race& race) {
    race.set_name("GloriousEmpire");
    race.set_victory_turns(VICTORY_UPDATES);
  });
  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.set_name("OtherEmpire");
    race.set_victory_turns(0);
  });

  auto result = handle_victory(ctx.em, true);
  test::expect_true(result.game_over);
  test::expect_eq(result.big_winners.size(), 1U);
  test::expect_true(result.big_winners.contains(races.newcomer));
  test::expect_true(result.lesser_winners.empty());

  // Mortal players receive victory broadcast telegrams
  test::expect_true(ctx.em.has_telegrams(races.newcomer, Race::leader_id));
  test::expect_true(ctx.em.has_telegrams(races.empire, Race::leader_id));

  auto tele1 = ctx.em.get_telegrams(races.newcomer, Race::leader_id);
  test::expect_eq(tele1.size(), 1U);
  test::expect_contains(tele1[0].message,
                        "This game of Galactic Bloodshed is now *over*");
  test::expect_contains(tele1[0].message,
                        "The big winner is\n*** [ 2] GloriousEmpire");
  test::expect_false(tele1[0].message.contains("Lesser winners:"));
}

void test_handle_victory_multiple_winners_and_lesser_winners() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // with_galaxy() provisions 6 non-asteroid planets across Sol, Vega, Antares.
  // VICTORY_PERCENT is 10, so std::max(1, 6 * 10 / 100) = 1 planet threshold
  // for lesser winner. Newcomers & Imperium are big winners (victory_turns >=
  // VICTORY_UPDATES)
  ctx.em.mutate_race(races.newcomer, [](Race& race) {
    race.set_name("EmpireAlpha");
    race.set_victory_turns(VICTORY_UPDATES);
  });
  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.set_name("EmpireBeta");
    race.set_victory_turns(VICTORY_UPDATES);
  });

  // Nomads (player 3) is lesser winner (controlled_planets >= 1, but
  // victory_turns < VICTORY_UPDATES)
  ctx.em.mutate_race(races.nomad, [](Race& race) {
    race.set_name("EmpireGamma");
    race.set_controlled_planets(1);
    race.set_victory_turns(1);
  });

  auto result = handle_victory(ctx.em, true);
  test::expect_true(result.game_over);
  test::expect_eq(result.big_winners.size(), 2U);
  test::expect_true(result.big_winners.contains(races.newcomer));
  test::expect_true(result.big_winners.contains(races.empire));
  test::expect_eq(result.lesser_winners.size(), 1U);
  test::expect_true(result.lesser_winners.contains(races.nomad));

  auto tele3 = ctx.em.get_telegrams(races.nomad, Race::leader_id);
  test::expect_eq(tele3.size(), 1U);
  test::expect_contains(tele3[0].message, "The big winners are\n");
  test::expect_contains(tele3[0].message, "EmpireAlpha");
  test::expect_contains(tele3[0].message, "EmpireBeta");
  test::expect_contains(tele3[0].message,
                        "Lesser winners:\n+++ [ 3] EmpireGamma");
}

void test_calculate_victory_scores_large_accumulation() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Test 64-bit integer overflow protection:
  // Accumulate huge money and resources that exceed 32-bit INT_MAX
  // (2,147,483,647)
  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.set_morale(100);
    // 3 billion in treasury across governors
    race.leader().set_money(3'000'000'000LL);
  });

  ctx.em.mutate_planet(starnum_t{1}, planetnum_t{1}, [&](Planet& planet) {
    planet.admin_override_colony_demographics(races.empire,
                                              {.numsectsowned = 500});
    auto& col = planet.ensure_colony(races.empire);
    col.set_explored(true);
    // 3 billion resources on planet (with_races seeded 1,000 initially)
    col.drain_stockpile();
    col.deposit_stockpile({
        .resources = 3'000'000'000LL,
        .destruct = 500'000'000LL,
        .fuel = 100'000'000,
    });
  });

  calculate_victory_scores(ctx.em);

  const auto* race_after = ctx.em.peek_race(races.empire);
  test::expect_ne(race_after, nullptr);
  // (VICT_RES * (3B + 0.5B) + VICT_MONEY * 3B + ...) / VICT_DIVISOR
  // > 0 and no negative integer overflow
  test::expect_gt(race_after->victory_score(), 0LL);
  // Specifically: 3.5B res + 3B money = 6.5B raw, divided by 10000 = ~650,000
  // victory score
  test::expect_ge(race_after->victory_score(), 600'000LL);

  // Accumulating near INT64_MAX across multiple planets does not overflow
  const resource_t max_res = std::numeric_limits<resource_t>::max();
  ctx.em.mutate_race(races.empire, [](Race& race) {
    race.leader().set_money(std::numeric_limits<money_t>::max());
  });
  for (const planetnum_t pnum : {planetnum_t{1}, planetnum_t{2}}) {
    ctx.em.mutate_planet(starnum_t{1}, pnum, [&](Planet& planet) {
      auto& col = planet.ensure_colony(races.empire);
      col.set_explored(true);
      col.drain_stockpile();
      col.deposit_stockpile({.resources = max_res, .destruct = max_res});
    });
  }
  calculate_victory_scores(ctx.em);
  test::expect_gt(ctx.em.peek_race(races.empire)->victory_score(), 0LL);

  // Huge fleet tech saturates cleanly to INT64_MAX without float-cast-overflow
  const shipnum_t high_tech = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                  .owned_by(races.empire)
                                  .build();
  ctx.em.mutate_ship(high_tech, [](Ship& s) { s.set_tech(1e25); });
  calculate_victory_scores(ctx.em);
  test::expect_eq(ctx.em.peek_race(races.empire)->victory_score(),
                  std::numeric_limits<victory_score_t>::max());
}

void test_schedule_calculation_pure() {
  // 0. ServerState segment predicates (consteval + runtime MC/DC)
  static_assert(!ServerState{.segments = 1, .nsegments_done = 0}
                     .has_remaining_segments());
  static_assert(!ServerState{.segments = 1, .nsegments_done = 1}
                     .has_remaining_segments());
  static_assert(
      ServerState{.segments = 3, .nsegments_done = 1}.has_remaining_segments());
  static_assert(!ServerState{.segments = 3, .nsegments_done = 3}
                     .has_remaining_segments());
  static_assert(
      ServerState{.segments = 1, .nsegments_done = 0}.next_segment_number() ==
      1);
  static_assert(
      ServerState{.segments = 3, .nsegments_done = 1}.next_segment_number() ==
      2);
  static_assert(
      ServerState{.segments = 3, .nsegments_done = 3}.next_segment_number() ==
      1);
  test::expect_false(
      ServerState{.segments = 1, .nsegments_done = 0}.has_remaining_segments());
  test::expect_true(
      ServerState{.segments = 3, .nsegments_done = 1}.has_remaining_segments());
  test::expect_false(
      ServerState{.segments = 3, .nsegments_done = 3}.has_remaining_segments());

  ServerState state{};
  state.segments = 4;
  state.update_time_minutes =
      60;  // 3600 seconds total -> 900 seconds per segment
  state.next_update_time = 10'000;
  state.next_segment_time = 9'100;
  state.nsegments_done = 2;

  // 1. Normal Update Schedule (Scheduled)
  // next_update_time becomes 10000 + 3600 = 13600
  // next_segment_time becomes next_update_time (10000) + 3600 / 4 = 10900
  // nsegments_done becomes 1
  auto upd = compute_update_schedule(state, /*current_time=*/9'900,
                                     TurnTrigger::Scheduled);
  test::expect_eq(upd.next_update_time, 13'600);
  test::expect_eq(upd.next_segment_time, 10'900);
  test::expect_eq(upd.nsegments_done, 1U);

  // 2. Forced Update Schedule (Forced)
  // based on current_time = 9900
  // next_update_time becomes 9900 + 3600 = 13500
  // next_segment_time becomes 9900 + 900 = 10800
  // nsegments_done becomes 1
  auto forced_upd = compute_update_schedule(state, /*current_time=*/9'900,
                                            TurnTrigger::Forced);
  test::expect_eq(forced_upd.next_update_time, 13'500);
  test::expect_eq(forced_upd.next_segment_time, 10'800);
  test::expect_eq(forced_upd.nsegments_done, 1U);

  // 3. Single-Segment Game (segments = 1) -> movement segments disabled
  ServerState single_seg_state{};
  single_seg_state.segments = 1;
  single_seg_state.update_time_minutes = 60;
  single_seg_state.next_update_time = 15'000;
  auto single_upd = compute_update_schedule(
      single_seg_state, /*current_time=*/10'000, TurnTrigger::Forced);
  test::expect_eq(single_upd.next_segment_time, 10'000 + (144 * 3600));
  test::expect_eq(single_upd.nsegments_done, 1U);

  // 4. Normal Segment Cadence (Scheduled)
  // next_segment_time advances by 3600 / 4 = 900: 9100 + 900 = 10000
  // nsegments_done increments from 2 to 3
  // next_update_time preserved as 10000
  auto seg = compute_segment_schedule(state, /*current_time=*/9'200,
                                      TurnTrigger::Scheduled);
  test::expect_eq(seg.next_segment_time, 10'000);
  test::expect_eq(seg.nsegments_done, 3U);
  test::expect_eq(seg.next_update_time, 10'000);

  // 4b. Scheduled ignores target_segment; final segment aligns to update time
  state.nsegments_done = 3;
  auto sched_final = compute_segment_schedule(
      state, /*current_time=*/9'200, TurnTrigger::Scheduled, segments_t{2});
  test::expect_eq(sched_final.nsegments_done, 4U);
  test::expect_eq(sched_final.next_segment_time, 10'000);
  test::expect_eq(sched_final.next_update_time, 10'000);

  // 5. Forced Segment with specific target_segment = 2
  // next_segment_time becomes current_time + 900 = 9200 + 900 = 10100
  // nsegments_done becomes 2
  // next_update_time = current_time + (3600 * (4 - 2 + 1)) / 4 = 11900
  state.nsegments_done = 2;
  auto override_seg = compute_segment_schedule(
      state, /*current_time=*/9'200, TurnTrigger::Forced, segments_t{2});
  test::expect_eq(override_seg.next_segment_time, 10'100);
  test::expect_eq(override_seg.nsegments_done, 2U);
  test::expect_eq(override_seg.next_update_time, 11'900);

  // 5b. Bare @@segment (no target or target 0) never pushes next_segment_time
  // past next_update_time (neither mid-cycle nor when nsegments_done == segs)
  auto mid_clamped = compute_segment_schedule(
      state, /*current_time=*/9'500, TurnTrigger::Forced, segments_t{0});
  test::expect_eq(mid_clamped.nsegments_done, 3U);
  test::expect_eq(mid_clamped.next_segment_time, 10'000);
  test::expect_eq(mid_clamped.next_update_time, 10'000);

  state.nsegments_done = 4;
  auto clamped_inc = compute_segment_schedule(state, /*current_time=*/9'200,
                                              TurnTrigger::Forced);
  test::expect_eq(clamped_inc.nsegments_done, 4U);
  test::expect_eq(clamped_inc.next_segment_time, 10'000);
  test::expect_eq(clamped_inc.next_update_time, 10'000);

  ServerState unanchored{};
  unanchored.segments = 4;
  unanchored.update_time_minutes = 60;
  unanchored.nsegments_done = 1;
  auto unanchored_seg = compute_segment_schedule(
      unanchored, /*current_time=*/9'200, TurnTrigger::Forced);
  test::expect_eq(unanchored_seg.next_segment_time, 10'100);

  auto clamped_target = compute_segment_schedule(
      state, /*current_time=*/9'200, TurnTrigger::Forced, segments_t{10});
  test::expect_eq(clamped_target.nsegments_done, 4U);
  test::expect_eq(clamped_target.next_update_time, 10'100);

  auto single_seg = compute_segment_schedule(
      single_seg_state, /*current_time=*/10'000, TurnTrigger::Forced);
  test::expect_eq(single_seg.nsegments_done, 1U);
  test::expect_eq(single_seg.next_segment_time, 10'000 + (144 * 3600));
  test::expect_eq(single_seg.next_update_time, 15'000);

  auto single_seg_reanchor =
      compute_segment_schedule(single_seg_state, /*current_time=*/10'000,
                               TurnTrigger::Forced, segments_t{1});
  test::expect_eq(single_seg_reanchor.next_update_time, 13'600);

  // 6. ServerState::record_server_start
  std::time_t t = 1'700'000'000;
  state.record_server_start(t);
  test::expect_eq(state.server_start_time, t);
  test::expect_contains(state.start_line(), "Server started  : ");
}

void test_do_segment_execution() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Give Empire a clear majority on Planet (1, 1) so full updates count it as
  // controlled and award planet_points.
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    for (Sector& s : smap) {
      s.colonize(races.empire, 100);
      s.set_condition(SectorType::SEC_LAND);
      s.set_fert(100);
      s.set_efficiency_bounded(50);
    }
  });
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
  });

  ctx.em.mutate_server_state([](ServerState& s) {
    s.segments = 3;
    s.update_time_minutes = 30;  // 1800s / 3 = 600s per segment
    s.nsegments_done = 1;
    s.next_segment_time = 1'000'000;
    s.next_update_time = 1'001'200;
  });

  RecordingSessionRegistry reg;

  // Baseline full update populates controlled_planets and planet_points once.
  do_turn(ctx.em, reg, TurnStepKind::Update);
  test::expect_eq(ctx.em.peek_race(races.empire)->controlled_planets(), 1);
  const ap_t baseline_points = ctx.em.peek_race(races.empire)->planet_points();
  test::expect_gt(baseline_points, 0);

  // Execute normal segment (next_update_time unchanged -> omits Next Update)
  {
    std::ostringstream log_buf;
    GB::log::ScopedSink sink{log_buf};
    do_segment(ctx.em, reg, TurnTrigger::Scheduled);
    test::expect_false(log_buf.str().contains("Next Update"));
    test::expect_contains(log_buf.str(), "Next Segment  3 :");
  }

  const auto* state = ctx.em.peek_server_state();
  test::expect_ne(state, nullptr);
  test::expect_eq(state->nsegments_done, 2U);
  test::expect_eq(state->next_segment_time, 1'000'600);

  // Movement segments must not re-accumulate controlled_planets or
  // planet_points.
  test::expect_eq(ctx.em.peek_race(races.empire)->controlled_planets(), 1);
  test::expect_eq(ctx.em.peek_race(races.empire)->planet_points(),
                  baseline_points);

  // Forced segment with target reschedules next_update_time and logs it
  {
    std::ostringstream log_buf;
    GB::log::ScopedSink sink{log_buf};
    do_segment(ctx.em, reg, TurnTrigger::Forced, segments_t{3});
    test::expect_contains(log_buf.str(), "Next Update   1 :");
    test::expect_contains(log_buf.str(), "Next Segment  1 :");
  }

  // Still unchanged after a second movement segment.
  ctx.em.clear_cache();
  test::expect_eq(ctx.em.peek_race(races.empire)->controlled_planets(), 1);
  test::expect_eq(ctx.em.peek_race(races.empire)->planet_points(),
                  baseline_points);

  // Notifications broadcast
  test::expect_true(reg.has_broadcast("DOING MOVEMENT"));
  test::expect_true(reg.has_broadcast("Segment finished"));

  // If segments <= 1 and not forced, do_segment returns immediately without
  // running
  ctx.em.mutate_server_state([](ServerState& s) {
    s.segments = 1;
    s.nsegments_done = 1;
  });
  reg.clear_notifications();
  do_segment(ctx.em, reg, TurnTrigger::Scheduled);
  test::expect_false(reg.has_broadcast("DOING MOVEMENT"));
}

void test_do_next_thing_dispatch() {
  TestContext ctx;
  ctx.with_races();

  ctx.em.mutate_server_state([](ServerState& s) {
    s.segments = 3;
    s.update_time_minutes = 30;
    s.nsegments_done = 1;
    s.next_segment_time = 1'000'000;
    s.next_update_time = 1'001'200;
  });

  RecordingSessionRegistry reg;

  // 1. Scheduled: nsegments_done (1) < segments (3) -> dispatches Segment
  test::expect_eq(do_next_thing(ctx.em, reg, TurnTrigger::Scheduled),
                  TurnStepKind::Segment);
  const auto* state1 = ctx.em.peek_server_state();
  test::expect_eq(state1->nsegments_done, 2U);
  test::expect_true(reg.has_broadcast("DOING MOVEMENT"));

  // 2. Forced: advances segment 2 -> 3 and re-anchors next_update_time
  reg.clear_notifications();
  const std::time_t before_forced = std::time(nullptr);
  test::expect_eq(do_next_thing(ctx.em, reg, TurnTrigger::Forced),
                  TurnStepKind::Segment);
  const auto* state_forced = ctx.em.peek_server_state();
  test::expect_eq(state_forced->nsegments_done, 3U);
  test::expect_eq(state_forced->next_segment_time,
                  state_forced->next_update_time);
  test::expect_ge(state_forced->next_update_time, before_forced + 600);

  // 3. When nsegments_done (3) >= segments (3), dispatches Update
  reg.clear_notifications();
  const turn_t updates_before = ctx.em.peek_server_state()->nupdates_done;
  test::expect_eq(do_next_thing(ctx.em, reg, TurnTrigger::Scheduled),
                  TurnStepKind::Update);
  const auto* state2 = ctx.em.peek_server_state();
  test::expect_eq(state2->nsegments_done, 1U);
  test::expect_true(reg.has_broadcast("DOING UPDATE"));
  test::expect_true(reg.has_broadcast("Update"));
  test::expect_eq(state2->nupdates_done, updates_before + 1);

  // 4. Single-segment game (segments = 1, even with nsegments_done = 0)
  // dispatches Update directly instead of no-op do_segment()
  ctx.em.mutate_server_state([](ServerState& s) {
    s.segments = 1;
    s.nsegments_done = 0;
  });
  reg.clear_notifications();
  const turn_t single_updates_before =
      ctx.em.peek_server_state()->nupdates_done;
  test::expect_eq(do_next_thing(ctx.em, reg, TurnTrigger::Scheduled),
                  TurnStepKind::Update);
  const auto* state3 = ctx.em.peek_server_state();
  test::expect_eq(state3->nsegments_done, 1U);
  test::expect_true(reg.has_broadcast("DOING UPDATE"));
  test::expect_eq(state3->nupdates_done, single_updates_before + 1);
}

void test_advance_race_technology() {
  TestContext ctx;
  const auto races = ctx.with_races();

  TurnStats stats{};
  stats.mutable_power_stats(races.empire).set_popn(10'000);
  stats.mutable_power_stats(races.empire).set_planets_owned(2);

  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_iq(100);
    r.set_tech(49.5);
    r.set_morale(10);
    r.set_turn(5);
    r.leader().record_maintenance(100);
    r.leader().set_money(1000);
  });

  auto r_handle = ctx.em.peek_race(races.empire);
  Race test_race = *r_handle;

  advance_race_technology(test_race, stats, ctx.em);

  test::expect_gt(test_race.iq(), 0);
  test::expect_gt(test_race.tech(), 49.0);
  test::expect_eq(test_race.morale(), 12);
  test::expect_eq(test_race.turn(), 6);
  test::expect_true(test_race.discoveries().hyperdrive);
  test::expect_eq(test_race.leader().money(), 900);
}

void test_update_victory_progress() {
  Race r{};
  r.set_player_id(1);
  r.set_victory_turns(2);

  // 1. Zero controlled planets -> victory_turns reset to 0
  r.set_controlled_planets(0);
  update_victory_progress(r, /*planet_count=*/10);
  test::expect_eq(r.victory_turns(), 0);

  // 2. Below threshold (10 planets * 10% = 1 planet threshold, race has 0)
  r.set_victory_turns(1);
  r.set_controlled_planets(0);
  update_victory_progress(r, /*planet_count=*/10);
  test::expect_eq(r.victory_turns(), 0);

  // 3. At or above threshold (10 planets * 10% = 1 planet, race controls 1)
  r.set_controlled_planets(1);
  update_victory_progress(r, /*planet_count=*/10);
  test::expect_eq(r.victory_turns(), 1);

  // Increments on consecutive turns
  update_victory_progress(r, /*planet_count=*/10);
  test::expect_eq(r.victory_turns(), 2);

  // 4. Threshold scaling with 100 planets -> 10 planets required
  r.set_controlled_planets(5);
  update_victory_progress(r, /*planet_count=*/100);
  test::expect_eq(r.victory_turns(), 0);
}

void test_check_language_translation_unlock() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Reset Newcomers' translation of Imperium to 0 and verify enrollment does
  // not store a redundant self-entry
  ctx.em.mutate_race(races.newcomer,
                     [&](Race& r) { r.set_translation(races.empire, 0); });

  // 1. Zero controlled planets: no unlock
  bool unlocked0 = check_language_translation_unlock(
      races.empire, /*controlled_planets=*/0, /*planet_count=*/20, ctx.em);
  test::expect_false(unlocked0);
  test::expect_eq(
      ctx.em.peek_race(races.newcomer)->translation_for(races.empire), 0);

  // 2. Below threshold (20 planets * 10% / 2 = 1 planet threshold, player
  // controls 0)
  bool unlocked_below = check_language_translation_unlock(
      races.empire, /*controlled_planets=*/0, /*planet_count=*/20, ctx.em);
  test::expect_false(unlocked_below);
  test::expect_eq(
      ctx.em.peek_race(races.newcomer)->translation_for(races.empire), 0);

  // 3. At or above threshold (20 planets * 10% / 2 = 1 planet, player controls
  // 1)
  bool unlocked = check_language_translation_unlock(
      races.empire, /*controlled_planets=*/1, /*planet_count=*/20, ctx.em);
  test::expect_true(unlocked);
  test::expect_eq(
      ctx.em.peek_race(races.newcomer)->translation_for(races.empire), 100);
  test::expect_false(
      ctx.em.peek_race(races.empire)->translations().contains(races.empire));
  test::expect_eq(ctx.em.peek_race(races.empire)->translation_for(races.empire),
                  100);
}

void test_sync_power_ratings() {
  TestContext ctx;
  const auto races = ctx.with_races();

  TurnStats stats{};
  stats.mutable_power_stats(races.empire).set_popn(5000);
  stats.mutable_power_stats(races.empire).set_planets_owned(1);

  ctx.em.mutate_race(races.empire,
                     [](Race& r) { r.leader().set_money(12'345); });
  ctx.em.mutate_block(races.empire, [&](Block& b) {
    b.invite(races.empire);
    b.pledge(races.empire);
  });

  sync_power_ratings(ctx.em, stats);

  // Verified aggregated money in stats
  test::expect_eq(stats.power_stats(races.empire).money(), 12'345);

  // Verified persisted power record
  const auto* power = ctx.em.peek_power(races.empire);
  test::expect_ne(power, nullptr);
  test::expect_eq(power->money(), 12'345);
  test::expect_eq(power->popn(), 5000);

  // Verified alliance block aggregated this turn's power record (not stale
  // data)
  const auto* blk = ctx.em.peek_block(races.empire);
  test::expect_ne(blk, nullptr);
  test::expect_eq(blk->members(), 1U);
  test::expect_eq(blk->popn(), 5000U);
  test::expect_eq(blk->money(), 12'345U);
}

void test_finalize_turn_update_integration() {
  TestContext ctx;
  const auto races = ctx.with_races();

  TurnStats stats{};
  stats.mutable_power_stats(races.empire).set_popn(1000);
  stats.mutable_power_stats(races.empire).set_planets_owned(1);

  ctx.em.mutate_race(races.empire, [](Race& r) {
    r.set_iq(100);
    r.set_controlled_planets(1);
    r.set_tech(49.5);
  });

  finalize_turn_update(ctx.em, stats);

  const auto* r_emp = ctx.em.peek_race(races.empire);
  test::expect_gt(r_emp->tech(), 49.5);
  test::expect_true(r_emp->discoveries().hyperdrive);
  test::expect_ge(r_emp->victory_turns(), 1);

  // Other race translation unlocked at 50% threshold
  const auto* r_other = ctx.em.peek_race(races.newcomer);
  test::expect_eq(r_other->translation_for(races.empire), 100);
}

void test_end_to_end_multi_turn_game_lifecycle() {
  seed_rand(42);
  Database db(":memory:");

  // 1. Procedurally generate a 6-star universe via UniverseGenerator
  GB::creator::UniverseConfig config{
      .num_stars = 6,
      .min_planets = 3,
      .max_planets = 4,
      .planetless_chance_percent = 0,
      .auto_name_stars = false,
      .auto_name_planets = false,
      .print_star_info = false,
      .print_planet_info = false,
      .deity_password = "godpass",
      .deity_gov_password = "govpass",
  };
  GB::creator::UniverseGenerator generator(config);
  auto gen_res = generator.generate(db);
  test::expect_eq(gen_res.num_stars, 6);

  JsonStore store(db);
  ServerState sstate{};
  sstate.segments = 2;
  sstate.update_time_minutes = 60;
  sstate.nsegments_done = 1;
  ServerStateRepository(store).save(sstate);

  EntityManager em(db);
  const auto* deity = em.peek_race(player_t{1});
  test::expect_ne(deity, nullptr);
  test::expect_true(deity->is_deity_race());
  test::expect_false(deity->guest());

  GB::creator::EnrollmentService enrollment(em);

  // 2. Enroll 5 empires (including Metamorphic Predator #0 and 4 standard
  // archetypes) on Stars 1..5 via EnrollmentService::enroll_player
  std::array<GB::creator::EnrollmentResult, 5> enrolled{};
  for (unsigned int i = 0; i < 5; ++i) {
    starnum_t home_star = i + 1;
    const auto* star_ptr = em.peek_star(home_star);
    test::expect_ne(star_ptr, nullptr);

    planetnum_t home_pnum = 1;
    const Planet* home_planet = nullptr;
    for (planetnum_t p = 1; p <= star_ptr->numplanets(); ++p) {
      const auto* candidate = em.peek_planet(home_star, p);
      if (candidate != nullptr && candidate->type() != PlanetType::ASTEROID) {
        home_pnum = p;
        home_planet = candidate;
        break;
      }
    }
    test::expect_ne(home_planet, nullptr);

    auto spec = GB::creator::race_archetypes[i].to_enrollment_spec(
        home_planet->type(), false);
    spec.name = std::format("Empire{}", i + 1);
    spec.password = "pass";
    spec.governor_password = "gov";
    spec.address = "empire@galaxy.org";
    spec.target_planet = PlanetId{home_star, home_pnum};

    enrolled[i] = enrollment.enroll_player(spec);
    test::expect_true(enrolled[i].success, enrolled[i].message);
    test::expect_eq(enrolled[i].player_num, player_t{static_cast<int>(i + 2)});

    player_t pid = enrolled[i].player_num;
    em.mutate_race(pid, [](Race& r) {
      r.set_tech(120.0);
      r.leader().set_money(5000);
    });

    // Seed initial homeworld colony population, troops, and stockpiles
    Coordinates cap = enrolled[i].capital_coords;
    em.mutate_sectormap(home_star, home_pnum, [&](SectorMap& smap) {
      auto& sect = smap.get(cap);
      sect.set_popn_exact(500);
      sect.set_troops(50);
      sect.set_efficiency_bounded(80);
    });
    em.mutate_planet(home_star, home_pnum, [&](Planet& p) {
      auto& col = p.ensure_colony(pid);
      col.drain_stockpile();
      col.deposit_stockpile({.resources = 1000, .destruct = 500, .fuel = 1000});
      col.set_tax(10);
      p.sync_demographics(*em.peek_sectormap(home_star, home_pnum));
    });
  }

  // 3. Form an alliance block on Block 2 with Players 2 and 3
  em.mutate_block(2, [](Block& b) {
    b.invite(2);
    b.pledge(2);
    b.invite(3);
    b.pledge(3);
  });

  // 4. Construct a fleet with hierarchical ship relationships
  const PlanetId home0 = test::require_value(enrolled[0].home_planet);
  const PlanetId home1 = test::require_value(enrolled[1].home_planet);
  shipnum_t carrier_id = TestShipBuilder(em, ShipType::STYPE_CARRIER)
                             .owned_by(2, 1)
                             .named("UNS Valiant")
                             .in_planet_orbit(home0.star(), home0.planet())
                             .build();
  shipnum_t fighter_id = TestShipBuilder(em, ShipType::STYPE_FIGHTER)
                             .owned_by(2, 1)
                             .named("Viper 1")
                             .docked_to(carrier_id)
                             .build();
  shipnum_t escort_id = TestShipBuilder(em, ShipType::STYPE_CRUISER)
                            .owned_by(2, 1)
                            .named("UNS Escort")
                            .in_star_orbit(home0.star())
                            .build();
  em.mutate_ship(escort_id, [&](Ship& s) {
    test::expect_true(s.set_protect_ship(carrier_id));
  });

  TestShipBuilder(em, ShipType::STYPE_DREADNT)
      .owned_by(3, 1)
      .named("IKS Negh'Var")
      .in_star_orbit(home1.star())
      .build();

  // 5. Post a market commodity lot from Player 2 with a bid from Player 3
  Commod lot{1, 2, 1, CommodType::RESOURCE, 200, home0};
  lot.place_bid(MarketBid{3, 1, 300, home1});
  CommodRepository(store).save(lot);

  em.clear_cache();
  test::verify_universe_invariants(em);

  // 6. Execute movement segment followed by Turn 1 full update
  RecordingSessionRegistry reg;
  do_segment(em, reg, TurnTrigger::Scheduled);
  test::verify_universe_invariants(em);

  do_update(em, reg, TurnTrigger::Forced);
  test::verify_universe_invariants(em, test::InvariantMode::FullPostTurn);

  // Verify market lot marked ready for delivery on Turn 1
  test::expect_true(em.peek_commod(1)->deliver());

  // Verify all 5 mortal races advanced to Turn 1 and Block 2 aggregated Players
  // 2 & 3
  for (player_t pid = 2; pid <= 6; ++pid) {
    const auto* r = em.peek_race(pid);
    test::expect_ne(r, nullptr);
    test::expect_eq(r->turn(), 1);
    test::expect_gt(em.peek_power(pid)->popn(), 0U);
  }
  // Verify Player 1 (Deity) also advanced to Turn 1
  const auto* deity_race = em.peek_race(player_t{1});
  test::expect_ne(deity_race, nullptr);
  test::expect_eq(deity_race->turn(), 1);

  const auto* blk2 = em.peek_block(2);
  test::expect_eq(blk2->members(), 2U);
  test::expect_eq(blk2->popn(),
                  em.peek_power(2)->popn() + em.peek_power(3)->popn());
  test::expect_gt(blk2->VPs(), 0U);

  // 7. Simulate mid-game combat ship destruction (destroying carrier and
  // Player 4's government ship) and verify FK scrubbing + Turn 2 update
  em.mutate_ship(carrier_id, [&](Ship& s) { kill_ship(em, 2, s); });
  em.mutate_ship(enrolled[2].gov_ship, [&](Ship& s) { kill_ship(em, 2, s); });

  test::expect_throws<EntityNotFoundError>(
      [&]() { (void)em.peek_ship(carrier_id); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { (void)em.peek_ship(fighter_id); });
  test::expect_throws<EntityNotFoundError>(
      [&]() { (void)em.peek_ship(enrolled[2].gov_ship); });
  test::expect_eq(em.peek_ship(escort_id)->protect().ship, std::nullopt);
  test::expect_eq(em.peek_race(4)->gov_ship(), std::nullopt);
  test::verify_universe_invariants(em);

  do_update(em, reg, TurnTrigger::Forced);
  em.clear_cache();
  test::verify_universe_invariants(em, test::InvariantMode::FullPostTurn);

  // Market lot settled and deleted on Turn 2
  test::expect_throws<EntityNotFoundError>([&]() { (void)em.peek_commod(1); });

  for (player_t pid = 1; pid <= 6; ++pid) {
    test::expect_eq(em.peek_race(pid)->turn(), 2);
  }
}

void test_doturn_mcdc_branches() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // 1. fix_stability mid-nova progression (1..14) and low-stability clamping
  ctx.em.mutate_star(1, [&](Star& s) {
    s.set_nova_stage(5);
    fix_stability(ctx.em, s);
    test::expect_eq(s.nova_stage(), 6);

    s.set_nova_stage(0);
    s.set_stability(0);
    fix_stability(ctx.em, s);
    test::expect_ge(s.stability(), 0);
  });

  // 2. compute_segment_schedule with Forced and no target_segment
  ServerState state{};
  state.segments = 4;
  state.update_time_minutes = 60;
  state.nsegments_done = 2;
  state.next_update_time = 20'000;
  auto calc = compute_segment_schedule(state, /*current_time=*/10'000,
                                       TurnTrigger::Forced);
  test::expect_eq(calc.nsegments_done, 3U);
  test::expect_eq(calc.next_update_time, 20'000);
  test::expect_eq(calc.next_segment_time, 10'900);

  // 3. compute_governed_status with deep-space/star-orbit habitat and
  // non-habitat carrier
  shipnum_t deep_hab_id = TestShipBuilder(ctx.em, ShipType::STYPE_HABITAT)
                              .owned_by(races.nomad)
                              .build();
  ctx.em.mutate_ship(deep_hab_id, [](Ship& s) { s.enter_deep_space(); });

  shipnum_t carrier_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                             .owned_by(races.nomad)
                             .in_star_orbit(1)
                             .build();

  shipnum_t gov_id = TestShipBuilder(ctx.em, ShipType::OTYPE_GOV)
                         .owned_by(races.nomad)
                         .docked_to(deep_hab_id)
                         .build();
  ctx.em.mutate_race(races.nomad, [&](Race& r) {
    r.set_gov_ship(gov_id);
    test::expect_false(compute_governed_status(r, ctx.em));
  });
  ctx.em.mutate_ship(deep_hab_id, [](Ship& s) { s.enter_star_orbit(1); });
  test::expect_true(
      compute_governed_status(*ctx.em.peek_race(races.nomad), ctx.em));
  ctx.em.mutate_ship(gov_id, [&](Ship& s) { s.dock_into_carrier(carrier_id); });
  test::expect_false(
      compute_governed_status(*ctx.em.peek_race(races.nomad), ctx.em));

  // 4. update_von_neumann_target where Newcomers has more hits than Nomads
  ctx.em.mutate_universe([&](Universe& u) {
    u.set_vn_hits(races.newcomer, 30);
    u.set_vn_hits(races.nomad, 10);
  });
  TurnStats stats{};
  update_von_neumann_target(ctx.em, stats);
  test::expect_eq(stats.VN_brain.most_mad, races.newcomer);

  // 5. Asteroid majority ownership + uninhabited planet with orbiting ship +
  // missiles targeting star vs planet during do_turn(TurnStepKind::Update)
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.set_type(PlanetType::ASTEROID);
    p.admin_override_colony_demographics(races.empire, {.numsectsowned = 20});
  });
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(races.empire)
      .in_planet_orbit(2, 2)
      .build();
  TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
      .owned_by(races.empire)
      .in_star_orbit(1)
      .with_on(false)
      .build();
  TestShipBuilder(ctx.em, ShipType::STYPE_MISSILE)
      .owned_by(races.empire)
      .in_planet_orbit(1, 1)
      .targeting_planet(1, 1)
      .with_on(false)
      .build();

  RecordingSessionRegistry reg;
  // Troop-only garrison on Planet (2, 2) has zero civilian star_stats.popn and
  // no ships in Star 2, yet keeps Star 2 inhabited via post_update_colonies.
  ctx.em.mutate_sectormap(2, 2, [&](SectorMap& smap) {
    auto& s = smap.get({0, 0});
    s.set_owner(races.nomad);
    s.set_troops(10);
  });
  // Probe controlled by sub-governor 2 arriving/orbiting at an uninhabited star
  // assigns initial star governor and retains Star::inhabited across do_turn
  ctx.em.mutate_race(races.newcomer, [](Race& r) { r.appoint_governor(2); });
  TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
      .owned_by(races.newcomer, 2)
      .in_planet_orbit(2, 2)
      .build();
  do_turn(ctx.em, reg, TurnStepKind::Update);
  test::expect_true(ctx.em.peek_star(2)->is_explored_by(races.newcomer));
  test::expect_true(ctx.em.peek_star(2)->is_inhabited_by(races.newcomer));
  test::expect_true(ctx.em.peek_star(2)->is_inhabited_by(races.nomad));
  test::expect_eq(ctx.em.peek_star(2)->governor(races.newcomer), governor_t{2});

  // 6. do_segment Forced when segments <= 1 and nogo turn suppression
  ctx.em.mutate_server_state([](ServerState& s) {
    s.segments = 1;
    s.nsegments_done = 1;
  });
  do_segment(ctx.em, reg, TurnTrigger::Forced, std::nullopt);
  do_segment(ctx.em, reg, TurnTrigger::Forced, segments_t{1});

  const std::filesystem::path nogo_path = pkg_state_path("nogo");
  std::filesystem::create_directories(nogo_path.parent_path());
  {
    std::ofstream nogo_file(nogo_path);
    nogo_file << "1\n";
  }
  do_update(ctx.em, reg, TurnTrigger::Scheduled);
  std::filesystem::remove(nogo_path);
}

void test_update_in_progress_guard_and_block_vps() {
  class ThrowingTurnRegistry final : public NullSessionRegistry {
  public:
    bool in_progress{false};
    bool saw_in_progress{false};
    bool throw_on_reconcile{false};

    [[nodiscard]] bool update_in_progress() const override {
      return in_progress;
    }

    void set_update_in_progress(bool val) override {
      in_progress = val;
    }

    void reconcile_connected_scopes() override {
      if (in_progress) {
        saw_in_progress = true;
      }
      if (throw_on_reconcile) {
        throw std::runtime_error("injected turn failure");
      }
    }
  };

  TestContext ctx;
  const auto races = ctx.with_races();

  // Seed stale block system counts; Block mutators keep VPs = 10 *
  // systems_owned without any extra end-of-turn rewrite.
  ctx.em.mutate_block(races.empire, [&](Block& b) {
    b.invite(races.empire);
    b.pledge(races.empire);
    b.set_systems_owned(5);
  });
  ctx.em.mutate_block(races.nomad, [&](Block& b) {
    b.invite(races.nomad);
    b.pledge(races.nomad);
    b.set_systems_owned(4);
  });
  test::expect_eq(ctx.em.peek_block(races.empire)->VPs(), 50);
  test::expect_eq(ctx.em.peek_block(races.nomad)->VPs(), 40);

  // Give empire sole occupation of stars 1 and 2 (2 systems -> 20 VPs), nomad 0
  for (const starnum_t snum : {starnum_t{1}, starnum_t{2}}) {
    ctx.em.mutate_sectormap(snum, planetnum_t{1}, [&](SectorMap& smap) {
      auto& s = smap.get({0, 0});
      s.set_owner(races.empire);
      s.set_popn_exact(100);
    });
  }

  ThrowingTurnRegistry reg;
  do_update(ctx.em, reg, TurnTrigger::Forced);
  test::expect_true(reg.saw_in_progress);
  test::expect_false(reg.update_in_progress());

  const auto* emp_block = ctx.em.peek_block(races.empire);
  test::expect_eq(emp_block->systems_owned(), 2);
  test::expect_eq(emp_block->VPs(), 20);
  const auto* nomad_block = ctx.em.peek_block(races.nomad);
  test::expect_eq(nomad_block->systems_owned(), 0);
  test::expect_eq(nomad_block->VPs(), 0);

  // Throwing during do_update restores update_in_progress to false
  reg.saw_in_progress = false;
  reg.throw_on_reconcile = true;
  test::expect_throws<std::runtime_error>(
      [&]() { do_update(ctx.em, reg, TurnTrigger::Forced); });
  test::expect_true(reg.saw_in_progress);
  test::expect_false(reg.update_in_progress());

  // Throwing during do_segment restores update_in_progress to false
  reg.saw_in_progress = false;
  test::expect_throws<std::runtime_error>(
      [&]() { do_segment(ctx.em, reg, TurnTrigger::Forced); });
  test::expect_true(reg.saw_in_progress);
  test::expect_false(reg.update_in_progress());

  // Direct do_turn restores a pre-existing true flag on unwind
  reg.in_progress = true;
  reg.saw_in_progress = false;
  test::expect_throws<std::runtime_error>(
      [&]() { do_turn(ctx.em, reg, TurnStepKind::Update); });
  test::expect_true(reg.saw_in_progress);
  test::expect_true(reg.update_in_progress());
}

}  // namespace

int main() {
  std::println(std::cout, "Running doturn unit tests...\n");

  std::println(std::cout, "  Testing advance_race_technology... ");
  test_advance_race_technology();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing update_victory_progress... ");
  test_update_victory_progress();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing check_language_translation_unlock... ");
  test_check_language_translation_unlock();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing sync_power_ratings... ");
  test_sync_power_ratings();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing finalize_turn_update integration... ");
  test_finalize_turn_update_integration();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing schedule calculation pure... ");
  test_schedule_calculation_pure();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_segment execution... ");
  test_do_segment_execution();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_next_thing dispatch... ");
  test_do_next_thing_dispatch();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing handle_victory disabled... ");
  test_handle_victory_disabled();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing handle_victory single winner... ");
  test_handle_victory_single_winner();
  std::println(std::cout, "PASS");

  std::println(
      std::cout,
      "  Testing handle_victory multiple winners and lesser winners... ");
  test_handle_victory_multiple_winners_and_lesser_winners();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing calculate_victory_scores large accumulation... ");
  test_calculate_victory_scores_large_accumulation();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing do_update voting reset and scheduling... ");
  test_do_update_voting_reset_and_scheduling();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing planet deposit_commodity... ");
  test_planet_deposit_commodity();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing process_market_transactions isolated... ");
  test_process_market_transactions_isolated();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing compute_governed_status... ");
  test_compute_governed_status();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing action points computation and distribution... ");
  test_action_points_computation_and_distribution();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing output_ground_attacks... ");
  test_output_ground_attacks();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing race turn accounting and maintenance... ");
  test_race_turn_accounting_and_maintenance();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing update_von_neumann_target... ");
  test_update_von_neumann_target();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing check_technological_discoveries... ");
  test_check_technological_discoveries();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing calculate_victory_scores isolated... ");
  test_calculate_victory_scores_isolated();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing fix_stability... ");
  test_fix_stability();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_turn segment vs update... ");
  []<typename B = bool> {
    static_assert(!requires(EntityManager& em, SessionRegistry& reg, B b) {
      do_turn(em, reg, b);
    });
  }();
  test_do_turn_segment_vs_update();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_turn market and maintenance... ");
  test_do_turn_market_and_maintenance();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing do_turn victory scores and discoveries... ");
  test_do_turn_victory_scores_and_discoveries();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing do_turn victory scores with derelict and "
                          "multiple players... ");
  test_do_turn_victory_scores_with_derelict_and_multiple_players();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing end-to-end multi-turn game lifecycle... ");
  test_end_to_end_multi_turn_game_lifecycle();
  std::println(std::cout, "PASS");

  std::println(std::cout, "  Testing doturn MC/DC branches... ");
  test_doturn_mcdc_branches();
  std::println(std::cout, "PASS");

  std::println(std::cout,
               "  Testing update_in_progress guard and block VPs... ");
  test_update_in_progress_guard_and_block_vps();
  std::println(std::cout, "PASS");

  std::println(std::cout, "All doturn tests passed!");
  return 0;
}
