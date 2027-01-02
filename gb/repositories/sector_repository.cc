// SPDX-License-Identifier: Apache-2.0

/// \file sector_repository.cc
/// \brief Relational SQLite implementation of SectorRepository.

module;

module gb.repositories;

import dallib;
import gb.entities;
import std;

namespace {

static_assert(
    std::to_underlying(SectorType::SEC_SEA) == 0 &&
        std::to_underlying(SectorType::SEC_WASTED) == 8 &&
        all_sector_types.size() == 9,
    "Keep in sync with tbl_sector CHECK constraints in gb/dal/schema.cc");

constexpr std::string_view select_sector_sql =
    "SELECT xpos, ypos, eff, fert, mobilization, crystals, resource, popn, "
    "troops, owner, type, condition FROM tbl_sector "
    "WHERE star_id = ? AND planet_order = ? AND xpos = ? AND ypos = ?";

constexpr std::string_view select_map_sql =
    "SELECT xpos, ypos, eff, fert, mobilization, crystals, resource, popn, "
    "troops, owner, type, condition FROM tbl_sector "
    "WHERE star_id = ? AND planet_order = ?";

constexpr std::string_view upsert_sector_sql =
    "INSERT INTO tbl_sector (star_id, planet_order, xpos, ypos, eff, fert, "
    "mobilization, crystals, resource, popn, troops, owner, type, condition) "
    "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
    "ON CONFLICT(star_id, planet_order, xpos, ypos) DO UPDATE SET "
    "eff = excluded.eff, fert = excluded.fert, "
    "mobilization = excluded.mobilization, crystals = excluded.crystals, "
    "resource = excluded.resource, popn = excluded.popn, "
    "troops = excluded.troops, owner = excluded.owner, "
    "type = excluded.type, condition = excluded.condition";

void bind_sector(Statement& stmt, PlanetId planet, Coordinates coords,
                 const Sector& sector) {
  const sector_struct& raw = SectorPersistence::to_struct(sector);
  stmt.bind_id(1, planet.star());
  stmt.bind_id(2, planet.planet());
  stmt.bind_int(3, coords.x);
  stmt.bind_int(4, coords.y);
  stmt.bind_int(5, raw.eff.value());
  stmt.bind_int(6, raw.fert.value());
  stmt.bind_int(7, raw.mobilization.value());
  stmt.bind_int64(8, raw.crystals);
  stmt.bind_int64(9, raw.resource);
  stmt.bind_int64(10, raw.popn);
  stmt.bind_int64(11, raw.troops);
  stmt.bind_optional_id(12, raw.owner);
  stmt.bind_int(13, std::to_underlying(raw.type));
  stmt.bind_int(14, std::to_underlying(raw.condition));
}

[[nodiscard]] Sector read_sector(const Statement& stmt) {
  return SectorPersistence::from_struct(sector_struct{
      .coords = Coordinates{stmt.column_int(0), stmt.column_int(1)},
      .eff = Percentage{stmt.column_int(2)},
      .fert = Percentage{stmt.column_int(3)},
      .mobilization = Percentage{stmt.column_int(4)},
      .crystals = stmt.column_int64(5),
      .resource = stmt.column_int64(6),
      .popn = stmt.column_int64(7),
      .troops = stmt.column_int64(8),
      .owner = stmt.column_optional_int(9).transform(
          [](std::int32_t id) { return player_t{id}; }),
      .type = static_cast<SectorType>(stmt.column_int(10)),
      .condition = static_cast<SectorType>(stmt.column_int(11)),
  });
}

}  // namespace

SectorRepository::SectorRepository(Database& database) : db(database) {}

std::optional<Sector> SectorRepository::find_sector(PlanetId planet,
                                                    Coordinates coords) {
  auto stmt = db.prepare(select_sector_sql);
  stmt.bind_id(1, planet.star());
  stmt.bind_id(2, planet.planet());
  stmt.bind_int(3, coords.x);
  stmt.bind_int(4, coords.y);
  if (!stmt.step()) {
    return std::nullopt;
  }
  return read_sector(stmt);
}

bool SectorRepository::save_sector(const Sector& sector, PlanetId planet,
                                   Coordinates coords) {
  auto stmt = db.prepare(upsert_sector_sql);
  bind_sector(stmt, planet, coords, sector);
  stmt.execute();
  return true;
}

SectorMap SectorRepository::load_map(const Planet& planet) {
  SectorMap smap(planet);
  auto stmt = db.prepare(select_map_sql);
  stmt.bind_id(1, planet.star_id());
  stmt.bind_id(2, planet.planet_order());

  while (stmt.step()) {
    Sector sector = read_sector(stmt);
    const Coordinates coord = sector.coords();
    smap.set(coord, std::move(sector));
  }

  smap.clear_dirty();
  return smap;
}

bool SectorRepository::save_map(SectorMap& map,
                                std::flat_set<Coordinates>* out_saved) {
  if (!map.is_any_dirty()) {
    return true;
  }
  // Prepare once and reuse across every dirty sector in this map.
  auto stmt = db.prepare(upsert_sector_sql);
  for (const auto [coord, sector] : map.consume_dirty_sectors()) {
    bind_sector(stmt, map.planet_id(), coord, sector);
    stmt.execute();
    stmt.reset();
    if (out_saved != nullptr) {
      out_saved->insert(coord);
    }
  }
  return true;
}
