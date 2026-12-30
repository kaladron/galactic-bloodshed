// SPDX-License-Identifier: Apache-2.0

/// \file universe_invariants_test.cc
/// \brief Negative and mode-coverage tests for
/// find_universe_invariant_violations() and verify_universe_invariants().

import commands;
import gb.entities;
import gb.services;
import test;
import std;

namespace {

void test_valid_universe_passes_both_modes() {
  TestContext ctx;
  const auto races = ctx.with_races();

  // Carrier + berthed shuttle + symmetrically moored cruisers
  const shipnum_t carrier = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                .owned_by(races.empire, 1)
                                .in_planet_orbit(1, 1)
                                .with_max_hangar(50)
                                .with_hangar(10)
                                .build();
  TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
      .owned_by(races.empire, 1)
      .docked_to(carrier)
      .build();

  const shipnum_t s1 = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                           .owned_by(races.empire, 1)
                           .in_planet_orbit(1, 1)
                           .build();
  const shipnum_t s2 = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                           .owned_by(races.empire, 1)
                           .in_planet_orbit(1, 1)
                           .build();
  ctx.em.mutate_ship(s1, [&](Ship& a) {
    ctx.em.mutate_ship(s2, [&](Ship& b) { a.moor_together(b); });
  });

  // Clean wasted sector (eff=0, mob=0) must pass wasted-sector check
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& s = smap.get({4, 4});
    s.clear_owner();
    s.set_popn_exact(0);
    s.set_troops(0);
    s.set_condition(SectorType::SEC_WASTED);
    s.set_efficiency_bounded(0);
    s.set_mobilization(0);
  });

  // Space mirrors (star-aimed & ship-aimed), transporter, and commodities
  const shipnum_t star_mirror = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                                    .owned_by(races.empire, 1)
                                    .in_star_orbit(1)
                                    .build();
  ctx.em.mutate_as<SpaceMirrorShip>(
      star_mirror, [](SpaceMirrorShip& m) { m.aim_at_star(1); });
  const shipnum_t ship_mirror = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                                    .owned_by(races.empire, 1)
                                    .in_planet_orbit(1, 1)
                                    .build();
  ctx.em.mutate_as<SpaceMirrorShip>(
      ship_mirror, [&](SpaceMirrorShip& m) { m.aim_at_ship(s1); });
  const shipnum_t xport = TestShipBuilder(ctx.em, ShipType::OTYPE_TRANSDEV)
                              .owned_by(races.empire, 1)
                              .in_planet_orbit(1, 1)
                              .build();
  ctx.em.mutate_as<TransporterShip>(
      xport, [&](TransporterShip& t) { t.set_target_ship(s2); });

  (void)ctx.em.create_commod(races.empire, governor_t{1}, CommodType::FUEL, 25,
                             PlanetTarget{1, 1});
  {
    auto lot =
        ctx.em.create_commod(races.empire, governor_t{1}, CommodType::RESOURCE,
                             50, PlanetTarget{1, 1});
    lot->place_bid(
        MarketBid{races.nomad, governor_t{1}, money_t{10}, PlanetTarget{1, 1}});
  }

  // Ensure FullPostTurn demographic + star inhabitation consistency on fixture
  for (starnum_t snum = 1; snum <= 3; ++snum) {
    const auto* star = ctx.em.peek_star(snum);
    for (planetnum_t pnum = 1; pnum <= star->numplanets(); ++pnum) {
      ctx.em.mutate_planet(snum, pnum, [&](Planet& p) {
        p.recalculate_mobilization(*ctx.em.peek_sectormap(snum, pnum));
      });
    }
  }

  test::expect_true(
      test::find_universe_invariant_violations(ctx.em).empty(),
      "Clean universe with symmetric mooring must satisfy Standard invariants");
  test::expect_true(
      test::find_universe_invariant_violations(
          ctx.em, test::InvariantMode::FullPostTurn)
          .empty(),
      "Synchronized fixture must satisfy FullPostTurn invariants");
}

void test_demographic_and_inhabited_desyncs_caught() {
  TestContext ctx;
  const auto races = ctx.with_races();

  for (starnum_t snum = 1; snum <= 3; ++snum) {
    const auto* star = ctx.em.peek_star(snum);
    for (planetnum_t pnum = 1; pnum <= star->numplanets(); ++pnum) {
      ctx.em.mutate_planet(snum, pnum, [&](Planet& p) {
        p.recalculate_mobilization(*ctx.em.peek_sectormap(snum, pnum));
      });
    }
  }

  // 1. Direct planet population & troops desyncs caught in both modes
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.admin_override_demographics(
        {.popn = p.popn() + 100, .troops = p.troops() + 10});
  });
  const auto pop_errs = test::find_universe_invariant_violations(ctx.em);
  test::expect_eq(pop_errs.size(), 2zu);
  test::expect_contains(pop_errs[0], "population");
  test::expect_contains(pop_errs[1], "troops");

  // Restore planet popn/troops, inject colony demographic & readiness desync
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
    p.admin_override_colony_demographics(
        races.empire, {.popn = p.colony(races.empire).popn() + 50,
                       .comread = 77U,
                       .guns = 9});
  });
  test::expect_true(test::find_universe_invariant_violations(ctx.em).empty(),
                    "Standard mode permits test colony overrides");
  const auto full_errs = test::find_universe_invariant_violations(
      ctx.em, test::InvariantMode::FullPostTurn);
  test::expect_ge(full_errs.size(), 3zu);

  // Restore colony totals, add empty-sector colony stats + desync Star
  // inhabited bitmap
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.recalculate_mobilization(*ctx.em.peek_sectormap(1, 1));
    p.admin_override_colony_demographics(races.nomad, {.popn = 25});
  });
  ctx.em.mutate_star(2, [&](Star& s) {
    s.mark_inhabited_by(races.newcomer);
    s.clear_inhabited_by(races.empire);
  });
  const auto star_errs = test::find_universe_invariant_violations(
      ctx.em, test::InvariantMode::FullPostTurn);
  test::expect_ge(star_errs.size(), 3zu);
}

void test_sector_wasted_and_unowned_desyncs_caught() {
  TestContext ctx;
  ctx.with_races();

  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    auto& wasted = smap.get({2, 2});
    wasted.set_condition(SectorType::SEC_WASTED);
    wasted.set_efficiency_bounded(25);
    wasted.set_mobilization(0);

    auto& wasted_mob = smap.get({2, 3});
    wasted_mob.set_condition(SectorType::SEC_WASTED);
    wasted_mob.set_efficiency_bounded(0);
    wasted_mob.set_mobilization(10);

    auto& unowned = smap.get({3, 3});
    unowned.clear_owner();
    unowned.set_popn_exact(400);

    auto& unowned_troops = smap.get({3, 4});
    unowned_troops.clear_owner();
    unowned_troops.set_troops(15);
  });

  const auto errs = test::find_universe_invariant_violations(ctx.em);
  test::expect_ge(errs.size(), 4zu);
  bool saw_wasted = false;
  bool saw_unowned = false;
  for (const auto& e : errs) {
    if (e.contains("Wasted sector")) saw_wasted = true;
    if (e.contains("Unowned sector")) saw_unowned = true;
  }
  test::expect_true(saw_wasted, "Wasted sector eff/mob must be flagged");
  test::expect_true(saw_unowned, "Unowned sector popn/troops must be flagged");
}

void test_ship_cycle_bounds_and_invariants_caught() {
  // 1. Cyclic LEVEL_SHIP carrier docking in memory (c1 -> c2 -> c1)
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    const shipnum_t c1 = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                             .owned_by(races.empire, 1)
                             .in_star_orbit(1)
                             .with_max_hangar(20)
                             .build();
    const shipnum_t c2 = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                             .owned_by(races.empire, 1)
                             .docked_to(c1)
                             .with_max_hangar(20)
                             .build();
    ctx.em.mutate_ship(c1,
                       [&](Ship& carrier) { carrier.dock_into_carrier(c2); });

    const auto errs = test::find_universe_invariant_violations(ctx.em);
    test::expect_false(errs.empty());
    test::expect_contains(errs[0], "Carrier docking cycle detected");
  }

  // 2. Dead active ship breaks live-ship, Gov_ship, protect, mirror, and
  // transporter links
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    const shipnum_t victim = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .build();
    const shipnum_t escort = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .build();
    const shipnum_t mirror = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                                 .owned_by(races.empire, 1)
                                 .in_star_orbit(1)
                                 .build();
    const shipnum_t xport = TestShipBuilder(ctx.em, ShipType::OTYPE_TRANSDEV)
                                .owned_by(races.empire, 1)
                                .in_star_orbit(1)
                                .build();
    ctx.em.mutate_race(races.empire, [&](Race& r) { r.set_gov_ship(victim); });
    ctx.em.mutate_ship(escort, [&](Ship& s) { s.set_protect_ship(victim); });
    ctx.em.mutate_as<SpaceMirrorShip>(
        mirror, [&](SpaceMirrorShip& m) { m.aim_at_ship(victim); });
    ctx.em.mutate_as<TransporterShip>(
        xport, [&](TransporterShip& t) { t.set_target_ship(victim); });

    auto scope = ctx.em.create_deferred_write_scope();
    ctx.em.mutate_ship(victim, [](Ship& s) { s.mark_destroyed(); });

    const auto errs = test::find_universe_invariant_violations(ctx.em);
    scope.rollback();
    test::expect_ge(errs.size(), 5zu);
    bool saw_dead = false;
    bool saw_protect = false;
    bool saw_mirror = false;
    bool saw_xport = false;
    bool saw_gov = false;
    for (const auto& e : errs) {
      if (e.contains("Dead ship")) saw_dead = true;
      if (e.contains("protects non-existent or dead")) saw_protect = true;
      if (e.contains("aims mirror at non-existent or dead")) saw_mirror = true;
      if (e.contains("targets transporter at non-existent or dead")) {
        saw_xport = true;
      }
      if (e.contains("missing or dead Gov_ship")) saw_gov = true;
    }
    test::expect_true(saw_dead);
    test::expect_true(saw_protect);
    test::expect_true(saw_mirror);
    test::expect_true(saw_xport);
    test::expect_true(saw_gov);
  }

  // 3. In-memory Ship::validate_invariants() failure (invalid gun caliber)
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    const shipnum_t s = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                            .owned_by(races.empire, 1)
                            .in_star_orbit(1)
                            .build();
    auto scope = ctx.em.create_deferred_write_scope();
    ctx.em.mutate_ship(s, [](Ship& ship) {
      ship.set_primary_battery(2, static_cast<guntype_t>(99));
    });

    const auto errs = test::find_universe_invariant_violations(ctx.em);
    scope.rollback();
    bool saw_validate = false;
    for (const auto& e : errs) {
      if (e.contains("validate_invariants()")) saw_validate = true;
    }
    test::expect_true(saw_validate);
  }

  // 4. Out-of-bounds landed ship coordinates flagged
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
        .owned_by(races.empire, 1)
        .landed_on(1, 1, {99, 99})
        .build();
    const auto errs = test::find_universe_invariant_violations(ctx.em);
    test::expect_false(errs.empty());
    test::expect_contains(errs[0], "out-of-bounds land_coords");
  }
}

void test_deity_owns_nothing_caught() {
  // 1. Ship owned by RaceRole::God
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
        .owned_by(races.deity, 1)
        .in_star_orbit(1)
        .build();
    const auto errs = test::find_universe_invariant_violations(ctx.em);
    test::expect_true(std::ranges::any_of(errs, [](std::string_view e) {
      return e.contains("owned by Deity race");
    }));
  }

  // 2. Colony record owned by RaceRole::God (even with 0 sectors)
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    ctx.em.mutate_planet(
        1, 2, [&](Planet& p) { (void)p.ensure_colony(races.deity); });
    const auto errs = test::find_universe_invariant_violations(ctx.em);
    test::expect_true(std::ranges::any_of(errs, [](std::string_view e) {
      return e.contains("colony record for Deity player 1");
    }));
  }

  // 3. Sector owned by RaceRole::God
  {
    TestContext ctx;
    const auto races = ctx.with_races();
    ctx.em.mutate_sectormap(1, 2, [&](SectorMap& smap) {
      smap.get({0, 0}).set_owner(races.deity);
    });
    const auto errs = test::find_universe_invariant_violations(ctx.em);
    test::expect_true(std::ranges::any_of(errs, [](std::string_view e) {
      return e.contains("is owned by Deity player 1");
    }));
  }
}

void test_dispatch_and_matrix_validation() {
  TestContext ctx;
  const auto races = ctx.with_races();
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_planet(PlanetId{1, 1});

  ctx.assert_dispatch_success(g, "mobilize 45");
  ctx.assert_dispatch_rejected(g, "mobilize 150");

  // Verify suppress_auto_invariants() suppresses checks and restores on exit
  {
    const auto suppress = ctx.suppress_auto_invariants();
    ctx.em.mutate_planet(1, 1, [](Planet& p) {
      p.admin_override_demographics({.popn = p.popn() + 100});
    });
    ctx.assert_dispatch_success(g, "mobilize 50");
    test::expect_false(
        test::find_universe_invariant_violations(ctx.em).empty());
    ctx.em.mutate_planet(1, 1, [&](Planet& p) {
      p.sync_demographics(*ctx.em.peek_sectormap(1, 1));
    });
  }

  TestCommandMatrix(ctx, "mobilize")
      .with_valid_command("mobilize 60")
      .with_invalid_command("mobilize 999")
      .with_expected_star_ap(1)
      .run_matrix(g);
}

}  // namespace

int main() {
  test_valid_universe_passes_both_modes();
  test_demographic_and_inhabited_desyncs_caught();
  test_sector_wasted_and_unowned_desyncs_caught();
  test_ship_cycle_bounds_and_invariants_caught();
  test_deity_owns_nothing_caught();
  test_dispatch_and_matrix_validation();

  std::println(std::cout, "\n✅ All universe_invariants tests passed!");
  return 0;
}
