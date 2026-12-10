// SPDX-License-Identifier: Apache-2.0

/// \file fuel_test.cc
/// \brief Unit tests for fuel (proj_fuel) command

import commands;
import gb.entities;
import gb.mechanics;
import gb.presentation.navigation;
import gb.services;
import gb.turn;
import test;
import std;

namespace {

constexpr player_t deity_player = 1;
constexpr player_t pilot_player = 2;
constexpr player_t enemy_player = 3;

void setup_fuel_world(TestContext& ctx) {
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Pilots", 100.0, false, pilot_player);
  world.add_race("Enemies", 100.0, false, enemy_player);
  ctx.with_populated_planet(1, 1, pilot_player, 100, Coordinates{1, 1});
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(pilot_player);
    s.mark_inhabited_by(pilot_player);
    s.set_AP(pilot_player, 50);
  });
  ctx.em.mutate_planet(1, 1,
                       [](Planet& p) { p.mark_explored_by(pilot_player); });
  ctx.em.mutate_star(2, [](Star& s) { s.mark_explored_by(pilot_player); });
  ctx.em.mutate_planet(2, 1,
                       [](Planet& p) { p.mark_explored_by(pilot_player); });
}

void test_fuel_matrix() {
  TestContext ctx;
  setup_fuel_world(ctx);

  shipnum_t ship_num = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                           .owned_by(pilot_player, 1)
                           .named("Explorer")
                           .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
                           .with_speed(2)
                           .with_fuel(100.0)
                           .build();

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry);
  ctx.setup_game_obj(g, pilot_player, 1);
  g.set_scope_star(1);

  // 1. 4-Way Command Matrix runner on fuel projection
  TestCommandMatrix(ctx, "fuel")
      .with_valid_argv({"fuel", std::format("#{}", ship_num.value), "/Vega"})
      .with_invalid_argv({"fuel", "#999", "/Vega"})
      .with_expected_star_ap(0)
      .run_matrix(g);

  test::expect_contains(g.out.str(), "FUEL ESTIMATES");

  // 2. Min args check (< 2 args)
  ctx.assert_dispatch_rejected(g, {"fuel"});
  test::expect_contains(g.out.str(), "Syntax: fuel <#ship> [<destination>]");

  // 3. Bad argument format (not starting with #) and too many args
  ctx.assert_dispatch_rejected(g, {"fuel", "1", "/Vega"});
  test::expect_contains(g.out.str(), "Invalid first option");

  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"fuel", "#1", "/Vega", "extra"});
  test::expect_contains(g.out.str(), "Invalid number of options");

  // 4. Non-numeric #ship, #0, trailing garbage, and integer overflow
  g.out.str("");
  for (const auto& bad :
       {"#abc", "#0", "#12abc", "#99999999999999999999", "#"}) {
    ctx.assert_dispatch_rejected(g, {"fuel", bad, "/Vega"});
    test::expect_contains(g.out.str(), "fuel: no such ship");
  }

  // 5. Unowned ship, landed ship without destination, stationary ship, factory
  shipnum_t enemy_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                             .owned_by(enemy_player, 1)
                             .in_star_orbit(1, SystemCoordinates{50.0, 0.0})
                             .with_speed(2)
                             .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"fuel", std::format("#{}", enemy_ship.value), "/Vega"});
  test::expect_contains(g.out.str(), "You do not own this ship.");

  shipnum_t landed_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                              .owned_by(pilot_player, 1)
                              .landed_on(1, 1, Coordinates(1, 1))
                              .with_speed(2)
                              .with_fuel(200.0)
                              .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(g,
                               {"fuel", std::format("#{}", landed_ship.value)});
  test::expect_contains(
      g.out.str(),
      "You must specify a destination for landed or docked ships...");

  // Landed ship WITH destination (planet scope destination in explored system)
  ctx.em.mutate_star(2, [](Star& s) { s.mark_explored_by(pilot_player); });
  g.out.str("");
  ctx.assert_dispatch_success(
      g, {"fuel", std::format("#{}", landed_ship.value), "/Vega/Vega Prime"});
  test::expect_contains(g.out.str(), "FUEL ESTIMATES");

  // Docked ship (is_landed() == true, whatorbits() == LEVEL_SHIP) & same-star
  // planet destination (/Sol/Earth)
  shipnum_t docked_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                              .owned_by(pilot_player, 1)
                              .docked_to(ship_num, 1)
                              .with_speed(2)
                              .with_fuel(100.0)
                              .build();
  ctx.assert_dispatch_success(
      g, {"fuel", std::format("#{}", docked_ship.value), "/Sol/Earth"});
  test::expect_contains(g.out.str(), "FUEL ESTIMATES");

  shipnum_t stopped_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                               .owned_by(pilot_player, 1)
                               .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
                               .with_speed(0)
                               .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"fuel", std::format("#{}", stopped_ship.value), "/Vega"});
  test::expect_contains(g.out.str(), "That ship is not moving!");

  shipnum_t factory_ship = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                               .owned_by(pilot_player, 1)
                               .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
                               .with_speed(1)
                               .build();
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"fuel", std::format("#{}", factory_ship.value), "/Vega"});
  test::expect_contains(g.out.str(),
                        "That ship does not have a speed rating...");

  // 6. Destination resolution errors: no destination orders, explicit '/',
  // bad scope, within 10.0 units, and unexplored system
  g.out.str("");
  ctx.assert_dispatch_rejected(g, {"fuel", std::format("#{}", ship_num.value)});
  test::expect_contains(g.out.str(),
                        "That ship currently has no destination orders...");

  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"fuel", std::format("#{}", ship_num.value), "/"});
  test::expect_contains(g.out.str(), "Invalid ship destination.");

  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"fuel", std::format("#{}", ship_num.value), "/NoSuchStar"});
  test::expect_contains(g.out.str(), "fuel:  bad scope.");

  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"fuel", std::format("#{}", ship_num.value), "/Sol"});
  test::expect_contains(g.out.str(),
                        "That ship is within 10.0 units of the destination.");

  ctx.em.mutate_star(2, [](Star& s) { s.clear_all_explored(); });
  g.out.str("");
  ctx.assert_dispatch_rejected(
      g, {"fuel", std::format("#{}", ship_num.value), "/Vega/Vega Prime"});
  test::expect_contains(g.out.str(),
                        "You haven't explored the destination system.");

  // 7. LEVEL_SHIP destinations (in-range owned, out-of-range, foreign, missing)
  //    plus insufficient fuel / max_fuel and JSON mode
  shipnum_t near_target = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                              .owned_by(pilot_player, 1)
                              .in_star_orbit(1, SystemCoordinates{50.0, 0.0})
                              .build();
  ctx.assert_dispatch_success(g, {"fuel", std::format("#{}", ship_num.value),
                                  std::format("#{}", near_target.value)});

  ctx.assert_dispatch_rejected(g, {"fuel", std::format("#{}", ship_num.value),
                                   std::format("#{}", docked_ship.value)});
  test::expect_contains(g.out.str(), "The ship's destination is out of range.");

  ctx.em.mutate_ship(ship_num,
                     [&](Ship& s) { s.set_ship_destination(enemy_ship); });
  ctx.assert_dispatch_rejected(g, {"fuel", std::format("#{}", ship_num.value)});
  test::expect_contains(g.out.str(), "Nice try.");
  // Out-of-range foreign ship also returns "Nice try." (no range oracle)
  shipnum_t far_enemy =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(enemy_player, 1)
          .in_deep_space(UniverseCoordinates{99999.0, 99999.0})
          .build();
  ctx.assert_dispatch_rejected(g, {"fuel", std::format("#{}", ship_num.value),
                                   std::format("#{}", far_enemy.value)});
  test::expect_contains(g.out.str(), "Nice try.");
  // Unexplored planet (/Sol/Mars) in an explored star is rejected for mortals,
  // allowed for Deity
  ctx.assert_dispatch_rejected(
      g, {"fuel", std::format("#{}", ship_num.value), "/Sol/Mars"});
  test::expect_contains(g.out.str(), "You have not explored Mars yet.");
  const shipnum_t deity_ship =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(deity_player, 1)
          .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
          .with_speed(2)
          .with_fuel(100.0)
          .build();
  GameObj god_g(ctx.em, registry);
  ctx.setup_game_obj(god_g, deity_player, 1);
  god_g.set_scope_star(1);
  ctx.assert_dispatch_success(
      god_g, {"fuel", std::format("#{}", deity_ship.value), "/Sol/Mars"});
  ctx.em.mutate_ship(ship_num,
                     [&](Ship& s) { s.set_ship_destination(near_target); });

  shipnum_t no_fuel_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                               .owned_by(pilot_player, 1)
                               .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
                               .with_speed(2)
                               .with_fuel(0.0)
                               .with_max_fuel(0.0)
                               .build();
  ctx.assert_dispatch_success(g,
                              {"fuel", std::format("#{}", no_fuel_ship.value),
                               std::format("#{}", near_target.value)});
  test::expect_contains(g.out.str(),
                        "The ship will not be able to complete the trip.");

  g.set_ui_mode(UiMode::JSON);
  ctx.assert_dispatch_success(
      g, {"fuel", std::format("#{}", ship_num.value), "/Vega"});
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "FUEL ESTIMATES");
  g.set_ui_mode(UiMode::ASCII);

  // 8. Sparse ship IDs: destroy stopped_ship so highest ship ID exceeds
  // num_ships(), verifying high-ID ship succeeds and deleted ID rejects cleanly
  shipnum_t sparse_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                              .owned_by(pilot_player, 1)
                              .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
                              .with_speed(2)
                              .with_fuel(100.0)
                              .build();
  ctx.em.mutate_ship(stopped_ship, [&](Ship& s) { ctx.em.destroy_ship(s); });
  ctx.assert_dispatch_success(g, {"fuel", std::format("#{}", sparse_ship),
                                  std::format("#{}", near_target)});
  ctx.assert_dispatch_rejected(
      g, {"fuel", std::format("#{}", stopped_ship), "/Vega"});
  test::expect_contains(g.out.str(), "Ship not found.");

  // 9. Issue #59: Space Probe (:) and auto-spawned Toxic Waste Container (w)
  // in star orbit and on planetary surface project fuel cleanly without manual
  // speed overrides, even when earlier ships were scrapped (id > num_ships()).
  shipnum_t probe_id = 0;
  {
    auto probe = ctx.em.create_ship(ShipType::OTYPE_PROBE, pilot_player);
    probe->set_governor(1);
    probe->enter_star_orbit(1);
    const auto star_coords = ctx.em.peek_star(1)->coordinates();
    probe->set_coordinates(star_coords + SystemCoordinates{514.11, 0.0});
    probe->add_fuel(19.54);
    probe_id = probe->number();
  }
  std::optional<shipnum_t> toxwc_id;
  ctx.em.with_star(1, [&](const Star& star) {
    ctx.em.with_race(pilot_player, [&](const Race& race) {
      ctx.em.mutate_planet_and_sectors(1, 1, [&](Planet& pl, SectorMap& smap) {
        pl.set_toxic(40);
        auto& col = pl.ensure_colony(pilot_player);
        col.set_tox_thresh(20);
        col.drain_stockpile();
        col.deposit(CommodType::RESOURCE, 100);
        toxwc_id = build_automated_waste_can(ctx.em, star, pl, smap, race);
      });
    });
  });
  test::expect_true(toxwc_id.has_value());

  // Fuel the landed auto-spawned canister and verify projection from planet
  // surface to /Vega, then launch into /Sol orbit alongside the probe and
  // verify `fuel #<id> /Sol` succeeds for both.
  ctx.em.mutate_star(2, [](Star& s) { s.mark_explored_by(pilot_player); });
  ctx.em.mutate_ship(*toxwc_id, [](Ship& s) { s.add_fuel(19.54); });
  ctx.assert_dispatch_success(g,
                              {"fuel", std::format("#{}", *toxwc_id), "/Vega"});
  test::expect_contains(g.out.str(), "FUEL ESTIMATES");

  ctx.em.mutate_ship(*toxwc_id, [&](Ship& s) {
    s.enter_star_orbit(1);
    const auto star_coords = ctx.em.peek_star(1)->coordinates();
    s.set_coordinates(star_coords + SystemCoordinates{514.11, 0.0});
  });
  ctx.assert_dispatch_success(g,
                              {"fuel", std::format("#{}", probe_id), "/Sol"});
  test::expect_contains(g.out.str(), "At Current Fuel Cargo");
  test::expect_contains(g.out.str(), "At Optimum Fuel Level");

  ctx.assert_dispatch_success(g,
                              {"fuel", std::format("#{}", *toxwc_id), "/Sol"});
  test::expect_contains(g.out.str(), "At Current Fuel Cargo");
  test::expect_contains(g.out.str(), "At Optimum Fuel Level");

  ctx.verify_universe_invariants();
}

void test_fuel_output_and_do_trip_branches() {
  TestContext ctx;
  setup_fuel_world(ctx);

  // 1. compute_trip_estimate with grav == 0 and segments == 1
  ctx.em.mutate_server_state([](ServerState& st) {
    st.segments = 1;
    st.nsegments_done = 1;
    st.update_time_minutes = 60;
  });
  {
    const auto est =
        compute_trip_estimate(ctx.em, 100.0, 25.0, 0.0, 10.0, 2, "Earth");
    test::expect_eq(static_cast<int>(est.arrival_status),
                    static_cast<int>(ArrivalTimeStatus::Available));
    const std::string rendered = GB::presentation::render_trip_estimate(est);
    test::expect_contains(rendered, "ESTIMATED Arrival Time:");
  }

  // 2. compute_trip_estimate with grav > 0 and non-divisible 10m / 4 segments
  // (150s per segment, not truncated to 120s) + single-newline UTC rendering
  ctx.em.mutate_server_state([](ServerState& st) {
    st.segments = 4;
    st.nsegments_done = 2;
    st.update_time_minutes = 10;
    st.next_segment_time = 1000;
  });
  {
    const auto est =
        compute_trip_estimate(ctx.em, 100.0, 25.0, 1.0, 10.0, 3, "Earth");
    test::expect_eq(est.estimated_arrival_time, std::time_t{1300});
    const std::string rendered = GB::presentation::render_trip_estimate(est);
    test::expect_contains(rendered, "used to launch from Earth");
    test::expect_contains(rendered, std::format("ESTIMATED Arrival Time: {}\n",
                                                format_timestamp(1300)));
    test::expect_false(rendered.ends_with("\n\n"));

    const auto zero_segs_est =
        compute_trip_estimate(ctx.em, 10.0, 0.0, 0.0, 10.0, 0, "");
    test::expect_eq(static_cast<int>(zero_segs_est.arrival_status),
                    static_cast<int>(ArrivalTimeStatus::Available));
  }

  // 3. compute_trip_estimate with segment discrepancy (nsegments_done >
  // segments or segments == 0) and ServerStateUnavailable
  ctx.em.mutate_server_state([](ServerState& st) {
    st.segments = 2;
    st.nsegments_done = 5;
  });
  {
    const auto est =
        compute_trip_estimate(ctx.em, 100.0, 25.0, 0.0, 10.0, 1, "Earth");
    const std::string rendered = GB::presentation::render_trip_estimate(est);
    test::expect_contains(
        rendered,
        "Estimated arrival time not available due to segment # discrepancy.");
  }
  ctx.em.mutate_server_state([](ServerState& st) { st.segments = 0; });
  {
    const auto est =
        compute_trip_estimate(ctx.em, 100.0, 25.0, 0.0, 10.0, 1, "Earth");
    test::expect_eq(static_cast<int>(est.arrival_status),
                    static_cast<int>(ArrivalTimeStatus::SegmentDiscrepancy));
  }
  {
    TripEstimate unavail_est{
        .distance = 50.0,
        .segments = 1,
        .fuel_used = 10.0,
        .arrival_status = ArrivalTimeStatus::ServerStateUnavailable,
    };
    test::expect_contains(GB::presentation::render_trip_estimate(unavail_est),
                          "Server state unavailable.");
  }

  // 4. do_trip with LEVEL_SHIP destination and out-of-fuel failure case
  ctx.em.mutate_server_state([](ServerState& st) {
    st.segments = 2;
    st.nsegments_done = 1;
  });
  const auto target_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                             .owned_by(pilot_player, 1)
                             .in_star_orbit(1, SystemCoordinates{25.0, 0.0})
                             .build();
  const auto runner_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                             .owned_by(pilot_player, 1)
                             .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
                             .with_speed(9)
                             .build();

  Place ship_dest{ScopeLevel::LEVEL_SHIP, 1, 1, target_id};
  const auto target_coords = ctx.em.peek_ship(target_id)->coordinates();
  {
    SimulatedShip sim{*ctx.em.peek_ship(runner_id)};
    const auto [ok, segs] =
        do_trip(ship_dest, sim, 500.0, 0.0, target_coords, ctx.em);
    test::expect_true(ok);
    test::expect_gt(segs, 0U);
  }
  {
    // Insufficient fuel (0.0) fails to resolve trip
    SimulatedShip sim{*ctx.em.peek_ship(runner_id)};
    const auto [ok, segs] =
        do_trip(ship_dest, sim, 0.0, 0.0, target_coords, ctx.em);
    test::expect_false(ok);
    test::expect_eq(segs, 1U);
  }
  {
    // Landed ship deducts launch gravity fuel before flying to destination,
    // and fails immediately if fuel < launch_gravity_fuel
    const auto orbit_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                   .owned_by(pilot_player, 1)
                                   .in_planet_orbit(1, 1)
                                   .with_speed(9)
                                   .build();
    const auto landed_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                    .owned_by(pilot_player, 1)
                                    .landed_on(1, 1, {0, 0})
                                    .with_speed(9)
                                    .build();

    SimulatedShip sim_orbit{*ctx.em.peek_ship(orbit_ship_id)};
    const auto [ok_orbit, segs_orbit] =
        do_trip(ship_dest, sim_orbit, 500.0, 0.0, target_coords, ctx.em);
    test::expect_true(ok_orbit);

    SimulatedShip sim_landed{*ctx.em.peek_ship(landed_ship_id)};
    const auto [ok_landed, segs_landed] =
        do_trip(ship_dest, sim_landed, 500.0, 1.0, target_coords, ctx.em);
    test::expect_true(ok_landed);
    test::expect_lt(sim_landed.fuel(), sim_orbit.fuel());

    SimulatedShip sim_landed_nofuel{*ctx.em.peek_ship(landed_ship_id)};
    const auto [ok_nofuel, segs_nofuel] =
        do_trip(ship_dest, sim_landed_nofuel, 0.0, 1.0, target_coords, ctx.em);
    test::expect_false(ok_nofuel);
    test::expect_eq(segs_nofuel, 0U);
  }
  {
    // Docked ship undocks before flying to destination
    SimulatedShip sim_docked{*ctx.em.peek_ship(runner_id)};
    sim_docked.dock_with_ship(target_id);
    const auto [ok_docked, segs_docked] =
        do_trip(ship_dest, sim_docked, 500.0, 0.0, target_coords, ctx.em);
    test::expect_true(ok_docked);
    test::expect_gt(segs_docked, 0U);
  }
  {
    // Hyperdrive ship waiting for update segment (fuel unchanged while
    // hyper_drive().on is true) exercises !tmpship.hyper_drive().on == false
    ctx.em.mutate_star(2, [](Star& s) {
      s.set_coordinates(UniverseCoordinates{5000.0, 0.0});
    });
    SimulatedShip sim_hyper{*ctx.em.peek_ship(runner_id)};
    sim_hyper.install_hyperdrive();
    sim_hyper.charge_hyperdrive();
    sim_hyper.install_crystal_mount();
    sim_hyper.mount_crystal();
    test::expect_true(sim_hyper.engage_hyperdrive());
    Place star_dest{ScopeLevel::LEVEL_STAR, 2, 0, 0};
    const auto star2_coords = ctx.em.peek_star(2)->coordinates();
    const auto [ok_hyper, segs_hyper] =
        do_trip(star_dest, sim_hyper, 500.0, 0.0, star2_coords, ctx.em);
    test::expect_true(ok_hyper);
    test::expect_eq(segs_hyper, 2U);
  }
  {
    // Carrier carrying heavy craft in hangar preserves carried mass in
    // SimulatedShip / domass (and works cleanly in Guest read-only sessions)
    const auto empty_carrier_id =
        TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
            .owned_by(pilot_player, 1)
            .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
            .with_fuel(500.0)
            .with_speed(4)
            .build();
    const auto loaded_carrier_id =
        TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
            .owned_by(pilot_player, 1)
            .in_star_orbit(1, SystemCoordinates{0.0, 0.0})
            .with_fuel(500.0)
            .with_speed(4)
            .with_max_hangar(200)
            .build();
    const auto heavy_cargo_id = TestShipBuilder(ctx.em, ShipType::STYPE_CARGO)
                                    .owned_by(pilot_player, 1)
                                    .docked_to(loaded_carrier_id, 1)
                                    .with_resource(1000)
                                    .build();
    test::expect_gt(ctx.em.peek_ship(heavy_cargo_id)->local_mass(), 0.0);

    SimulatedShip sim_empty{*ctx.em.peek_ship(empty_carrier_id)};
    SimulatedShip sim_loaded{*ctx.em.peek_ship(loaded_carrier_id)};
    const auto [ok_empty, _] =
        do_trip(ship_dest, sim_empty, 500.0, 0.0, target_coords, ctx.em);
    const auto [ok_loaded, __] =
        do_trip(ship_dest, sim_loaded, 500.0, 0.0, target_coords, ctx.em);
    test::expect_true(ok_empty);
    test::expect_true(ok_loaded);
    test::expect_lt(sim_loaded.fuel(), sim_empty.fuel());

    // Guest read-only session running 'fuel' on a loaded carrier succeeds
    auto& registry = get_test_session_registry();
    GameObj guest_g(ctx.em, registry);
    ctx.em.mutate_race(pilot_player,
                       [](Race& r) { r.set_role(RaceRole::Guest); });
    ctx.setup_game_obj(guest_g, pilot_player, 1);
    guest_g.set_scope_ship(loaded_carrier_id);
    ctx.assert_dispatch_success(guest_g,
                                {"fuel",
                                 std::format("#{}", loaded_carrier_id.value),
                                 std::format("#{}", target_id.value)},
                                0);
    ctx.em.mutate_race(pilot_player,
                       [](Race& r) { r.set_role(RaceRole::Mortal); });
  }
}

}  // namespace

int main() {
  test_fuel_matrix();
  test_fuel_output_and_do_trip_branches();
  std::println(std::cout, "✓ fuel_test passed!");
  return 0;
}
