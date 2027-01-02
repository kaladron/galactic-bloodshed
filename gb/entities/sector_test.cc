// SPDX-License-Identifier: Apache-2.0

/// \file sector_test.cc
/// \brief Unit tests for Sector domain methods, devastation, supernova
/// radiation, and invariant handling.

import gb.entities;
import gb.log;
import test;
import std;

namespace {

void test_sector_devastate() {
  Sector sector = make_test_sector({
      .coords = {2, 3},
      .eff = 85,
      .fert = 90,
      .mobilization = 30,
      .crystals = 5,
      .resource = 250,
      .popn = 1500,
      .troops = 200,
      .owner = player_t{2},
      .type = SectorType::SEC_LAND,
      .condition = SectorType::SEC_LAND,
  });

  test::expect_true(sector.is_owned());
  test::expect_false(sector.is_empty());
  test::expect_false(sector.is_wasted());

  sector.devastate();

  test::expect_eq(sector.get_condition(), SectorType::SEC_WASTED);
  test::expect_true(sector.is_wasted());
  test::expect_eq(sector.owner(), std::nullopt);
  test::expect_eq(sector.get_owner(), player_t{0});
  test::expect_eq(sector.get_popn(), 0);
  test::expect_eq(sector.get_troops(), 0);
  test::expect_eq(sector.get_mobilization(), 0);
  test::expect_eq(sector.get_eff(), 0);
  test::expect_true(sector.is_empty());
  test::expect_false(sector.is_owned());

  // Coordinates and geology remain intact
  test::expect_eq(sector.coords().x, 2);
  test::expect_eq(sector.coords().y, 3);
  test::expect_eq(sector.get_type(), SectorType::SEC_LAND);
}

void test_sector_apply_supernova() {
  seed_rand(42);

  // Test active supernova stage (< 14): resource + 1, fert - 20%, ~50% popn
  // killed
  Sector sector = make_test_sector({
      .fert = 100,
      .resource = 50,
      .popn = 1000,
      .owner = player_t{2},
  });

  sector.apply_supernova(5);
  test::expect_eq(sector.get_resource(), 51);
  test::expect_eq(sector.get_fert(), 80);
  test::expect_true(sector.get_popn() > 400 && sector.get_popn() < 600);
  test::expect_eq(sector.get_owner(), player_t{2});

  // Test terminal supernova stage 14: resource + 1, fert - 20%, full wipe
  Sector dying_sector = make_test_sector({
      .coords = {1, 1},
      .eff = 90,
      .fert = 80,
      .mobilization = 70,
      .resource = 10,
      .popn = 500,
      .troops = 50,
      .owner = player_t{2},
  });

  dying_sector.apply_supernova(14);
  test::expect_eq(dying_sector.get_resource(), 11);
  test::expect_eq(dying_sector.get_fert(), 64);
  test::expect_eq(dying_sector.get_eff(), 0);
  test::expect_eq(dying_sector.get_mobilization(), 0);
  test::expect_eq(dying_sector.get_popn(), 0);
  test::expect_eq(dying_sector.get_troops(), 0);
  test::expect_eq(dying_sector.owner(), std::nullopt);
  test::expect_eq(dying_sector.get_owner(), player_t{0});
  test::expect_true(dying_sector.is_empty());
}

void test_sector_plating_and_ownership() {
  // Land sector plating
  Sector land = make_test_sector({
      .eff = 40,
      .condition = SectorType::SEC_LAND,
  });
  land.plate();
  test::expect_eq(land.get_eff(), 100);
  test::expect_eq(land.get_condition(), SectorType::SEC_PLATED);
  test::expect_true(land.is_plated());

  // Gas sector plating (efficiency goes to 100, but condition remains SEC_GAS)
  Sector gas = make_test_sector({
      .eff = 40,
      .condition = SectorType::SEC_GAS,
  });
  gas.plate();
  test::expect_eq(gas.get_eff(), 100);
  test::expect_eq(gas.get_condition(), SectorType::SEC_GAS);
  test::expect_false(gas.is_plated());

  // clear_owner_if_empty
  Sector populated = make_test_sector({
      .popn = 100,
      .owner = player_t{2},
  });
  populated.clear_owner_if_empty();
  test::expect_eq(populated.get_owner(), player_t{2});

  Sector empty = make_test_sector({
      .owner = player_t{2},
  });
  empty.clear_owner_if_empty();
  test::expect_eq(empty.owner(), std::nullopt);
  test::expect_eq(empty.get_owner(), player_t{0});
}

void test_sector_invariants() {
  Sector s1 = make_test_sector({
      .coords = {0, 0},
      .eff = 50,
      .fert = 50,
      .resource = 100,
      .popn = 500,
      .owner = player_t{2},
  });
  Sector s2 = make_test_sector({
      .coords = {0, 1},
      .eff = 50,
      .fert = 50,
      .resource = 100,
      .popn = 200,
      .owner = player_t{2},
  });

  // Population transfer
  s1.transfer_popn_to(s2, 100);
  test::expect_eq(s1.get_popn(), 400);
  test::expect_eq(s2.get_popn(), 300);

  // Transfer clamping when exceeding source
  s1.transfer_popn_to(s2, 1000);
  test::expect_eq(s1.get_popn(), 0);
  test::expect_eq(s2.get_popn(), 700);

  // Efficiency & Fertility bounds (0-100)
  s1.set_fert(150);
  test::expect_eq(s1.get_fert(), 100);
  s1.set_fert(-20);
  test::expect_eq(s1.get_fert(), 0);

  s1.set_efficiency_bounded(150);
  test::expect_eq(s1.get_eff(), 100);
  s1.set_efficiency_bounded(-20);
  test::expect_eq(s1.get_eff(), 0);

  s1.improve_efficiency(50);
  test::expect_eq(s1.get_eff(), 50);
  s1.improve_efficiency(80);  // Saturates at 100
  test::expect_eq(s1.get_eff(), 100);

  s1.degrade_efficiency(30);
  test::expect_eq(s1.get_eff(), 70);
  s1.degrade_efficiency(100);  // Bottoms at 0
  test::expect_eq(s1.get_eff(), 0);

  // Resources
  s1.add_resource(50);
  test::expect_eq(s1.get_resource(), 150);
  s1.subtract_resource(50);
  test::expect_eq(s1.get_resource(), 100);
  s1.subtract_resource(-20);  // Negative ignored
  test::expect_eq(s1.get_resource(), 100);
  s1.subtract_resource(200);  // Clamps to 0
  test::expect_eq(s1.get_resource(), 0);
}

void test_sector_terraform() {
  Sector sector = make_test_sector({
      .eff = 80,
      .mobilization = 50,
      .popn = 1000,
      .troops = 100,
      .owner = player_t{2},
      .type = SectorType::SEC_SEA,
      .condition = SectorType::SEC_ICE,
  });

  sector.terraform(SectorType::SEC_LAND);
  test::expect_eq(sector.get_condition(), SectorType::SEC_LAND);
  test::expect_eq(sector.get_type(), SectorType::SEC_SEA);  // Geology preserved
  test::expect_eq(sector.get_eff(), 0);
  test::expect_eq(sector.get_mobilization(), 0);
  test::expect_eq(sector.get_popn(), 0);
  test::expect_eq(sector.get_troops(), 0);
  test::expect_eq(sector.owner(), std::nullopt);
  test::expect_eq(sector.get_owner(), player_t{0});
  test::expect_true(sector.is_empty());
}

void test_sector_colonize_and_claim() {
  Sector sector = make_test_sector({
      .condition = SectorType::SEC_FOREST,
  });

  sector.colonize(player_t{2}, 2);
  test::expect_eq(sector.get_owner(), player_t{2});
  test::expect_eq(sector.get_popn(), 2);
  test::expect_eq(sector.get_troops(), 0);
  test::expect_true(sector.is_owned());

  sector.claim(player_t{3});
  test::expect_eq(sector.get_owner(), player_t{3});

  sector.clear_colony();
  test::expect_false(sector.is_owned());
  test::expect_eq(sector.owner(), std::nullopt);
  test::expect_eq(sector.get_popn(), 0);
}

void test_sector_troops_and_mobilization() {
  Sector sector = make_test_sector({
      .mobilization = 20,
      .troops = 50,
  });

  // Mobilization adjustment & clamping
  sector.adjust_mobilization(15);
  test::expect_eq(sector.get_mobilization(), 35);
  sector.adjust_mobilization(-40);  // Bottoms at 0
  test::expect_eq(sector.get_mobilization(), 0);
  sector.adjust_mobilization(150);  // Caps at 100
  test::expect_eq(sector.get_mobilization(), 100);

  sector.set_mobilization_bounded(45);
  test::expect_eq(sector.get_mobilization(), 45);
  sector.clear_mobilization();
  test::expect_eq(sector.get_mobilization(), 0);
  sector.set_mobilization_bounded(200);  // Clamps to 100
  test::expect_eq(sector.get_mobilization(), 100);
  sector.set_mobilization_bounded(-10);  // Clamps to 0
  test::expect_eq(sector.get_mobilization(), 0);

  // Troops operations
  sector.add_troops(25);
  test::expect_eq(sector.get_troops(), 75);
  sector.subtract_troops(10);
  test::expect_eq(sector.get_troops(), 65);
  sector.subtract_troops(100);  // Clamps to 0
  test::expect_eq(sector.get_troops(), 0);

  sector.set_troops_exact(100);
  test::expect_eq(sector.get_troops(), 100);
  sector.clear_troops();
  test::expect_eq(sector.get_troops(), 0);
}

void test_sector_transfer_autoclaim() {
  Sector source = make_test_sector({
      .popn = 100,
      .owner = player_t{2},
  });
  Sector target = make_test_sector({
      .popn = 0,
  });

  source.transfer_popn_to(target, 40);
  test::expect_eq(source.get_popn(), 60);
  test::expect_eq(target.get_popn(), 40);
  test::expect_eq(target.get_owner(), player_t{2});
}

void test_sectormap_range_views() {
  Planet planet{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, 2}};
  SectorMap smap(planet);

  // Setup sectors:
  // (0,0): owner 2, popn 100 (populated)
  // (1,0): owner 2, popn 0 (unpopulated)
  // (0,1): owner 3, popn 50 (populated)
  // (1,1): unowned, popn 0
  smap.get(Coordinates{0, 0}).set_owner(2);
  smap.get(Coordinates{0, 0}).set_popn_exact(100);

  smap.get(Coordinates{1, 0}).set_owner(2);
  smap.get(Coordinates{1, 0}).set_popn_exact(0);

  smap.get(Coordinates{0, 1}).set_owner(3);
  smap.get(Coordinates{0, 1}).set_popn_exact(50);

  smap.get(Coordinates{1, 1}).clear_owner();
  smap.get(Coordinates{1, 1}).set_popn_exact(0);

  // 1. Direct SectorMap iteration
  std::size_t total_count = 0;
  for (const Sector& s : smap) {
    test::expect_false(s.is_wasted());
    ++total_count;
  }
  test::expect_eq(total_count, 4UL);

  // 2. smap.owned()
  std::size_t owned_count = 0;
  for (const Sector& s : smap.owned()) {
    test::expect_true(s.is_owned());
    ++owned_count;
  }
  test::expect_eq(owned_count, 3UL);

  // 2. smap.owned_by()
  std::size_t p2_count = 0;
  for (const Sector& s : smap.owned_by(player_t{2})) {
    test::expect_eq(s.get_owner(), player_t{2});
    ++p2_count;
  }
  test::expect_eq(p2_count, 2UL);

  std::size_t p3_count = 0;
  for (const Sector& s : smap.owned_by(player_t{3})) {
    test::expect_eq(s.get_owner(), player_t{3});
    ++p3_count;
  }
  test::expect_eq(p3_count, 1UL);

  // 3. smap.populated()
  std::size_t pop_count = 0;
  for (const Sector& s : smap.populated()) {
    test::expect_true(s.is_populated());
    ++pop_count;
  }
  test::expect_eq(pop_count, 2UL);

  // 4. smap.populated_by()
  std::size_t p2_pop_count = 0;
  for (const Sector& s : smap.populated_by(player_t{2})) {
    test::expect_eq(s.get_owner(), player_t{2});
    test::expect_true(s.is_populated());
    ++p2_pop_count;
  }
  test::expect_eq(p2_pop_count, 1UL);

  // 5. Mutable iteration through view
  for (Sector& s : smap.owned_by(player_t{2})) {
    s.add_resource(50);
  }
  test::expect_eq(smap.get(Coordinates{0, 0}).get_resource(), 50);
  test::expect_eq(smap.get(Coordinates{1, 0}).get_resource(), 50);
  test::expect_eq(smap.get(Coordinates{0, 1}).get_resource(), 0);

  // 6. Const SectorMap range views
  const SectorMap& const_smap = smap;
  test::expect_throws<std::out_of_range>(
      [&]() { static_cast<void>(const_smap.get_const_ref({-1, 0})); });
  test::expect_throws<std::out_of_range>(
      [&]() { static_cast<void>(const_smap.get(2, 0)); });
  test::expect_throws<std::out_of_range>(
      [&]() { static_cast<void>(const_smap.get(0, 2)); });
  std::size_t const_owned_count = 0;
  for (const Sector& s : const_smap.owned_by(player_t{2})) {
    test::expect_eq(s.get_resource(), 50);
    ++const_owned_count;
  }
  test::expect_eq(const_owned_count, 2UL);

  // 7. smap.filter(pred) and dirty-tracking safety
  smap.clear_dirty();
  test::expect_eq(smap.dirty_count(), 0UL);

  std::size_t filtered_count = 0;
  for (Sector& s : smap.filter([&](const Sector& s) noexcept {
         return s.is_owned_by(2) && s.get_popn() > 0;
       })) {
    s.add_resource(25);
    ++filtered_count;
  }
  test::expect_eq(filtered_count, 1UL);
  test::expect_eq(smap.dirty_count(), 1UL);
  test::expect_true(smap.is_dirty({0, 0}));
  test::expect_false(smap.is_dirty({1, 0}));
  test::expect_false(smap.is_dirty({0, 1}));
  test::expect_false(smap.is_dirty({1, 1}));

  // Non-matching filter marks zero sectors dirty
  smap.clear_dirty();
  for (Sector& s : smap.filter([](const Sector&) noexcept { return false; })) {
    s.add_resource(100);
  }
  test::expect_eq(smap.dirty_count(), 0UL);

  // Filter with member function pointer
  std::size_t occupied_count = 0;
  for (const Sector& s : smap.filter(&Sector::is_occupied)) {
    test::expect_true(s.is_occupied());
    ++occupied_count;
  }
  test::expect_eq(occupied_count, 2UL);

  // 8. smap.shuffle_if(pred) and dirty-tracking safety
  smap.clear_dirty();
  std::size_t shuffled_matches = 0;
  for (Sector& s : smap.shuffle_if(
           [](const Sector& s) noexcept { return s.is_owned_by(3); })) {
    s.add_resource(10);
    ++shuffled_matches;
  }
  test::expect_eq(shuffled_matches, 1UL);
  test::expect_eq(smap.dirty_count(), 1UL);
  test::expect_true(smap.is_dirty({0, 1}));
  test::expect_false(smap.is_dirty({0, 0}));

  // Non-matching shuffle_if marks zero sectors dirty
  smap.clear_dirty();
  for (Sector& s :
       smap.shuffle_if([](const Sector&) noexcept { return false; })) {
    s.add_resource(100);
  }
  test::expect_eq(smap.dirty_count(), 0UL);

  // Const shuffle_if with member function pointer
  std::size_t const_shuffled_count = 0;
  for (const Sector& s : const_smap.shuffle_if(&Sector::is_occupied)) {
    test::expect_true(s.is_occupied());
    ++const_shuffled_count;
  }
  test::expect_eq(const_shuffled_count, 2UL);

  // 9. smap.within_box(low, high) and dirty tracking
  smap.clear_dirty();
  std::size_t box_count = 0;
  for (Sector& s : smap.within_box(Coordinates{0, 0}, Coordinates{0, 1})) {
    s.add_resource(5);
    ++box_count;
  }
  test::expect_eq(box_count, 2UL);
  test::expect_eq(smap.dirty_count(), 2UL);
  test::expect_true(smap.is_dirty({0, 0}));
  test::expect_true(smap.is_dirty({0, 1}));
  test::expect_false(smap.is_dirty({1, 0}));
  test::expect_false(smap.is_dirty({1, 1}));

  // Const within_box
  std::size_t const_box_count = 0;
  for (const Sector& s :
       const_smap.within_box(Coordinates{1, 0}, Coordinates{1, 1})) {
    test::expect_eq(s.coords().x, 1);
    ++const_box_count;
  }
  test::expect_eq(const_box_count, 2UL);

  // 10. smap.rows() const 1D span slices
  std::size_t row_count = 0;
  for (const auto row : const_smap.rows()) {
    test::expect_eq(row.size(), 2UL);
    for (const Sector& s : row) {
      test::expect_eq(s.coords().y, static_cast<int>(row_count));
    }
    ++row_count;
  }
  test::expect_eq(row_count, 2UL);
}

void test_sector_resource_and_crystal_predicates() {
  Sector empty_res = make_test_sector({
      .crystals = 0,
      .resource = 0,
  });
  test::expect_false(empty_res.has_resource());
  test::expect_false(empty_res.has_crystals());

  Sector with_res = make_test_sector({
      .crystals = 5,
      .resource = 100,
  });
  test::expect_true(with_res.has_resource());
  test::expect_true(with_res.has_crystals());
}

void test_sector_colonizable_predicates() {
  Race race{};
  race.set_likesbest(SectorType::SEC_FOREST);

  // 1. Unowned, non-wasted, matching climate -> colonizable
  Sector candidate = make_test_sector({
      .condition = SectorType::SEC_FOREST,
  });
  test::expect_true(candidate.is_colonizable_by(race));
  test::expect_true(candidate.is_colonizable_by(SectorType::SEC_FOREST));

  // 2. Already owned -> not colonizable
  Sector owned = make_test_sector({
      .owner = player_t{2},
      .condition = SectorType::SEC_FOREST,
  });
  test::expect_false(owned.is_colonizable_by(race));
  test::expect_false(owned.is_colonizable_by(SectorType::SEC_FOREST));

  // 3. Wasted -> not colonizable
  Sector wasted = make_test_sector({
      .condition = SectorType::SEC_WASTED,
  });
  test::expect_false(wasted.is_colonizable_by(race));
  test::expect_false(wasted.is_colonizable_by(SectorType::SEC_FOREST));

  // 4. Unowned, non-wasted, different climate -> not colonizable
  Sector desert = make_test_sector({
      .condition = SectorType::SEC_DESERT,
  });
  test::expect_false(desert.is_colonizable_by(race));
  test::expect_false(desert.is_colonizable_by(SectorType::SEC_FOREST));
}

void test_sector_bombardable_and_ownership_predicates() {
  // 1. Owned by enemy, valid condition -> bombardable
  Sector enemy_sector = make_test_sector({
      .owner = player_t{2},
      .condition = SectorType::SEC_LAND,
  });
  test::expect_true(enemy_sector.is_bombardable_by(player_t{3}));
  test::expect_true(enemy_sector.is_owned_by(player_t{2}));
  test::expect_false(enemy_sector.is_owned_by(player_t{3}));

  // 2. Owned by attacker -> not bombardable
  test::expect_false(enemy_sector.is_bombardable_by(player_t{2}));

  // 3. Unowned -> not bombardable
  Sector unowned_sector = make_test_sector({
      .condition = SectorType::SEC_LAND,
  });
  test::expect_false(unowned_sector.is_bombardable_by(player_t{3}));
  test::expect_false(unowned_sector.is_owned_by(player_t{3}));
  test::expect_false(unowned_sector.is_owned_by(player_t{0}));

  // 4. Owned by enemy, but wasted -> not bombardable
  Sector wasted_enemy_sector = make_test_sector({
      .owner = player_t{2},
      .condition = SectorType::SEC_WASTED,
  });
  test::expect_false(wasted_enemy_sector.is_bombardable_by(player_t{3}));
}

void test_sector_recover_fertility() {
  Race race{};
  race.set_fertilize(100);

  // 1. Natural fertilization at 100% succeeds on every roll up to 100
  seed_rand(42);
  for (int i = 0; i < 200; ++i) {
    Sector sector = make_test_sector({
        .fert = 98,
        .type = SectorType::SEC_LAND,
        .condition = SectorType::SEC_LAND,
    });
    sector.recover_fertility(race);
    test::expect_eq(sector.get_fert(), 99);
  }

  // 2. Fertility is strictly capped at 100
  Sector max_fert = make_test_sector({
      .fert = 100,
      .type = SectorType::SEC_LAND,
      .condition = SectorType::SEC_LAND,
  });
  max_fert.recover_fertility(race);
  test::expect_eq(max_fert.get_fert(), 100);

  // 3. Wasted sectors do not gain fertility from fertilization
  Sector wasted = make_test_sector({
      .fert = 50,
      .type = SectorType::SEC_LAND,
      .condition = SectorType::SEC_WASTED,
  });
  // Temporarily disable natural repair to test fertility isolation
  wasted.recover_fertility(race);
  test::expect_eq(wasted.get_fert(), 50);

  // 4. Natural repair restores wasted sector to original geology type
  bool repaired = false;
  for (int i = 0; i < 200; ++i) {
    wasted.recover_fertility(race);
    if (!wasted.is_wasted()) {
      repaired = true;
      break;
    }
  }
  test::expect_true(repaired);
  test::expect_eq(wasted.get_condition(), SectorType::SEC_LAND);
}

void test_sector_update_efficiency() {
  Race race{};
  race.set_player_id(player_t{2});
  race.set_metabolism(10.0);
  race.set_like(SectorType::SEC_LAND, 1.0);
  race.set_like(SectorType::SEC_GAS, 1.0);

  Planet planet{PlanetId{1, 1}};
  planet.ensure_colony(2).set_tax(0);  // 100% chance of development

  // 1. Unowned sector does not mutate or throw
  Sector unowned = make_test_sector({
      .eff = 50,
      .condition = SectorType::SEC_LAND,
  });
  unowned.update_efficiency(race, planet);
  test::expect_eq(unowned.get_eff(), 50);

  // 2. Owned sector develops efficiency based on metabolism
  Sector developing = make_test_sector({
      .eff = 20,
      .owner = player_t{2},
      .condition = SectorType::SEC_LAND,
  });
  seed_rand(42);
  static_assert(!noexcept(developing.update_efficiency(race, planet)));
  developing.update_efficiency(race, planet);
  test::expect_true(developing.get_eff() > 20);

  // 3. Reaching 100% efficiency automatically plates land sector
  Sector near_max = make_test_sector({
      .eff = 95,
      .owner = player_t{2},
      .condition = SectorType::SEC_LAND,
  });
  near_max.update_efficiency(race, planet);
  test::expect_eq(near_max.get_eff(), 100);
  test::expect_eq(near_max.get_condition(), SectorType::SEC_PLATED);
  test::expect_true(near_max.is_plated());

  // 4. Gas sectors plate to 100% efficiency but retain SEC_GAS condition
  Sector gas_sector = make_test_sector({
      .eff = 95,
      .owner = player_t{2},
      .condition = SectorType::SEC_GAS,
  });
  gas_sector.update_efficiency(race, planet);
  test::expect_eq(gas_sector.get_eff(), 100);
  test::expect_eq(gas_sector.get_condition(), SectorType::SEC_GAS);
  test::expect_false(gas_sector.is_plated());

  // 5. Already at 100% efficiency triggers plating directly
  Sector already_max = make_test_sector({
      .eff = 100,
      .owner = player_t{2},
      .condition = SectorType::SEC_LAND,
  });
  already_max.update_efficiency(race, planet);
  test::expect_eq(already_max.get_condition(), SectorType::SEC_PLATED);
}

void test_sector_produce_resources() {
  Race race{};
  race.set_player_id(player_t{2});
  race.set_metabolism(1.0);

  // 1. Unowned sector does not produce or throw
  Sector unowned = make_test_sector({
      .eff = 100,
      .resource = 500,
      .condition = SectorType::SEC_LAND,
  });
  const Stockpile unowned_prod = unowned.produce_resources(race);
  test::expect_eq(unowned.get_resource(), 500);
  test::expect_true(unowned_prod.empty());

  // 2. Standard resource extraction on land sector
  Sector land = make_test_sector({
      .eff = 100,
      .mobilization = 0,
      .resource = 1000,
      .owner = player_t{2},
      .condition = SectorType::SEC_LAND,
  });
  seed_rand(42);
  const Stockpile land_prod = land.produce_resources(race);
  const resource_t extracted = 1000 - land.get_resource();
  test::expect_true(extracted > 0);
  test::expect_eq(land_prod.resources, extracted);
  test::expect_eq(land_prod.destruct, 0);
  test::expect_eq(land_prod.fuel, extracted);

  // 3. Gas sector doubles fuel production
  Sector gas = make_test_sector({
      .eff = 100,
      .mobilization = 0,
      .resource = 1000,
      .owner = player_t{2},
      .condition = SectorType::SEC_GAS,
  });
  seed_rand(42);
  const Stockpile gas_prod = gas.produce_resources(race);
  const resource_t gas_extracted = 1000 - gas.get_resource();
  test::expect_true(gas_extracted > 0);
  test::expect_eq(gas_prod.resources, gas_extracted);
  test::expect_eq(gas_prod.fuel, gas_extracted * 2);

  // 4. Mobilized sector produces destruct instead of resources
  Sector mobilized = make_test_sector({
      .eff = 100,
      .mobilization = 100,
      .resource = 1000,
      .owner = player_t{2},
      .condition = SectorType::SEC_LAND,
  });
  seed_rand(42);
  const Stockpile mob_prod = mobilized.produce_resources(race);
  const resource_t mob_extracted = 1000 - mobilized.get_resource();
  test::expect_true(mob_extracted > 0);
  test::expect_eq(mob_prod.resources, 0);
  test::expect_eq(mob_prod.destruct, mob_extracted);

  // 5. Continuous fractional metabolism scaling
  Race low_metabolism{};
  low_metabolism.set_player_id(player_t{2});
  low_metabolism.set_metabolism(0.5);
  Sector frac_sector = make_test_sector({
      .eff = 100,
      .mobilization = 0,
      .resource = 1000,
      .owner = player_t{2},
      .condition = SectorType::SEC_LAND,
  });
  seed_rand(42);
  const Stockpile frac_prod = frac_sector.produce_resources(low_metabolism);
  const resource_t frac_extracted = 1000 - frac_sector.get_resource();
  test::expect_true(frac_extracted > 0);
  test::expect_eq(frac_prod.resources, frac_extracted);

  // 6. Sector depletion cannot exceed available resource
  Race productive_race{};
  productive_race.set_player_id(player_t{2});
  productive_race.set_metabolism(10.0);
  Sector scarce_sector = make_test_sector({
      .eff = 100,
      .mobilization = 0,
      .resource = 5,
      .owner = player_t{2},
      .condition = SectorType::SEC_LAND,
  });
  const Stockpile dep_prod = scarce_sector.produce_resources(productive_race);
  test::expect_eq(scarce_sector.get_resource(), 0);
  test::expect_eq(dep_prod.resources, 5);

  // 7. Zero resource or zero efficiency produces nothing
  Sector empty_sec = make_test_sector({
      .eff = 0,
      .resource = 100,
      .owner = player_t{2},
      .condition = SectorType::SEC_LAND,
  });
  const Stockpile empty_prod = empty_sec.produce_resources(race);
  test::expect_eq(empty_sec.get_resource(), 100);
  test::expect_true(empty_prod.empty());
}

void test_sector_mine_crystals() {
  Race race{};
  race.set_player_id(player_t{2});
  race.set_discovery(&TechDiscoveries::crystal);

  // 1. Unowned sector cannot be mined
  Sector unowned = make_test_sector({
      .eff = 100,
      .crystals = 5,
  });
  test::expect_false(unowned.mine_crystals(race));
  test::expect_eq(unowned.get_crystals(), 5);

  // 2. Sector with no crystals returns false
  Sector empty = make_test_sector({
      .eff = 100,
      .crystals = 0,
      .owner = player_t{2},
  });
  test::expect_false(empty.mine_crystals(race));

  // 3. Race without crystal discovery cannot mine
  Race undiscovered{};
  undiscovered.set_player_id(player_t{2});
  undiscovered.set_discovery(&TechDiscoveries::crystal, false);
  Sector with_crystals = make_test_sector({
      .eff = 100,
      .crystals = 5,
      .owner = player_t{2},
  });
  test::expect_false(with_crystals.mine_crystals(undiscovered));
  test::expect_eq(with_crystals.get_crystals(), 5);

  // 4. Sector with zero efficiency cannot mine
  Sector zero_eff = make_test_sector({
      .eff = 0,
      .crystals = 5,
      .owner = player_t{2},
  });
  test::expect_false(zero_eff.mine_crystals(race));
  test::expect_eq(zero_eff.get_crystals(), 5);

  // 5. Sector with 100% efficiency and discovery mines 1 crystal
  Sector rich = make_test_sector({
      .eff = 100,
      .crystals = 3,
      .owner = player_t{2},
  });
  test::expect_true(rich.mine_crystals(race));
  test::expect_eq(rich.get_crystals(), 2);
}

void test_sector_deplete_resource() {
  Sector s = make_test_sector({.resource = 100});

  // 1. Partial depletion
  resource_t depleted = s.deplete_resource(35);
  test::expect_eq(depleted, 35);
  test::expect_eq(s.get_resource(), 65);

  // 2. Excess depletion smoothly clamps to 0 without error
  depleted = s.deplete_resource(200);
  test::expect_eq(depleted, 65);
  test::expect_eq(s.get_resource(), 0);

  // 3. Depletion on empty sector returns 0
  depleted = s.deplete_resource(50);
  test::expect_eq(depleted, 0);
  test::expect_eq(s.get_resource(), 0);

  // 4. Zero or negative depletion is a no-op
  s.add_resource(50);
  test::expect_eq(s.deplete_resource(0), 0);
  test::expect_eq(s.deplete_resource(-10), 0);
  test::expect_eq(s.get_resource(), 50);
}

void test_sector_defense_bonus() {
  Sector sea = make_test_sector({.condition = SectorType::SEC_SEA});
  Sector land = make_test_sector({.condition = SectorType::SEC_LAND});
  Sector mount = make_test_sector({.condition = SectorType::SEC_MOUNT});
  Sector desert = make_test_sector({.condition = SectorType::SEC_DESERT});
  Sector forest = make_test_sector({.condition = SectorType::SEC_FOREST});
  Sector plated = make_test_sector({.condition = SectorType::SEC_PLATED});
  Sector wasted = make_test_sector({.condition = SectorType::SEC_WASTED});

  test::expect_eq(sea.defense_bonus(), 1);
  test::expect_eq(land.defense_bonus(), 1);
  test::expect_eq(mount.defense_bonus(), 3);
  test::expect_eq(desert.defense_bonus(), 2);
  test::expect_eq(forest.defense_bonus(), 3);
  test::expect_eq(plated.defense_bonus(), 4);
  test::expect_eq(wasted.defense_bonus(), 0);
  test::expect_throws<std::out_of_range>(
      []() { (void)sector_defense_bonus[static_cast<SectorType>(99)]; });

  test::expect_eq(sea.combat_defense_factor(), 2.0);
  test::expect_eq(mount.combat_defense_factor(), 4.0);
  test::expect_eq(forest.combat_defense_factor(), 4.0);
  test::expect_eq(plated.combat_defense_factor(), 5.0);
  test::expect_eq(wasted.combat_defense_factor(), 1.0);
  test::expect_throws<std::invalid_argument>([]() {
    (void)make_test_sector({.condition = static_cast<SectorType>(99)});
  });
}

void test_sector_type_and_condition_names() {
  static_assert(sector_type_name(SectorType::SEC_SEA) == "ocean");
  static_assert(sector_type_name(SectorType::SEC_LAND) == "land");
  static_assert(sector_type_name(SectorType::SEC_MOUNT) == "mountainous");
  static_assert(sector_type_name(SectorType::SEC_GAS) == "gaseous");
  static_assert(sector_type_name(SectorType::SEC_ICE) == "ice");
  static_assert(sector_type_name(SectorType::SEC_FOREST) == "forest");
  static_assert(sector_type_name(SectorType::SEC_DESERT) == "desert");
  static_assert(sector_type_name(SectorType::SEC_PLATED) == "plated");
  static_assert(sector_type_name(SectorType::SEC_WASTED) == "wasted");
  static_assert(get_sector_char(SectorType::SEC_SEA) == CHAR_SEA);
  static_assert(get_sector_char(SectorType::SEC_WASTED) == CHAR_WASTED);
  []<typename Int = int, typename PT = PlanetType> {
    static_assert(!requires(Int x) { sector_type_name(x); });
    static_assert(!requires(PT pt) { sector_type_name(pt); });
    static_assert(!requires(Int x) { get_sector_char(x); });
    static_assert(!requires(PT pt) { get_sector_char(pt); });
  }();

  Sector s{};
  s.set_type(SectorType::SEC_MOUNT);
  s.set_condition(SectorType::SEC_PLATED);
  test::expect_eq(s.type_name(), "mountainous");
  test::expect_eq(s.condition_name(), "plated");

  s.set_condition(SectorType::SEC_WASTED);
  test::expect_eq(s.condition_name(), "wasted");

  Sector formatted = make_test_sector({
      .coords = {1, 2},
      .eff = 75,
      .fert = 60,
      .mobilization = 40,
      .crystals = 3,
      .resource = 120,
      .popn = 500,
      .troops = 25,
      .owner = player_t{2},
      .type = SectorType::SEC_MOUNT,
      .condition = SectorType::SEC_PLATED,
  });
  test::expect_eq(std::format("{}", formatted), "Efficiency: 75\n"
                                                "Fertility: 60\n"
                                                "Mobilization: 40\n"
                                                "Crystals: 3\n"
                                                "Resource: 120\n"
                                                "Population: 500\n"
                                                "Troops: 25\n"
                                                "Owner: 2\n"
                                                "Type: mountainous\n"
                                                "Condition: plated\n");
}

void test_sector_hydration_setters_and_helpers() {
  // 0. Compile-time SectorPersistence guardrails & constexpr round-trip
  static_assert(!std::is_constructible_v<Sector, const sector_struct&>);
  static_assert(!std::is_copy_constructible_v<Sector>);
  static_assert(!std::is_copy_assignable_v<Sector>);
  static_assert(!std::is_copy_constructible_v<SectorMap>);
  static_assert(!std::is_copy_assignable_v<SectorMap>);
  static_assert(![]<typename T>(std::type_identity<T>) {
    return requires(const T& s) { T{s}; } ||
           requires(T& a, const T& b) { a = b; } ||
           requires(const T& a, const T& b) { a <=> b; } ||
           requires(const T& s) { s.to_struct(); } ||
           requires { &T::validate_sector_struct; };
  }(std::type_identity<Sector>{}));
  static_assert(![]<typename M>(std::type_identity<M>) {
    return requires(const M& m) { M{m}; } || requires(M& a, const M& b) {
      a = b;
    } || requires(M& m, Coordinates c, const sector_struct& s) {
      m.set(c, s);
    } || requires { &M::validated_dimensions; };
  }(std::type_identity<SectorMap>{}));
  static_assert([]() consteval {
    const sector_struct raw{.coords = {2, 3},
                            .eff = 80,
                            .fert = 60,
                            .mobilization = 25,
                            .crystals = 4,
                            .resource = 300,
                            .popn = 500,
                            .troops = 10,
                            .owner = player_t{2},
                            .type = SectorType::SEC_LAND,
                            .condition = SectorType::SEC_PLATED};
    const Sector hydrated = SectorPersistence::from_struct(raw);
    return SectorPersistence::to_struct(hydrated) == raw;
  }());

  // 1. Hydration validation rejects negative counters/coords and owner < 1
  test::expect_throws<std::invalid_argument>([]() {
    (void)SectorPersistence::from_struct(sector_struct{.coords = {-1, 0}});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)SectorPersistence::from_struct(sector_struct{.coords = {0, -1}});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)SectorPersistence::from_struct(sector_struct{.crystals = -1});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)SectorPersistence::from_struct(sector_struct{.resource = -1});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)SectorPersistence::from_struct(sector_struct{.popn = -1});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)SectorPersistence::from_struct(sector_struct{.troops = -1});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)SectorPersistence::from_struct(sector_struct{.owner = player_t{0}});
  });
  test::expect_throws<std::invalid_argument>([]() {
    (void)Sector(Coordinates{0, 0}, 0, 0, 0, 0, -5, 0, 0, std::nullopt,
                 SectorType::SEC_LAND, SectorType::SEC_LAND);
  });
  for (const int raw : {-1, 9, 99}) {
    const auto bad = static_cast<SectorType>(raw);
    test::expect_throws<std::invalid_argument>([bad]() {
      (void)SectorPersistence::from_struct(sector_struct{.type = bad});
    });
    test::expect_throws<std::invalid_argument>([bad]() {
      (void)SectorPersistence::from_struct(sector_struct{.condition = bad});
    });
    test::expect_throws<std::invalid_argument>([bad]() {
      (void)Sector(Coordinates{0, 0}, 0, 0, 0, 0, 0, 0, 0, std::nullopt, bad,
                   SectorType::SEC_LAND);
    });
    test::expect_throws<std::invalid_argument>([bad]() {
      (void)Sector(Coordinates{0, 0}, 0, 0, 0, 0, 0, 0, 0, std::nullopt,
                   SectorType::SEC_LAND, bad);
    });
  }

  // 2. set_coords and SectorType mutators reject invalid values without
  // mutating state
  Sector s{};
  s.set_type(SectorType::SEC_MOUNT);
  s.set_condition(SectorType::SEC_LAND);
  s.colonize(player_t{2}, 50);
  test::expect_throws<std::invalid_argument>([&]() { s.set_coords({-1, 0}); });
  test::expect_throws<std::invalid_argument>([&]() { s.set_coords({0, -1}); });
  constexpr auto bad_sector_type = static_cast<SectorType>(99);
  test::expect_throws<std::invalid_argument>(
      [&]() { s.set_type(bad_sector_type); });
  test::expect_throws<std::invalid_argument>(
      [&]() { s.set_condition(bad_sector_type); });
  test::expect_throws<std::invalid_argument>(
      [&]() { s.terraform(bad_sector_type); });
  test::expect_eq(s.get_type(), SectorType::SEC_MOUNT);
  test::expect_eq(s.get_condition(), SectorType::SEC_LAND);
  test::expect_eq(s.owner(), player_t{2});
  test::expect_eq(s.get_popn(), 50);
  s.clear_colony();

  // 3. Negative setters and arithmetic guards clamp/ignore and log violations
  std::ostringstream inv_logs;
  {
    GB::log::ScopedSink sink{inv_logs};
    s.set_crystals(-3);
    s.set_resource(-10);
    s.set_popn_exact(-20);
    s.set_troops(-5);
    s.set_troops_exact(-8);
    test::expect_eq(s.get_crystals(), 0);
    test::expect_eq(s.get_resource(), 0);
    test::expect_eq(s.get_popn(), 0);
    test::expect_eq(s.get_troops(), 0);

    s.set_resource(50);
    s.add_resource(-10);
    test::expect_eq(s.get_resource(), 50);
    s.add_resource(std::numeric_limits<resource_t>::max());
    test::expect_eq(s.get_resource(), std::numeric_limits<resource_t>::max());

    s.set_popn_exact(100);
    s.subtract_popn(-10);
    test::expect_eq(s.get_popn(), 100);

    s.set_troops_exact(40);
    s.subtract_troops(-10);
    test::expect_eq(s.get_troops(), 40);

    Sector dest{};
    s.transfer_popn_to(dest, 0);  // Zero transfer is a no-op
    test::expect_eq(s.get_popn(), 100);
    s.transfer_popn_to(s, 10);  // Self-transfer is a no-op
    test::expect_eq(s.get_popn(), 100);
    s.transfer_popn_to(dest, -10);  // Negative transfer ignored
    test::expect_eq(s.get_popn(), 100);
    test::expect_eq(dest.get_popn(), 0);
  }
  test::expect_contains(inv_logs.str(), "Sector");

  // 4. adjust_fertility saturates silently and estimated_production computes
  // metabolism * eff^2 / 200
  std::ostringstream fert_logs;
  {
    GB::log::ScopedSink sink{fert_logs};
    s.set_fert(80);
    s.adjust_fertility(50);
    test::expect_eq(s.get_fert(), 100);
    s.adjust_fertility(-150);
    test::expect_eq(s.get_fert(), 0);
  }
  test::expect_eq(fert_logs.str(), "");

  Race race{};
  race.set_metabolism(2.0);
  s.set_efficiency_bounded(50);
  test::expect_eq(s.estimated_production(race), 25.0);
  s.set_efficiency_bounded(0);
  test::expect_eq(s.estimated_production(race), 0.0);
  race.set_metabolism(0.0);
  s.set_efficiency_bounded(100);
  test::expect_eq(s.estimated_production(race), 0.0);

  // 5. SectorMap guards negative dimensions and empty get_random()
  test::expect_throws<std::invalid_argument>([]() {
    Planet bad_x{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{-1, 2}};
    (void)SectorMap(bad_x);
  });
  test::expect_throws<std::invalid_argument>([]() {
    Planet bad_y{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{2, -1}};
    (void)SectorMap(bad_y);
  });

  Planet empty_zero{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 0}};
  SectorMap empty_map(empty_zero);
  test::expect_eq(empty_map.num_sectors(), 0);
  test::expect_eq(empty_map.dimensions(), Coordinates{0, 0});
  test::expect_throws<std::out_of_range>(
      [&]() { (void)empty_map.get_random(); });
  const SectorMap& const_empty = empty_map;
  test::expect_throws<std::out_of_range>(
      [&]() { (void)const_empty.get_random(); });

  Planet zero_x{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{0, 3}};
  SectorMap zero_x_map(zero_x);
  test::expect_eq(zero_x_map.dimensions(), Coordinates{0, 0});
  test::expect_eq(zero_x_map.num_sectors(), 0);

  Planet zero_y{PlanetId{1, 1}, PlanetType::EARTH, Coordinates{3, 0}};
  SectorMap zero_y_map(zero_y);
  test::expect_eq(zero_y_map.dimensions(), Coordinates{0, 0});
  test::expect_eq(zero_y_map.num_sectors(), 0);
}

}  // namespace

int main() {
  test_sector_devastate();
  test_sector_apply_supernova();
  test_sector_plating_and_ownership();
  test_sector_invariants();
  test_sector_terraform();
  test_sector_colonize_and_claim();
  test_sector_troops_and_mobilization();
  test_sector_transfer_autoclaim();
  test_sectormap_range_views();
  test_sector_resource_and_crystal_predicates();
  test_sector_colonizable_predicates();
  test_sector_bombardable_and_ownership_predicates();
  test_sector_recover_fertility();
  test_sector_update_efficiency();
  test_sector_produce_resources();
  test_sector_mine_crystals();
  test_sector_deplete_resource();
  test_sector_defense_bonus();
  test_sector_type_and_condition_names();
  test_sector_hydration_setters_and_helpers();
  return 0;
}
