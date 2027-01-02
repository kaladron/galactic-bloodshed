// SPDX-License-Identifier: Apache-2.0

/// \file misc_repositories_test.cc
/// \brief Unit tests for miscellaneous repositories (Commod, Block, Power,
/// Universe, ServerState, ShipExam).

import dallib;
import gb.entities;
import gb.repositories;
import test;
import std;

// Test file for miscellaneous repositories:
// CommodRepository, BlockRepository, PowerRepository, UniverseRepository,
// and ServerStateRepository

void test_commod_repository() {
  // Setup
  TestContext ctx;
  ctx.with_races();
  CommodRepository repo(ctx.db);

  // Test data
  Commod c1{1, 1, 2, CommodType::FUEL, 100, PlanetTarget{1, 1}};
  c1.mark_ready_for_delivery();
  c1.place_bid(MarketBid{4, 5, 75, PlanetTarget{2, 1}});

  // Save and retrieve
  test::expect_true(repo.save(c1));
  auto retrieved = repo.find_by_id(1);
  test::expect_true(retrieved.has_value());
  if (retrieved) {
    test::expect_eq(retrieved->owner(), 1);
    test::expect_eq(retrieved->governor(), 2);
    test::expect_eq(retrieved->amount(), 100);
    test::expect_eq(retrieved->bid(), 75);
    test::expect_eq(retrieved->active_bid(), c1.active_bid());
  }

  // Update via domain bid raise
  c1.place_bid(MarketBid{4, 5, 200, PlanetTarget{2, 1}});
  test::expect_true(repo.save(c1));
  retrieved = repo.find_by_id(1);
  test::expect_true(retrieved.has_value());
  if (retrieved) {
    test::expect_eq(retrieved->bid(), 200);
    test::expect_eq(retrieved->active_bid(), c1.active_bid());
  }

  // Multiple commods
  Commod c2{5, 2, 1, CommodType::RESOURCE, 500, PlanetTarget{3, 1}};
  test::expect_true(repo.save(c2));
  test::expect_true(repo.find_by_id(1).has_value());
  test::expect_true(repo.find_by_id(5).has_value());

  // Non-existent commod
  auto none = repo.find_by_id(999);
  test::expect_false(none.has_value());

  // Remove
  repo.delete_commod(1);
  test::expect_false(repo.find_by_id(1).has_value());
  const auto unbid = test::require_value(repo.find_by_id(5));
  test::expect_false(unbid.deliver());
  test::expect_false(unbid.active_bid().has_value());
  {
    auto bid_stmt = ctx.db.prepare(
        "SELECT bidder, bid_governor, bid_amount, star_to, planet_to "
        "FROM tbl_commod WHERE id = 5");
    test::expect_true(bid_stmt.step());
    for (int col = 0; col < 5; ++col) {
      test::expect_true(bid_stmt.is_null(col));
    }
  }

  // Relational CHECK, STRICT, and ReadOnlyScope enforcement on tbl_commod
  test::expect_throws<SqliteError>(
      [&] { (void)ctx.db.prepare("SELECT data FROM tbl_commod"); });
  for (const std::string_view bad_sql : {
           "INSERT INTO tbl_commod(id, owner, governor, type, amount, deliver, "
           "star_from, planet_from) VALUES(0, 1, 1, 0, 10, 0, 1, 1)",
           "INSERT INTO tbl_commod(id, owner, governor, type, amount, deliver, "
           "star_from, planet_from) VALUES(20, 1, 0, 0, 10, 0, 1, 1)",
           "INSERT INTO tbl_commod(id, owner, governor, type, amount, deliver, "
           "star_from, planet_from) VALUES(21, 1, 1, 99, 10, 0, 1, 1)",
           "INSERT INTO tbl_commod(id, owner, governor, type, amount, deliver, "
           "star_from, planet_from) VALUES(22, 1, 1, 0, 0, 0, 1, 1)",
           "INSERT INTO tbl_commod(id, owner, governor, type, amount, deliver, "
           "star_from, planet_from) VALUES(23, 1, 1, 0, 10, 2, 1, 1)",
           "INSERT INTO tbl_commod(id, owner, governor, type, amount, deliver, "
           "star_from, planet_from, bidder, bid_governor, bid_amount, star_to, "
           "planet_to) VALUES(24, 1, 1, 0, 10, 0, 1, 1, 2, 1, 0, 1, 1)",
           "INSERT INTO tbl_commod(id, owner, governor, type, amount, deliver, "
           "star_from, planet_from, bidder, bid_governor, bid_amount, star_to, "
           "planet_to) VALUES(25, 1, 1, 0, 10, 0, 1, 1, 2, 0, 5, 1, 1)",
           "INSERT INTO tbl_commod(id, owner, governor, type, amount, deliver, "
           "star_from, planet_from) VALUES(26, 1, 1, 0, 'bad', 0, 1, 1)",
       }) {
    test::expect_throws<SqliteError>(
        [&] { ctx.db.prepare(bad_sql).execute(); });
  }
  {
    auto ro = ctx.db.create_read_only_scope();
    test::expect_throws<ReadOnlyError>([&] { (void)repo.save(c2); });
    test::expect_throws<ReadOnlyError>([&] { repo.delete_commod(5); });
  }

  // CommodPersistence::from_struct rejects invalid storage records directly
  test::expect_throws<std::invalid_argument>([&] {
    (void)CommodPersistence::from_struct(commod_struct{
        .id = 0, .owner = 1, .governor = 1, .amount = 10, .origin = {1, 1}});
  });
  test::expect_throws<std::invalid_argument>([&] {
    (void)CommodPersistence::from_struct(commod_struct{
        .id = 20, .owner = 1, .governor = 0, .amount = 10, .origin = {1, 1}});
  });
  test::expect_throws<std::invalid_argument>([&] {
    (void)CommodPersistence::from_struct(
        commod_struct{.id = 21,
                      .owner = 1,
                      .governor = 1,
                      .type = static_cast<CommodType>(99),
                      .amount = 10,
                      .origin = {1, 1}});
  });
  test::expect_throws<std::invalid_argument>([&] {
    (void)CommodPersistence::from_struct(commod_struct{
        .id = 22, .owner = 1, .governor = 1, .amount = 0, .origin = {1, 1}});
  });
  test::expect_throws<std::invalid_argument>([&] {
    (void)CommodPersistence::from_struct(commod_struct{
        .id = 23,
        .owner = 1,
        .governor = 1,
        .amount = 10,
        .origin = {1, 1},
        .active_bid = market_bid_struct{
            .bidder = 2, .governor = 1, .amount = 0, .destination = {1, 1}}});
  });

  std::println(std::cout, "✓ All CommodRepository tests passed");
}

void test_block_repository() {
  // Setup
  Database db(":memory:");
  initialize_schema(db);
  JsonStore store(db);
  RaceRepository races(store);
  for (player_t p : {player_t{1}, player_t{3}}) {
    races.save(make_test_race({.player = p}));
  }
  BlockRepository repo(store);

  // Test data
  Block b1{player_t{1}, "Alliance Alpha"};
  b1.set_motto("United we stand");
  b1.add_member(player_t{1});
  b1.set_systems_owned(10);
  b1.accumulate_member_power(make_test_power(player_t{1}, {.money = 5000}));

  // Save and retrieve
  test::expect_true(repo.save(b1));
  auto retrieved = test::require_value(repo.find_by_id(1));
  test::expect_eq(retrieved.Playernum(), 1);
  test::expect_eq(retrieved.name(), "Alliance Alpha");
  test::expect_eq(retrieved.systems_owned(), 10);
  test::expect_eq(retrieved.VPs(), 100);

  // Update
  b1.set_systems_owned(200);
  b1.set_motto("Updated motto");
  test::expect_true(repo.save(b1));
  retrieved = test::require_value(repo.find_by_id(1));
  test::expect_eq(retrieved.systems_owned(), 200);
  test::expect_eq(retrieved.VPs(), 2000);
  test::expect_eq(retrieved.motto(), "Updated motto");

  // Multiple blocks
  Block b2{player_t{3}, "Beta Coalition"};
  b2.set_systems_owned(50);
  test::expect_true(repo.save(b2));
  test::expect_true(repo.find_by_id(1).has_value());
  test::expect_true(repo.find_by_id(3).has_value());

  // Remove
  test::expect_true(repo.remove(3));
  test::expect_false(repo.find_by_id(3).has_value());

  // Corrupt JSON hydration checks
  if (const auto valid_json = store.retrieve("tbl_block", 1)) {
    auto corrupt_field = [&](std::string_view from, std::string_view to) {
      std::string bad_json = *valid_json;
      const auto pos = bad_json.find(from);
      test::expect_ne(pos, std::string::npos);
      bad_json.replace(pos, from.size(), to);
      test::expect_true(store.store("tbl_block", 1, bad_json));
      test::expect_throws<std::invalid_argument>(
          [&]() { (void)repo.find_by_id(1); });
    };
    corrupt_field(R"("VPs":2000)", R"("VPs":999)");
    corrupt_field(R"("members":1)", R"("members":5)");
    corrupt_field(R"("invited":[1])", R"("invited":[0])");
    test::expect_true(store.store("tbl_block", 1, R"({"VPs":"bad"})"));
    test::expect_throws<std::runtime_error>(
        [&]() { (void)repo.find_by_id(1); });
    test::expect_true(store.store("tbl_block", 1, *valid_json));
  }

  std::println(std::cout, "✓ All BlockRepository tests passed");
}

void test_power_repository() {
  // Setup
  Database db(":memory:");
  initialize_schema(db);
  JsonStore store(db);
  RaceRepository races(store);
  for (player_t p : {player_t{1}, player_t{2}, player_t{5}}) {
    races.save(make_test_race({.player = p}));
  }
  PowerRepository repo(store);

  // Test data
  Power p1 = make_test_power(player_t{1}, {.troops = 1000,
                                           .popn = 5000,
                                           .resource = 2000,
                                           .fuel = 500,
                                           .destruct = 100,
                                           .ships_owned = 25,
                                           .planets_owned = 5,
                                           .money = 10000});

  // Save and retrieve
  test::expect_true(repo.save(p1));
  auto retrieved = test::require_value(repo.find_by_id(1));
  test::expect_eq(retrieved.troops(), 1000);
  test::expect_eq(retrieved.popn(), 5000);
  test::expect_eq(retrieved.ships_owned(), 25);
  test::expect_eq(retrieved.money(), 10000);

  // Update
  p1.set_troops(2000);
  p1.set_ships_owned(30);
  test::expect_true(repo.save(p1));
  retrieved = test::require_value(repo.find_by_id(1));
  test::expect_eq(retrieved.troops(), 2000);
  test::expect_eq(retrieved.ships_owned(), 30);

  // Multiple power entries (one per player)
  test::expect_true(repo.save(make_test_power(
      player_t{2}, {.troops = 500, .popn = 2000, .ships_owned = 10})));
  test::expect_true(repo.find_by_id(1).has_value());
  test::expect_true(repo.find_by_id(2).has_value());

  // Monotonic next available ID
  p1.set_id(5);
  test::expect_true(repo.save(p1));
  const auto next_id = repo.next_available_id();
  test::expect_eq(next_id, 6);  // Should return max + 1 (6)

  // Corrupt JSON hydration checks
  if (const auto valid_json = store.retrieve("tbl_power", 2)) {
    std::string bad_json = *valid_json;
    const auto pos = bad_json.find(R"("troops":500)");
    test::expect_ne(pos, std::string::npos);
    bad_json.replace(pos, 12, R"("troops":-5)");
    test::expect_true(store.store("tbl_power", 2, bad_json));
    test::expect_throws<std::invalid_argument>(
        [&]() { (void)repo.find_by_id(2); });
    test::expect_true(store.store("tbl_power", 2, R"({"troops":"bad"})"));
    test::expect_throws<std::runtime_error>(
        [&]() { (void)repo.find_by_id(2); });
    test::expect_true(store.store("tbl_power", 2, *valid_json));
  }

  std::println(std::cout, "✓ All PowerRepository tests passed");
}

void test_universe_repository() {
  // Setup
  Database db(":memory:");
  initialize_schema(db);
  JsonStore store(db);
  UniverseRepository repo(store);

  // Test data - Universe is typically a singleton
  Universe sd{};
  for (player_t p : all_players()) {
    sd.set_AP(p, (p.value - 1) * 2);
  }
  sd.set_vn_target(1, VnTargetRecord(1, starnum_t{5}, starnum_t{10}));
  sd.set_vn_target(2, VnTargetRecord(2, std::nullopt, starnum_t{15}));

  // Save and retrieve global data
  test::expect_true(repo.save(sd));
  auto retrieved = test::require_value(repo.get_global_data());
  test::expect_eq(retrieved.get_AP(1), 0);
  test::expect_eq(retrieved.get_AP(6), 10);
  test::expect_eq(retrieved.vn_primary_star(1), starnum_t{5});

  // Update global data
  sd.set_vn_hits(1, 9);
  test::expect_true(repo.save(sd));
  retrieved = test::require_value(repo.get_global_data());
  test::expect_eq(retrieved.vn_hits(1), 9U);

  // Map preservation
  for (player_t p : all_players()) {
    test::expect_eq(retrieved.get_AP(p), (p.value - 1) * 2);
  }

  // VN target records preserved
  test::expect_eq(retrieved.vn_hits(2), 2U);
  test::expect_eq(retrieved.vn_primary_star(1), starnum_t{5});
  test::expect_eq(retrieved.vn_primary_star(2), std::nullopt);
  test::expect_eq(retrieved.vn_secondary_star(1), starnum_t{10});
  test::expect_eq(retrieved.vn_secondary_star(2), starnum_t{15});

  Universe max_ap{};
  max_ap.set_AP(1, LIMIT_APs);
  test::expect_true(repo.save(max_ap));
  test::expect_eq(test::require_value(repo.get_global_data()).get_AP(1),
                  LIMIT_APs);
  for (const std::string_view bad_ap :
       {R"({"AP":{"1":-5}})", R"({"AP":{"1":256}})"}) {
    test::expect_true(store.store("tbl_universe", 1, bad_ap));
    test::expect_throws<std::runtime_error>(
        [&]() { (void)repo.get_global_data(); });
  }
  test::expect_true(store.store("tbl_universe", 1, R"({"AP":"bad"})"));
  test::expect_throws<std::runtime_error>(
      [&]() { (void)repo.get_global_data(); });

  std::println(std::cout, "✓ All UniverseRepository tests passed");
}

void test_server_state_repository() {
  // Setup
  Database db(":memory:");
  initialize_schema(db);
  JsonStore store(db);
  ServerStateRepository repo(store);

  // Absent row returns nullopt
  test::expect_false(repo.get_state().has_value());

  // Test data - ServerState is a singleton with id=1
  ServerState state{};
  state.segments = 10;
  state.next_update_time = 1735000000;   // Some future timestamp
  state.next_segment_time = 1734900000;  // Earlier timestamp
  state.update_time_minutes = 60;
  state.nsegments_done = 3;
  state.welcome_message = "Welcome to Galactic Bloodshed!";

  // Save and retrieve server state
  test::expect_true(repo.save(state));
  auto retrieved = test::require_value(repo.get_state());
  test::expect_eq(retrieved.segments, 10);
  test::expect_eq(retrieved.next_update_time, 1735000000);
  test::expect_eq(retrieved.next_segment_time, 1734900000);
  test::expect_eq(retrieved.update_time_minutes, 60);
  test::expect_eq(retrieved.nsegments_done, 3);
  test::expect_eq(retrieved.welcome_message, "Welcome to Galactic Bloodshed!");

  // Update server state
  state.segments = 15;
  state.nsegments_done = 7;
  state.update_time_minutes = 120;
  state.welcome_message = "Updated welcome message!";
  test::expect_true(repo.save(state));
  retrieved = test::require_value(repo.get_state());
  test::expect_eq(retrieved.segments, 15);
  test::expect_eq(retrieved.nsegments_done, 7);
  test::expect_eq(retrieved.update_time_minutes, 120);
  test::expect_eq(retrieved.welcome_message, "Updated welcome message!");

  // Timestamps are preserved
  test::expect_eq(retrieved.next_update_time, 1735000000);
  test::expect_eq(retrieved.next_segment_time, 1734900000);

  // Unparseable JSON throws std::runtime_error naming the table
  test::expect_true(
      store.store("tbl_server_state", 1, R"({"segments":"bad"})"));
  bool threw = false;
  try {
    (void)repo.get_state();
  } catch (const std::runtime_error& ex) {
    threw = true;
    test::expect_contains(std::string_view(ex.what()), "tbl_server_state");
  }
  test::expect_true(threw);

  std::println(std::cout, "✓ All ServerStateRepository tests passed");
}

void test_ship_exam_repository() {
  // Setup
  Database db(":memory:");
  initialize_schema(db);
  JsonStore store(db);
  ShipExamRepository repo(store);

  // Test data
  ShipExam exam1{.ship_type = ShipType::STYPE_POD,
                 .name = "Spore pod",
                 .description =
                     "A small seed pod grown to colonize other planets."};

  // Save and retrieve
  test::expect_true(repo.save(exam1));
  auto retrieved = test::require_value(repo.find_by_type(ShipType::STYPE_POD));
  test::expect_eq(retrieved.ship_type, ShipType::STYPE_POD);
  test::expect_eq(retrieved.name, "Spore pod");
  test::expect_eq(retrieved.description,
                  "A small seed pod grown to colonize other planets.");

  // Update
  exam1.description = "Updated spore pod description.";
  test::expect_true(repo.save(exam1));
  retrieved = test::require_value(repo.find_by_type(ShipType::STYPE_POD));
  test::expect_eq(retrieved.description, "Updated spore pod description.");

  // Multiple ship exams
  ShipExam exam2{.ship_type = ShipType::STYPE_SHUTTLE,
                 .name = "Shuttle",
                 .description = "Short range transport craft."};
  test::expect_true(repo.save(exam2));
  test::expect_true(repo.find_by_type(ShipType::STYPE_POD).has_value());
  test::expect_true(repo.find_by_type(ShipType::STYPE_SHUTTLE).has_value());

  // Non-existent ship exam
  auto none = repo.find_by_type(static_cast<ShipType>(999));
  test::expect_false(none.has_value());

  // Unparseable ship exam throws instead of returning nullopt
  test::expect_true(store.store("tbl_ship_exam",
                                std::to_underlying(ShipType::STYPE_CARRIER),
                                R"({"ship_type":"bad"})"));
  test::expect_throws<std::runtime_error>(
      [&]() { (void)repo.find_by_type(ShipType::STYPE_CARRIER); });

  // Remove
  test::expect_true(repo.remove(std::to_underlying(ShipType::STYPE_POD)));
  test::expect_false(repo.find_by_type(ShipType::STYPE_POD).has_value());
  test::expect_true(repo.find_by_type(ShipType::STYPE_SHUTTLE).has_value());

  // Test seed_from_file using pkg_data_path("exam.dat"): verify all 46
  // canonical ShipType headings, build-damage parity with ship_templates, and
  // absence of non-canonical mod drift.
  {
    static constexpr std::array<std::string_view, NUMSTYPES> expected_headings =
        {
            "Spore Pod",
            "Shuttle",
            "Carrier",
            "Dreadnaught",
            "Battleship",
            "Interceptor",
            "Cruiser",
            "Destroyer",
            "Fighter Group",
            "Explorer",
            "Space Habitat",
            "Space Station",
            "Orbital Assault Platform",
            "Cargo Ship",
            "Tanker",
            "Space Mine",
            "Space Mirror",
            "Space Telescope",
            "Ground Telescope",
            "Tractor-Repulsor Beam",
            "Atmosphere Processor",
            "Dust Canister",
            "Greenhouse Gases",
            "Von Neumann Machine",
            "Berserker",
            "Governmental Center",
            "Mind Control Laser",
            "Toxic Waste Container",
            "Space Probe",
            "Gamma Ray Laser",
            "Factory",
            "Terraforming Device",
            "Berserker Control Center",
            "Berserker Autofac",
            "Audio-Vibratory-Physio-Molecular Transport Device",
            "Missile",
            "Planetary Defense Network",
            "Quarry",
            "Space Plow",
            "Dome",
            "Weapons Plant",
            "Space Port",
            "Anti-Ballistic Missile Battery",
            "AFV",
            "Bunker",
            "Lander",
        };

    Database seed_db(":memory:");
    initialize_schema(seed_db);
    JsonStore seed_store(seed_db);
    ShipExamRepository seed_repo(seed_store);
    test::expect_true(
        seed_repo.seed_from_file(pkg_data_path("exam.dat").string()));
    for (int i = 0; i < NUMSTYPES; ++i) {
      const auto stype = static_cast<ShipType>(i);
      auto exam = test::require_value(seed_repo.find_by_type(stype));
      test::expect_false(exam.description.contains('\r'));

      const auto newline_pos = exam.description.find('\n');
      const std::string_view first_line =
          (newline_pos == std::string::npos)
              ? std::string_view(exam.description)
              : std::string_view(exam.description).substr(0, newline_pos);
      test::expect_eq(first_line,
                      expected_headings[static_cast<std::size_t>(i)]);
      test::expect_ne(newline_pos, std::string::npos);

      const auto& tmpl = ship_template(stype);
      if (tmpl.base_damage > 0) {
        test::expect_contains(exam.description,
                              std::format("{}% damage", tmpl.base_damage));
      } else {
        test::expect_false(exam.description.contains("% damage"));
      }
      for (std::string_view bogus :
           {"Mine Sweeper", "Colonizer", "Light Carrier", "Dhuttle",
            "Super Pod", "Traktori-vetosade", "48% damage", "72% damage",
            "autoscrap", "limit command", "order i aim"}) {
        test::expect_false(exam.description.contains(bogus));
      }
    }
  }

  // Test seed_from_file validation: missing file, wrong section counts, and
  // CRLF normalization
  {
    Database val_db(":memory:");
    initialize_schema(val_db);
    JsonStore val_store(val_db);
    ShipExamRepository val_repo(val_store);

    test::expect_false(
        val_repo.seed_from_file("/nonexistent/path/to/exam.dat"));

    const auto tmp_exam =
        std::filesystem::temp_directory_path() / "test_ship_exam_seed.dat";
    auto write_sections = [&](int count) {
      std::ofstream out(tmp_exam, std::ios::binary);
      for (int i = 0; i < count; ++i) {
        out << "~\r\nHeading " << i << "\r\nBody line " << i << "\r\n";
      }
    };

    write_sections(NUMSTYPES - 1);
    test::expect_false(val_repo.seed_from_file(tmp_exam.string()));
    test::expect_false(val_repo.find_by_type(ShipType::STYPE_POD).has_value());

    write_sections(NUMSTYPES + 1);
    test::expect_false(val_repo.seed_from_file(tmp_exam.string()));
    test::expect_false(val_repo.find_by_type(ShipType::STYPE_POD).has_value());

    write_sections(NUMSTYPES);
    test::expect_true(val_repo.seed_from_file(tmp_exam.string()));
    auto crlf_exam =
        test::require_value(val_repo.find_by_type(ShipType::STYPE_POD));
    test::expect_eq(crlf_exam.description, "Heading 0\nBody line 0");

    std::filesystem::remove(tmp_exam);
  }

  std::println(std::cout, "✓ All ShipExamRepository tests passed");
}

void test_news_and_telegram_relational_constraints() {
  Database db(":memory:");
  initialize_schema(db);
  JsonStore store(db);
  RaceRepository races(store);
  test::expect_true(races.save(make_test_race({.player = player_t{1}})));

  NewsRepository news(db);
  test::expect_true(news.get_since(NewsType::ANNOUNCE).empty());
  test::expect_throws<SqliteError>(
      [&] { (void)db.prepare("SELECT data FROM tbl_news"); });
  test::expect_throws<SqliteError>([&] {
    db.prepare("INSERT INTO tbl_news(id, type, message, timestamp) "
               "VALUES('bad', 0, 'x', 1)")
        .execute();
  });
  test::expect_throws<SqliteError>(
      [&] { (void)news.add(static_cast<NewsType>(99), "bad"); });
  const auto empty_news_id = news.add(NewsType::ANNOUNCE, "");
  const auto news_rows = news.get_since(NewsType::ANNOUNCE);
  test::expect_eq(news_rows.size(), 1u);
  test::expect_eq(news_rows[0].id, empty_news_id);
  test::expect_eq(news_rows[0].message, "");

  TelegramRepository telegrams(db);
  test::expect_true(telegrams.get(player_t{1}, governor_t{1}).empty());
  test::expect_throws<SqliteError>(
      [&] { (void)db.prepare("SELECT data FROM tbl_telegram"); });
  test::expect_throws<SqliteError>([&] {
    db.prepare("INSERT INTO tbl_telegram(id, recipient_player, "
               "recipient_governor, message, timestamp) "
               "VALUES('bad', 1, 1, 'x', 1)")
        .execute();
  });
  const auto empty_tg_id = telegrams.add(player_t{1}, governor_t{1}, "");
  const auto tg_rows = telegrams.get(player_t{1}, governor_t{1});
  test::expect_eq(tg_rows.size(), 1u);
  test::expect_eq(tg_rows[0].id, empty_tg_id);
  test::expect_eq(tg_rows[0].message, "");

  {
    auto ro = db.create_read_only_scope();
    test::expect_eq(news.get_since(NewsType::ANNOUNCE).size(), 1u);
    test::expect_eq(telegrams.count(player_t{1}, governor_t{1}), 1);
    test::expect_eq(telegrams.get(player_t{1}, governor_t{1}).size(), 1u);
    test::expect_throws<ReadOnlyError>(
        [&] { (void)news.add(NewsType::ANNOUNCE, "blocked"); });
    test::expect_throws<ReadOnlyError>(
        [&] { (void)news.purge_type(NewsType::ANNOUNCE); });
    test::expect_throws<ReadOnlyError>([&] { (void)news.purge_all(); });
    test::expect_throws<ReadOnlyError>(
        [&] { (void)telegrams.add(player_t{1}, governor_t{1}, "blocked"); });
    test::expect_throws<ReadOnlyError>(
        [&] { telegrams.delete_for_governor(player_t{1}, governor_t{1}); });
    test::expect_throws<ReadOnlyError>([&] { (void)telegrams.purge_all(); });
  }

  static_assert(!std::is_copy_constructible_v<CommodRepository>);
  static_assert(!std::is_copy_assignable_v<CommodRepository>);
  static_assert(std::is_move_constructible_v<CommodRepository>);
  static_assert(!std::is_move_assignable_v<CommodRepository>);
  static_assert(!std::is_copy_constructible_v<NewsRepository>);
  static_assert(!std::is_copy_assignable_v<NewsRepository>);
  static_assert(std::is_move_constructible_v<NewsRepository>);
  static_assert(!std::is_move_assignable_v<NewsRepository>);
  static_assert(!std::is_copy_constructible_v<TelegramRepository>);
  static_assert(!std::is_copy_assignable_v<TelegramRepository>);
  static_assert(std::is_move_constructible_v<TelegramRepository>);
  static_assert(!std::is_move_assignable_v<TelegramRepository>);

  std::println(std::cout,
               "✓ News and Telegram relational constraint tests passed");
}

int main() {
  std::println(std::cout, "Running miscellaneous repository tests...\n");

  test_commod_repository();
  test_block_repository();
  test_power_repository();
  test_universe_repository();
  test_server_state_repository();
  test_ship_exam_repository();
  test_news_and_telegram_relational_constraints();

  std::println(std::cout, "\n✅ All miscellaneous repository tests passed!");
  return 0;
}
