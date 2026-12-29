// SPDX-License-Identifier: Apache-2.0

/// \file presentation_test.cc
/// \brief Unit tests for gb.presentation JSON envelope rendering, UiMode
/// dispatch, and entity std::formatter specializations.

import dallib;
import glaze.json;
import gb.entities;
import gb.mechanics;
import gb.services;
import gb.presentation;
import gb.presentation.json;
import session;
import test;
import std;

struct SampleCommandResult {
  player_t player{1};
  governor_t governor{0};
  starnum_t star{3};
  planetnum_t planet{2};
  shipnum_t ship{42};
  Percentage efficiency{85};
  Temperature temperature{22};
  Coordinates sector{4, 7};
  std::string status{"launched"};
};

struct DecodedMessageEnvelope {
  std::string type;
  GB::presentation::MessageView data;
};

namespace {

void test_render_json_envelope_and_polymorphic_presenter() {
  const SampleCommandResult result{
      .player = player_t{2},
      .governor = governor_t{1},
      .star = starnum_t{5},
      .planet = planetnum_t{3},
      .ship = shipnum_t{19},
      .efficiency = Percentage{90},
      .temperature = Temperature{-15},
      .sector = Coordinates{2, 6},
      .status = "launched",
  };

  const std::string json_out =
      GB::presentation::render_json_envelope("launch_result", result);
  test::expect_eq(
      json_out,
      "{\"type\":\"launch_result\",\"data\":{\"player\":2,\"governor\":1,"
      "\"star\":5,\"planet\":3,\"ship\":19,\"efficiency\":90,"
      "\"temperature\":-15,\"sector\":{\"x\":2,\"y\":6},"
      "\"status\":\"launched\"}}\n");

  const TripEstimate est{
      .distance = 42.5,
      .segments = 2,
      .fuel_used = 12.0,
      .launch_gravity_fuel = 0.0,
      .launch_planet_name = "",
      .arrival_status = ArrivalTimeStatus::ServerStateUnavailable,
      .estimated_arrival_time = 0,
  };

  const std::string dispatched_ascii =
      GB::presentation::render_for_mode(UiMode::ASCII, est);
  test::expect_contains(dispatched_ascii, "Total Distance = 42.50");
  test::expect_contains(dispatched_ascii, "Server state unavailable.");

  const std::string dispatched_json =
      GB::presentation::render_for_mode(UiMode::JSON, est);
  test::expect_contains(dispatched_json, R"("type":"message")");
  test::expect_contains(dispatched_json, "Total Distance = 42.50");

  static_assert(std::is_aggregate_v<CapturedShipEvent>);
  static_assert(std::is_aggregate_v<CapturedShipsReport>);

  const CapturedShipsReport empty_captured{};
  test::expect_eq(
      GB::presentation::render_for_mode(UiMode::ASCII, empty_captured), "");
  test::expect_eq(
      GB::presentation::render_for_mode(UiMode::JSON, empty_captured), "");

  const OrderUpdate empty_order_update{};
  test::expect_eq(
      GB::presentation::render_for_mode(UiMode::ASCII, empty_order_update), "");
  test::expect_eq(
      GB::presentation::render_for_mode(UiMode::JSON, empty_order_update), "");

  const CapturedShipsReport populated_captured{
      .captured_ships =
          {
              CapturedShipEvent{
                  .ship_number = shipnum_t{12},
                  .ship_display = "f12 Fighter",
                  .new_owner = Recipient{player_t{1}, governor_t{0}},
              },
          },
  };
  test::expect_eq(
      GB::presentation::render_for_mode(UiMode::ASCII, populated_captured),
      "f12 Fighter CAPTURED!\n");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, populated_captured),
      R"("type":"message")");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, populated_captured),
      "f12 Fighter CAPTURED!");

  static_assert(std::is_aggregate_v<ReactorOverloadEvent>);
  static_assert(std::is_aggregate_v<MechAttackPeopleResult>);
  static_assert(std::is_aggregate_v<PeopleAttackMechResult>);
  static_assert(std::is_aggregate_v<MechDefendEngagementRound>);
  static_assert(std::is_aggregate_v<MechDefendResult>);

  const ReactorOverloadEvent exploded{
      .outcome = ReactorOverloadOutcome::ShipExploded,
      .owner = Recipient{player_t{1}, governor_t{0}},
      .scope = ScopeLevel::LEVEL_STAR,
      .star_id = starnum_t{1},
      .location_display = "/Sol",
      .ship_display = "B1 Battleship",
  };
  test::expect_eq(
      GB::presentation::render_for_mode(UiMode::ASCII, exploded),
      "/Sol: Matter-antimatter EXPLOSION from overloaded crystal on B1 "
      "Battleship\n");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, exploded),
      R"("type":"combat_event")");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, exploded),
      R"("kind":"reactor_overload")");

  const ReactorOverloadEvent damaged_crystal{
      .outcome = ReactorOverloadOutcome::CrystalDamaged,
      .owner = Recipient{player_t{1}, governor_t{0}},
      .scope = ScopeLevel::LEVEL_STAR,
      .star_id = starnum_t{1},
      .location_display = "/Sol",
      .ship_display = "B1 Battleship",
  };
  test::expect_eq(
      GB::presentation::render_for_mode(UiMode::ASCII, damaged_crystal),
      "/Sol: Crystal damaged from overloading on B1 Battleship.\n");

  static_assert(std::is_aggregate_v<CriticalHitSystemsDamage>);
  static_assert(std::is_aggregate_v<CriticalHitResult>);
  static_assert(std::is_aggregate_v<ShipShotResult>);
  static_assert(std::is_aggregate_v<BombardResult>);
  static_assert(std::is_aggregate_v<MineShipVictimReport>);
  static_assert(std::is_aggregate_v<MineDetonationReport>);

  const ShipShotResult ship_shot{
      .attacker_kind = ShipShotAttackerKind::Ship,
      .attacker_player = player_t{1},
      .attacker_display = "d1 Destroyer",
      .target_location_display = "/Sol",
      .target_display = "c2 Cruiser",
      .target_alive = false,
      .weapon = ShipShotWeaponKind::HeavyGuns,
      .strength = 3,
      .range = 12.0,
      .hits = 2,
      .hit_probability = 75,
      .damage = 45,
      .total_damage = 100,
      .radiation_dosage = 0,
      .total_radiation = 0,
      .armor_reduced_to = armor_t{4},
      .penetrations = 1,
      .effective_armor = 4,
      .defense = 2,
      .penetration_probability = 0.5,
      .critical =
          CriticalHitResult{
              .count = 1,
              .damage = 15,
              .systems =
                  CriticalHitSystemsDamage{
                      .cew_destroyed = true,
                      .laser_destroyed = true,
                      .cloak_destroyed = true,
                      .hyper_drive_destroyed = true,
                      .reduced_max_speed = speed_t{2},
                      .reduced_armor = armor_t{3},
                  },
          },
      .collateral =
          CollateralDamage{
              .civilian_casualties = 5,
              .military_casualties = 2,
              .primary_guns_lost = 1,
              .secondary_guns_lost = 1,
          },
  };
  const std::string ship_shot_ascii =
      GB::presentation::render_for_mode(UiMode::ASCII, ship_shot);
  test::expect_contains(ship_shot_ascii,
                        "/Sol: d1 Destroyer DESTROYED c2 Cruiser\n");
  test::expect_contains(ship_shot_ascii, "CEW ");
  test::expect_contains(ship_shot_ascii, "Laser ");
  test::expect_contains(ship_shot_ascii, "Cloak ");
  test::expect_contains(ship_shot_ascii, "Hyper-drive ");
  test::expect_contains(ship_shot_ascii, "Speed=2");
  test::expect_contains(ship_shot_ascii, "Armor=3");
  test::expect_contains(ship_shot_ascii, "5 civ + 2 mil casualties");
  test::expect_contains(ship_shot_ascii,
                        "1 primary/1 secondary guns destroyed");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, ship_shot),
      R"("type":"combat_event")");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, ship_shot),
      R"("kind":"ship_shot")");

  const ShipShotResult planet_rad_shot{
      .attacker_kind = ShipShotAttackerKind::Planet,
      .attacker_player = player_t{1},
      .attacker_display = "/Sol/Terra",
      .target_location_display = "/Sol/Terra",
      .target_display = "c2 Cruiser",
      .target_alive = true,
      .weapon = ShipShotWeaponKind::Radiation,
      .strength = 4,
      .range = 0.0,
      .hits = 2,
      .hit_probability = 60,
      .damage = 0,
      .total_damage = 10,
      .radiation_dosage = 30,
      .total_radiation = 50,
  };
  const std::string planet_rad_ascii =
      GB::presentation::render_ship_shot_long(planet_rad_shot);
  test::expect_contains(planet_rad_ascii,
                        "/Sol/Terra [1] attacked c2 Cruiser\n");
  test::expect_contains(planet_rad_ascii, "Rad: 30% for a total of 50%");

  const BombardResult bombard_res{
      .ship_display = "B1 Battleship",
      .location_display = "/Sol/Terra",
      .previous_sector_owner = player_t{2},
      .sectors_destroyed = 2,
      .nuked_players = {player_t{2}},
  };
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::ASCII, bombard_res),
      "B1 Battleship bombards /Sol/Terra [2]\n\t2 sectors destroyed\n");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, bombard_res),
      R"("type":"combat_event")");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, bombard_res),
      R"("kind":"bombard_result")");

  const MineDetonationReport mine_report{
      .ship_display = "M1 Mine",
      .orbit_display = "/Sol/Terra",
      .ship_victims = {},
      .planet_strike = bombard_res,
  };
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::ASCII, mine_report),
      "M1 Mine detonated at /Sol/Terra\n");
  test::expect_contains(
      GB::presentation::render_mine_planet_strike_telegram(mine_report),
      "2 sectors destroyed.");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, mine_report),
      R"("type":"combat_event")");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, mine_report),
      R"("kind":"mine_detonation")");

  const MechAttackPeopleResult mech_attack{
      .location_display = "/Sol/Terra",
      .ship_display = "M1 Mech",
      .defender_race_name = "Humans",
      .defender_player = 1,
      .sector_coords = Coordinates{1, 2},
      .sector_condition = "plowed",
      .guns_fired = 2,
      .initial_civ = 100,
      .initial_mil = 50,
      .surviving_civ = 80,
      .surviving_mil = 40,
      .civ_killed = 20,
      .mil_killed = 10,
      .attack_strength = 15.0,
      .defense_strength = 10.0,
  };
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::ASCII, mech_attack),
      "M1 Mech attacked Humans [1]");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, mech_attack),
      R"("type":"combat_event")");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, mech_attack),
      R"("kind":"mech_attack_people")");

  const PeopleAttackMechResult people_attack{
      .location_display = "/Sol/Terra",
      .attacker_race_name = "Humans",
      .attacker_player = 1,
      .mech_alive = true,
      .ship_display = "M1 Mech",
      .ship_type_name = "AFV",
      .target_coords = Coordinates{1, 2},
      .sector_condition = "plowed",
      .attacker_civ = 100,
      .attacker_mil = 50,
      .attack_strength = 12.0,
      .defense_strength = 8.0,
      .damage_inflicted = 5,
      .total_damage = 25,
  };
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::ASCII, people_attack),
      "Humans [1] attacked M1 Mech");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, people_attack),
      R"("type":"combat_event")");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, people_attack),
      R"("kind":"people_attack_mech")");
}

void test_gameobj_ui_mode_and_present() {
  TestContext ctx;
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, player_t{1});

  const TripEstimate est{
      .distance = 10.0,
      .segments = 1,
      .fuel_used = 3.0,
      .launch_gravity_fuel = 0.0,
      .launch_planet_name = "",
      .arrival_status = ArrivalTimeStatus::ServerStateUnavailable,
      .estimated_arrival_time = 0,
  };

  test::expect_eq(g.ui_mode(), UiMode::ASCII);
  g.present(est);
  test::expect_contains(g.out.str(), "Total Distance = 10.00");

  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  test::expect_eq(g.ui_mode(), UiMode::JSON);
  g.present(est);
  test::expect_contains(g.out.str(), R"("type":"message")");
  test::expect_contains(g.out.str(), "Total Distance = 10.00");

  g.set_ui_mode(UiMode::ASCII);
  test::expect_eq(g.ui_mode(), UiMode::ASCII);
}

void test_bless_presentation() {
  using GB::presentation::BlessProperty;
  using GB::presentation::BlessResult;
  using GB::presentation::render_bless_notification;

  test::expect_eq(
      render_bless_notification({.target_player = 2,
                                 .property = BlessProperty::Password,
                                 .value = std::string{"sec"}}),
      "Deity changed your race password to `sec`\n");
  test::expect_eq(render_bless_notification(
                      {.target_player = 2, .property = BlessProperty::Pods}),
                  "Deity gave you pod ability.\n");
  test::expect_eq(render_bless_notification(
                      {.target_player = 2,
                       .property = BlessProperty::SectorPreference,
                       .value =
                           GB::presentation::SectorPrefBlessing{
                               .sector = SectorType::SEC_SEA, .percent = 60}}),
                  "Deity set your ocean preference to 60%\n");
  test::expect_eq(
      render_bless_notification(
          {.target_player = 2,
           .property = BlessProperty::SectorPreference,
           .value =
               GB::presentation::SectorPrefBlessing{
                   .sector = SectorType::SEC_MOUNT, .percent = 55}}),
      "Deity set your mountainous preference to 55%\n");
  test::expect_eq(
      render_bless_notification(
          {.target_player = 2, .property = BlessProperty::Money, .value = 500}),
      "Deity gave you 500 money.\n");
  test::expect_eq(
      render_bless_notification({.target_player = 2,
                                 .property = BlessProperty::Fertility,
                                 .value = 75}),
      "Deity gave you a fetilization ability of 75.\n");
  test::expect_eq(
      render_bless_notification(
          {.target_player = 2, .property = BlessProperty::Fight, .value = 80}),
      "Deity set your fighting ability to 80.\n");
  test::expect_eq(
      render_bless_notification(
          {.target_player = 2, .property = BlessProperty::MaxIq, .value = 200}),
      "Deity gave you a maximum IQ of 200.\n");
  test::expect_eq(
      render_bless_notification(
          {.target_player = 2, .property = BlessProperty::Mass, .value = 2.5}),
      "Deity gave you 2.50 mass.\n");
  test::expect_eq(
      render_bless_notification({.target_player = 2,
                                 .property = BlessProperty::Adventurism,
                                 .value = 0.45}),
      "Deity gave you 45 % adventurism.\n");
  test::expect_eq(
      render_bless_notification({.target_player = 2,
                                 .property = BlessProperty::ExploreBit,
                                 .star_name = "Sol",
                                 .planet_name = "Earth"}),
      "Deity set your explored bit at /Sol/Earth.\n");
  test::expect_eq(
      render_bless_notification({.target_player = 2,
                                 .property = BlessProperty::NoExploreBit,
                                 .star_name = "Sol",
                                 .planet_name = "Earth"}),
      "Deity reset your explored bit at /Sol/Earth.\n");
  test::expect_eq(
      render_bless_notification({.target_player = 2,
                                 .property = BlessProperty::PlanetPopulation,
                                 .value = 2500,
                                 .star_name = "Sol",
                                 .planet_name = "Earth"}),
      "Deity set your population variable to 2500 at /Sol/Earth.\n");
  test::expect_eq(
      render_bless_notification({.target_player = 2,
                                 .property = BlessProperty::Inhabited,
                                 .star_name = "Sol",
                                 .planet_name = "Earth"}),
      "Deity has set your inhabited bit for /Sol/Earth.\n");
  test::expect_eq(
      render_bless_notification({.target_player = 2,
                                 .property = BlessProperty::NumSectsOwned,
                                 .value = 42,
                                 .star_name = "Sol",
                                 .planet_name = "Earth"}),
      "Deity set your \"numsectsowned\" variable at /Sol/Earth to 42.\n");
  test::expect_eq(
      render_bless_notification({.target_player = 2,
                                 .property = BlessProperty::Resources,
                                 .value = 100,
                                 .star_name = "Sol",
                                 .planet_name = "Earth"}),
      "Deity gave you 100 resources at Sol/Earth.\n");

  const BlessResult ap_res{.target_player = 2,
                           .property = BlessProperty::ActionPoints,
                           .value = 30,
                           .star_name = "Sol"};
  test::expect_eq(render_bless_notification(ap_res),
                  "Deity gave you 30 action points at Sol.\n");
}

void test_planet_turn_bulletins() {
  namespace pres = GB::presentation;

  test::expect_true(pres::render_recovery_report({}).empty());
  test::expect_true(
      pres::render_recovery_report({.shares = {pres::RecoveryShareRow{
                                        .player = 1, .race_name = "Alpha"}},
                                    .total_stolen = {}})
          .empty());

  const pres::RecoveryReportViewModel recovery_vm{
      .star_id = 1,
      .star_name = "Sol",
      .planet_name = "Earth",
      .planet_num = 1,
      .shares = {pres::RecoveryShareRow{
          .player = 1,
          .race_name = "Humanoid",
          .share = {.resources = 60, .destruct = 30, .fuel = 10, .crystals = 3},
      }},
      .total_stolen = {.resources = 60,
                       .destruct = 30,
                       .fuel = 10,
                       .crystals = 3},
  };
  const std::string recovery_ascii = pres::render_recovery_report(recovery_vm);
  test::expect_contains(recovery_ascii, "Recovery Report: Planet /Sol/Earth\n");
  test::expect_contains(recovery_ascii, "Humanoid");
  test::expect_contains(recovery_ascii, "Total:");

  test::expect_eq(
      pres::render_planet_turn_autoreport(
          {.star_name = "Sol",
           .planet_name = "Mars",
           .production = {.resources = 5, .destruct = 1, .fuel = 2}}),
      "\nFrom /Sol/Mars\nTotal      Prod: 5r 2f 1d\n");

  const std::string nova_wet = pres::render_planet_nova_bulletin(
      {.star_name = "Sol", .planet_name = "Earth", .seas_boiling = true});
  test::expect_contains(nova_wet, "Seas and rivers are boiling!\n");
  test::expect_false(nova_wet.contains('~'));

  const std::string nova_dry = pres::render_planet_nova_bulletin(
      {.star_name = "Sol", .planet_name = "Mars", .seas_boiling = false});
  test::expect_false(nova_dry.contains("Seas and rivers are boiling!"));
  test::expect_false(nova_dry.contains('~'));

  test::expect_contains(
      pres::render_slave_revolt_bulletin(
          {.star_name = "Sol", .planet_name = "Earth", .former_master = 2}),
      "All population belonging to player #2 on the planet have been killed!");
}

void test_ship_combat_turn_bulletins() {
  namespace pres = GB::presentation;

  test::expect_eq(
      pres::render_spore_pod_explosion({.pod_display = "p1 Pod",
                                        .orbit_path = "/Sol",
                                        .colonized_planet_name = "Earth"}),
      "p1 Pod has warmed and exploded at /Sol\n\tmeta-colony "
      "established on Earth.");
  test::expect_eq(pres::render_spore_pod_explosion(
                      {.pod_display = "p1 Pod", .orbit_path = "/Sol"}),
                  "p1 Pod has warmed and exploded at /Sol\n\tno spores have "
                  "survived.");
  test::expect_eq(pres::render_spore_pod_decay("p1 Pod", "/Sol/Earth"),
                  "p1 Pod has decayed at /Sol/Earth\n");
  test::expect_contains(
      pres::render_atmosphere_device_dissipated("/Sol/Earth", false),
      "Canister of dust");
  test::expect_contains(
      pres::render_atmosphere_device_dissipated("/Sol/Earth", true),
      "Greenhouse gases");

  test::expect_eq(pres::render_mirror_ship_strike({.mirror_display = "m1 Lens",
                                                   .target_display = "s2 Craft",
                                                   .damage_applied = 0,
                                                   .destroyed = false}),
                  "m1 Lens aimed at s2 Craft\n");
  test::expect_eq(pres::render_mirror_ship_strike({.mirror_display = "m1 Lens",
                                                   .target_display = "s2 Craft",
                                                   .damage_applied = 45,
                                                   .destroyed = true}),
                  "m1 Lens aimed at s2 Craft\n45% damage done.\ns2 Craft "
                  "DESTROYED!!!\n");

  const BombardResult bombard_res{.ship_display = "B9 Nemesis",
                                  .location_display = "/Sol/Earth",
                                  .previous_sector_owner = 2,
                                  .sectors_destroyed = 3};
  test::expect_eq(
      pres::render_missile_planet_drop_telegram(bombard_res, "/Sol/Earth"),
      "B9 Nemesis dropped on /Sol/Earth.\n\t3 sectors destroyed.\n");
  test::expect_eq(
      pres::render_missile_planet_drop_news(bombard_res, "/Sol/Earth"),
      "B9 Nemesis dropped on /Sol/Earth.\n");

  const pres::BerserkerBombardNotice bers{.ship_number = 9,
                                          .ship_letter = 'B',
                                          .ship_name = "Nemesis",
                                          .attacker = 1,
                                          .star_name = "Sol",
                                          .planet_name = "Earth",
                                          .target = {4, 5},
                                          .old_owner = 2,
                                          .sectors_destroyed = 3};
  test::expect_contains(
      pres::render_berserker_bombard_owner_report(bers, bombard_res),
      "sector 4,5 (owner 2). 3 sectors destroyed.\n");
  test::expect_contains(pres::render_berserker_bombard_victim_alert(bers),
                        "B9 Nemesis bombarded sector 4,5; 3 sectors destroyed");
  test::expect_eq(pres::render_berserker_bombard_news(bers),
                  "B9 Nemesis [1] bombards Sol/Earth\n");
  test::expect_contains(pres::render_berserker_pdn_cancelled("/Sol/Earth"),
                        "PDNs are present");
  test::expect_contains(pres::render_berserker_saturation_report(bers),
                        "Planet /Sol/Earth has been saturation bombed.");
  test::expect_contains(pres::render_berserker_no_weapons(bers),
                        "B9 Nemesis has no weapons to bombard with.");

  test::expect_eq(pres::render_vn_theft_telegram({.amount = 20,
                                                  .victim = 2,
                                                  .ship_letter = 'V',
                                                  .ship_number = 7,
                                                  .orbit_path = "/Sol/Earth"}),
                  "20 resources stolen from [2] by V7 at /Sol/Earth.");
  test::expect_eq(
      pres::render_berserker_constructed_telegram("V7 101", "B8 Fury"),
      "V7 101 constructed B8 Fury.");
  test::expect_eq(
      pres::render_star_ground_assault_news({.star_name = "Sol",
                                             .attacker_name = "Terrans",
                                             .attacker = 1,
                                             .defender_name = "Martians",
                                             .defender = 2,
                                             .assaults = 4}),
      "Sol: Terrans [1] assaults Martians [2] 4 times.\n");
}

void test_empire_turn_bulletins() {
  namespace pres = GB::presentation;
  const pres::MarketLotSettlementNotice settlement{.lot = 12,
                                                   .type = CommodType::FUEL,
                                                   .amount = 50,
                                                   .bid = 300,
                                                   .seller = 2,
                                                   .seller_name = "VegaCorp",
                                                   .buyer = 1,
                                                   .buyer_name = "SolEmpire",
                                                   .star_name = "Sol",
                                                   .planet_name = "Earth"};
  test::expect_eq(pres::render_market_purchase_telegram(settlement),
                  "Lot 12 purchased from VegaCorp [2] at a cost of 300.\n"
                  "   50 fuel arrived at /Sol/Earth\n");
  test::expect_eq(pres::render_market_sale_telegram(settlement),
                  "Lot 12 (50 fuel) sold to SolEmpire [1] at a cost of 300.\n");

  test::expect_eq(pres::render_star_nova_bulletin("Betelgeuse", true),
                  "***** BULLETIN! ******\n\n  Scientists report that star "
                  "Betelgeuse\nis undergoing nova.\n");
  test::expect_eq(pres::render_star_nova_bulletin("Betelgeuse", false),
                  "Notice\n\n  Scientists report that star Betelgeuse\nis no "
                  "longer undergoing nova.\n");

  const std::string single_victory = pres::render_victory_announcement(
      {.big_winners = {{.player = 1, .name = "SolEmpire"}}});
  test::expect_contains(single_victory,
                        "*** Attention ***\n"
                        "This game of Galactic Bloodshed is now *over*\n"
                        "The big winner is\n"
                        "*** [ 1] SolEmpire");
  test::expect_false(single_victory.contains("Lesser winners:"));

  const std::string multi_victory = pres::render_victory_announcement(
      {.big_winners = {{.player = 1, .name = "Alpha"},
                       {.player = 2, .name = "Beta"}},
       .lesser_winners = {{.player = 3, .name = "Gamma"}}});
  test::expect_contains(multi_victory, "The big winners are\n");
  test::expect_contains(multi_victory, "*** [ 1] Alpha");
  test::expect_contains(multi_victory, "*** [ 2] Beta");
  test::expect_contains(multi_victory, "Lesser winners:\n+++ [ 3] Gamma");
}

void test_detect_terminal_capabilities() {
  using GB::presentation::detect_terminal_capabilities;
  test::expect_false(detect_terminal_capabilities("").ansi_sgr);
  test::expect_false(detect_terminal_capabilities("dumb").ansi_sgr);
  const auto xterm = detect_terminal_capabilities("XTERM-256color");
  test::expect_true(xterm.ansi_sgr && xterm.color && xterm.utf8);
  const auto vt = detect_terminal_capabilities("vt100");
  test::expect_true(vt.ansi_sgr && !vt.color);
  const auto unknown = detect_terminal_capabilities("adm3a");
  test::expect_false(unknown.ansi_sgr || unknown.color);
}

void test_canonical_session_message_error_views() {
  TestContext ctx;
  const auto races = ctx.with_races();
  auto& registry = get_test_session_registry();
  GameObj g(ctx.em, registry, races.empire, governor_t{1});
  ctx.setup_game_obj(g, races.empire, 1);
  g.set_scope_planet(PlanetId{1, 1});

  // SessionView intentionally does not satisfy HasModeRenderOverload so
  // commands cannot emit duplicate {"type":"session"} stanzas via g.present().
  static_assert(
      !GB::presentation::HasModeRenderOverload<GB::presentation::SessionView>);

  test::expect_eq(GB::presentation::do_prompt(g), " ( [100] /Sol/Earth )\n");

  g.set_ui_mode(UiMode::JSON);
  const std::string session_json = GB::presentation::do_prompt(g);
  test::expect_count(session_json, R"("type":"session")", 1);
  test::expect_contains(session_json, R"("race_name":"Imperium")");
  test::expect_contains(session_json, R"("path":"/Sol/Earth")");

  const auto msg_vm =
      GB::presentation::make_output_message("Order executed.\n");
  test::expect_eq(msg_vm.channel, GB::presentation::MessageChannel::Output);
  test::expect_eq(msg_vm.message, "Order executed.\n");
  test::expect_eq(GB::presentation::render_message(msg_vm),
                  "Order executed.\n");
  test::expect_contains(GB::presentation::render_json_message(msg_vm),
                        "\"type\":\"message\"");
  test::expect_eq(GB::presentation::render_for_mode(UiMode::ASCII, msg_vm),
                  "Order executed.\n");
  test::expect_contains(GB::presentation::render_for_mode(UiMode::JSON, msg_vm),
                        "\"type\":\"message\"");

  g.out.str("");
  g.set_ui_mode(UiMode::ASCII);
  g.present(msg_vm);
  test::expect_eq(g.out.str(), "Order executed.\n");

  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  g.present(msg_vm);
  test::expect_contains(g.out.str(), "\"type\":\"message\"");
  test::expect_contains(g.out.str(), "\"message\":\"Order executed.\\n\"");

  const GB::presentation::ErrorView err_vm{
      .code = "INVALID_SCOPE",
      .command = "upgrade",
      .message = "Cannot upgrade at star scope.\n",
  };
  test::expect_eq(GB::presentation::render_error(err_vm),
                  "Cannot upgrade at star scope.\n");
  test::expect_contains(GB::presentation::render_json_error(err_vm),
                        "\"type\":\"error\"");
  test::expect_eq(GB::presentation::render_for_mode(UiMode::ASCII, err_vm),
                  "Cannot upgrade at star scope.\n");
  test::expect_contains(GB::presentation::render_for_mode(UiMode::JSON, err_vm),
                        "\"type\":\"error\"");

  g.out.str("");
  g.set_ui_mode(UiMode::ASCII);
  g.present(err_vm);
  test::expect_eq(g.out.str(), "Cannot upgrade at star scope.\n");

  g.out.str("");
  g.set_ui_mode(UiMode::JSON);
  g.present(err_vm);
  test::expect_contains(g.out.str(), "\"type\":\"error\"");
  test::expect_contains(g.out.str(), "\"code\":\"INVALID_SCOPE\"");
  test::expect_contains(g.out.str(), "\"command\":\"upgrade\"");
}

void test_canonical_star_planet_sector_projectors() {
  TestContext ctx;
  ctx.with_galaxy();
  TestWorldBuilder(ctx)
      .add_race("Terrans", 10.0, false, 2)
      .add_race("Aliens", 10.0, false, 3);
  ctx.with_populated_planet(1, 1, 2, 100, Coordinates{0, 0});
  ctx.em.mutate_star(1, [](Star& s) { s.mark_explored_by(2); });
  ctx.em.mutate_planet(1, 1, [](Planet& p) { p.mark_explored_by(2); });

  const player_t viewer_id = 2;
  const player_t alien_id = 3;
  const ScopeContext viewer1{
      .player = viewer_id,
      .governor = 0,
      .god = false,
  };
  const ScopeContext god_viewer{
      .player = 1,
      .governor = 0,
      .god = true,
  };

  // 0. ScopeContext::can_see combinator (deity always sees; mortal delegates)
  test::expect_true(viewer1.can_see(true));
  test::expect_false(viewer1.can_see(false));
  test::expect_true(god_viewer.can_see(true));
  test::expect_true(god_viewer.can_see(false));

  // 1. project_star_view
  // Unexplored star for mortal (Vega = 2)
  const auto sv_unexplored =
      GB::presentation::project_star_view(ctx.em, viewer1, 2);
  test::expect_eq(sv_unexplored.snum, 2);
  test::expect_eq(sv_unexplored.name, "Vega");
  test::expect_false(sv_unexplored.explored);
  test::expect_false(sv_unexplored.details.has_value());
  const std::string sv_json_unexp =
      GB::presentation::render_json_star_view(sv_unexplored);
  test::expect_contains(sv_json_unexp, R"("type":"star")");
  test::expect_contains(sv_json_unexp, R"("name":"Vega")");
  test::expect_contains(sv_json_unexp, R"("explored":false)");

  // Explored star for mortal with low tech (Sol = 1, tech = 5 <
  // TECH_SEE_STABILITY)
  ctx.em.mutate_race(viewer_id, [](Race& r) { r.set_tech(5.0); });
  const auto sv_low_tech =
      GB::presentation::project_star_view(ctx.em, viewer1, 1);
  test::expect_true(sv_low_tech.explored);
  const auto& low_tech_details = test::require_value(sv_low_tech.details);
  test::expect_false(low_tech_details.stability.has_value());
  test::expect_eq(low_tech_details.planets.size(), 2);

  // Explored star for mortal with high tech (Sol = 1, tech = 20 >=
  // TECH_SEE_STABILITY)
  ctx.em.mutate_race(viewer_id, [](Race& r) { r.set_tech(20.0); });
  const auto sv_high_tech =
      GB::presentation::project_star_view(ctx.em, viewer1, 1);
  test::expect_true(
      test::require_value(sv_high_tech.details).stability.has_value());
  const std::string sv_json_exp =
      GB::presentation::render_json_star_view(sv_high_tech);
  test::expect_contains(sv_json_exp, R"("type":"star")");
  test::expect_contains(sv_json_exp, R"("explored":true)");

  // 2. project_planet_view
  // Unseen planet for mortal (Vega-Prime = star 2, planet 1)
  const auto pv_blind =
      GB::presentation::project_planet_view(ctx.em, viewer1, PlanetId{2, 1});
  test::expect_eq(pv_blind.snum, 2);
  test::expect_eq(pv_blind.pnum, 1);
  test::expect_eq(pv_blind.star_name, "Vega");
  test::expect_eq(pv_blind.name, "Vega-Prime");
  test::expect_false(pv_blind.explored);
  test::expect_false(pv_blind.environment.has_value());
  test::expect_false(pv_blind.colony.has_value());
  const std::string pv_json_blind =
      GB::presentation::render_json_planet_view(pv_blind);
  test::expect_contains(pv_json_blind, R"("type":"planet")");
  test::expect_contains(pv_json_blind, R"("explored":false)");

  // Orbiting ship sight on unexplored planet (place ship in orbit of
  // Vega-Prime)
  ctx.em.mutate_race(viewer_id,
                     [](Race& r) { r.set_tech(5.0); });  // < TECH_EXPLORE
  TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
      .owned_by(viewer_id)
      .in_planet_orbit(2, 1)
      .with_crew(10, 0)
      .build();

  const auto pv_orbit =
      GB::presentation::project_planet_view(ctx.em, viewer1, PlanetId{2, 1});
  test::expect_false(pv_orbit.explored);
  const auto& pv_orbit_env = test::require_value(pv_orbit.environment);
  test::expect_true(pv_orbit_env.aliens_unknown);
  test::expect_true(pv_orbit_env.aliens.empty());
  test::expect_false(pv_orbit.colony.has_value());
  test::expect_contains(
      GB::presentation::render_mobilize_status({.planet = pv_orbit}),
      "You have not explored Vega-Prime yet.");
  test::expect_contains(
      GB::presentation::render_tax_status({.planet = pv_orbit}),
      "You have not explored Vega-Prime yet.");
  test::expect_contains(
      GB::presentation::render_route_list({.planet = pv_orbit}),
      "You have not explored Vega-Prime yet.");

  // Orbiting ship sight on unexplored planet with high tech (reveals aliens)
  ctx.em.mutate_race(viewer_id,
                     [](Race& r) { r.set_tech(15.0); });  // >= TECH_EXPLORE
  const auto pv_orbit_high_tech =
      GB::presentation::project_planet_view(ctx.em, viewer1, PlanetId{2, 1});
  test::expect_false(
      test::require_value(pv_orbit_high_tech.environment).aliens_unknown);

  // Mortal with numsectsowned > 0 on an unexplored planet
  ctx.em.mutate_planet(2, 1, [&](Planet& p) {
    p.clear_explored_by(viewer_id);
    p.admin_override_colony_demographics(viewer_id, {.numsectsowned = 1});
  });
  const auto pv_unexp_owned =
      GB::presentation::project_planet_view(ctx.em, viewer1, PlanetId{2, 1});
  test::expect_true(pv_unexp_owned.environment.has_value());
  test::expect_true(pv_unexp_owned.colony.has_value());
  ctx.em.mutate_planet(2, 1, [&](Planet& p) {
    p.admin_override_colony_demographics(viewer_id, {.numsectsowned = 0});
  });

  // Explored & colonized planet (Earth = star 1, planet 1)
  // Without crystal discovery:
  ctx.em.mutate_race(viewer_id, [](Race& r) {
    r.set_discovery(&TechDiscoveries::crystal, false);
    r.set_tech(TECH_EXPLORE);
  });
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{0, 0}).set_crystals(5);
  });
  const auto pv_no_crystal =
      GB::presentation::project_planet_view(ctx.em, viewer1, PlanetId{1, 1});
  test::expect_false(test::require_value(pv_no_crystal.environment)
                         .crystal_sectors.has_value());
  test::expect_true(pv_no_crystal.colony.has_value());

  // With crystal discovery, routes, and alien presence:
  ctx.em.mutate_race(viewer_id, [&](Race& r) {
    r.set_discovery(&TechDiscoveries::crystal, true);
    r.declare_war_on(alien_id);
  });
  // Add active route, inactive configured route, active route without
  // destination, and an empty route spec (pruned automatically):
  ctx.em.mutate_planet(1, 1, [&](Planet& p) {
    p.mark_explored_by(viewer_id);
    p.configure_route(viewer_id, 1,
                      {
                          .active = true,
                          .destination = PlanetTarget{2, 1},
                          .load = CommodityManifest::parse("fr"),
                          .unload = CommodityManifest::parse("dx"),
                          .landing_coords = Coordinates{3, 4},
                      });
    p.configure_route(viewer_id, 2,
                      {
                          .active = false,
                          .destination = PlanetTarget{2, 1},
                          .landing_coords = Coordinates{5, 6},
                      });
    p.activate_route(viewer_id, 3);
    p.configure_route(viewer_id, 4, {});

    // Alien presence: alien_id owns 1 sector
    p.admin_override_colony_demographics(alien_id, {.numsectsowned = 1});
  });
  ctx.em.mutate_sectormap(1, 1, [&](SectorMap& smap) {
    smap.get(Coordinates{1, 0}).set_owner(alien_id);
  });

  const auto pv_full =
      GB::presentation::project_planet_view(ctx.em, viewer1, PlanetId{1, 1});
  test::expect_true(pv_full.explored);
  test::expect_true(pv_full.environment.has_value());
  if (pv_full.environment) {
    test::expect_true(pv_full.environment->crystal_sectors.has_value());
    if (pv_full.environment->crystal_sectors) {
      test::expect_eq(*pv_full.environment->crystal_sectors, 1);
    }
    test::expect_false(pv_full.environment->aliens_unknown);
    test::expect_eq(pv_full.environment->aliens.size(), 1);
    test::expect_eq(pv_full.environment->aliens[0].player, alien_id);
    test::expect_true(pv_full.environment->aliens[0].at_war);
  }

  test::expect_true(pv_full.colony.has_value());
  if (pv_full.colony) {
    const auto& col_view = *pv_full.colony;
    test::expect_eq(col_view.routes.size(), 3);
    test::expect_true(col_view.routes[0].active);
    const std::optional<GB::presentation::RouteDestinationView> expected_dest{
        GB::presentation::RouteDestinationView{.star = 2, .planet = 1}};
    test::expect_eq(col_view.routes[0].destination, expected_dest);
    test::expect_eq(col_view.routes[0].dest_star_name, "Vega");
    test::expect_eq(col_view.routes[0].dest_planet_name, "Vega-Prime");
    test::expect_eq(col_view.routes[0].landing_coords, Coordinates{3, 4});
    test::expect_true(col_view.routes[0].load.fuel);
    test::expect_true(col_view.routes[0].load.resources);
    test::expect_true(col_view.routes[0].unload.destruct);
    test::expect_true(col_view.routes[0].unload.crystals);
    test::expect_false(col_view.routes[1].active);
    test::expect_true(col_view.routes[2].active);
    test::expect_false(col_view.routes[2].destination.has_value());
    test::expect_eq(col_view.routes[2].dest_star_name, "");
    test::expect_eq(col_view.routes[2].dest_planet_name, "");
  }

  // Test neutral alien presence:
  ctx.em.mutate_race(viewer_id, [&](Race& r) { r.make_peace_with(alien_id); });
  const auto pv_neutral =
      GB::presentation::project_planet_view(ctx.em, viewer1, PlanetId{1, 1});
  test::expect_false(
      test::require_value(pv_neutral.environment).aliens[0].at_war);

  const std::string pv_json_full =
      GB::presentation::render_json_planet_view(pv_full);
  test::expect_contains(pv_json_full, R"("type":"planet")");
  test::expect_contains(pv_json_full, R"("star_name":"Sol")");
  test::expect_contains(pv_json_full, R"("colony":)");
  test::expect_contains(pv_json_full, R"("last_production":{"commodities":)");
  test::expect_contains(pv_json_full, R"("estimated_capacity":)");
  test::expect_contains(pv_json_full, R"("routes":)");
  test::expect_false(pv_json_full.contains("atmospheric_effects"));

  // Active atmospheric effects: projected for visible planet, hidden on unseen
  // planet, omitted when empty, and never exposing per-effect ages
  ctx.em.mutate_planet(1, 1, [](Planet& p) {
    p.add_atmospheric_effect(AtmosphericEffectKind::Dust);
    p.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
    p.add_atmospheric_effect(AtmosphericEffectKind::Greenhouse);
  });
  ctx.em.mutate_planet(3, 1, [](Planet& p) {
    p.add_atmospheric_effect(AtmosphericEffectKind::Dust);
  });
  const auto pv_atm =
      GB::presentation::project_planet_view(ctx.em, viewer1, PlanetId{1, 1});
  if (pv_atm.environment && pv_atm.environment->atmospheric_effects) {
    const auto& atm = *pv_atm.environment->atmospheric_effects;
    test::expect_eq(atm.dust_count, 1);
    test::expect_eq(atm.greenhouse_count, 2);
    test::expect_eq(atm.temp_modifier, 10);
  } else {
    test::expect_true(false, "Expected projected atmospheric_effects on (1,1)");
  }
  const std::string pv_json_atm =
      GB::presentation::render_json_planet_view(pv_atm);
  test::expect_contains(
      pv_json_atm,
      R"("atmospheric_effects":{"dust_count":1,"greenhouse_count":2,"temp_modifier":10})");
  test::expect_false(pv_json_atm.contains(R"("age")"));

  const auto pv_unseen_atm =
      GB::presentation::project_planet_view(ctx.em, viewer1, PlanetId{3, 1});
  test::expect_false(pv_unseen_atm.environment.has_value());
  test::expect_false(GB::presentation::render_json_planet_view(pv_unseen_atm)
                         .contains("atmospheric_effects"));

  // render_survey_planet_overview with nullopt vm.planet.environment omits line
  test::expect_false(GB::presentation::render_survey_planet_overview(
                         GB::presentation::SurveyPlanetOverviewViewModel{})
                         .contains("Atmospheric effects"));

  // 3. project_sector_grid_view
  // Unseen planet returns std::nullopt (Star 3, Planet 1 for mortal viewer1)
  const auto grid_mortal_unseen = GB::presentation::project_sector_grid_view(
      ctx.em, viewer1, PlanetId{3, 1});
  test::expect_false(grid_mortal_unseen.has_value());

  // Full grid on Earth (1, 1)
  const auto& grid_full_val =
      test::require_value(GB::presentation::project_sector_grid_view(
          ctx.em, viewer1, PlanetId{1, 1}));
  test::expect_false(grid_full_val.partial);
  test::expect_eq(grid_full_val.snum, 1);
  test::expect_eq(grid_full_val.pnum, 1);

  // Sparse coordinate filter on Earth
  // Sector {0, 0} is owned by viewer_id with crystals
  // Sector {1, 0} is owned by alien_id (foreign)
  // Sector {2, 0} is unowned (set owner to 0)
  ctx.em.mutate_sectormap(1, 1, [](SectorMap& smap) {
    smap.get(Coordinates{2, 0}).set_owner(0);
    smap.get(Coordinates{2, 0}).set_crystals(0);
  });
  // Add landed visible ship at {0, 0}
  TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
      .owned_by(viewer_id)
      .landed_on(1, 1, Coordinates{0, 0})
      .with_crew(10, 0)
      .build();
  // Add orbiting (unlanded) ship at planet 1, 1
  TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
      .owned_by(viewer_id)
      .in_planet_orbit(1, 1)
      .with_crew(10, 0)
      .build();
  // Add foreign landed canister at {0, 0} (visible to viewers with sight)
  TestShipBuilder(ctx.em, ShipType::OTYPE_CANIST)
      .owned_by(alien_id)
      .landed_on(1, 1, Coordinates{0, 0})
      .build();

  const std::flat_set<Coordinates> filter{Coordinates{0, 0}, Coordinates{1, 0},
                                          Coordinates{2, 0}};
  const auto& grid_filtered_val =
      test::require_value(GB::presentation::project_sector_grid_view(
          ctx.em, viewer1, PlanetId{1, 1}, &filter));
  test::expect_true(grid_filtered_val.partial);
  test::expect_eq(grid_filtered_val.sectors.size(), 3);

  // Sector {0, 0}: owned by viewer_id, has viewer + foreign landed ships, and
  // crystals
  const auto& sec0 = grid_filtered_val.sectors[0];
  test::expect_eq(sec0.coords, (Coordinates{0, 0}));
  test::expect_eq(sec0.owner, viewer_id);
  test::expect_eq(sec0.ships.size(), 2);
  test::expect_eq(sec0.ships[0].owner, viewer_id);
  test::expect_eq(sec0.ships[1].owner, alien_id);
  const auto& sec0_details = test::require_value(sec0.details);
  test::expect_true(sec0_details.crystals);
  test::expect_true(sec0_details.mobilization.has_value());

  // Sector {1, 0}: owned by alien_id (foreign) -> mobilization hidden from
  // mortal
  const auto& sec1 = grid_filtered_val.sectors[1];
  test::expect_eq(sec1.coords, (Coordinates{1, 0}));
  test::expect_eq(sec1.owner, alien_id);
  test::expect_false(
      test::require_value(sec1.details).mobilization.has_value());

  // Sector {2, 0}: unowned -> owner nullopt, mobilization nullopt, crystals
  // false
  const auto& sec2 = grid_filtered_val.sectors[2];
  test::expect_eq(sec2.coords, (Coordinates{2, 0}));
  test::expect_false(sec2.owner.has_value());
  const auto& sec2_details = test::require_value(sec2.details);
  test::expect_false(sec2_details.mobilization.has_value());
  test::expect_false(sec2_details.crystals);

  // JSON rendering of sector grid view
  const std::string grid_json =
      GB::presentation::render_json_sector_grid_view(grid_filtered_val);
  test::expect_contains(grid_json, R"("type":"sectors")");
  test::expect_contains(grid_json, R"("partial":true)");
  test::expect_contains(grid_json, R"("sectors":)");
}

void test_sector_grid_landed_ship_visibility() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t viewer_id = races.newcomer;
  const player_t enemy_id = races.empire;
  const ScopeContext mortal{.player = viewer_id, .governor = 1, .god = false};
  const ScopeContext deity{.player = races.deity, .governor = 1, .god = true};
  const Coordinates coord{0, 0};
  const std::flat_set<Coordinates> filter{coord};

  // Mark planet (1, 2) explored for viewer_id with zero owned sectors
  ctx.em.mutate_star(1, [&](Star& s) { s.mark_explored_by(viewer_id); });
  ctx.em.mutate_planet(1, 2, [&](Planet& p) { p.mark_explored_by(viewer_id); });

  const auto enemy_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                              .owned_by(enemy_id, 1)
                              .landed_on(1, 2, coord)
                              .build();
  const auto own_blind_ship = TestShipBuilder(ctx.em, ShipType::STYPE_SHUTTLE)
                                  .owned_by(viewer_id, 1)
                                  .landed_on(1, 2, coord)
                                  .with_crew(0, 0)
                                  .build();

  // (a) & (c) No local sight: enemy landed ship omitted, own blind ship kept
  const auto& grid_no_sight =
      test::require_value(GB::presentation::project_sector_grid_view(
          ctx.em, mortal, PlanetId{1, 2}, &filter));
  test::expect_eq(grid_no_sight.sectors.size(), 1U);
  test::expect_eq(grid_no_sight.sectors[0].ships.size(), 1U);
  test::expect_eq(grid_no_sight.sectors[0].ships[0].id, own_blind_ship);
  const std::string no_sight_json =
      GB::presentation::render_json_sector_grid_view(grid_no_sight);
  const std::string own_id_json =
      std::format(R"("id":{},)", own_blind_ship.value);
  const std::string enemy_id_json =
      std::format(R"("id":{},)", enemy_ship.value);
  test::expect_contains(no_sight_json, own_id_json);
  test::expect_not_contains(no_sight_json, enemy_id_json);

  // Dirty-entity sector deltas flow through the same sight filter
  DirtyEntitySet dirty{};
  dirty.sectors[{starnum_t{1}, planetnum_t{2}}].insert(coord);
  const std::string mortal_delta =
      GB::presentation::render_dirty_entities_json(ctx.em, mortal, dirty);
  test::expect_contains(mortal_delta, R"("type":"sectors")");
  test::expect_not_contains(mortal_delta, enemy_id_json);
  test::expect_contains(mortal_delta, own_id_json);

  // (d) Deity sees both landed ships without local sight
  const auto& grid_deity =
      test::require_value(GB::presentation::project_sector_grid_view(
          ctx.em, deity, PlanetId{1, 2}, &filter));
  test::expect_eq(grid_deity.sectors[0].ships.size(), 2U);
  const std::string deity_delta =
      GB::presentation::render_dirty_entities_json(ctx.em, deity, dirty);
  test::expect_contains(deity_delta, enemy_id_json);

  // (b1) Local sight via orbiting probe reveals the enemy landed ship
  (void)TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
      .owned_by(viewer_id, 1)
      .in_planet_orbit(1, 2)
      .build();
  const auto& grid_probe_sight =
      test::require_value(GB::presentation::project_sector_grid_view(
          ctx.em, mortal, PlanetId{1, 2}, &filter));
  test::expect_eq(grid_probe_sight.sectors[0].ships.size(), 2U);

  // (b2) Local sight via owned sector alone (no ships) also reveals enemy ship
  ctx.em.mutate_star(2, [&](Star& s) { s.mark_explored_by(viewer_id); });
  ctx.with_populated_planet(2, 1, viewer_id, 50, Coordinates{1, 0});
  ctx.em.mutate_planet(2, 1, [&](Planet& p) { p.mark_explored_by(viewer_id); });
  const auto enemy_on_colony = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                   .owned_by(enemy_id, 1)
                                   .landed_on(2, 1, coord)
                                   .build();
  const auto& grid_colony_sight =
      test::require_value(GB::presentation::project_sector_grid_view(
          ctx.em, mortal, PlanetId{2, 1}, &filter));
  test::expect_eq(grid_colony_sight.sectors[0].ships.size(), 1U);
  test::expect_eq(grid_colony_sight.sectors[0].ships[0].id, enemy_on_colony);
}

void test_canonical_ship_view_projectors() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t viewer_id = races.newcomer;
  const player_t foreign_id = races.empire;

  const ScopeContext viewer1{
      .player = viewer_id,
      .governor = 0,
      .god = false,
  };

  // Add active ships with crew for viewer_id at Sol (star scope) and Earth
  // (planet scope)
  TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
      .owned_by(viewer_id)
      .in_star_orbit(1)
      .with_crew(10, 0)
      .build();
  TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
      .owned_by(viewer_id)
      .landed_on(1, 1, Coordinates{0, 0})
      .with_crew(10, 0)
      .build();

  // 1. SightContext memoization test (star and planet cache hit/miss)
  GB::presentation::SightContext sight;
  // Star sight miss then hit
  test::expect_true(sight.has_star_sight(ctx.em, viewer_id, 1));
  test::expect_true(sight.has_star_sight(ctx.em, viewer_id, 1));
  // Planet sight miss then hit
  test::expect_true(sight.has_planet_sight(ctx.em, viewer_id, PlanetId{1, 1}));
  test::expect_true(sight.has_planet_sight(ctx.em, viewer_id, PlanetId{1, 1}));

  // 2. project_deleted_ship_view
  const auto deleted_view = GB::presentation::project_deleted_ship_view(99);
  test::expect_eq(deleted_view.id, 99);
  test::expect_false(deleted_view.alive);
  test::expect_false(deleted_view.governor.has_value());
  test::expect_false(deleted_view.location.has_value());
  test::expect_false(deleted_view.internal.has_value());

  // 3. Dead ship returns deleted_view only when visible to the viewer
  const auto dead_ship = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                             .numbered(99)
                             .owned_by(viewer_id)
                             .with_alive(false)
                             .build_in_memory();
  const auto dead_view = test::require_value(
      GB::presentation::project_ship_view(ctx.em, viewer1, *dead_ship));
  test::expect_false(dead_view.alive);
  test::expect_eq(dead_view.id, 99);
  test::expect_false(dead_view.governor.has_value());

  const auto hidden_dead_ship = TestShipBuilder(ShipType::STYPE_SHUTTLE)
                                    .numbered(98)
                                    .owned_by(foreign_id)
                                    .in_deep_space()
                                    .with_alive(false)
                                    .build_in_memory();
  test::expect_false(
      GB::presentation::project_ship_view(ctx.em, viewer1, *hidden_dead_ship)
          .has_value());
  const ScopeContext dead_deity{
      .player = races.deity, .governor = 2, .god = true};
  test::expect_eq(
      test::require_value(GB::presentation::project_ship_view(
                              ctx.em, dead_deity, *hidden_dead_ship))
          .id,
      98);

  // 4. Contact visibility:
  const auto s1_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                         .owned_by(viewer_id)
                         .in_star_orbit(1)
                         .build();

  // Deep space foreign ship (DeepSpace) -> invisible to foreign
  // mortal
  const auto univ_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                .owned_by(foreign_id)
                                .in_deep_space()
                                .build();
  const auto univ_proj = GB::presentation::project_ship_view(
      ctx.em, viewer1, *ctx.em.peek_ship(univ_ship_id));
  test::expect_false(univ_proj.has_value());

  // Foreign visible ship in system orbit with star sight -> visible
  const auto foreign_star_ship_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(foreign_id)
          .in_star_orbit(1)
          .build();
  const auto foreign_star_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(foreign_star_ship_id), &sight));
  test::expect_eq(foreign_star_proj.id, foreign_star_ship_id);
  // Foreign ship: internal view must be nullopt
  test::expect_false(foreign_star_proj.internal.has_value());
  // Location view present (star scope)
  const auto& foreign_star_loc =
      test::require_value(foreign_star_proj.location);
  test::expect_eq(foreign_star_loc.level, ScopeLevel::LEVEL_STAR);
  test::expect_eq(foreign_star_loc.snum, starnum_t{1});
  test::expect_false(foreign_star_loc.pnum.has_value());

  // Foreign landed ship with planet sight (planet scope)
  const auto foreign_landed_ship_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(foreign_id)
          .landed_on(1, 1, Coordinates{0, 0})
          .with_crew(10, 0)
          .build();
  const auto foreign_landed_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(foreign_landed_ship_id), &sight));
  const auto& foreign_landed_loc =
      test::require_value(foreign_landed_proj.location);
  test::expect_true(foreign_landed_loc.landed);
  test::expect_eq(foreign_landed_loc.level, ScopeLevel::LEVEL_PLAN);
  test::expect_eq(foreign_landed_loc.snum, starnum_t{1});
  test::expect_eq(foreign_landed_loc.pnum, planetnum_t{1});

  // Foreign orbiting ship at planet (not Landed, OrbitingPlanet)
  const auto foreign_orbit_ship_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(foreign_id)
          .in_planet_orbit(1, 1)
          .with_crew(10, 0)
          .build();
  const auto foreign_orbit_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(foreign_orbit_ship_id)));
  test::expect_false(test::require_value(foreign_orbit_proj.location).landed);

  // Foreign invisible ship (orbiting stealth mine) -> returns nullopt
  const auto foreign_invis_id = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                                    .owned_by(foreign_id)
                                    .in_planet_orbit(1, 1)
                                    .build();
  const auto foreign_invis_proj = GB::presentation::project_ship_view(
      ctx.em, viewer1, *ctx.em.peek_ship(foreign_invis_id), &sight);
  test::expect_false(foreign_invis_proj.has_value());

  // Foreign hangar-berthed craft (Berthed) -> hidden from
  // mortals even with system sight, visible to Deity
  const auto foreign_carrier_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
          .owned_by(foreign_id)
          .in_star_orbit(1)
          .with_max_hangar(100)
          .build();
  const auto foreign_hangar_id =
      TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
          .owned_by(foreign_id)
          .in_star_orbit(1)
          .build();
  test::expect_true(
      ctx.em.dock_carrier(foreign_hangar_id, foreign_carrier_id).has_value());
  test::expect_false(
      GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(foreign_hangar_id), &sight)
          .has_value());
  const ScopeContext god_viewer{
      .player = races.deity, .governor = 1, .god = true};
  const auto god_hangar_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, god_viewer, *ctx.em.peek_ship(foreign_hangar_id), &sight));
  test::expect_eq(test::require_value(god_hangar_proj.location).dest_shipno,
                  foreign_carrier_id);

  // Foreign spaceborne ship with private intercept order (ShipTarget, !docked)
  // hides dest_shipno from mortals while exposing it to
  // Deity
  ctx.em.mutate_ship(foreign_star_ship_id,
                     [&](Ship& s) { s.set_ship_destination(s1_id); });
  const auto intercept_mortal_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(foreign_star_ship_id), &sight));
  test::expect_false(test::require_value(intercept_mortal_proj.location)
                         .dest_shipno.has_value());
  const auto intercept_god_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, god_viewer, *ctx.em.peek_ship(foreign_star_ship_id), &sight));
  test::expect_eq(test::require_value(intercept_god_proj.location).dest_shipno,
                  s1_id);

  // 5. SpaceMirrorShip targeting and orientation
  const auto mirror_id = TestShipBuilder(ctx.em, ShipType::STYPE_MIRROR)
                             .owned_by(viewer_id)
                             .in_star_orbit(1)
                             .build();
  ctx.em.mutate_as<SpaceMirrorShip>(
      mirror_id, [](SpaceMirrorShip& m) { m.aim_at_planet(PlanetId{1, 1}); });
  const auto mirror_proj = GB::presentation::project_ship_view(
      ctx.em, viewer1, *ctx.em.peek_ship(mirror_id));
  test::expect_true(mirror_proj.has_value());
  if (mirror_proj.has_value() && mirror_proj->location.has_value()) {
    test::expect_true(mirror_proj->location->mirror_orientation.has_value());
    test::expect_contains(GB::presentation::render_json_ship_view(*mirror_proj),
                          "\"mirror_orientation\":");
  }
  test::expect_false(foreign_star_loc.mirror_orientation.has_value());

  // 6. Own ship internal view (owner viewing):
  // - LEVEL_STAR destination
  ctx.em.mutate_ship(s1_id, [](Ship& s) { s.set_star_destination(1); });
  const auto s1_proj_star =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(s1_id)));
  const auto& s1_star_internal = test::require_value(s1_proj_star.internal);
  test::expect_eq(s1_star_internal.navigation.dest_level,
                  ScopeLevel::LEVEL_STAR);
  test::expect_eq(s1_star_internal.navigation.dest_star, starnum_t{1});
  test::expect_false(s1_star_internal.navigation.dest_planet.has_value());

  // - LEVEL_PLAN destination
  ctx.em.mutate_ship(s1_id,
                     [](Ship& s) { s.set_planet_destination(PlanetId{1, 1}); });
  const auto s1_proj_plan =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(s1_id)));
  const auto& s1_plan_internal = test::require_value(s1_proj_plan.internal);
  test::expect_eq(s1_plan_internal.navigation.dest_level,
                  ScopeLevel::LEVEL_PLAN);
  test::expect_eq(s1_plan_internal.navigation.dest_star, starnum_t{1});
  test::expect_eq(s1_plan_internal.navigation.dest_planet, planetnum_t{1});

  // - LEVEL_UNIV destination
  ctx.em.mutate_ship(s1_id, [](Ship& s) { s.clear_destination(); });
  const auto s1_proj_univ =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(s1_id)));
  const auto& s1_univ_internal = test::require_value(s1_proj_univ.internal);
  test::expect_eq(s1_univ_internal.navigation.dest_level,
                  ScopeLevel::LEVEL_UNIV);
  test::expect_false(s1_univ_internal.navigation.dest_star.has_value());
  test::expect_false(s1_univ_internal.navigation.dest_planet.has_value());

  // Own deep space ship (DeepSpace) -> snum and pnum nullopt
  const auto own_univ_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                               .owned_by(viewer_id)
                               .in_deep_space()
                               .build();
  const auto own_univ_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(own_univ_id)));
  const auto& own_univ_loc = test::require_value(own_univ_proj.location);
  test::expect_eq(own_univ_loc.level, ScopeLevel::LEVEL_UNIV);
  test::expect_false(own_univ_loc.snum.has_value());
  test::expect_false(own_univ_loc.pnum.has_value());

  // 7. Factory blueprints:
  // - Non-factory ship has factory == nullopt
  test::expect_false(s1_univ_internal.factory.has_value());

  // - Factory unconfigured with STYPE_POD
  const auto factory_pod_id = TestShipBuilder(ctx.em, ShipType::OTYPE_FACTORY)
                                  .owned_by(viewer_id)
                                  .in_star_orbit(1)
                                  .build();
  ctx.em.mutate_ship(factory_pod_id, [](Ship& s) {
    s.as<FactoryShip>()->set_blueprint_build_type(ShipType::STYPE_POD);
  });
  const auto fact_pod_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(factory_pod_id)));
  const auto& fact_pod_factory =
      test::require_value(test::require_value(fact_pod_proj.internal).factory);
  test::expect_false(fact_pod_factory.configured);

  // - Factory unconfigured with OTYPE_FACTORY
  ctx.em.mutate_ship(factory_pod_id, [](Ship& s) {
    s.as<FactoryShip>()->set_blueprint_build_type(ShipType::OTYPE_FACTORY);
  });
  const auto fact_fact_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(factory_pod_id)));
  test::expect_false(
      test::require_value(test::require_value(fact_fact_proj.internal).factory)
          .configured);

  // - Factory configured with STYPE_CRUISER
  ctx.em.mutate_ship(factory_pod_id, [](Ship& s) {
    s.as<FactoryShip>()->configure_blueprint(ShipType::STYPE_CRUISER);
  });
  const auto fact_cruiser_proj =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, viewer1, *ctx.em.peek_ship(factory_pod_id)));
  const auto& fact_cruiser_factory = test::require_value(
      test::require_value(fact_cruiser_proj.internal).factory);
  test::expect_true(fact_cruiser_factory.configured);
  test::expect_eq(fact_cruiser_factory.build_type, ShipType::STYPE_CRUISER);

  // 8. JSON rendering of ShipView
  const std::string json_ship =
      GB::presentation::render_json_ship_view(fact_cruiser_proj);
  test::expect_contains(json_ship, R"("type":"ship")");
  test::expect_contains(json_ship, R"("alive":true)");
  test::expect_contains(json_ship, R"("location":)");
  test::expect_contains(json_ship, R"("internal":)");
  test::expect_contains(json_ship, R"("factory":)");
  test::expect_contains(json_ship, R"("special":{"kind":"factory")");

  const std::string json_deleted =
      GB::presentation::render_json_ship_view(deleted_view);
  test::expect_contains(json_deleted, R"("type":"ship")");
  test::expect_contains(json_deleted, R"("alive":false)");
  test::expect_not_contains(json_deleted, R"("governor")");
}

void test_deleted_ship_delta_and_governor_visibility() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t viewer_id = races.newcomer;
  const player_t foreign_id = races.empire;
  for (const player_t pid : {viewer_id, foreign_id}) {
    ctx.em.mutate_race(pid, [](Race& r) {
      if (!r.has_governor(2)) {
        r.appoint_governor(2, {.name = "Sub", .password = "pw"});
      }
    });
  }

  const ScopeContext mortal{.player = viewer_id, .governor = 1, .god = false};
  const ScopeContext deity{.player = races.deity, .governor = 2, .god = true};

  // Viewer holds sight in star 1 orbit and planet (1, 1) orbit only
  (void)TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
      .owned_by(viewer_id, 1)
      .in_star_orbit(1)
      .build();
  (void)TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
      .owned_by(viewer_id, 1)
      .in_planet_orbit(1, 1)
      .build();

  // ShipView.governor: omitted for visible foreign ships, kept for own & deity
  const auto own_gov_ship = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                                .owned_by(viewer_id, 2)
                                .in_star_orbit(1)
                                .build();
  const auto foreign_star_seen =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(foreign_id, 2)
          .in_star_orbit(1)
          .build();
  const auto foreign_view =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, mortal, *ctx.em.peek_ship(foreign_star_seen)));
  test::expect_false(foreign_view.governor.has_value());
  test::expect_not_contains(
      GB::presentation::render_json_ship_view(foreign_view), R"("governor")");

  const auto own_view = test::require_value(GB::presentation::project_ship_view(
      ctx.em, mortal, *ctx.em.peek_ship(own_gov_ship)));
  test::expect_eq(own_view.governor, governor_t{2});
  test::expect_contains(GB::presentation::render_json_ship_view(own_view),
                        R"("governor":2)");

  const auto deity_view =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, deity, *ctx.em.peek_ship(foreign_star_seen)));
  test::expect_eq(deity_view.governor, governor_t{2});
  test::expect_contains(GB::presentation::render_json_ship_view(deity_view),
                        R"("governor":2)");

  // Unowned autonomous ship omits both owner and governor even for Deity
  const auto unowned_vn_id = TestShipBuilder(ctx.em, ShipType::OTYPE_VN)
                                 .unowned()
                                 .in_star_orbit(1)
                                 .build();
  const auto vn_deity_view =
      test::require_value(GB::presentation::project_ship_view(
          ctx.em, deity, *ctx.em.peek_ship(unowned_vn_id)));
  test::expect_eq(vn_deity_view.owner, std::nullopt);
  test::expect_eq(vn_deity_view.governor, std::nullopt);
  const std::string vn_json =
      GB::presentation::render_json_ship_view(vn_deity_view);
  test::expect_not_contains(vn_json, R"("owner")");
  test::expect_not_contains(vn_json, R"("governor")");
  test::expect_contains(GB::presentation::render_berserker_bombard_news(
                            {.ship_number = shipnum_t{7},
                             .ship_letter = 'V',
                             .ship_name = "0",
                             .attacker = std::nullopt,
                             .star_name = "Sol",
                             .planet_name = "Earth"}),
                        "V7 0 [auto] bombards Sol/Earth");
  const GB::presentation::TacticalViewModel unowned_tac{
      .entries = {{
          .ship_header =
              GB::presentation::TacticalShipHeader{.number = shipnum_t{1},
                                                   .type_letter = 'C',
                                                   .active = true,
                                                   .name = "Cruiser"},
          .targets = {{
              .ship =
                  GB::presentation::TacticalShipTargetRow{
                      .number = shipnum_t{7},
                      .relation_indicator = ' ',
                      .owner = std::nullopt,
                      .governor = governor_t{1},
                      .type_letter = 'V',
                      .name = "0",
                      .active = true,
                  },
          }},
      }},
  };
  const std::string tac_out = GB::presentation::render_tactical(unowned_tac);
  test::expect_contains(tac_out, "auto");
  test::expect_not_contains(tac_out, "auto,1");
  test::expect_not_contains(tac_out, "1,1");
  // Verify invariants hold with an unowned autonomous ship present.
  ctx.verify_universe_invariants();

  // Deleted-ship JSON deltas across scope, sight, mine, carrier, and ownership
  const auto foreign_star_unseen =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(foreign_id, 1)
          .in_star_orbit(2)
          .build();
  const auto foreign_planet_seen =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(foreign_id, 1)
          .in_planet_orbit(1, 1)
          .build();
  const auto foreign_planet_unseen =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(foreign_id, 1)
          .in_planet_orbit(1, 2)
          .build();
  const auto foreign_mine_unlanded =
      TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
          .owned_by(foreign_id, 1)
          .in_planet_orbit(1, 1)
          .build();
  const auto foreign_mine_landed = TestShipBuilder(ctx.em, ShipType::STYPE_MINE)
                                       .owned_by(foreign_id, 1)
                                       .landed_on(1, 1, Coordinates{0, 0})
                                       .build();
  const auto foreign_deep_space =
      TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
          .owned_by(foreign_id, 1)
          .in_deep_space()
          .build();
  const auto foreign_carrier = TestShipBuilder(ctx.em, ShipType::STYPE_CARRIER)
                                   .owned_by(foreign_id, 1)
                                   .in_star_orbit(1)
                                   .with_max_hangar(100)
                                   .build();
  const auto foreign_hangar = TestShipBuilder(ctx.em, ShipType::STYPE_FIGHTER)
                                  .owned_by(foreign_id, 1)
                                  .in_star_orbit(1)
                                  .build();
  test::expect_true(
      ctx.em.dock_carrier(foreign_hangar, foreign_carrier).has_value());
  // Viewer's sole ship in star 2: own tombstone stays visible, foreign stays
  // hidden once no surviving sighted ship remains in star 2.
  const auto own_sole_star2 = TestShipBuilder(ctx.em, ShipType::OTYPE_PROBE)
                                  .owned_by(viewer_id, 1)
                                  .in_star_orbit(2)
                                  .build();

  ctx.em.begin_mutation_tracking();
  for (const shipnum_t id :
       {foreign_star_seen, foreign_star_unseen, foreign_planet_seen,
        foreign_planet_unseen, foreign_mine_unlanded, foreign_mine_landed,
        foreign_deep_space, foreign_carrier, own_sole_star2}) {
    ctx.em.mutate_ship(id, [&](Ship& s) { ctx.em.destroy_ship(s); });
  }
  ctx.em.stop_mutation_tracking();

  const DirtyEntitySet dirty = ctx.em.take_dirty_entities();
  test::expect_true(dirty.ships.empty());
  const std::string mortal_delta =
      GB::presentation::render_dirty_entities_json(ctx.em, mortal, dirty);
  const std::string deity_delta =
      GB::presentation::render_dirty_entities_json(ctx.em, deity, dirty);
  test::expect_not_contains(mortal_delta, R"("governor")");
  test::expect_not_contains(deity_delta, R"("governor")");

  for (const shipnum_t id :
       {foreign_star_seen, foreign_planet_seen, foreign_mine_landed,
        foreign_carrier, own_sole_star2}) {
    const std::string token = std::format(R"("id":{},"alive":false)", id.value);
    test::expect_contains(mortal_delta, token);
    test::expect_contains(deity_delta, token);
  }
  for (const shipnum_t id :
       {foreign_star_unseen, foreign_planet_unseen, foreign_mine_unlanded,
        foreign_deep_space, foreign_hangar}) {
    const std::string token = std::format(R"("id":{},"alive":false)", id.value);
    test::expect_not_contains(mortal_delta, token);
    test::expect_contains(deity_delta, token);
  }
  ctx.verify_universe_invariants();
}

void test_canonical_race_block_market_combat_views() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t self_id = races.nomad;
  const player_t foreign_id = races.newcomer;
  const player_t third_id = races.empire;

  ctx.em.mutate_power(self_id, [&](Power& p) {
    p.set_troops(1000);
    p.set_popn(50000);
    p.set_resource(5000);
    p.set_fuel(2500);
    p.set_destruct(100);
    p.set_ships_owned(15);
    p.set_planets_owned(3);
    p.set_money(20000);
  });
  ctx.em.mutate_power(foreign_id, [&](Power& p) {
    p.set_troops(2000);
    p.set_popn(60000);
    p.set_resource(7000);
    p.set_fuel(3000);
    p.set_destruct(500);
    p.set_ships_owned(25);
    p.set_planets_owned(4);
    p.set_money(15000);
  });

  ctx.em.mutate_block(self_id, [&](Block& b) {
    b.set_name("FederationBloc");
    b.set_motto("Peace and exploration");
    b.invite(foreign_id);
    b.add_member(self_id);
    b.set_systems_owned(12);
    b.accumulate_member_power(make_test_power(self_id, {.popn = 80000,
                                                        .resource = 9000,
                                                        .fuel = 4000,
                                                        .destruct = 200,
                                                        .ships_owned = 25,
                                                        .money = 35000}));
  });
  ctx.em.mutate_block(foreign_id, [&](Block& b) {
    b.set_name("KlingonEmpire");
    b.set_motto("Honor in combat");
    b.add_member(foreign_id);
    b.set_systems_owned(4);
    b.accumulate_member_power(make_test_power(foreign_id, {.popn = 60000,
                                                           .resource = 7000,
                                                           .fuel = 3000,
                                                           .destruct = 500,
                                                           .ships_owned = 30,
                                                           .money = 15000}));
  });

  const ScopeContext viewer1{
      .player = self_id,
      .governor = 0,
      .god = false,
  };

  // 1. project_race_view for self (self_id inspecting self_id)
  // First with Gov_ship unset (nullopt / 0)
  auto race1_view = GB::presentation::project_race_view(
      ctx.em, viewer1, self_id, std::optional<int>{1});
  test::expect_eq(race1_view.player, self_id);
  test::expect_eq(race1_view.name, "Nomads");
  test::expect_false(race1_view.dissolved);
  test::expect_false(race1_view.is_god);
  test::expect_false(race1_view.is_guest);
  test::expect_eq(race1_view.know_pct, 100);
  test::expect_eq(race1_view.you_to_them,
                  GB::presentation::DiplomaticRelation::Neutral);
  test::expect_eq(race1_view.them_to_you,
                  GB::presentation::DiplomaticRelation::Neutral);

  // Verify self details when Gov_ship == nullopt
  const auto& self_details = test::require_value(race1_view.self);
  test::expect_false(self_details.gov_ship.has_value());
  test::expect_false(self_details.governors.empty());
  test::expect_eq(self_details.governors[0].id, 1);

  // Exact stats for self
  test::expect_true(race1_view.stats.birthrate.has_value());
  test::expect_true(race1_view.stats.conditions.has_value());
  test::expect_true(race1_view.stats.best_sector.has_value());

  // Exact standings for self
  const auto& self_standings = test::require_value(race1_view.standings);
  test::expect_eq(self_standings.rank, 1);
  test::expect_eq(self_standings.troops, 1000);
  test::expect_eq(self_standings.popn, 50000);
  test::expect_eq(self_standings.money, 20000);
  test::expect_eq(self_standings.ships, 15);
  test::expect_eq(self_standings.planets, 3);
  test::expect_eq(self_standings.resource, 5000);
  test::expect_eq(self_standings.fuel, 2500);
  test::expect_eq(self_standings.destruct, 100);

  // Now set Gov_ship != 0 with an actual ship in tbl_ship
  const auto gov_ship_id = TestShipBuilder(ctx.em, ShipType::STYPE_CRUISER)
                               .owned_by(self_id)
                               .in_star_orbit(1)
                               .build();
  ctx.em.mutate_race(self_id,
                     [gov_ship_id](Race& r) { r.set_gov_ship(gov_ship_id); });
  race1_view = GB::presentation::project_race_view(ctx.em, viewer1, self_id,
                                                   std::optional<int>{1});
  test::expect_eq(
      test::require_value(test::require_value(race1_view.self).gov_ship),
      gov_ship_id);

  // 2. project_race_view for foreign mortal at different translation thresholds
  // Target foreign_id has Metamorph set
  ctx.em.mutate_race(foreign_id, [](Race& r) {
    r.set_metamorph(true);
    r.set_likesbest(SectorType::SEC_LAND);
  });

  // A. know <= 10
  ctx.em.mutate_race(
      self_id, [&](Race& r) { r.set_translation(foreign_id, Percentage{5}); });
  const auto race2_know5 =
      GB::presentation::project_race_view(ctx.em, viewer1, foreign_id);
  test::expect_false(race2_know5.self.has_value());
  test::expect_false(race2_know5.stats.is_metamorph.has_value());
  test::expect_false(race2_know5.stats.best_sector.has_value());
  test::expect_false(race2_know5.stats.conditions.has_value());
  test::expect_false(race2_know5.stats.fertilize.has_value());
  test::expect_false(race2_know5.stats.birthrate.has_value());
  test::expect_false(race2_know5.stats.temp.has_value());
  test::expect_false(race2_know5.stats.mass.has_value());
  test::expect_false(race2_know5.stats.tech.has_value());
  test::expect_false(
      test::require_value(race2_know5.standings).troops.has_value());

  // B. 10 < know <= 50
  ctx.em.mutate_race(
      self_id, [&](Race& r) { r.set_translation(foreign_id, Percentage{30}); });
  const auto race2_know30 =
      GB::presentation::project_race_view(ctx.em, viewer1, foreign_id);
  test::expect_false(race2_know30.self.has_value());
  test::expect_false(race2_know30.stats.is_metamorph.has_value());
  test::expect_false(race2_know30.stats.best_sector.has_value());
  test::expect_true(race2_know30.stats.conditions.has_value());
  test::expect_true(race2_know30.stats.fertilize.has_value());
  test::expect_true(race2_know30.stats.birthrate.has_value());
  test::expect_true(race2_know30.stats.temp.has_value());
  test::expect_true(race2_know30.stats.mass.has_value());
  test::expect_true(race2_know30.stats.tech.has_value());
  test::expect_true(
      test::require_value(race2_know30.standings).troops.has_value());

  // C. 50 < know <= 80
  ctx.em.mutate_race(
      self_id, [&](Race& r) { r.set_translation(foreign_id, Percentage{60}); });
  const auto race2_know60 =
      GB::presentation::project_race_view(ctx.em, viewer1, foreign_id);
  test::expect_true(test::require_value(race2_know60.stats.is_metamorph));
  test::expect_false(race2_know60.stats.best_sector.has_value());

  // D. know > 80
  ctx.em.mutate_race(
      self_id, [&](Race& r) { r.set_translation(foreign_id, Percentage{90}); });
  const auto race2_know90 =
      GB::presentation::project_race_view(ctx.em, viewer1, foreign_id);
  test::expect_true(race2_know90.stats.is_metamorph.has_value());
  test::expect_eq(test::require_value(race2_know90.stats.best_sector),
                  SectorType::SEC_LAND);

  // 3. Diplomatic stances: Neutral, Allied, AtWar
  // Viewer declares alliance with foreign_id
  ctx.em.mutate_race(self_id,
                     [&](Race& r) { r.declare_alliance_with(foreign_id); });
  auto dip_view =
      GB::presentation::project_race_view(ctx.em, viewer1, foreign_id);
  test::expect_eq(dip_view.you_to_them,
                  GB::presentation::DiplomaticRelation::Allied);
  test::expect_eq(dip_view.them_to_you,
                  GB::presentation::DiplomaticRelation::Neutral);

  // Foreign declares war on viewer
  ctx.em.mutate_race(foreign_id, [&](Race& r) { r.declare_war_on(self_id); });
  dip_view = GB::presentation::project_race_view(ctx.em, viewer1, foreign_id);
  test::expect_eq(dip_view.you_to_them,
                  GB::presentation::DiplomaticRelation::Allied);
  test::expect_eq(dip_view.them_to_you,
                  GB::presentation::DiplomaticRelation::AtWar);

  // Viewer declares war on foreign_id (rescinding alliance first)
  ctx.em.mutate_race(self_id, [&](Race& r) {
    r.rescind_alliance_with(foreign_id);
    r.declare_war_on(foreign_id);
  });
  dip_view = GB::presentation::project_race_view(ctx.em, viewer1, foreign_id);
  test::expect_eq(dip_view.you_to_them,
                  GB::presentation::DiplomaticRelation::AtWar);
  test::expect_eq(dip_view.them_to_you,
                  GB::presentation::DiplomaticRelation::AtWar);

  // 4. project_block_view
  // Self block (id = self_id)
  const auto block1_view =
      GB::presentation::project_block_view(ctx.em, viewer1, self_id);
  test::expect_eq(block1_view.block_id, self_id);
  test::expect_eq(block1_view.name, "FederationBloc");
  test::expect_eq(block1_view.motto, "Peace and exploration");
  test::expect_eq(block1_view.know_pct, 100);
  test::expect_eq(block1_view.members, std::vector<player_t>{self_id});
  test::expect_eq(block1_view.invited,
                  (std::vector<player_t>{foreign_id, self_id}));
  test::expect_eq(block1_view.pledged, std::vector<player_t>{self_id});
  const auto& block1_standings = test::require_value(block1_view.standings);
  test::expect_eq(block1_standings.victory_score, 120);
  test::expect_eq(block1_standings.money, 35000);
  test::expect_eq(block1_standings.popn, 80000);
  test::expect_eq(block1_standings.ships, 25);
  test::expect_eq(block1_standings.planets, 12);
  test::expect_eq(block1_standings.resource, 9000);
  test::expect_eq(block1_standings.fuel, 4000);
  test::expect_eq(block1_standings.destruct, 200);
  test::expect_false(block1_standings.troops.has_value());

  // Foreign block (id = foreign_id) at know = 90
  const auto block2_view =
      GB::presentation::project_block_view(ctx.em, viewer1, foreign_id);
  test::expect_eq(block2_view.block_id, foreign_id);
  test::expect_eq(block2_view.name, "KlingonEmpire");
  test::expect_eq(block2_view.know_pct, 90);
  const auto& block2_standings = test::require_value(block2_view.standings);
  test::expect_true(block2_standings.victory_score.has_value());
  test::expect_false(block2_standings.troops.has_value());

  // Foreign block at know <= 10
  ctx.em.mutate_race(
      self_id, [&](Race& r) { r.set_translation(foreign_id, Percentage{5}); });
  const auto block2_low =
      GB::presentation::project_block_view(ctx.em, viewer1, foreign_id);
  test::expect_false(
      test::require_value(block2_low.standings).victory_score.has_value());

  // 5. project_market_lot_view and project_deleted_market_lot_view
  auto commod_handle = ctx.em.create_commod(foreign_id, 1, CommodType::RESOURCE,
                                            100, PlanetTarget{1, 1});

  // A. No shipping dest star, no bid, not yet ready for delivery
  const auto lot1 = GB::presentation::project_market_lot_view(ctx.em, viewer1,
                                                              *commod_handle);
  test::expect_eq(lot1.id, commod_handle->id());
  test::expect_true(lot1.active);
  test::expect_false(lot1.deliver);
  test::expect_eq(lot1.shipping_cost, 0);
  test::expect_false(lot1.dest_star.has_value());
  test::expect_false(lot1.dest_planet.has_value());

  // A2. Ready-for-delivery (*) lot remains active in JSON (distinct from
  // deleted tombstone)
  commod_handle->mark_ready_for_delivery();
  const auto lot_deliver = GB::presentation::project_market_lot_view(
      ctx.em, viewer1, *commod_handle);
  test::expect_true(lot_deliver.active);
  test::expect_true(lot_deliver.deliver);
  test::expect_contains(
      GB::presentation::render_json_market_lot_view(lot_deliver),
      R"("active":true,"deliver":true)");

  // B. Foreign bidder (bidder = third_id, destination hidden from viewer1)
  //    and non-zero shipping cost to Vega (star 2) at distance >= 10000
  commod_handle->place_bid(MarketBid{third_id, 1, 600, PlanetTarget{2, 1}});
  ctx.em.mutate_star(2, [](Star& s) { s.set_coordinates({20000.0, 0.0}); });
  const auto lot_shipping = GB::presentation::project_market_lot_view(
      ctx.em, viewer1, *commod_handle, std::optional<starnum_t>{2});
  test::expect_gt(lot_shipping.shipping_cost, 0);

  const auto lot_foreign_bid = GB::presentation::project_market_lot_view(
      ctx.em, viewer1, *commod_handle);
  test::expect_eq(lot_foreign_bid.bidder, third_id);
  test::expect_eq(lot_foreign_bid.bid, 600);
  test::expect_false(lot_foreign_bid.dest_star.has_value());
  test::expect_false(lot_foreign_bid.dest_planet.has_value());

  // C. Self bidder (bidder = self_id, destination visible to viewer1)
  commod_handle->place_bid(MarketBid{self_id, 1, 700, PlanetTarget{1, 1}});
  const auto lot_self_bid = GB::presentation::project_market_lot_view(
      ctx.em, viewer1, *commod_handle);
  test::expect_eq(lot_self_bid.bidder, self_id);
  test::expect_eq(lot_self_bid.bid, 700);
  test::expect_eq(test::require_value(lot_self_bid.dest_star), 1);
  test::expect_eq(test::require_value(lot_self_bid.dest_planet), 1);

  // E. project_deleted_market_lot_view
  const auto deleted_lot =
      GB::presentation::project_deleted_market_lot_view(commod_handle->id());
  test::expect_eq(deleted_lot.id, commod_handle->id());
  test::expect_false(deleted_lot.active);
  test::expect_false(deleted_lot.deliver);

  // 6. JSON rendering with raw string literals R"(...)"
  const std::string race_json =
      GB::presentation::render_json_race_view(race1_view);
  test::expect_contains(race_json, R"("type":"race")");
  test::expect_contains(race_json, R"("name":"Nomads")");
  test::expect_contains(race_json, R"("stats":)");
  test::expect_contains(race_json, R"("standings":)");
  test::expect_contains(race_json, R"("self":)");

  const std::string block_json =
      GB::presentation::render_json_block_view(block1_view);
  test::expect_contains(block_json, R"("type":"block")");
  test::expect_contains(block_json, R"("name":"FederationBloc")");
  test::expect_contains(block_json, R"("members":[3])");

  const std::string market_json =
      GB::presentation::render_json_market_lot_view(lot_self_bid);
  test::expect_contains(market_json, R"("type":"market_lot")");
  test::expect_contains(market_json, R"("active":true)");
  test::expect_contains(market_json, R"("bid":700)");

  const std::string combat_json = GB::presentation::render_json_combat_event(
      "bombard", "B9 Nemesis bombarded /Sol/Earth\n",
      BombardResult{
          .ship_display = "B9 Nemesis",
          .location_display = "/Sol/Earth",
          .previous_sector_owner = 2,
          .sectors_destroyed = 3,
      });
  test::expect_contains(combat_json, R"("type":"combat_event")");
  test::expect_contains(combat_json, R"("kind":"bombard")");
  test::expect_contains(combat_json,
                        R"("summary":"B9 Nemesis bombarded /Sol/Earth\n")");
  test::expect_contains(combat_json, R"("ship_display":"B9 Nemesis")");
  test::expect_contains(combat_json, R"("sectors_destroyed":3)");

  // 6. WhoisViewModel and NewsBundleResult branches
  const GB::presentation::WhoisViewModel whois_with_errors{
      .entries = {GB::presentation::WhoisEntry{.player = 1,
                                               .race_name = "Humans"}},
      .races = {GB::presentation::RaceView{.player = 1, .name = "Humans"}},
      .errors = {GB::presentation::ErrorView{.code = "not_found",
                                             .message = "Unknown race"}},
  };
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, whois_with_errors),
      R"("type":"race")");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::JSON, whois_with_errors),
      R"("type":"error")");
  test::expect_contains(
      GB::presentation::render_for_mode(UiMode::ASCII, whois_with_errors),
      "Humans");

  const GB::presentation::NewsBundleResult news_bundle_full{
      .combat = {GB::presentation::TimestampedMessage{
          .id = 1, .timestamp = 100, .message = "Combat news"}},
      .business = {GB::presentation::TimestampedMessage{
          .id = 2, .timestamp = 101, .message = "Business news"}},
      .bulletins = {GB::presentation::TimestampedMessage{
          .id = 3, .timestamp = 102, .message = "Bulletin news"}},
  };
  const auto news_full_json =
      GB::presentation::render_for_mode(UiMode::JSON, news_bundle_full);
  test::expect_contains(news_full_json, "Combat news");
  test::expect_contains(news_full_json, "Business news");
  test::expect_contains(news_full_json, "Bulletin news");

  const GB::presentation::NewsBundleResult news_bundle_empty{};
  const auto news_empty_json =
      GB::presentation::render_for_mode(UiMode::JSON, news_bundle_empty);
  test::expect_contains(news_empty_json, R"("type":"message")");
}

void test_project_block_view_sparse_player_ids() {
  TestContext ctx;
  TestWorldBuilder(ctx)
      .add_race("Terrans", 100.0, false, 1)
      .add_race("Vulcans", 120.0, false, 4);

  ctx.em.mutate_block(1, [](Block& b) {
    b.invite(1);
    b.pledge(1);
    b.invite(4);
    b.pledge(4);
  });

  const ScopeContext viewer1{
      .player = 1,
      .governor = 0,
      .god = false,
  };

  const auto block1_view =
      GB::presentation::project_block_view(ctx.em, viewer1, 1);
  test::expect_eq(block1_view.block_id, 1);
  test::expect_eq(block1_view.members, (std::vector<player_t>{1, 4}));
  test::expect_eq(block1_view.invited, (std::vector<player_t>{1, 4}));
  test::expect_eq(block1_view.pledged, (std::vector<player_t>{1, 4}));
}

void test_project_race_view_governor_privacy() {
  TestContext ctx;
  const auto races = ctx.with_races();
  const player_t target = races.empire;

  ctx.em.mutate_race(target, [](Race& r) {
    r.leader().name = "Prime";
    r.leader().login = 1001;
    r.leader().set_money(1100);
    r.leader().record_tax_income(111);
    r.leader().record_maintenance(112);
    r.leader().record_tech_cost(113);
    r.leader().record_market_cost(114);
    r.leader().record_market_profit(115);
    r.leader().set_default_scope_planet(PlanetId{1, 1});

    r.appoint_governor(2, {.name = "SubTwo", .password = "pw2"});
    auto& g2 = r.governor(2);
    g2.login = 2002;
    g2.set_money(2200);
    g2.record_tax_income(221);
    g2.record_maintenance(222);
    g2.record_tech_cost(223);
    g2.record_market_cost(224);
    g2.record_market_profit(225);
    g2.set_default_scope_star(2);

    r.appoint_governor(3, {.name = "SubThree", .password = "pw3"});
    auto& g3 = r.governor(3);
    g3.login = 3003;
    g3.set_money(3300);
    g3.record_tax_income(331);
    g3.record_maintenance(332);
    g3.record_tech_cost(333);
    g3.record_market_cost(334);
    g3.record_market_profit(335);
    g3.set_default_scope_univ();
  });

  const auto expect_private_present =
      [](const GB::presentation::GovernorSummaryView& gv, bool present) {
        test::expect_eq(gv.money.has_value(), present);
        test::expect_eq(gv.income.has_value(), present);
        test::expect_eq(gv.maintain.has_value(), present);
        test::expect_eq(gv.cost_tech.has_value(), present);
        test::expect_eq(gv.cost_market.has_value(), present);
        test::expect_eq(gv.profit_market.has_value(), present);
        test::expect_eq(gv.last_login.has_value(), present);
        test::expect_eq(gv.default_level.has_value(), present);
        test::expect_eq(gv.default_star.has_value(), present);
        test::expect_eq(gv.default_planet.has_value(), present);
      };

  // Leader sees all 3 governors' private fields
  const ScopeContext leader{.player = target, .governor = 1, .god = false};
  const auto leader_view =
      GB::presentation::project_race_view(ctx.em, leader, target);
  const auto& leader_govs = test::require_value(leader_view.self).governors;
  test::expect_eq(leader_govs.size(), 3U);
  for (const auto& gv : leader_govs) {
    expect_private_present(gv, true);
  }

  // Subordinate governor 2 sees only its own private fields; id/name/home stay
  const ScopeContext sub2{.player = target, .governor = 2, .god = false};
  const auto sub2_view =
      GB::presentation::project_race_view(ctx.em, sub2, target);
  const auto& sub2_govs = test::require_value(sub2_view.self).governors;
  test::expect_eq(sub2_govs.size(), 3U);
  for (const auto& gv : sub2_govs) {
    test::expect_false(gv.name.empty());
    test::expect_gt(gv.home_star, 0);
    test::expect_gt(gv.home_planet, 0);
    expect_private_present(gv, gv.id == governor_t{2});
  }
  const std::string sub2_json =
      GB::presentation::render_json_race_view(sub2_view);
  test::expect_contains(sub2_json, R"("cost_tech":223)");
  test::expect_contains(sub2_json, R"("profit_market":225)");
  for (const std::string_view hidden :
       {R"("maintain":112)", R"("cost_market":114)", R"("maintain":332)",
        R"("cost_tech":333)", R"("last_login":1001)", R"("last_login":3003)"}) {
    test::expect_not_contains(sub2_json, hidden);
  }

  // Foreign mortal sees no self section at all
  const ScopeContext foreign{
      .player = races.nomad, .governor = 1, .god = false};
  test::expect_false(
      GB::presentation::project_race_view(ctx.em, foreign, target)
          .self.has_value());

  // Deity (even with governor != 1) sees all governors of the foreign race
  const ScopeContext deity{.player = races.deity, .governor = 2, .god = true};
  const auto deity_view =
      GB::presentation::project_race_view(ctx.em, deity, target);
  const auto& deity_govs = test::require_value(deity_view.self).governors;
  test::expect_eq(deity_govs.size(), 3U);
  for (const auto& gv : deity_govs) {
    expect_private_present(gv, true);
  }
}

void test_render_ascii_orbit_map_coordinate_bounds() {
  const GB::presentation::OrbitViewModel bounds_vm{
      .stars =
          {
              {.coords = {std::numeric_limits<double>::quiet_NaN(), 100.0},
               .label = "NanX"},
              {.coords = {100.0, std::numeric_limits<double>::infinity()},
               .label = "InfY"},
              {.coords = {-1e30, 1e30}, .label = "ExtremeFinite"},
          },
  };
  const std::string bounds_map =
      GB::presentation::render_ascii_orbit_map(bounds_vm);
  test::expect_contains(bounds_map, "ExtremeFinite");
  test::expect_eq(std::ranges::count(bounds_map, '*'), 4);
}

void test_render_json_envelope_escapes_control_chars() {
  std::string all_controls;
  all_controls.reserve(32);
  for (unsigned char ch = 0; ch < 0x20U; ++ch) {
    all_controls.push_back(static_cast<char>(ch));
  }
  const std::string long_payload = "prefix:" + all_controls + ":suffix";
  const std::array<std::string_view, 3> cases = {
      std::string_view{"\x1b", 1},
      all_controls,
      long_payload,
  };

  for (const std::string_view payload : cases) {
    const std::string wire = GB::presentation::render_json_message(
        GB::presentation::make_output_message(std::string(payload)));
    test::expect_false(wire.empty());
    test::expect_eq(wire.back(), '\n');
    const std::string json_body = wire.substr(0, wire.size() - 1U);
    const bool has_raw_control = std::ranges::any_of(json_body, [](char ch) {
      return static_cast<unsigned char>(ch) < 0x20U;
    });
    test::expect_false(has_raw_control);

    DecodedMessageEnvelope decoded{};
    const auto ec = glz::read_json(decoded, json_body);
    test::expect_false(static_cast<bool>(ec));
    test::expect_eq(decoded.type, "message");
    test::expect_eq(decoded.data.message, payload);
  }
}

}  // namespace

int main() {
  test_render_json_envelope_and_polymorphic_presenter();
  test_gameobj_ui_mode_and_present();
  test_bless_presentation();
  test_planet_turn_bulletins();
  test_ship_combat_turn_bulletins();
  test_empire_turn_bulletins();
  test_detect_terminal_capabilities();
  test_canonical_session_message_error_views();
  test_canonical_star_planet_sector_projectors();
  test_sector_grid_landed_ship_visibility();
  test_canonical_ship_view_projectors();
  test_deleted_ship_delta_and_governor_visibility();
  test_canonical_race_block_market_combat_views();
  test_project_race_view_governor_privacy();
  test_project_block_view_sparse_player_ids();
  test_render_ascii_orbit_map_coordinate_bounds();
  test_render_json_envelope_escapes_control_chars();
  return 0;
}
