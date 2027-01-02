// SPDX-License-Identifier: Apache-2.0

/// \file misc_repositories.cc
/// \brief Implementation of CommodRepository, BlockRepository, PowerRepository,
/// UniverseRepository, ServerStateRepository, ShipExamRepository,
/// NewsRepository, and TelegramRepository.

module;

import strong_id;
import glaze.json;

module gb.repositories;

import gb.repositories.glaze;
import dallib;
import gb.entities;
import std;

namespace glz {

template <>
struct meta<vn_target_struct> {
  using T = vn_target_struct;
  static constexpr auto value =
      object("hits", &T::hits, "primary_star", &T::primary_star,
             "secondary_star", &T::secondary_star);
};

template <>
struct meta<universe_struct> {
  using T = universe_struct;
  static constexpr auto value =
      object("AP", &T::AP, "vn_targets", &T::vn_targets);
};

template <>
struct meta<block_struct> {
  using T = block_struct;
  static constexpr auto value = object(
      "Playernum", &T::Playernum, "name", &T::name, "motto", &T::motto,
      "invited", &T::invited, "pledged", &T::pledged, "members", &T::members,
      "popn", &T::popn, "resource", &T::resource, "fuel", &T::fuel, "destruct",
      &T::destruct, "ships_owned", &T::ships_owned, "systems_owned",
      &T::systems_owned, "VPs", &T::VPs, "money", &T::money);
};

template <>
struct meta<power_struct> {
  using T = power_struct;
  static constexpr auto value = object(
      "id", &T::id, "troops", &T::troops, "popn", &T::popn, "resource",
      &T::resource, "fuel", &T::fuel, "destruct", &T::destruct, "ships_owned",
      &T::ships_owned, "planets_owned", &T::planets_owned, "money", &T::money);
};

template <>
struct meta<ServerState> {
  using T = ServerState;
  static constexpr auto value =
      object("segments", &T::segments, "next_update_time", &T::next_update_time,
             "next_segment_time", &T::next_segment_time, "update_time_minutes",
             &T::update_time_minutes, "nsegments_done", &T::nsegments_done,
             "nupdates_done", &T::nupdates_done, "server_start_time",
             &T::server_start_time, "last_update_time", &T::last_update_time,
             "last_segment_time", &T::last_segment_time, "welcome_message",
             &T::welcome_message);
};

template <>
struct meta<ShipExam> {
  using T = ShipExam;
  static constexpr auto value =
      object("ship_type", &T::ship_type, "name", &T::name, "description",
             &T::description);
};

}  // namespace glz

namespace {

// Non-template cold helper so each parse_json_row<T> shares one formatting and
// throw site and glz::format_error is instantiated eagerly rather than at EOF
// (avoids a Clang 22.1.8 ASTReader SIGSEGV under -fsyntax-only
// -Wuninitialized in clang-tidy and clang-query).
[[noreturn]] void throw_json_parse_error(std::string_view table_name,
                                         const glz::error_ctx& ec,
                                         const std::string& json_str) {
  throw std::runtime_error(std::format("Failed to parse JSON row from {}: {}",
                                       table_name,
                                       glz::format_error(ec, json_str)));
}

template <typename T>
[[nodiscard]] T parse_json_row(std::string_view table_name,
                               const std::string& json_str) {
  T data{};
  if (const auto ec = glz::read_json(data, json_str)) {
    throw_json_parse_error(table_name, ec, json_str);
  }
  return data;
}

struct RepoJsonOpts : glz::opts {
  bool escape_control_characters = true;
};

template <typename T>
std::optional<std::string> write_json_row(const T& value) {
  std::string out;
  if (glz::write<RepoJsonOpts{}>(value, out)) {
    return std::nullopt;
  }
  return out;
}

constexpr std::string_view select_commod_sql =
    "SELECT id, owner, governor, type, amount, deliver, star_from, "
    "planet_from, bidder, bid_governor, bid_amount, star_to, planet_to "
    "FROM tbl_commod WHERE id = ?";

constexpr std::string_view upsert_commod_sql =
    "INSERT INTO tbl_commod (id, owner, governor, type, amount, deliver, "
    "star_from, planet_from, bidder, bid_governor, bid_amount, star_to, "
    "planet_to) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
    "ON CONFLICT(id) DO UPDATE SET owner = excluded.owner, "
    "governor = excluded.governor, type = excluded.type, "
    "amount = excluded.amount, deliver = excluded.deliver, "
    "star_from = excluded.star_from, planet_from = excluded.planet_from, "
    "bidder = excluded.bidder, bid_governor = excluded.bid_governor, "
    "bid_amount = excluded.bid_amount, star_to = excluded.star_to, "
    "planet_to = excluded.planet_to";

constexpr std::string_view next_commod_id_sql =
    "SELECT MAX("
    "  IFNULL((SELECT MAX(id) FROM tbl_commod), 0),"
    "  IFNULL((SELECT seq FROM sqlite_sequence WHERE name = 'tbl_commod'), 0)"
    ") + 1";

[[nodiscard]] std::int64_t current_unix_timestamp() {
  return std::chrono::duration_cast<std::chrono::seconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

}  // namespace

std::optional<Commod> CommodRepository::find_by_id(commodnum_t id) {
  auto stmt = db.prepare(select_commod_sql);
  stmt.bind_id(1, id);
  if (!stmt.step()) {
    return std::nullopt;
  }
  const std::optional<market_bid_struct> active_bid =
      [&]() -> std::optional<market_bid_struct> {
    if (stmt.is_null(8)) {
      return std::nullopt;
    }
    return market_bid_struct{
        .bidder = player_t{stmt.column_int(8)},
        .governor = governor_t{stmt.column_int(9)},
        .amount = stmt.column_int64(10),
        .destination =
            planet_target_struct{
                .star = starnum_t{static_cast<starnum_t::value_type>(
                    stmt.column_int64(11))},
                .planet = planetnum_t{static_cast<planetnum_t::value_type>(
                    stmt.column_int64(12))},
            },
    };
  }();
  return CommodPersistence::from_struct(commod_struct{
      .id = commodnum_t{stmt.column_int64(0)},
      .owner = player_t{stmt.column_int(1)},
      .governor = governor_t{stmt.column_int(2)},
      .type = static_cast<CommodType>(stmt.column_int(3)),
      .amount = stmt.column_int64(4),
      .deliver = stmt.column_bool(5),
      .origin =
          planet_target_struct{
              .star = starnum_t{static_cast<starnum_t::value_type>(
                  stmt.column_int64(6))},
              .planet = planetnum_t{static_cast<planetnum_t::value_type>(
                  stmt.column_int64(7))},
          },
      .active_bid = active_bid,
  });
}

bool CommodRepository::save(const Commod& commod) {
  const commod_struct& raw = CommodPersistence::to_struct(commod);
  auto stmt = db.prepare(upsert_commod_sql);
  stmt.bind_id(1, raw.id);
  stmt.bind_id(2, raw.owner);
  stmt.bind_id(3, raw.governor);
  stmt.bind_int(4, std::to_underlying(raw.type));
  stmt.bind_int64(5, raw.amount);
  stmt.bind_bool(6, raw.deliver);
  stmt.bind_id(7, raw.origin.star);
  stmt.bind_id(8, raw.origin.planet);
  if (raw.active_bid) {
    stmt.bind_id(9, raw.active_bid->bidder);
    stmt.bind_id(10, raw.active_bid->governor);
    stmt.bind_int64(11, raw.active_bid->amount);
    stmt.bind_id(12, raw.active_bid->destination.star);
    stmt.bind_id(13, raw.active_bid->destination.planet);
  } else {
    stmt.bind_null(9);
    stmt.bind_null(10);
    stmt.bind_null(11);
    stmt.bind_null(12);
    stmt.bind_null(13);
  }
  stmt.execute();
  return true;
}

void CommodRepository::delete_commod(commodnum_t id) {
  auto stmt = db.prepare("DELETE FROM tbl_commod WHERE id = ?");
  stmt.bind_id(1, id);
  stmt.execute();
}

std::int64_t CommodRepository::next_available_id() {
  auto stmt = db.prepare(next_commod_id_sql);
  if (!stmt.step()) {
    return 1;
  }
  return stmt.column_int64(0);
}

std::optional<std::string> BlockRepository::serialize(const Block& b) const {
  return write_json_row(BlockPersistence::to_struct(b));
}

Block BlockRepository::deserialize(const std::string& json_str) const {
  return BlockPersistence::from_struct(
      parse_json_row<block_struct>(table_name, json_str));
}

std::optional<std::string> PowerRepository::serialize(const Power& p) const {
  return write_json_row(PowerPersistence::to_struct(p));
}

Power PowerRepository::deserialize(const std::string& json_str) const {
  return PowerPersistence::from_struct(
      parse_json_row<power_struct>(table_name, json_str));
}

std::optional<std::string>
UniverseRepository::serialize(const Universe& universe) const {
  return write_json_row(UniversePersistence::to_struct(universe));
}

Universe UniverseRepository::deserialize(const std::string& json_str) const {
  return UniversePersistence::from_struct(
      parse_json_row<universe_struct>(table_name, json_str));
}

std::optional<std::string>
ServerStateRepository::serialize(const ServerState& state) const {
  return write_json_row(state);
}

ServerState
ServerStateRepository::deserialize(const std::string& json_str) const {
  return parse_json_row<ServerState>(table_name, json_str);
}

// TODO(C++26): Replace runtime file loading and tbl_ship_exam seeding with
// compile-time #embed (P1967R14) once Clang enables #embed in -std=c++26
// without -Wc23-extensions and clang-scan-deps tracks embedded dependencies.
bool ShipExamRepository::seed_from_file(const std::string& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file.is_open()) {
    return false;
  }
  std::string content((std::istreambuf_iterator<char>(file)),
                      std::istreambuf_iterator<char>());
  file.close();
  std::erase(content, '\r');

  std::vector<std::string> descriptions;
  descriptions.reserve(NUMSTYPES);
  std::size_t start = 0;
  while (start <= content.size()) {
    const std::size_t end = content.find('~', start);
    const std::string_view section = (end == std::string::npos)
                                         ? content.subview(start)
                                         : content.subview(start, end - start);
    const auto first = section.find_first_not_of(" \t\n");
    if (first != std::string_view::npos) {
      const auto last = section.find_last_not_of(" \t\n");
      descriptions.emplace_back(section.substr(first, last - first + 1));
    }
    if (end == std::string::npos) break;
    start = end + 1;
  }

  if (descriptions.size() != static_cast<std::size_t>(NUMSTYPES)) {
    return false;
  }

  for (int type = 0; type < NUMSTYPES; ++type) {
    const auto stype = static_cast<ShipType>(type);
    save(ShipExam{
        .ship_type = stype,
        .name = std::string(ship_template(stype).name),
        .description = std::move(descriptions[static_cast<std::size_t>(type)]),
    });
  }
  return true;
}

std::optional<std::string>
ShipExamRepository::serialize(const ShipExam& exam) const {
  return write_json_row(exam);
}

ShipExam ShipExamRepository::deserialize(const std::string& json_str) const {
  return parse_json_row<ShipExam>(table_name, json_str);
}

news_id_t NewsRepository::add(NewsType type, std::string_view message) {
  auto stmt = db.prepare("INSERT INTO tbl_news (type, message, timestamp) "
                         "VALUES (?, ?, ?) RETURNING id");
  stmt.bind_int(1, std::to_underlying(type));
  stmt.bind_text(2, message);
  stmt.bind_int64(3, current_unix_timestamp());
  if (!stmt.step()) {
    throw SqliteError("INSERT INTO tbl_news RETURNING id returned no row");
  }
  return news_id_t{stmt.column_int64(0)};
}

std::vector<NewsItem> NewsRepository::get_since(NewsType type,
                                                news_id_t since_id) {
  auto stmt =
      db.prepare("SELECT id, type, message, timestamp FROM tbl_news "
                 "WHERE type = ? AND id > ? ORDER BY timestamp ASC, id ASC");
  stmt.bind_int(1, std::to_underlying(type));
  stmt.bind_id(2, since_id);
  std::vector<NewsItem> items;
  while (stmt.step()) {
    items.push_back(NewsItem{
        .id = news_id_t{stmt.column_int64(0)},
        .type = static_cast<NewsType>(stmt.column_int(1)),
        .message = stmt.column_text(2),
        .timestamp = stmt.column_int64(3),
    });
  }
  return items;
}

bool NewsRepository::purge_type(NewsType type) {
  auto stmt = db.prepare("DELETE FROM tbl_news WHERE type = ?");
  stmt.bind_int(1, std::to_underlying(type));
  stmt.execute();
  return true;
}

bool NewsRepository::purge_all() {
  db.prepare("DELETE FROM tbl_news").execute();
  return true;
}

telegram_id_t TelegramRepository::add(player_t player, governor_t governor,
                                      std::string_view message) {
  auto stmt =
      db.prepare("INSERT INTO tbl_telegram "
                 "(recipient_player, recipient_governor, message, timestamp) "
                 "VALUES (?, ?, ?, ?) RETURNING id");
  stmt.bind_id(1, player);
  stmt.bind_id(2, governor);
  stmt.bind_text(3, message);
  stmt.bind_int64(4, current_unix_timestamp());
  if (!stmt.step()) {
    throw SqliteError("INSERT INTO tbl_telegram RETURNING id returned no row");
  }
  return telegram_id_t{stmt.column_int64(0)};
}

std::vector<TelegramItem> TelegramRepository::get(player_t player,
                                                  governor_t governor) {
  auto stmt = db.prepare(
      "SELECT id, recipient_player, recipient_governor, message, timestamp "
      "FROM tbl_telegram WHERE recipient_player = ? AND recipient_governor = ? "
      "ORDER BY timestamp ASC, id ASC");
  stmt.bind_id(1, player);
  stmt.bind_id(2, governor);
  std::vector<TelegramItem> items;
  while (stmt.step()) {
    items.push_back(TelegramItem{
        .id = telegram_id_t{stmt.column_int64(0)},
        .recipient_player = player_t{stmt.column_int(1)},
        .recipient_governor = governor_t{stmt.column_int(2)},
        .message = stmt.column_text(3),
        .timestamp = stmt.column_int64(4),
    });
  }
  return items;
}

void TelegramRepository::delete_for_governor(player_t player,
                                             governor_t governor) {
  auto stmt = db.prepare("DELETE FROM tbl_telegram "
                         "WHERE recipient_player = ? AND "
                         "recipient_governor = ?");
  stmt.bind_id(1, player);
  stmt.bind_id(2, governor);
  stmt.execute();
}

int TelegramRepository::count(player_t player, governor_t governor) {
  auto stmt = db.prepare("SELECT COUNT(*) FROM tbl_telegram "
                         "WHERE recipient_player = ? AND "
                         "recipient_governor = ?");
  stmt.bind_id(1, player);
  stmt.bind_id(2, governor);
  if (!stmt.step()) {
    return 0;
  }
  return stmt.column_int(0);
}

bool TelegramRepository::purge_all() {
  db.prepare("DELETE FROM tbl_telegram").execute();
  return true;
}
