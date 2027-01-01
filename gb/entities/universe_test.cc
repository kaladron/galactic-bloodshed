// SPDX-License-Identifier: Apache-2.0

/// \file universe_test.cc
/// \brief Unit tests for VnTargetRecord, Universe Action Points (AP),
/// Von Neumann (VN) tracking, and EntityManager persistence.

import dallib;
import gb.entities;
import gb.services;
import test;
import std;

void test_vn_target_record() {
  std::println(std::cout, "Test: VnTargetRecord destruction and retaliation");

  static_assert(std::is_aggregate_v<vn_target_struct>);
  static_assert(std::is_aggregate_v<universe_struct>);
  static_assert(!std::is_aggregate_v<VnTargetRecord>);
  static_assert(!std::constructible_from<Universe, universe_struct>);
  static_assert(![]<typename T>() {
    return requires(const T& u) { u.get_struct(); } ||
           requires(const T& u) { u.to_struct(); };
  }.template operator()<Universe>());
  static_assert(![]<typename T>() {
    return requires(const T& r) { r.to_struct(); };
  }.template operator()<VnTargetRecord>());

  VnTargetRecord record{};
  test::expect_eq(record.hits(), 0U);
  test::expect_eq(record.primary_star(), std::nullopt);
  test::expect_eq(record.secondary_star(), std::nullopt);
  test::expect_true(record.empty());
  test::expect_eq(record.select_retaliation_star(true), std::nullopt);
  test::expect_eq(record.select_retaliation_star(false), std::nullopt);

  // Encapsulated constructor rejects invalid star ID 0
  test::expect_throws<std::invalid_argument>(
      []() { (void)VnTargetRecord(1, starnum_t{0}, std::nullopt); });
  test::expect_throws<std::invalid_argument>(
      []() { (void)VnTargetRecord(1, std::nullopt, starnum_t{0}); });

  // Invalid star ID 0 throws std::out_of_range
  test::expect_throws<std::out_of_range>(
      [&]() { record.record_destruction_star(0, false); });

  // First star populates primary_star regardless of replace_primary
  record.record_destruction_star(10, false);
  test::expect_eq(record.primary_star(), starnum_t{10});
  test::expect_eq(record.secondary_star(), std::nullopt);
  test::expect_false(record.empty());
  test::expect_eq(record.select_retaliation_star(true), starnum_t{10});
  test::expect_eq(record.select_retaliation_star(false), starnum_t{10});

  // Second star populates secondary_star regardless of replace_primary
  record.record_destruction_star(20, true);
  test::expect_eq(record.primary_star(), starnum_t{10});
  test::expect_eq(record.secondary_star(), starnum_t{20});
  test::expect_eq(record.select_retaliation_star(true), starnum_t{10});
  test::expect_eq(record.select_retaliation_star(false), starnum_t{20});

  // When both are occupied, replace_primary=true overwrites primary_star
  record.record_destruction_star(30, true);
  test::expect_eq(record.primary_star(), starnum_t{30});
  test::expect_eq(record.secondary_star(), starnum_t{20});

  // When both are occupied, replace_primary=false overwrites secondary_star
  record.record_destruction_star(40, false);
  test::expect_eq(record.primary_star(), starnum_t{30});
  test::expect_eq(record.secondary_star(), starnum_t{40});

  // Fallback when only secondary_star is set and hits saturates at UINT32_MAX
  test::expect_false(VnTargetRecord(0, std::nullopt, starnum_t{5}).empty());
  VnTargetRecord secondary_only(std::numeric_limits<std::uint32_t>::max(),
                                std::nullopt, starnum_t{55});
  secondary_only.increment_hits();
  test::expect_eq(secondary_only.hits(),
                  std::numeric_limits<std::uint32_t>::max());
  test::expect_eq(secondary_only.select_retaliation_star(true), starnum_t{55});
  test::expect_eq(secondary_only.select_retaliation_star(false), starnum_t{55});

  std::println(std::cout, "  ✓ VnTargetRecord methods work correctly");
}

void test_universe_AP_methods() {
  std::println(std::cout, "Test: Universe AP (Action Points) methods");

  Universe universe{};
  const auto& const_universe = universe;

  // Non-inserting const lookup returns 0
  test::expect_eq(const_universe.get_AP(1), 0);
  test::expect_false(const_universe.has_AP(1));
  test::expect_false(const_universe.has_any_AP());

  // Set AP for player 1
  universe.set_AP(1, 100);
  test::expect_true(const_universe.has_AP(1));
  test::expect_true(const_universe.has_any_AP());
  test::expect_eq(const_universe.get_AP(1), 100);
  test::expect_eq(const_universe.AP(1), 100);
  test::expect_throws<std::out_of_range>([&]() { universe.set_AP(1, -1); });
  test::expect_throws<std::out_of_range>([&]() { universe.set_AP(1, 256); });

  // Deduct AP
  universe.deduct_AP(1, 30);
  test::expect_eq(const_universe.get_AP(1), 70);

  // Deduct more than available (should clamp to 0 and erase sparse entry)
  universe.deduct_AP(1, 200);
  test::expect_eq(const_universe.get_AP(1), 0);
  test::expect_false(const_universe.has_AP(1));
  test::expect_throws<std::out_of_range>([&]() { universe.deduct_AP(1, -1); });

  // Add AP and verify saturation at LIMIT_APs and floor at 0
  universe.add_AP(1, 500);
  test::expect_eq(const_universe.get_AP(1), LIMIT_APs);
  universe.add_AP(1, std::numeric_limits<ap_delta_t>::max());
  test::expect_eq(const_universe.get_AP(1), LIMIT_APs);
  universe.deduct_AP(1, LIMIT_APs);
  test::expect_eq(const_universe.get_AP(1), 0);
  universe.add_AP(1, 120);
  universe.add_AP(1, std::numeric_limits<ap_delta_t>::min());
  test::expect_false(const_universe.has_AP(1));
  universe.add_AP(1, 120);

  // add_AP_capped respects explicit cap, default LIMIT_APs, and saturation
  universe.add_AP_capped(4, 100, LIMIT_APs);
  test::expect_eq(const_universe.get_AP(4), 100);
  universe.add_AP_capped(4, std::numeric_limits<ap_delta_t>::max(), LIMIT_APs);
  test::expect_eq(const_universe.get_AP(4), LIMIT_APs);
  universe.add_AP_capped(4, -1000, LIMIT_APs);
  test::expect_false(const_universe.has_AP(4));

  // Test multiple players
  universe.set_AP(2, 200);
  universe.set_AP(3, 255);
  test::expect_eq(const_universe.get_AP(2), 200);
  test::expect_eq(const_universe.get_AP(3), 255);
  test::expect_eq(const_universe.get_AP(1), 120);

  // Invalid player ID 0 throws std::out_of_range
  test::expect_throws<std::out_of_range>(
      [&]() { (void)const_universe.get_AP(0); });
  test::expect_throws<std::out_of_range>(
      [&]() { (void)const_universe.has_AP(0); });
  test::expect_throws<std::out_of_range>([&]() { universe.set_AP(0, 10); });

  std::println(std::cout, "  ✓ AP methods work correctly");
}

void test_universe_VN_methods() {
  std::println(std::cout, "Test: Universe VN (Von Neumann) tracking methods");

  Universe universe{};
  const auto& const_universe = universe;

  // Non-inserting const lookup returns default record
  test::expect_eq(const_universe.vn_hits(1), 0U);
  test::expect_eq(const_universe.vn_target(1), VnTargetRecord{});
  test::expect_false(const_universe.has_vn_target(1));
  test::expect_false(const_universe.has_any_vn_targets());

  // Record VN kill in deep space (no star)
  universe.record_vn_kill(1, std::nullopt, false);
  test::expect_true(const_universe.has_vn_target(1));
  test::expect_true(const_universe.has_any_vn_targets());
  test::expect_eq(const_universe.vn_hits(1), 1U);
  test::expect_eq(const_universe.vn_primary_star(1), std::nullopt);
  test::expect_eq(const_universe.vn_secondary_star(1), std::nullopt);

  // Record VN kills in star systems
  universe.record_vn_kill(1, starnum_t{42}, false);
  test::expect_eq(const_universe.vn_hits(1), 2U);
  test::expect_eq(const_universe.vn_primary_star(1), starnum_t{42});
  test::expect_eq(const_universe.vn_secondary_star(1), std::nullopt);

  universe.record_vn_kill(1, starnum_t{100}, false);
  test::expect_eq(const_universe.vn_hits(1), 3U);
  test::expect_eq(const_universe.vn_primary_star(1), starnum_t{42});
  test::expect_eq(const_universe.vn_secondary_star(1), starnum_t{100});
  test::expect_eq(const_universe.select_vn_retaliation_star(1, true),
                  starnum_t{42});
  test::expect_eq(const_universe.select_vn_retaliation_star(1, false),
                  starnum_t{100});

  // Decrement VN hits
  universe.decrement_vn_hits(1);
  test::expect_eq(const_universe.vn_hits(1), 2U);

  // Decrement at 0 or missing player should not underflow, and reaching empty
  // prunes the sparse entry
  universe.decrement_vn_hits(2);
  test::expect_eq(const_universe.vn_hits(2), 0U);
  test::expect_false(const_universe.has_vn_target(2));

  universe.set_vn_hits(2, 1);
  test::expect_true(const_universe.has_vn_target(2));
  universe.decrement_vn_hits(2);
  test::expect_eq(const_universe.vn_hits(2), 0U);
  test::expect_false(const_universe.has_vn_target(2));
  universe.decrement_vn_hits(2);
  test::expect_eq(const_universe.vn_hits(2), 0U);

  // set_vn_hits(p, 0) prunes empty records without inserting for absent players
  universe.set_vn_hits(3, 0);
  test::expect_false(const_universe.has_vn_target(3));
  universe.set_vn_hits(3, 4);
  test::expect_true(const_universe.has_vn_target(3));
  universe.set_vn_hits(3, 0);
  test::expect_false(const_universe.has_vn_target(3));

  // Records with stars stay present when hits drop to 0, then clear via
  // set_vn_target(empty)
  universe.set_vn_hits(1, 0);
  test::expect_true(const_universe.has_vn_target(1));
  test::expect_eq(const_universe.vn_hits(1), 0U);
  universe.decrement_vn_hits(1);
  test::expect_true(const_universe.has_vn_target(1));
  universe.set_vn_target(1, VnTargetRecord{});
  test::expect_false(const_universe.has_vn_target(1));

  // Invalid player ID 0 or star ID 0 throws std::out_of_range with strong
  // exception safety (no partial mutation on record_vn_kill)
  test::expect_throws<std::out_of_range>(
      [&]() { (void)const_universe.vn_hits(0); });
  test::expect_throws<std::out_of_range>(
      [&]() { (void)const_universe.has_vn_target(0); });
  test::expect_throws<std::out_of_range>(
      [&]() { (void)const_universe.vn_target(0); });
  test::expect_throws<std::out_of_range>([&]() { universe.set_vn_hits(0, 1); });
  test::expect_throws<std::out_of_range>(
      [&]() { universe.set_vn_target(0, VnTargetRecord{}); });
  test::expect_throws<std::out_of_range>(
      [&]() { universe.record_vn_kill(0, starnum_t{1}, false); });
  test::expect_throws<std::out_of_range>(
      [&]() { universe.record_vn_kill(5, starnum_t{0}, false); });
  test::expect_false(const_universe.has_vn_target(5));
  test::expect_eq(const_universe.vn_hits(5), 0U);
  test::expect_throws<std::out_of_range>(
      [&]() { universe.decrement_vn_hits(0); });

  std::println(std::cout, "  ✓ VN tracking methods work correctly");
}

void test_universe_hydration() {
  std::println(std::cout, "Test: UniversePersistence hydration");

  // Reject invalid player IDs, negative AP, and invalid VN star IDs
  test::expect_throws<std::invalid_argument>([]() {
    universe_struct bad{};
    bad.AP.emplace(player_t{0}, 10);
    (void)UniversePersistence::from_struct(bad);
  });
  test::expect_throws<std::out_of_range>([]() {
    universe_struct bad{};
    bad.AP.emplace(player_t{1}, -5);
  });
  test::expect_throws<std::out_of_range>([]() {
    universe_struct bad{};
    bad.AP.emplace(player_t{1}, 256);
  });
  test::expect_throws<std::invalid_argument>([]() {
    universe_struct bad{};
    bad.vn_targets.emplace(player_t{0}, vn_target_struct{.hits = 1});
    (void)UniversePersistence::from_struct(bad);
  });
  test::expect_throws<std::invalid_argument>([]() {
    universe_struct bad{};
    bad.vn_targets.emplace(
        player_t{1}, vn_target_struct{.hits = 1, .primary_star = starnum_t{0}});
    (void)UniversePersistence::from_struct(bad);
  });
  test::expect_throws<std::invalid_argument>([]() {
    universe_struct bad{};
    bad.vn_targets.emplace(
        player_t{1},
        vn_target_struct{.hits = 1, .secondary_star = starnum_t{0}});
    (void)UniversePersistence::from_struct(bad);
  });

  // Zero AP and empty VN records are pruned on hydration
  universe_struct sparse{};
  sparse.AP.emplace(player_t{1}, 0);
  sparse.AP.emplace(player_t{2}, 25);
  sparse.vn_targets.emplace(player_t{1}, vn_target_struct{});
  sparse.vn_targets.emplace(
      player_t{2}, vn_target_struct{.hits = 2, .primary_star = starnum_t{3}});
  Universe hydrated = UniversePersistence::from_struct(sparse);
  test::expect_false(hydrated.has_AP(1));
  test::expect_eq(hydrated.get_AP(2), 25);
  test::expect_false(hydrated.has_vn_target(1));
  test::expect_true(hydrated.has_vn_target(2));
  test::expect_eq(hydrated.vn_hits(2), 2U);
  test::expect_eq(hydrated.vn_primary_star(2), starnum_t{3});
  const universe_struct exported = UniversePersistence::to_struct(hydrated);
  test::expect_eq(exported.AP.size(), 1zu);
  test::expect_eq(exported.AP.at(2), 25);
  test::expect_eq(exported.vn_targets.size(), 1zu);
  test::expect_eq(exported.vn_targets.at(2),
                  vn_target_struct{.hits = 2, .primary_star = starnum_t{3}});

  std::println(std::cout, "  ✓ Universe hydration validation works correctly");
}

void test_universe_persistence() {
  std::println(std::cout, "Test: Universe persistence with EntityManager");

  Database db(":memory:");
  initialize_schema(db);

  // Now use EntityManager to seed, retrieve, and verify
  EntityManager em(db);
  {
    Universe u{};
    u.set_AP(1, 100);
    u.set_AP(2, 200);
    u.set_vn_target(1, VnTargetRecord(5, starnum_t{3}, starnum_t{7}));
    em.seed_universe(u);
  }
  const auto* universe = em.peek_universe();
  test::expect_ne(universe, nullptr);
  test::expect_eq(universe->get_AP(1), 100);
  test::expect_eq(universe->get_AP(2), 200);
  test::expect_eq(universe->vn_hits(1), 5U);
  test::expect_eq(universe->vn_primary_star(1), starnum_t{3});
  test::expect_eq(universe->vn_secondary_star(1), starnum_t{7});

  // Modify via EntityManager
  em.mutate_universe([](Universe& universe_mut) {
    universe_mut.set_AP(1, 150);
    universe_mut.record_vn_kill(1, starnum_t{9}, true);
  });

  // Clear cache to force reload from DB
  em.clear_cache();

  // Retrieve and verify modification
  const auto* universe2 = em.peek_universe();
  test::expect_ne(universe2, nullptr);
  test::expect_eq(universe2->get_AP(1), 150);
  test::expect_eq(universe2->get_AP(2), 200);
  test::expect_eq(universe2->vn_hits(1), 6U);
  test::expect_eq(universe2->vn_primary_star(1), starnum_t{9});
  test::expect_eq(universe2->vn_secondary_star(1), starnum_t{7});

  std::println(std::cout, "  ✓ Persistence with EntityManager works correctly");
}

int main() {
  test_vn_target_record();
  test_universe_AP_methods();
  test_universe_VN_methods();
  test_universe_hydration();
  test_universe_persistence();

  std::println(std::cout, "\n✅ All Universe tests passed!");
  return 0;
}
