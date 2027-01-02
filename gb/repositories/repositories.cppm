// SPDX-License-Identifier: Apache-2.0

/// \file repositories.cppm
/// \brief Primary module interface for data access repositories
/// (gb.repositories).

export module gb.repositories;

import dallib;
import gb.entities;
import std;

// Base template for repositories
// Provides common CRUD operations for entity types
// Derived classes must implement serialize/deserialize for their specific type
export template <typename T>
class Repository {
protected:
  JsonStore& store;
  std::string table_name;

  // Derived classes must implement these for their specific type.
  // deserialize() returns the parsed entity or throws std::runtime_error when
  // the stored JSON cannot be parsed.
  [[nodiscard]] virtual std::optional<std::string>
  serialize(const T& entity) const = 0;
  [[nodiscard]] virtual T deserialize(const std::string& json) const = 0;

public:
  Repository(JsonStore& js, std::string table)
      : store(js), table_name(std::move(table)) {}

  virtual ~Repository() = default;

  // Delete copy, allow move
  Repository(const Repository&) = delete (
      "Repository holds a JsonStore reference; use std::move or pass "
      "by reference");
  Repository& operator=(const Repository&) = delete (
      "Repository holds a JsonStore reference; use std::move or pass "
      "by reference");
  Repository(Repository&&) = default;
  Repository& operator=(Repository&&) = default;

  // Save entity with given ID
  bool save(const KeyValue& id, const T& entity) {
    if (auto json = serialize(entity)) {
      return store.store(table_name, id, *json);
    }
    return false;
  }

  // Find entity by ID
  std::optional<T> find(const KeyValue& id) {
    return store.retrieve(table_name, id).transform([this](const auto& json) {
      return deserialize(json);
    });
  }

  // Find entity by composite keys
  std::optional<T>
  find_multi(const std::vector<std::pair<std::string, KeyValue>>& keys) {
    return store.retrieve_multi(table_name, keys)
        .transform([this](const auto& json) { return deserialize(json); });
  }

  // Remove entity by ID
  bool remove(const KeyValue& id) {
    return store.remove(table_name, id);
  }

  // Get next available ID
  std::int64_t next_available_id() {
    return store.find_next_available_id(table_name);
  }

  // List all IDs in the table
  std::vector<std::int64_t> list_ids() {
    return store.list_ids(table_name);
  }

  // Find entities matching a SQL WHERE clause (may include ORDER BY)
  std::vector<T> find_where(const std::string& where_clause = "",
                            const std::vector<KeyValue>& params = {}) {
    const auto rows = store.retrieve_where(table_name, where_clause, params);
    std::vector<T> results;
    results.reserve(rows.size());
    for (const auto& json : rows) {
      results.push_back(deserialize(json));
    }
    return results;
  }

  // Remove entities matching a SQL WHERE clause (or all rows if empty)
  bool remove_where(const std::string& where_clause = "",
                    const std::vector<KeyValue>& params = {}) {
    return store.remove_where(table_name, where_clause, params);
  }

  // Count entities matching a SQL WHERE clause (or all rows if empty)
  int count_where(const std::string& where_clause = "",
                  const std::vector<KeyValue>& params = {}) {
    return store.count_where(table_name, where_clause, params);
  }
};

// RaceRepository - provides type-safe access to Race entities
export class RaceRepository : public Repository<Race> {
public:
  RaceRepository(JsonStore& store);

  // Domain-specific methods
  std::optional<Race> find_by_player(player_t player);
  bool save(const Race& race);

protected:
  [[nodiscard]] std::optional<std::string>
  serialize(const Race& race) const override;
  [[nodiscard]] Race deserialize(const std::string& json_str) const override;
};

// ShipRepository - provides polymorphic persistence for Ship and its subclasses
export class ShipRepository {
  JsonStore& store;
  std::string table_name{"tbl_ship"};

  [[nodiscard]] std::optional<std::string> serialize(const Ship& ship) const;

public:
  explicit ShipRepository(JsonStore& store);

  ShipRepository(const ShipRepository&) = delete (
      "ShipRepository holds a JsonStore reference; use std::move or "
      "pass by reference");
  ShipRepository& operator=(const ShipRepository&) = delete (
      "ShipRepository holds a JsonStore reference; use std::move or "
      "pass by reference");
  ShipRepository(ShipRepository&&) = default;
  ShipRepository& operator=(ShipRepository&&) = delete (
      "ShipRepository cannot be move-assigned because it binds a "
      "JsonStore reference");

  // Domain-specific methods
  [[nodiscard]] std::unique_ptr<Ship> find_ship(shipnum_t num);
  bool save(const Ship& ship);
  void delete_ship(shipnum_t num);
  shipnum_t next_ship_number();
  std::int64_t next_available_id();
  shipnum_t count_all_ships();
  std::vector<std::int64_t> list_ids();

  // Spatial and indexed query methods
  [[nodiscard]] std::vector<shipnum_t> find_in_star_system(starnum_t star_id);
  [[nodiscard]] std::vector<shipnum_t> find_in_star(starnum_t star_id);
  [[nodiscard]] std::vector<shipnum_t> find_on_planet(PlanetId planet);
  [[nodiscard]] std::vector<shipnum_t> find_in_hangar(shipnum_t carrier_id);
  [[nodiscard]] std::vector<shipnum_t> find_by_owner(player_t owner_id);
  [[nodiscard]] std::vector<shipnum_t> find_at_scope(ScopeLevel scope);
  [[nodiscard]] std::vector<shipnum_t> find_alive();
};

// PlanetRepository - provides type-safe access to Planet entities
// Planets are stored with composite key (star_id, planet_order)
export class PlanetRepository : public Repository<Planet> {
public:
  PlanetRepository(JsonStore& store);

  // Domain-specific methods
  // Note: Planets use composite keys (star_id, planet_order) in database
  std::optional<Planet> find_by_location(PlanetId id);
  bool save(const Planet& planet);

protected:
  [[nodiscard]] std::optional<std::string>
  serialize(const Planet& planet) const override;
  [[nodiscard]] Planet deserialize(const std::string& json_str) const override;

private:
  // Helper for internal use with explicit parameters
  bool save_planet_impl(const Planet& planet, PlanetId id);
};

// StarRepository - provides type-safe access to Star entities
export class StarRepository : public Repository<Star> {
public:
  StarRepository(JsonStore& store);

  // Domain-specific methods
  std::optional<Star> find_by_number(starnum_t num);
  bool save(const Star& star);

protected:
  [[nodiscard]] std::optional<std::string>
  serialize(const Star& star) const override;
  [[nodiscard]] Star deserialize(const std::string& json_str) const override;
};

// SectorRepository - provides type-safe access to Sector entities persisted in
// the relational tbl_sector table (WITHOUT ROWID, STRICT).
export class SectorRepository {
  Database& db;

public:
  explicit SectorRepository(Database& database);

  SectorRepository(const SectorRepository&) = delete (
      "SectorRepository holds a Database reference; use std::move or "
      "pass by reference");
  SectorRepository& operator=(const SectorRepository&) = delete (
      "SectorRepository holds a Database reference; use std::move or "
      "pass by reference");
  SectorRepository(SectorRepository&&) = default;
  SectorRepository& operator=(SectorRepository&&) = delete (
      "SectorRepository cannot be move-assigned because it binds a "
      "Database reference");

  std::optional<Sector> find_sector(PlanetId planet, Coordinates coords);
  std::optional<Sector> find_sector(PlanetId planet, int x, int y) {
    return find_sector(planet, Coordinates{x, y});
  }

  bool save_sector(const Sector& sector, PlanetId planet, Coordinates coords);
  bool save_sector(const Sector& sector, PlanetId planet, int x, int y) {
    return save_sector(sector, planet, Coordinates{x, y});
  }

  // Bulk operations for sector maps
  SectorMap load_map(const Planet& planet);
  bool save_map(SectorMap& map,
                std::flat_set<Coordinates>* out_saved = nullptr);
};

// ============================================================================
// CommodRepository - Relational repository for commodity market data
// ============================================================================
export class CommodRepository {
  Database& db;

public:
  explicit CommodRepository(Database& database) : db(database) {}

  CommodRepository(const CommodRepository&) = delete (
      "CommodRepository holds a Database reference; use std::move or "
      "pass by reference");
  CommodRepository& operator=(const CommodRepository&) = delete (
      "CommodRepository holds a Database reference; use std::move or "
      "pass by reference");
  CommodRepository(CommodRepository&&) = default;
  CommodRepository& operator=(CommodRepository&&) = delete (
      "CommodRepository cannot be move-assigned because it binds a "
      "Database reference");

  // Domain-specific methods
  [[nodiscard]] std::optional<Commod> find_by_id(commodnum_t id);
  bool save(const Commod& commod);
  void delete_commod(commodnum_t id);
  [[nodiscard]] std::int64_t next_available_id();
};

// ============================================================================
// BlockRepository - Repository for alliance block data
// ============================================================================
export class BlockRepository : public Repository<Block> {
public:
  explicit BlockRepository(JsonStore& store)
      : Repository<Block>(store, "tbl_block") {}

  // Domain-specific methods
  std::optional<Block> find_by_id(player_t id) {
    return find(id);
  }
  bool save(const Block& b) {
    return Repository<Block>::save(b.Playernum(), b);
  }

protected:
  [[nodiscard]] std::optional<std::string>
  serialize(const Block& b) const override;
  [[nodiscard]] Block deserialize(const std::string& json_str) const override;
};

// ============================================================================
// PowerRepository - Repository for player power statistics
// ============================================================================
export class PowerRepository : public Repository<Power> {
public:
  explicit PowerRepository(JsonStore& store)
      : Repository<Power>(store, "tbl_power") {}

  // Domain-specific methods
  std::optional<Power> find_by_id(player_t id) {
    return find(id);
  }
  bool save(const Power& p) {
    return Repository<Power>::save(p.id(), p);
  }

protected:
  [[nodiscard]] std::optional<std::string>
  serialize(const Power& p) const override;
  [[nodiscard]] Power deserialize(const std::string& json_str) const override;
};

// ============================================================================
// UniverseRepository - Repository for global universe-wide statistics
// ============================================================================
export class UniverseRepository : public Repository<Universe> {
public:
  explicit UniverseRepository(JsonStore& store)
      : Repository<Universe>(store, "tbl_universe") {}

  // Domain-specific methods
  // Note: Universe is a singleton (id=1)
  std::optional<Universe> get_global_data() {
    return find(1);
  }
  bool save(const Universe& universe) {
    return Repository<Universe>::save(1, universe);
  }

protected:
  [[nodiscard]] std::optional<std::string>
  serialize(const Universe& universe) const override;
  [[nodiscard]] Universe
  deserialize(const std::string& json_str) const override;
};

// ============================================================================
// ServerStateRepository - Repository for server scheduling state
// ============================================================================
export class ServerStateRepository : public Repository<ServerState> {
public:
  explicit ServerStateRepository(JsonStore& store)
      : Repository<ServerState>(store, "tbl_server_state") {}

  // Domain-specific methods
  // Note: ServerState is a singleton (id=1)
  std::optional<ServerState> get_state() {
    return find(1);
  }
  bool save(const ServerState& state) {
    return Repository<ServerState>::save(1, state);
  }

protected:
  [[nodiscard]] std::optional<std::string>
  serialize(const ServerState& state) const override;
  [[nodiscard]] ServerState
  deserialize(const std::string& json_str) const override;
};

// ============================================================================
// ShipExamRepository - Repository for ship examination descriptions
// ============================================================================
export class ShipExamRepository : public Repository<ShipExam> {
public:
  explicit ShipExamRepository(JsonStore& store)
      : Repository<ShipExam>(store, "tbl_ship_exam") {}

  // Domain-specific methods
  std::optional<ShipExam> find_by_type(ShipType ship_type) {
    return find(std::to_underlying(ship_type));
  }
  bool save(const ShipExam& exam) {
    return Repository<ShipExam>::save(std::to_underlying(exam.ship_type), exam);
  }

  bool seed_from_file(const std::string& path);

protected:
  [[nodiscard]] std::optional<std::string>
  serialize(const ShipExam& exam) const override;
  [[nodiscard]] ShipExam
  deserialize(const std::string& json_str) const override;
};

// ============================================================================
// NewsRepository - Relational repository for news items
// ============================================================================
export class NewsRepository {
  Database& db;

public:
  explicit NewsRepository(Database& database) : db(database) {}

  NewsRepository(const NewsRepository&) = delete (
      "NewsRepository holds a Database reference; use std::move or "
      "pass by reference");
  NewsRepository& operator=(const NewsRepository&) = delete (
      "NewsRepository holds a Database reference; use std::move or "
      "pass by reference");
  NewsRepository(NewsRepository&&) = default;
  NewsRepository& operator=(NewsRepository&&) = delete (
      "NewsRepository cannot be move-assigned because it binds a "
      "Database reference");

  news_id_t add(NewsType type, std::string_view message);
  [[nodiscard]] std::vector<NewsItem>
  get_since(NewsType type, news_id_t since_id = news_id_t{0});
  bool purge_type(NewsType type);
  bool purge_all();
};

// ============================================================================
// TelegramRepository - Relational repository for telegram items
// ============================================================================
export class TelegramRepository {
  Database& db;

public:
  explicit TelegramRepository(Database& database) : db(database) {}

  TelegramRepository(const TelegramRepository&) = delete (
      "TelegramRepository holds a Database reference; use std::move or "
      "pass by reference");
  TelegramRepository& operator=(const TelegramRepository&) = delete (
      "TelegramRepository holds a Database reference; use std::move or "
      "pass by reference");
  TelegramRepository(TelegramRepository&&) = default;
  TelegramRepository& operator=(TelegramRepository&&) = delete (
      "TelegramRepository cannot be move-assigned because it binds a "
      "Database reference");

  telegram_id_t add(player_t player, governor_t governor,
                    std::string_view message);
  [[nodiscard]] std::vector<TelegramItem> get(player_t player,
                                              governor_t governor);
  void delete_for_governor(player_t player, governor_t governor);
  [[nodiscard]] int count(player_t player, governor_t governor);
  bool purge_all();
};
