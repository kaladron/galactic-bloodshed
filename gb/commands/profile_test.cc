// SPDX-License-Identifier: Apache-2.0

/// \file profile_test.cc
/// \brief Test profile command functionality and reporting via
/// CommandDescriptor.

import gb.entities;
import gb.services;
import test;
import commands;
import std;

namespace {

constexpr player_t p1 = 2;
constexpr player_t p2 = 3;

void test_profile_dispatch() {
  std::println(std::cout, "Test: profile command dispatch and reporting");

  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder world(ctx);
  world.add_race("Federation", 100.0, false, p1);
  world.add_race("Klingons", 100.0, false, p2);
  ctx.with_populated_planet(1, 1, p1, 1000);

  const auto gov_id = TestShipBuilder(ctx.em, ShipType::OTYPE_GOV)
                          .owned_by(p1, 1)
                          .landed_on(1, 1, Coordinates{0, 0})
                          .with_crew(100, 0)
                          .build();
  ctx.em.mutate_race(p1, [&](Race& r) {
    r.set_gov_ship(gov_id);
    r.governor(Race::leader_id).set_default_scope_planet(PlanetId{1, 1});
    r.governor(Race::leader_id).homesystem = 1;
    r.governor(Race::leader_id).homeplanetnum = 1;
  });
  ctx.em.mutate_star(1, [](Star& s) {
    s.mark_explored_by(p1);
    s.mark_inhabited_by(p1);
    s.set_AP(p1, 50);
  });
  ctx.em.mutate_planet(1, 1, [](Planet& pl) { pl.mark_explored_by(p1); });

  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, p1, governor_t{1});
  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 1. Profile for self (default baseline: capital, normal race, mortal)
  ctx.assert_dispatch_success(g, "profile");
  std::string out = g.out.str();
  test::expect_contains(out, "Racial profile for Federation");
  test::expect_contains(out, "Default Scope: /Sol/Earth");
  test::expect_contains(out, std::format("Designated Capital: #{}", gov_id));
  test::expect_contains(out, "Normal Race");
  std::println(std::cout, "    ✓ Baseline self profile verified");

  // 2. Profile for self without capital, with metamorphosis, deity, and
  // discoveries (interim role swap on p1 until Step 3.19)
  {
    const auto suppress = ctx.suppress_auto_invariants();
    ctx.em.mutate_race(p1, [](Race& r) {
      r.set_role(RaceRole::God);
      r.clear_gov_ship();
      r.set_morale(100);
      r.set_metamorph(true);
      r.set_discoveries({
          .hyperdrive = true,
          .laser = true,
          .cew = true,
          .vn = true,
          .tractor_beam = true,
          .transporter = true,
          .avpm = true,
          .cloak = true,
          .wormhole = true,
          .crystal = true,
      });
    });
    g.set_god(true);

    ctx.assert_dispatch_success(g, "profile");
    out = g.out.str();
    ctx.em.mutate_race(p1, [](Race& r) { r.set_role(RaceRole::Mortal); });
    g.set_god(false);
  }
  test::expect_contains(out, "*** Diety Status ***");
  test::expect_contains(out, "NO DESIGNATED CAPITAL!!");
  test::expect_contains(out, "Morale: 100");
  test::expect_contains(out, "Metamorphic Race");
  test::expect_contains(out, "Crystals");
  test::expect_contains(out, "Hyper-drive");
  test::expect_contains(out, "Combat Lasers");
  test::expect_contains(out, "Confined Energy Weapons");
  test::expect_contains(out, "Von Neumann Machines");
  test::expect_contains(out, "Tractor Beam");
  test::expect_contains(out, "Transporter");
  test::expect_contains(out, "AVPM");
  test::expect_contains(out, "Cloaking");
  test::expect_contains(out, "Wormhole");
  std::println(std::cout,
               "    ✓ Advanced self profile (capital, deity, tech) verified");

  // 3. Profile for other player by name with high translation (> 80)
  ctx.em.mutate_race(p1, [](Race& r) {
    r.set_role(RaceRole::Mortal);
    r.set_translation(p2, Percentage{90});
  });
  g.set_god(false);
  ctx.em.mutate_race(p2, [](Race& r) {
    r.set_info("Warrior empire");
    r.set_likesbest(SectorType::SEC_MOUNT);
    r.set_birthrate(0.55);
    r.set_mass(0.75);
  });

  ctx.assert_dispatch_success(g, "profile Klingons");
  out = g.out.str();

  ctx.assert_dispatch_rejected(g, "profile 2 extra");
  test::expect_contains(g.out.str(), "Syntax: profile [<race name>]");
  test::expect_contains(out, "Race report on Klingons");
  test::expect_contains(out, "Personal: Warrior empire");
  test::expect_contains(out, "%Know:   90%");
  test::expect_contains(out, "Normal Race");
  test::expect_contains(out, "Rate:    55%");
  test::expect_false(out.contains("%%"));
  test::expect_contains(out, sector_type_name(SectorType::SEC_MOUNT));
  std::println(std::cout,
               "    ✓ Other player profile (translate > 80) verified");

  // 4. Profile for other player with low translation (<= 50)
  ctx.em.mutate_race(p1,
                     [](Race& r) { r.set_translation(p2, Percentage{30}); });

  ctx.assert_dispatch_success(g, "profile 3");
  out = g.out.str();
  test::expect_contains(out, "Race report on Klingons");
  test::expect_contains(out, "Unknown Race");
  test::expect_contains(out, " ? ");
  std::println(std::cout,
               "    ✓ Other player profile (translate <= 50) verified");

  // 5–6. Profile for other player gates deity status on viewer g.god() &&
  // target r.is_deity_race(), while self-profile reflects race.is_deity_race().
  ctx.em.mutate_race(p1,
                     [](Race& r) { r.set_translation(p2, Percentage{90}); });
  ctx.em.mutate_race(p2, [](Race& r) {
    r.set_role(RaceRole::Mortal);
    r.set_metamorph(true);
  });
  g.set_god(true);
  ctx.assert_dispatch_success(g, "profile");
  test::expect_not_contains(g.out.str(), "*** Diety Status ***");

  ctx.assert_dispatch_success(g, "profile 3");
  out = g.out.str();
  test::expect_false(out.contains("*** Deity Status ***"));
  test::expect_contains(out, "Metamorphic Race");
  std::println(std::cout,
               "    ✓ God viewing mortal Metamorph race profile verified");

  // 6. Session g.god() reveals a Deity target slot; RaceRole::God without
  // session g.god() does not.
  ctx.assert_dispatch_success(g, "profile 1");
  test::expect_contains(g.out.str(), "*** Deity Status ***");

  ctx.setup_game_obj(g, player_t{1}, 1);
  g.set_god(false);
  ctx.assert_dispatch_success(g, "profile 1");
  test::expect_not_contains(g.out.str(), "*** Deity Status ***");
  std::println(std::cout, "    ✓ Mutual deity status verified");

  ctx.setup_game_obj(g, p1, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // 7. JSON mode rendering for both self and other profile
  g.set_ui_mode(UiMode::JSON);
  g.out.str("");
  ctx.assert_dispatch_success(g, "profile");
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("name":"Federation")");

  g.out.str("");
  ctx.assert_dispatch_success(g, "profile 3");
  test::expect_contains(g.out.str(), R"("type":"race")");
  test::expect_contains(g.out.str(), R"("name":"Klingons")");
  g.set_ui_mode(UiMode::ASCII);
  std::println(std::cout, "    ✓ JSON mode profile rendering verified");

  // 8. Error case: non-existent player
  ctx.assert_dispatch_rejected(g, "profile 99");
  test::expect_contains(g.out.str(), "Player does not exist");
  std::println(std::cout, "    ✓ Non-existent player rejected");

  // 9. Command matrix validation (roles, guests, governor, scopes)
  TestCommandMatrix(ctx, "profile")
      .with_valid_command("profile")
      .with_invalid_command("profile 99")
      .run_matrix(g);
}

void test_profile_disembodied_race() {
  std::println(std::cout,
               "Test: profile for disembodied deity (homesystem = 0)");

  TestContext ctx;
  ctx.with_galaxy();
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{1}, governor_t{1});

  ctx.setup_game_obj(g, 1, 1);
  g.set_scope_univ();

  ctx.assert_dispatch_success(g, "profile");
  const std::string out = g.out.str();
  test::expect_contains(out, "*** Diety Status ***");
  test::expect_contains(out, "Default Scope: /None/None");
  test::expect_contains(out, "NO DESIGNATED CAPITAL!!");
  std::println(std::cout, "    ✓ Disembodied deity self-profile verified");

  // 0-planet home star reports /VoidStar/None without throwing out-of-range
  ctx.create_star("VoidStar", 4).build();
  ctx.em.mutate_race(1, [](Race& r) {
    r.governor(Race::leader_id).homesystem = 4;
    r.governor(Race::leader_id).homeplanetnum = 1;
  });
  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_success(g, "profile");
  test::expect_contains(g.out.str(), "Default Scope: /VoidStar/None");

  // homeplanetnum = 0 on populated star reports /Sol/None; out-of-bounds
  // homesystem (> num_stars) falls back to /None/None
  ctx.em.mutate_race(1, [](Race& r) {
    r.governor(Race::leader_id).homesystem = 1;
    r.governor(Race::leader_id).homeplanetnum = 0;
  });
  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_success(g, "profile");
  test::expect_contains(g.out.str(), "Default Scope: /Sol/None");

  ctx.em.mutate_race(
      1, [](Race& r) { r.governor(Race::leader_id).homesystem = 99; });
  ctx.setup_game_obj(g, 1, 1);
  ctx.assert_dispatch_success(g, "profile");
  test::expect_contains(g.out.str(), "Default Scope: /None/None");
}

}  // namespace

int main() {
  test_profile_dispatch();
  test_profile_disembodied_race();
  std::println(std::cout, "\n✅ All profile tests passed!");
  return 0;
}
