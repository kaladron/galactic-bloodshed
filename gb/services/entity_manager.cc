// SPDX-License-Identifier: Apache-2.0

/// \file entity_manager.cc
/// \brief Implementation of EntityManager caching, transactions, and DAL
/// persistence.

module;

import std;

module gb.services;

import dallib;
import gb.repositories;

namespace {
// Private template helpers for reducing code duplication
// These implement the common pattern: check cache, load if needed, manage
// refcounts

// TODO(clang-23): Replace with std::addressof(*opt) at call sites once Clang
// stops treating std::optional<T&> as gsl::Owner and emitting false-positive
// -Wreturn-stack-address on std::addressof(*opt) / &*opt (verified on
// Clang 22.1.8 with libc++ 22).
template <typename T>
const T* opt_ref_ptr(std::optional<const T&> opt) noexcept {
  return opt.operator->();
}

template <typename Entity, typename Key, typename FindFn>
Entity*
peek_entity_impl(Key key,
                 std::unordered_map<Key, std::unique_ptr<Entity>>& cache,
                 FindFn find_fn) {
  // Check if already cached
  if (auto it = cache.find(key); it != cache.end()) {
    return it->second.get();
  }

  // Load from repository if not cached
  auto found = find_fn(key);
  if (!found) {
    return nullptr;
  }

  // Cache the entity without incrementing refcount (read-only peek)
  if constexpr (std::is_same_v<decltype(found), std::unique_ptr<Entity>>) {
    return cache.emplace(key, std::move(found)).first->second.get();
  } else {
    return cache.emplace(key, std::make_unique<Entity>(std::move(*found)))
        .first->second.get();
  }
}

template <typename Entity, typename Key, typename FindFn, typename SaveFn,
          typename ReleaseFn>
EntityHandle<Entity>
get_entity_impl(EntityManager* manager, Key key,
                std::unordered_map<Key, std::unique_ptr<Entity>>& cache,
                std::unordered_map<Key, int>& refcount, FindFn find_fn,
                SaveFn save_fn, ReleaseFn release_fn) {
  if (manager->is_read_only()) {
    throw ReadOnlyError(
        "ReadOnlyScope blocked mutable entity handle acquisition");
  }
  Entity* entity = peek_entity_impl(key, cache, std::move(find_fn));
  if (!entity) {
    return {manager, nullptr, [](Entity&) {}};
  }
  refcount[key]++;
  return {manager, entity,
          [manager, save_fn](Entity& e) {
            if (!manager->is_deferred_write()) {
              save_fn(e);
            }
          },
          [release_fn, key]() { release_fn(key); }};
}

template <typename Entity, typename LoadFn>
Entity* peek_singleton_impl(std::unique_ptr<Entity>& cache, LoadFn load_fn) {
  if (!cache) {
    auto loaded = load_fn();
    if (!loaded) {
      return nullptr;
    }
    cache = std::make_unique<Entity>(std::move(*loaded));
  }
  return cache.get();
}

template <typename Entity, typename LoadFn, typename SaveFn, typename ReleaseFn>
EntityHandle<Entity> get_singleton_impl(EntityManager* manager,
                                        std::unique_ptr<Entity>& cache,
                                        int& refcount, LoadFn load_fn,
                                        SaveFn save_fn, ReleaseFn release_fn) {
  if (manager->is_read_only()) {
    throw ReadOnlyError(
        "ReadOnlyScope blocked mutable singleton handle acquisition");
  }
  Entity* entity = peek_singleton_impl(cache, std::move(load_fn));
  if (!entity) {
    return {manager, nullptr, [](Entity&) {}};
  }
  refcount++;
  return {manager, entity,
          [manager, save_fn](Entity& e) {
            if (!manager->is_deferred_write()) {
              save_fn(e);
            }
          },
          std::move(release_fn)};
}

template <typename Id>
void queue_deletion_impl(const EntityManager& manager, std::vector<Id>& pending,
                         Id id, std::string_view fn_name) {
  if (manager.is_read_only()) {
    throw ReadOnlyError(
        std::format("ReadOnlyScope blocked EntityManager::{}", fn_name));
  }
  if (!manager.is_deletion_barrier_active()) {
    throw DeletionBarrierRequiredError(std::format(
        "{}({}) called without an active DeletionBarrier", fn_name, id));
  }
  pending.push_back(id);
}

template <typename Entity, typename Key>
void release_entity_impl(
    Key key, std::unordered_map<Key, std::unique_ptr<Entity>>& /*cache*/,
    std::unordered_map<Key, int>& refcount) {
  auto it = refcount.find(key);
  if (it != refcount.end()) {
    it->second--;
    if (it->second <= 0) {
      refcount.erase(it);
    }
  }
}

template <typename Entity, typename Key>
void clear_cache_impl(std::unordered_map<Key, std::unique_ptr<Entity>>& cache,
                      std::unordered_map<Key, int>& refcount) {
  std::erase_if(cache, [&refcount](const auto& entry) {
    return !refcount.contains(entry.first);
  });
}

template <typename Entity, typename Key, typename SaveFn>
void flush_cache_impl(std::unordered_map<Key, std::unique_ptr<Entity>>& cache,
                      SaveFn save_fn) {
  for (auto& [key, entity] : cache) {
    save_fn(*entity);
  }
}

template <typename Id>
void ensure_no_active_handles(const std::vector<Id>& pending,
                              const std::unordered_map<Id, int>& refcount,
                              std::string_view label) {
  for (Id id : pending) {
    if (auto ref_it = refcount.find(id); ref_it != refcount.end()) {
      throw EntityInUseError(std::format(
          "Cannot delete {} {}: still referenced by {} active handle(s)", label,
          id, ref_it->second));
    }
  }
}
}  // namespace

struct EntityManager::Storage {
  Database& db;
  JsonStore store;
  RaceRepository races;
  ShipRepository ships;
  PlanetRepository planets;
  StarRepository stars;
  SectorRepository sectors;
  CommodRepository commods;
  BlockRepository blocks;
  PowerRepository powers;
  UniverseRepository universe_repo;
  ServerStateRepository server_state_repo;
  ShipExamRepository ship_exams;
  NewsRepository news;
  TelegramRepository telegrams;
  std::optional<Database::ReadOnlyScope> db_read_only;
  int read_only_depth = 0;

  explicit Storage(Database& database)
      : db(database), store(database), races(store), ships(store),
        planets(store), stars(store), sectors(store), commods(store),
        blocks(store), powers(store), universe_repo(store),
        server_state_repo(store), ship_exams(store), news(store),
        telegrams(store) {}
};

EntityManager::EntityManager(Database& database)
    : storage_(std::make_unique<Storage>(database)) {}

EntityManager::~EntityManager() = default;

bool EntityManager::is_read_only() const noexcept {
  return storage_ && storage_->db.is_read_only();
}

EntityManager::ReadOnlyScope::ReadOnlyScope(EntityManager& em) noexcept
    : em_(&em) {
  if (++em_->storage_->read_only_depth == 1) {
    em_->storage_->db_read_only.emplace(em_->storage_->db);
  }
}

EntityManager::ReadOnlyScope::~ReadOnlyScope() noexcept {
  if (em_ && --em_->storage_->read_only_depth == 0) {
    em_->storage_->db_read_only.reset();
  }
}

EntityManager::ReadOnlyScope::ReadOnlyScope(ReadOnlyScope&& other) noexcept
    : em_(std::exchange(other.em_, nullptr)) {}

// Race entity methods
EntityHandle<Race> EntityManager::get_race(player_t player) {
  auto handle = get_entity_impl<Race>(
      this, player, race_cache, race_refcount,
      [this](player_t p) { return storage_->races.find_by_player(p); },
      [this](Race& r) {
        storage_->races.save(r);
        if (tracking_mutations_) {
          dirty_entities_.races.insert(r.player_id());
        }
      },
      [this](player_t p) { release_race(p); });
  if (!handle) {
    throw EntityNotFoundError(std::format("Race not found: player={}", player));
  }
  return handle;
}

std::optional<const Race&> EntityManager::find_race(player_t player)
    [[clang::lifetimebound]] {
  const auto* race =
      peek_entity_impl<Race>(player, race_cache, [this](player_t p) {
        return storage_->races.find_by_player(p);
      });
  if (!race) return std::nullopt;
  return *race;
}

const Race* EntityManager::peek_race(player_t player) {
  if (const auto race = find_race(player)) {
    return opt_ref_ptr(race);
  }
  throw EntityNotFoundError(std::format("Race not found: player={}", player));
}

void EntityManager::release_race(player_t player) {
  release_entity_impl<Race>(player, race_cache, race_refcount);
}

EntityHandle<Race> EntityManager::create_race(const Race& race_data) {
  player_t player = race_data.player_id() != 0 ? race_data.player_id()
                                               : next_available_player_id();
  Race new_race = race_data;
  new_race.set_player_id(player);

  // Save through repository (DAL)
  storage_->races.save(new_race);
  if (tracking_mutations_) {
    dirty_entities_.races.insert(player);
  }

  // Auto-seed baseline block with self-membership if not existing (or update
  // name and ensure self-membership if uncustomized)
  std::optional<Block> block_to_save;
  if (auto cached_it = block_cache.find(player);
      cached_it != block_cache.end()) {
    if (cached_it->second->motto().empty()) {
      cached_it->second->set_name(new_race.name());
    }
    cached_it->second->add_member(player);
    block_to_save = *cached_it->second;
  } else if (auto existing_block = storage_->blocks.find_by_id(player);
             existing_block) {
    if (existing_block->motto().empty()) {
      existing_block->set_name(new_race.name());
    }
    existing_block->add_member(player);
    block_to_save = *existing_block;
  } else {
    Block seeded{player, new_race.name()};
    seeded.add_member(player);
    block_to_save = std::move(seeded);
  }
  storage_->blocks.save(*block_to_save);
  if (!block_refcount.contains(player)) {
    block_cache.insert_or_assign(player,
                                 std::make_unique<Block>(*block_to_save));
  }
  if (tracking_mutations_) {
    dirty_entities_.blocks.insert(player);
  }

  // Auto-seed baseline power if not existing
  if (!power_cache.contains(player) && !storage_->powers.find_by_id(player)) {
    Power seeded_power{player};
    storage_->powers.save(seeded_power);
    power_cache.insert_or_assign(player, std::make_unique<Power>(seeded_power));
  }

  if (auto cached_race = race_cache.find(player);
      cached_race != race_cache.end()) {
    *cached_race->second = new_race;
  } else {
    race_cache.emplace(player, std::make_unique<Race>(new_race));
  }
  return get_race(player);
}

// Ship entity methods
EntityHandle<Ship> EntityManager::get_ship(shipnum_t num) {
  auto handle = get_entity_impl<Ship>(
      this, num, ship_cache, ship_refcount,
      [this](shipnum_t n) -> std::unique_ptr<Ship> {
        if (std::ranges::contains(pending_ship_deletions_, n)) {
          return nullptr;
        }
        return storage_->ships.find_ship(n);
      },
      [this](Ship& s) {
        if (!std::ranges::contains(pending_ship_deletions_, s.number())) {
          storage_->ships.save(s);
          if (tracking_mutations_) {
            dirty_entities_.ships.insert(s.number());
          }
        }
      },
      [this](shipnum_t n) { release_ship(n); });
  if (!handle) {
    throw EntityNotFoundError(std::format("Ship not found: ship_id={}", num));
  }
  return handle;
}

std::optional<const Ship&> EntityManager::find_ship(shipnum_t num)
    [[clang::lifetimebound]] {
  if (std::ranges::contains(pending_ship_deletions_, num)) {
    return std::nullopt;
  }
  const auto* ship =
      peek_entity_impl<Ship>(num, ship_cache, [this](shipnum_t n) {
        return storage_->ships.find_ship(n);
      });
  if (!ship) return std::nullopt;
  return *ship;
}

const Ship* EntityManager::peek_ship(shipnum_t num) {
  if (const auto ship = find_ship(num)) {
    return opt_ref_ptr(ship);
  }
  // Preserve pointer stability for ships already cached inside a
  // DeletionBarrier until the barrier drains.
  if (const auto it = ship_cache.find(num); it != ship_cache.end()) {
    return it->second.get();
  }
  throw EntityNotFoundError(std::format("Ship not found: ship_id={}", num));
}

void EntityManager::release_ship(shipnum_t num) {
  release_entity_impl<Ship>(num, ship_cache, ship_refcount);
  if (deletion_barrier_active_) return;
  if (ship_refcount.contains(num)) return;
  auto it = std::ranges::find(pending_ship_deletions_, num);
  if (it != pending_ship_deletions_.end()) {
    retire_cached_ship(num);
    if (!is_deferred_write()) {
      pending_ship_deletions_.erase(it);
      commit_ship_deletion(num);
    }
  }
}

void EntityManager::retire_cached_ship(shipnum_t num) {
  auto node = ship_cache.extract(num);
  if (node.empty()) return;
  if (active_transactions_ > 0 || deferred_write_depth_ > 0) {
    retired_ships_.push_back(std::move(node.mapped()));
  }
}

void EntityManager::reclaim_retired_ships() noexcept {
  if (active_transactions_ == 0 && deferred_write_depth_ == 0) {
    retired_ships_.clear();
  }
}

void EntityManager::commit_ship_deletion(shipnum_t num) {
  const auto node = pending_deleted_ships_.extract(num);
  storage_->ships.delete_ship(num);
  if (!tracking_mutations_) {
    return;
  }
  dirty_entities_.ships.erase(num);
  if (!node.empty()) {
    dirty_entities_.deleted_ships.insert_or_assign(num, node.mapped());
  }
}

EntityHandle<Ship> EntityManager::create_ship(std::unique_ptr<Ship> ship) {
  if (!ship) {
    throw std::invalid_argument("create_ship: null ship provided");
  }

  // Get next available ship number if not explicitly specified
  shipnum_t num =
      ship->number() != 0 ? ship->number() : storage_->ships.next_ship_number();
  if (ship_cache.contains(num)) {
    throw std::logic_error(
        std::format("create_ship: ship #{} is already cached", num));
  }
  ship->set_number(num);

  // Save immediately to database before mutating in-memory caches
  storage_->ships.save(*ship);
  std::erase(pending_ship_deletions_, num);
  pending_deleted_ships_.erase(num);
  if (tracking_mutations_) {
    dirty_entities_.deleted_ships.erase(num);
    dirty_entities_.ships.insert(num);
  }

  ship_cache.emplace(num, std::move(ship));
  return get_ship(num);
}

EntityHandle<Ship> EntityManager::create_ship(ShipType type, player_t owner) {
  return create_ship(ShipFactory::create_from_template(type, owner));
}

void EntityManager::delete_ship(shipnum_t num) {
  queue_deletion_impl(*this, pending_ship_deletions_, num, "delete_ship");
  if (!tracking_mutations_ || pending_deleted_ships_.contains(num)) {
    return;
  }
  // Read without populating ship_cache so active DeletionBarrier peeks stay
  // pointer-stable.
  if (const auto it = ship_cache.find(num); it != ship_cache.end()) {
    pending_deleted_ships_.emplace(num,
                                   ShipContactSnapshot::from_ship(*it->second));
  } else if (const auto loaded = storage_->ships.find_ship(num)) {
    pending_deleted_ships_.emplace(num,
                                   ShipContactSnapshot::from_ship(*loaded));
  }
}

void EntityManager::delete_commod(commodnum_t id) {
  queue_deletion_impl(*this, pending_commod_deletions_, id, "delete_commod");
}

EntityHandle<Commod> EntityManager::create_commod(player_t owner,
                                                  governor_t governor,
                                                  CommodType type,
                                                  resource_t amount,
                                                  PlanetTarget origin) {
  const commodnum_t id{storage_->commods.next_available_id()};
  Commod new_commod{id, owner, governor, type, amount, origin};
  // Save through repository (DAL) before mutating in-memory caches
  storage_->commods.save(new_commod);
  std::erase(pending_commod_deletions_, id);
  if (tracking_mutations_) {
    dirty_entities_.deleted_commods.erase(id);
    dirty_entities_.commods.insert(id);
  }

  commod_cache.insert_or_assign(id, std::make_unique<Commod>(new_commod));
  return get_commod(id);
}

// Planet entity methods
EntityHandle<Planet> EntityManager::get_planet(PlanetId id) {
  const auto dirty_key = std::make_pair(id.star(), id.planet());
  auto handle = get_entity_impl<Planet>(
      this, id, planet_cache, planet_refcount,
      [this](PlanetId key) {
        return storage_->planets.find_by_location(key.star(), key.planet());
      },
      [this, dirty_key](Planet& p) {
        storage_->planets.save(p);
        if (tracking_mutations_) {
          dirty_entities_.planets.insert(dirty_key);
        }
      },
      [this](PlanetId key) { release_planet(key); });
  if (!handle) {
    throw EntityNotFoundError(std::format(
        "Planet not found: star_id={}, planet_id={}", id.star(), id.planet()));
  }
  return handle;
}

const Planet* EntityManager::peek_planet(PlanetId id) {
  const auto* planet =
      peek_entity_impl<Planet>(id, planet_cache, [this](PlanetId key) {
        return storage_->planets.find_by_location(key.star(), key.planet());
      });
  if (!planet) {
    throw EntityNotFoundError(std::format(
        "Planet not found: star_id={}, planet_id={}", id.star(), id.planet()));
  }
  return planet;
}

void EntityManager::release_planet(PlanetId id) {
  release_entity_impl<Planet>(id, planet_cache, planet_refcount);
}

// Star entity methods
EntityHandle<Star> EntityManager::get_star(starnum_t num) {
  auto handle = get_entity_impl<Star>(
      this, num, star_cache, star_refcount,
      [this](starnum_t n) { return storage_->stars.find_by_number(n); },
      [this, num](Star& s) {
        storage_->stars.save(s);
        if (tracking_mutations_) {
          dirty_entities_.stars.insert(num);
        }
      },
      [this](starnum_t n) { release_star(n); });
  if (!handle) {
    throw EntityNotFoundError(std::format("Star not found: star_id={}", num));
  }
  return handle;
}

std::optional<const Star&> EntityManager::find_star(starnum_t num)
    [[clang::lifetimebound]] {
  const auto* star =
      peek_entity_impl<Star>(num, star_cache, [this](starnum_t n) {
        return storage_->stars.find_by_number(n);
      });
  if (!star) return std::nullopt;
  return *star;
}

const Star* EntityManager::peek_star(starnum_t num) {
  if (const auto star = find_star(num)) {
    return opt_ref_ptr(star);
  }
  throw EntityNotFoundError(std::format("Star not found: star_id={}", num));
}

void EntityManager::release_star(starnum_t num) {
  release_entity_impl<Star>(num, star_cache, star_refcount);
}

// Commod entity methods
EntityHandle<Commod> EntityManager::get_commod(commodnum_t id) {
  auto handle = get_entity_impl<Commod>(
      this, id, commod_cache, commod_refcount,
      [this](commodnum_t i) -> std::optional<Commod> {
        if (std::ranges::contains(pending_commod_deletions_, i)) {
          return std::nullopt;
        }
        return storage_->commods.find_by_id(i);
      },
      [this, id](Commod& c) {
        if (!std::ranges::contains(pending_commod_deletions_, c.id())) {
          storage_->commods.save(c);
          if (tracking_mutations_) {
            dirty_entities_.commods.insert(id);
          }
        }
      },
      [this](commodnum_t i) { release_commod(i); });
  if (!handle) {
    throw EntityNotFoundError(std::format("Commodity not found: id={}", id));
  }
  return handle;
}

std::optional<const Commod&> EntityManager::find_commod(commodnum_t id)
    [[clang::lifetimebound]] {
  if (std::ranges::contains(pending_commod_deletions_, id)) {
    return std::nullopt;
  }
  const auto* commod =
      peek_entity_impl<Commod>(id, commod_cache, [this](commodnum_t i) {
        return storage_->commods.find_by_id(i);
      });
  if (!commod) return std::nullopt;
  return *commod;
}

const Commod* EntityManager::peek_commod(commodnum_t id) {
  if (const auto commod = find_commod(id)) {
    return opt_ref_ptr(commod);
  }
  // Preserve pointer stability for commodities already cached inside a
  // DeletionBarrier until the barrier drains.
  if (const auto it = commod_cache.find(id); it != commod_cache.end()) {
    return it->second.get();
  }
  throw EntityNotFoundError(std::format("Commodity not found: id={}", id));
}

void EntityManager::release_commod(commodnum_t id) {
  release_entity_impl<Commod>(id, commod_cache, commod_refcount);
}

// Block entity methods
EntityHandle<Block> EntityManager::get_block(player_t id) {
  auto handle = get_entity_impl<Block>(
      this, id, block_cache, block_refcount,
      [this](player_t i) { return storage_->blocks.find_by_id(i); },
      [this, id](Block& b) {
        storage_->blocks.save(b);
        if (tracking_mutations_) {
          dirty_entities_.blocks.insert(id);
        }
      },
      [this](player_t i) { release_block(i); });
  if (!handle) {
    throw EntityNotFoundError(std::format("Block not found: id={}", id));
  }
  return handle;
}

std::optional<const Block&> EntityManager::find_block(player_t id)
    [[clang::lifetimebound]] {
  const auto* b = peek_entity_impl<Block>(id, block_cache, [this](player_t i) {
    return storage_->blocks.find_by_id(i);
  });
  if (!b) return std::nullopt;
  return *b;
}

const Block* EntityManager::peek_block(player_t id) {
  if (const auto b = find_block(id)) {
    return opt_ref_ptr(b);
  }
  throw EntityNotFoundError(std::format("Block not found: id={}", id));
}

void EntityManager::release_block(player_t id) {
  release_entity_impl<Block>(id, block_cache, block_refcount);
}

// Power entity methods
EntityHandle<Power> EntityManager::get_power(player_t id) {
  auto handle = get_entity_impl<Power>(
      this, id, power_cache, power_refcount,
      [this](player_t i) { return storage_->powers.find_by_id(i); },
      [this](Power& p) { storage_->powers.save(p); },
      [this](player_t i) { release_power(i); });
  if (!handle) {
    throw EntityNotFoundError(std::format("Power not found: id={}", id));
  }
  return handle;
}

std::optional<const Power&> EntityManager::find_power(player_t id)
    [[clang::lifetimebound]] {
  const auto* p = peek_entity_impl<Power>(id, power_cache, [this](player_t i) {
    return storage_->powers.find_by_id(i);
  });
  if (!p) return std::nullopt;
  return *p;
}

const Power* EntityManager::peek_power(player_t id) {
  if (const auto p = find_power(id)) {
    return opt_ref_ptr(p);
  }
  throw EntityNotFoundError(std::format("Power not found: id={}", id));
}

void EntityManager::release_power(player_t id) {
  release_entity_impl<Power>(id, power_cache, power_refcount);
}

// Universe entity methods (singleton)
EntityHandle<Universe> EntityManager::get_universe() {
  auto handle = get_singleton_impl<Universe>(
      this, global_universe_cache, global_universe_refcount,
      [this]() { return storage_->universe_repo.get_global_data(); },
      [this](Universe& sd) {
        storage_->universe_repo.save(sd);
        if (tracking_mutations_) {
          dirty_entities_.universe_dirty = true;
        }
      },
      [this]() { release_universe(); });
  if (!handle) {
    throw EntityNotFoundError("Universe not found");
  }
  return handle;
}

const Universe* EntityManager::peek_universe() {
  const auto* u =
      peek_singleton_impl<Universe>(global_universe_cache, [this]() {
        return storage_->universe_repo.get_global_data();
      });
  if (!u) {
    throw EntityNotFoundError("Universe not found");
  }
  return u;
}

int EntityManager::count_non_asteroid_planets() {
  return storage_->db.count_non_asteroid_planets();
}

void EntityManager::release_universe() {
  if (global_universe_refcount > 0) {
    global_universe_refcount--;
  }
}

// ServerState entity methods (singleton)
EntityHandle<ServerState> EntityManager::get_server_state() {
  return get_singleton_impl<ServerState>(
      this, server_state_cache, server_state_refcount,
      [this]() {
        return std::optional<ServerState>(
            storage_->server_state_repo.get_state().value_or(ServerState{}));
      },
      [this](ServerState& state) {
        storage_->server_state_repo.save(state);
        if (tracking_mutations_) {
          dirty_entities_.server_state_dirty = true;
        }
      },
      [this]() { release_server_state(); });
}

const ServerState* EntityManager::peek_server_state() {
  return peek_singleton_impl<ServerState>(server_state_cache, [this]() {
    return std::optional<ServerState>(
        storage_->server_state_repo.get_state().value_or(ServerState{}));
  });
}

void EntityManager::release_server_state() {
  if (server_state_refcount > 0) {
    server_state_refcount--;
  }
}

namespace {
ShipExam load_or_default_ship_exam(ShipExamRepository& repo,
                                   ShipType ship_type) {
  if (auto existing = repo.find_by_type(ship_type)) {
    return std::move(*existing);
  }
  const auto& tmpl = ship_template(ship_type);
  return ShipExam{.ship_type = ship_type,
                  .name = std::string(tmpl.name),
                  .description = std::format("{}\n", tmpl.name)};
}
}  // namespace

EntityHandle<ShipExam> EntityManager::get_ship_exam(ShipType ship_type) {
  return get_entity_impl<ShipExam>(
      this, ship_type, ship_exam_cache, ship_exam_refcount,
      [this](ShipType type) {
        return std::optional<ShipExam>(
            load_or_default_ship_exam(storage_->ship_exams, type));
      },
      [this](ShipExam& exam) { storage_->ship_exams.save(exam); },
      [this](ShipType type) { release_ship_exam(type); });
}

const ShipExam* EntityManager::peek_ship_exam(ShipType ship_type) {
  return peek_entity_impl<ShipExam>(
      ship_type, ship_exam_cache, [this](ShipType type) {
        return std::optional<ShipExam>(
            load_or_default_ship_exam(storage_->ship_exams, type));
      });
}

void EntityManager::release_ship_exam(ShipType ship_type) {
  release_entity_impl<ShipExam>(ship_type, ship_exam_cache, ship_exam_refcount);
}

// Query methods
commodnum_t EntityManager::max_commod_id() {
  auto ids = storage_->store.list_ids("tbl_commod");
  return ids.empty() ? commodnum_t{0} : commodnum_t{ids.back()};
}

commodnum_t EntityManager::next_available_commod_id() {
  return commodnum_t{storage_->commods.next_available_id()};
}

player_t EntityManager::max_race_player() {
  auto ids = storage_->store.list_ids("tbl_race");
  return ids.empty() ? player_t{0}
                     : player_t{static_cast<player_t::value_type>(ids.back())};
}

player_t EntityManager::next_available_player_id() {
  static_assert(sizeof(player_t::value_type) < sizeof(std::int64_t),
                "find_next_available_id adds 1 in 64-bit SQLite integer space");
  const std::int64_t next = storage_->races.next_available_id();
  if (!std::in_range<player_t::value_type>(next)) {
    throw std::overflow_error(
        std::format("Player ID space exhausted (next={})", next));
  }
  return player_t{static_cast<player_t::value_type>(next)};
}

starnum_t EntityManager::num_stars() {
  return starnum_t{static_cast<starnum_t::value_type>(
      storage_->store.list_ids("tbl_star").size())};
}

starnum_t EntityManager::max_star_id() {
  auto ids = storage_->store.list_ids("tbl_star");
  return ids.empty()
             ? starnum_t{0}
             : starnum_t{static_cast<starnum_t::value_type>(ids.back())};
}

starnum_t EntityManager::next_available_star_id() {
  return starnum_t{static_cast<starnum_t::value_type>(
      storage_->store.find_next_available_id("tbl_star"))};
}

EntityHandle<Star> EntityManager::create_star(const Star& star_data) {
  const starnum_t snum = star_data.star_id();
  storage_->stars.save(star_data);
  if (tracking_mutations_) {
    dirty_entities_.stars.insert(snum);
  }
  if (auto cached = star_cache.find(snum); cached != star_cache.end()) {
    *cached->second = star_data;
  } else {
    star_cache.emplace(snum, std::make_unique<Star>(star_data));
  }
  return get_star(snum);
}

EntityHandle<Planet>
EntityManager::create_planet(Planet planet_data, SectorMap smap,
                             std::string_view planet_name) {
  const starnum_t snum = planet_data.star_id();
  const planetnum_t pnum = planet_data.planet_order();
  if (smap.star_id() != snum || smap.planet_order() != pnum) {
    throw std::invalid_argument(
        std::format("SectorMap ({}, {}) does not match Planet ({}, {})",
                    smap.star_id(), smap.planet_order(), snum, pnum));
  }
  const PlanetId id = planet_data.id();
  const auto dirty_key = std::make_pair(snum, pnum);

  // Sync parent Star::pnames if a name was supplied or slot is currently unset
  mutate_star(snum, [&](Star& star) {
    const bool slot_empty =
        pnum.value > star.numplanets() || star.get_planet_name(pnum).empty();
    if (!planet_name.empty()) {
      star.set_planet_name(pnum, planet_name);
    } else if (slot_empty) {
      star.set_planet_name(pnum, std::format("Planet-{}", pnum.value));
    }
  });

  storage_->planets.save(planet_data);
  if (tracking_mutations_) {
    dirty_entities_.planets.insert(dirty_key);
  }

  std::flat_set<Coordinates> saved_coords;
  storage_->sectors.save_map(smap,
                             tracking_mutations_ ? &saved_coords : nullptr);
  if (tracking_mutations_ && !saved_coords.empty()) {
    dirty_entities_.sectors[dirty_key].insert_range(saved_coords);
  }

  if (auto cached = planet_cache.find(id); cached != planet_cache.end()) {
    *cached->second = std::move(planet_data);
  } else {
    planet_cache.emplace(id, std::make_unique<Planet>(std::move(planet_data)));
  }
  if (auto cached = sectormap_cache.find(id); cached != sectormap_cache.end()) {
    *cached->second = std::move(smap);
  } else {
    sectormap_cache.emplace(id, std::make_unique<SectorMap>(std::move(smap)));
  }
  return get_planet(id);
}

void EntityManager::seed_universe(const Universe& universe) {
  storage_->universe_repo.save(universe);
  if (tracking_mutations_) {
    dirty_entities_.universe_dirty = true;
  }
  if (global_universe_cache) {
    *global_universe_cache = universe;
  } else {
    global_universe_cache = std::make_unique<Universe>(universe);
  }
}

bool EntityManager::seed_ship_exams(const std::string& path) {
  if (!storage_->ship_exams.seed_from_file(path)) {
    return false;
  }
  clear_cache_impl<ShipExam>(ship_exam_cache, ship_exam_refcount);
  return true;
}

shipnum_t EntityManager::num_ships() {
  // Count ships by listing all IDs in the database
  return storage_->store.list_ids("tbl_ship").size();
}

shipnum_t EntityManager::next_available_ship_number() {
  return storage_->ships.next_ship_number();
}

player_t EntityManager::max_block_id() {
  auto ids = storage_->store.list_ids("tbl_block");
  return ids.empty() ? player_t{0}
                     : player_t{static_cast<player_t::value_type>(ids.back())};
}

player_t EntityManager::max_power_id() {
  auto ids = storage_->store.list_ids("tbl_power");
  return ids.empty() ? player_t{0}
                     : player_t{static_cast<player_t::value_type>(ids.back())};
}

template <typename Pred>
std::vector<shipnum_t>
EntityManager::reconcile_ship_query(std::vector<shipnum_t> ids,
                                    Pred&& matches) const {
  std::erase_if(ids, [this, &matches](shipnum_t id) {
    if (std::ranges::contains(pending_ship_deletions_, id)) {
      return true;
    }
    auto it = ship_cache.find(id);
    if (it == ship_cache.end()) {
      return false;
    }
    if (!it->second->alive()) {
      return true;
    }
    return !matches(*it->second);
  });

  bool added = false;
  for (const auto& [id, ship] : ship_cache) {
    if (!ship->alive()) continue;
    if (std::ranges::contains(pending_ship_deletions_, id)) continue;
    if (!matches(*ship)) continue;
    ids.push_back(id);
    added = true;
  }
  if (added) {
    std::ranges::sort(ids);
    const auto dup = std::ranges::unique(ids);
    ids.erase(dup.begin(), dup.end());
  }
  return ids;
}

std::vector<shipnum_t> EntityManager::ships_in_star_system(starnum_t star_id) {
  if (star_id < 1) {
    return {};
  }
  auto ids = storage_->ships.find_in_star_system(star_id);
  if (ship_cache.empty()) {
    std::erase_if(ids, [this](shipnum_t id) {
      return std::ranges::contains(pending_ship_deletions_, id);
    });
    return ids;
  }

  // Snapshot DB hits and cached IDs before calling peek_ship() /
  // effective_ship_orbit(), which may insert uncached ancestors into
  // ship_cache.
  const std::flat_set<shipnum_t> db_ids(std::sorted_unique, ids.begin(),
                                        ids.end());
  std::vector<shipnum_t> queue = std::move(ids);
  queue.reserve(queue.size() + ship_cache.size());
  for (const auto& [id, _] : ship_cache) {
    queue.push_back(id);
  }
  std::ranges::sort(queue);
  const auto dup = std::ranges::unique(queue);
  queue.erase(dup.begin(), dup.end());

  std::flat_set<shipnum_t> seen(std::sorted_unique, queue.begin(), queue.end());
  std::vector<shipnum_t> result;
  result.reserve(queue.size());
  for (std::size_t i = 0; i < queue.size(); ++i) {
    const shipnum_t id = queue[i];
    if (std::ranges::contains(pending_ship_deletions_, id)) {
      continue;
    }
    const Ship* ship = peek_ship(id);
    if (!ship->alive()) {
      continue;
    }
    if (enclosing_star(effective_ship_orbit(*ship)) != star_id) {
      continue;
    }
    result.push_back(id);
    // A carrier that moved into star_id without flushing yet may still hold
    // uncached descendants in SQLite absent from the initial CTE seed.
    if (!db_ids.contains(id)) {
      for (const shipnum_t child_id : storage_->ships.find_in_hangar(id)) {
        if (seen.insert(child_id).second) {
          queue.push_back(child_id);
        }
      }
    }
  }
  std::ranges::sort(result);
  return result;
}

std::vector<shipnum_t> EntityManager::ships_in_star(starnum_t star_id) {
  return reconcile_ship_query(
      storage_->ships.find_in_star(star_id), [star_id](const Ship& s) {
        return unberthed_frame(s.location()) == OrbitalFrame{InStar{star_id}};
      });
}

std::vector<shipnum_t> EntityManager::ships_on_planet(starnum_t star_id,
                                                      planetnum_t planet_id) {
  return reconcile_ship_query(
      storage_->ships.find_on_planet(star_id, planet_id),
      [star_id, planet_id](const Ship& s) {
        const auto planet =
            unberthed_frame(s.location()).and_then(enclosing_planet);
        return planet && planet->star() == star_id &&
               planet->planet() == planet_id;
      });
}

std::vector<shipnum_t> EntityManager::ships_in_hangar(shipnum_t carrier_id) {
  return reconcile_ship_query(
      storage_->ships.find_in_hangar(carrier_id), [carrier_id](const Ship& s) {
        const auto* berthed = std::get_if<Berthed>(&s.location());
        return berthed != nullptr && berthed->carrier == carrier_id;
      });
}

std::vector<shipnum_t> EntityManager::ships_by_owner(player_t owner_id) {
  return reconcile_ship_query(
      storage_->ships.find_by_owner(owner_id),
      [owner_id](const Ship& s) { return s.owner() == owner_id; });
}

std::vector<shipnum_t> EntityManager::ships_at_scope(ScopeLevel scope) {
  return reconcile_ship_query(
      storage_->ships.find_at_scope(scope), [scope](const Ship& s) {
        return unberthed_frame(s.location())
                   .transform(frame_scope)
                   .value_or(ScopeLevel::LEVEL_SHIP) == scope;
      });
}

std::vector<shipnum_t> EntityManager::ships_alive() {
  return reconcile_ship_query(storage_->ships.find_alive(),
                              [](const Ship&) { return true; });
}

std::vector<shipnum_t> EntityManager::ships_all() {
  auto ids = storage_->store.list_ids("tbl_ship");
  std::vector<shipnum_t> result;
  result.reserve(ids.size());
  for (const std::int64_t id : ids) {
    const shipnum_t snum{static_cast<shipnum_t::value_type>(id)};
    if (!std::ranges::contains(pending_ship_deletions_, snum)) {
      result.push_back(snum);
    }
  }
  return result;
}

std::vector<commodnum_t> EntityManager::commods_all() {
  auto ids = storage_->store.list_ids("tbl_commod");
  std::vector<commodnum_t> result;
  result.reserve(ids.size());
  for (const std::int64_t id : ids) {
    const commodnum_t cnum{id};
    if (!std::ranges::contains(pending_commod_deletions_, cnum)) {
      result.push_back(cnum);
    }
  }
  return result;
}

// Utility methods
void EntityManager::flush_all() {
  ensure_no_active_handles(pending_ship_deletions_, ship_refcount, "ship");
  ensure_no_active_handles(pending_commod_deletions_, commod_refcount,
                           "commodity");

  // Save all cached entities - entities now contain their own IDs
  flush_cache_impl<Race>(race_cache,
                         [this](Race& r) { storage_->races.save(r); });
  flush_cache_impl<Ship>(ship_cache, [this](Ship& s) {
    if (!std::ranges::contains(pending_ship_deletions_, s.number())) {
      storage_->ships.save(s);
    }
  });
  flush_cache_impl<Planet>(planet_cache,
                           [this](Planet& p) { storage_->planets.save(p); });
  flush_cache_impl<Star>(star_cache,
                         [this](Star& s) { storage_->stars.save(s); });
  flush_cache_impl<SectorMap>(sectormap_cache, [this](SectorMap& sm) {
    storage_->sectors.save_map(sm);
  });
  flush_cache_impl<Commod>(commod_cache, [this](Commod& c) {
    if (!std::ranges::contains(pending_commod_deletions_, c.id())) {
      storage_->commods.save(c);
    }
  });
  flush_cache_impl<Block>(block_cache,
                          [this](Block& b) { storage_->blocks.save(b); });
  flush_cache_impl<Power>(power_cache,
                          [this](Power& p) { storage_->powers.save(p); });
  flush_cache_impl<ShipExam>(
      ship_exam_cache, [this](ShipExam& e) { storage_->ship_exams.save(e); });

  if (global_universe_cache) {
    storage_->universe_repo.save(*global_universe_cache);
  }

  if (server_state_cache) {
    storage_->server_state_repo.save(*server_state_cache);
  }

  for (shipnum_t num : pending_ship_deletions_) {
    retire_cached_ship(num);
    storage_->ships.delete_ship(num);
  }
  clear_pending_ship_deletions();

  for (commodnum_t id : pending_commod_deletions_) {
    commod_cache.erase(id);
    storage_->commods.delete_commod(id);
  }
  pending_commod_deletions_.clear();
}

void EntityManager::optimize() {
  storage_->db.optimize();
}

void EntityManager::clear_cache() {
  // Clear entities that have no active handles (refcount == 0)
  // Keep entities with active handles to avoid breaking those handles
  clear_cache_impl<Race>(race_cache, race_refcount);
  clear_cache_impl<Ship>(ship_cache, ship_refcount);
  clear_cache_impl<Planet>(planet_cache, planet_refcount);
  clear_cache_impl<Star>(star_cache, star_refcount);
  clear_cache_impl<SectorMap>(sectormap_cache, sectormap_refcount);
  clear_cache_impl<Commod>(commod_cache, commod_refcount);
  clear_cache_impl<Block>(block_cache, block_refcount);
  clear_cache_impl<Power>(power_cache, power_refcount);
  clear_cache_impl<ShipExam>(ship_exam_cache, ship_exam_refcount);

  // Clear global Universe if no active handles
  if (global_universe_refcount == 0) {
    global_universe_cache.reset();
  }

  // Clear server state if no active handles
  if (server_state_refcount == 0) {
    server_state_cache.reset();
  }

  reclaim_retired_ships();
}

// Business logic operations
std::optional<player_t>
EntityManager::find_player_by_name(std::string_view name) {
  if (name.empty()) return std::nullopt;

  for (const Race& race : RaceList::readonly(*this)) {
    if (name == race.name() || name == std::format("{}", race.player_id())) {
      return race.player_id();
    }
  }
  return std::nullopt;
}

namespace {
void scrub_ship_foreign_keys(EntityManager& em, shipnum_t target_id) {
  if (target_id == 0) return;
  for (shipnum_t other_id : em.ships_alive()) {
    const auto* other = em.peek_ship(other_id);
    if (const auto* mirror = other->as<SpaceMirrorShip>()) {
      if (mirror->aimed_ship() == target_id) {
        em.mutate_as<SpaceMirrorShip>(
            other_id, [](SpaceMirrorShip& m) { m.clear_aim(); });
      }
    } else if (const auto* trans = other->as<TransporterShip>()) {
      if (trans->target_ship() == target_id) {
        em.mutate_as<TransporterShip>(other_id, [](TransporterShip& t) {
          t.set_target_ship(std::nullopt);
        });
      }
    }
    if (other->protect().ship == target_id) {
      em.mutate_ship(other_id, [](Ship& s) { s.clear_protect_ship(); });
    }
    if (other->moored_ship_id() == target_id) {
      em.mutate_ship(other_id, [](Ship& s) { s.undock_from_ship(); });
    } else if (destination_ship(other->destination()) == target_id) {
      em.mutate_ship(other_id, [](Ship& s) { s.clear_destination(); });
    }
  }
}
}  // namespace

void EntityManager::transfer_ship_ownership(Ship& ship, player_t new_owner,
                                            governor_t new_gov) {
  if (is_read_only()) {
    throw ReadOnlyError(
        "ReadOnlyScope blocked EntityManager::transfer_ship_ownership");
  }
  const player_t old_owner = ship.owner();
  ship.set_owner(new_owner);
  ship.set_governor(new_gov);
  if (old_owner == new_owner || old_owner == 0 || ship.number() == 0) {
    return;
  }
  if (peek_race(old_owner)->gov_ship() == ship.number()) {
    mutate_race(old_owner, [](Race& r) { r.clear_gov_ship(); });
  }
}

void EntityManager::destroy_ship(Ship& ship) {
  if (is_read_only()) {
    throw ReadOnlyError("ReadOnlyScope blocked EntityManager::destroy_ship");
  }
  const shipnum_t num = ship.number();
  const player_t owner = ship.owner();
  ship.mark_destroyed();
  ship.set_notified(false); /* prepare the ship for recycling */
  if (num != 0 && !std::ranges::contains(pending_ship_deletions_, num)) {
    pending_ship_deletions_.push_back(num);
    if (tracking_mutations_) {
      pending_deleted_ships_.try_emplace(num,
                                         ShipContactSnapshot::from_ship(ship));
    }
  }

  if (owner != 0 && num != 0 && peek_race(owner)->gov_ship() == num) {
    mutate_race(owner, [](Race& r) { r.clear_gov_ship(); });
  }

  /* undock the stuff docked with it */
  if (ship.moored_ship_id()) {
    ship.undock_from_ship();
  }

  /* if this ship is inside a living carrier, adjust hangar and ancestor mass */
  if (const auto* berthed = std::get_if<Berthed>(&ship.location())) {
    const shipnum_t carrier_id = berthed->carrier;
    if (!std::ranges::contains(pending_ship_deletions_, carrier_id)) {
      mutate_ship(carrier_id,
                  [&](Ship& carrier) { carrier.unload_docked_craft(ship); });
      propagate_ancestor_mass_delta(carrier_id, -ship.mass());
    }
  }

  /* landed ships are retired recursively */
  if (num != 0) {
    for (auto ship_handle : ShipList::in_carrier(*this, num)) {
      destroy_ship(*ship_handle);
    }
  }

  ship.clear_destination();
  scrub_ship_foreign_keys(*this, num);

  // Re-append after recursive child retirements so pending_ship_deletions_
  // drains in leaf-first post-order during DeferredWriteScope::commit().
  if (num != 0) {
    std::erase(pending_ship_deletions_, num);
    pending_ship_deletions_.push_back(num);
  }
  if (!ship_refcount.contains(num)) {
    release_ship(num);
  }
}

std::vector<shipnum_t> EntityManager::ancestor_carriers(shipnum_t ship_id) {
  const auto* current = peek_ship(ship_id);
  std::flat_set<shipnum_t> visited{ship_id};
  std::vector<shipnum_t> ancestors;
  while (const auto* berthed = std::get_if<Berthed>(&current->location())) {
    const shipnum_t parent_id = berthed->carrier;
    if (!visited.insert(parent_id).second) {
      throw std::runtime_error(
          std::format("Carrier cycle detected at ship {}", parent_id));
    }
    current = peek_ship(parent_id);
    ancestors.push_back(parent_id);
  }
  return ancestors;
}

OrbitalFrame EntityManager::effective_ship_orbit(const Ship& ship) {
  const Ship* root = &ship;
  if (const auto* berthed = std::get_if<Berthed>(&ship.location())) {
    if (ship.number() != 0 && ship.number() == berthed->carrier) {
      throw std::runtime_error(
          std::format("Carrier cycle detected at ship {}", ship.number()));
    }
    const auto ancestors = ancestor_carriers(berthed->carrier);
    if (ship.number() != 0 && std::ranges::contains(ancestors, ship.number())) {
      throw std::runtime_error(
          std::format("Carrier cycle detected at ship {}", ship.number()));
    }
    root = peek_ship(ancestors.empty() ? berthed->carrier : ancestors.back());
  }
  return unberthed_frame(root->location()).value_or(DeepSpace{});
}

void EntityManager::sync_carrier_descendants(const Ship& carrier) {
  if (carrier.number() == 0 || carrier.hangar() <= 0) return;
  for (shipnum_t child_id : ships_in_hangar(carrier.number())) {
    mutate_ship(child_id, [&](Ship& child) {
      child.sync_carrier_position(carrier.coordinates(), carrier.land_coords());
    });
    sync_carrier_descendants(*peek_ship(child_id));
  }
}

void EntityManager::propagate_ancestor_mass_delta(shipnum_t direct_carrier_id,
                                                  double delta_mass) {
  constexpr double mass_delta_epsilon = 1e-9;
  if (std::abs(delta_mass) < mass_delta_epsilon) return;
  for (const shipnum_t ancestor_id : ancestor_carriers(direct_carrier_id)) {
    mutate_ship(ancestor_id,
                [&](Ship& anc) { anc.adjust_carried_mass(delta_mass); });
  }
}

void EntityManager::propagate_carried_mass_delta(const Ship& ship,
                                                 double delta_mass) {
  if (ship.number() == 0 || !std::holds_alternative<Berthed>(ship.location())) {
    return;
  }
  constexpr double mass_delta_epsilon = 1e-9;
  if (std::abs(delta_mass) < mass_delta_epsilon) return;
  for (const shipnum_t ancestor_id : ancestor_carriers(ship.number())) {
    mutate_ship(ancestor_id,
                [&](Ship& anc) { anc.adjust_carried_mass(delta_mass); });
  }
}

std::expected<void, DockError>
EntityManager::dock_carrier(shipnum_t child_id, shipnum_t carrier_id) {
  if (child_id == carrier_id) {
    return std::unexpected(DockError::SelfDocking);
  }

  const auto* child_peek = peek_ship(child_id);
  const auto* carrier_peek = peek_ship(carrier_id);
  const auto carrier_ancestors = ancestor_carriers(carrier_id);

  // Cycle detection: ensure child_id is not an ancestor of carrier_id
  if (std::ranges::contains(carrier_ancestors, child_id)) {
    return std::unexpected(DockError::CycleDetected);
  }

  const auto* root_peek = carrier_ancestors.empty()
                              ? carrier_peek
                              : peek_ship(carrier_ancestors.back());
  const auto dock_check = std::visit(
      overloaded{
          [](const Berthed&) -> std::optional<DockError> {
            return DockError::NotSpaceborne;
          },
          [](const Moored&) -> std::optional<DockError> {
            return DockError::NotSpaceborne;
          },
          [&](const Landed& child) -> std::optional<DockError> {
            const auto* root = std::get_if<Landed>(&root_peek->location());
            if (root == nullptr) {
              return DockError::NotSpaceborne;
            }
            if (child.planet != root->planet || child.sector != root->sector) {
              return DockError::ScopeMismatch;
            }
            return std::nullopt;
          },
          [&](const Spaceborne& child) -> std::optional<DockError> {
            if (std::holds_alternative<Landed>(root_peek->location())) {
              return DockError::NotSpaceborne;
            }
            if (child.frame != effective_ship_orbit(*root_peek)) {
              return DockError::ScopeMismatch;
            }
            return std::nullopt;
          },
      },
      child_peek->location());
  if (dock_check) {
    return std::unexpected(*dock_check);
  }

  if (child_peek->size() > carrier_peek->hangar_space()) {
    return std::unexpected(DockError::CarrierFull);
  }

  const UniverseCoordinates root_coords = root_peek->coordinates();
  const Coordinates root_land = root_peek->land_coords();
  const double child_mass = child_peek->mass();

  // Atomically mutate carrier and child
  mutate_ship(carrier_id, [&](Ship& carrier) {
    mutate_ship(child_id, [&](Ship& child) {
      child.dock_into_carrier(carrier);
      child.sync_carrier_position(root_coords, root_land);
      carrier.load_docked_craft(child);
    });
  });
  sync_carrier_descendants(*peek_ship(child_id));

  // Propagate mass delta up ancestor carriers
  propagate_ancestor_mass_delta(carrier_id, child_mass);

  return {};
}

std::expected<void, UndockError>
EntityManager::undock_carrier(shipnum_t child_id, ScopeLevel orbit_level) {
  const auto* child_peek = peek_ship(child_id);
  const auto carrier_id_opt = child_peek->carrier_id();
  if (!carrier_id_opt) {
    return std::unexpected(UndockError::NotDocked);
  }

  const shipnum_t carrier_id = *carrier_id_opt;
  const auto target_frame = resolve_launch_frame(
      effective_ship_orbit(*peek_ship(carrier_id)), orbit_level);
  const double child_mass = child_peek->mass();

  mutate_ship(carrier_id, [&](Ship& carrier) {
    mutate_ship(child_id, [&](Ship& child) {
      carrier.unload_docked_craft(child);
      child.sync_carrier_position(carrier.coordinates(), carrier.land_coords());
      child.undock_into_frame(target_frame);
    });
  });
  sync_carrier_descendants(*peek_ship(child_id));

  // Propagate mass reduction up ancestor carriers
  propagate_ancestor_mass_delta(carrier_id, -child_mass);

  return {};
}

std::expected<void, DockError> EntityManager::moor_ships(shipnum_t ship1_id,
                                                         shipnum_t ship2_id) {
  if (ship1_id == ship2_id) {
    return std::unexpected(DockError::SelfDocking);
  }

  const auto* s1_peek = peek_ship(ship1_id);
  const auto* s2_peek = peek_ship(ship2_id);

  const auto* s1_space = std::get_if<Spaceborne>(&s1_peek->location());
  if (s1_space == nullptr) {
    return std::unexpected(DockError::NotSpaceborne);
  }
  const auto* s2_space = std::get_if<Spaceborne>(&s2_peek->location());
  if (s2_space == nullptr) {
    return std::unexpected(DockError::NotSpaceborne);
  }

  if (s1_space->frame != s2_space->frame) {
    return std::unexpected(DockError::ScopeMismatch);
  }

  mutate_ship(ship1_id, [&](Ship& s1) {
    mutate_ship(ship2_id, [&](Ship& s2) { s1.moor_together(s2); });
  });

  return {};
}

std::expected<void, UndockError>
EntityManager::unmoor_ships(shipnum_t ship_id) {
  const auto* s_peek = peek_ship(ship_id);
  const auto other_id = s_peek->moored_ship_id();
  if (!other_id) {
    return std::unexpected(UndockError::NotDocked);
  }

  mutate_ship(ship_id, [&](Ship& s1) { s1.undock_from_ship(); });
  mutate_ship(*other_id, [&](Ship& s2) {
    if (s2.moored_ship_id() == ship_id) {
      s2.undock_from_ship();
    }
  });

  return {};
}

// SectorMap operations (cached with RAII like other entities)
EntityHandle<SectorMap> EntityManager::get_sectormap(PlanetId id) {
  const auto dirty_key = std::make_pair(id.star(), id.planet());
  return get_entity_impl<SectorMap>(
      this, id, sectormap_cache, sectormap_refcount,
      [this](PlanetId key) {
        const auto& planet = *peek_planet(key);
        return std::optional<SectorMap>(storage_->sectors.load_map(planet));
      },
      [this, dirty_key](SectorMap& sm) {
        if (tracking_mutations_) {
          std::flat_set<Coordinates> saved;
          storage_->sectors.save_map(sm, &saved);
          if (!saved.empty()) {
            auto& tracked = dirty_entities_.sectors[dirty_key];
            tracked.insert(saved.begin(), saved.end());
          }
        } else {
          storage_->sectors.save_map(sm);
        }
      },
      [this](PlanetId key) { release_sectormap(key); });
}

const SectorMap* EntityManager::peek_sectormap(PlanetId id) {
  return peek_entity_impl<SectorMap>(id, sectormap_cache, [this](PlanetId key) {
    const auto& planet = *peek_planet(key);
    return std::optional<SectorMap>(storage_->sectors.load_map(planet));
  });
}

void EntityManager::release_sectormap(PlanetId id) {
  release_entity_impl<SectorMap>(id, sectormap_cache, sectormap_refcount);
}

// News operations (Service Layer)
news_id_t EntityManager::post_news(NewsType type, std::string_view message) {
  return storage_->news.add(type, message);
}

std::vector<NewsItem> EntityManager::get_news_since(NewsType type,
                                                    news_id_t since_id) {
  return storage_->news.get_since(type, since_id);
}

void EntityManager::purge_all_news() {
  storage_->news.purge_all();
}

// Telegram operations (Service Layer)
telegram_id_t EntityManager::post_telegram(player_t player, governor_t governor,
                                           std::string_view message) {
  return storage_->telegrams.add(player, governor, message);
}

std::vector<TelegramItem> EntityManager::get_telegrams(player_t player,
                                                       governor_t governor) {
  return storage_->telegrams.get(player, governor);
}

void EntityManager::delete_telegrams(player_t player, governor_t governor) {
  storage_->telegrams.delete_for_governor(player, governor);
}

bool EntityManager::has_telegrams(player_t player, governor_t governor) {
  return storage_->telegrams.count(player, governor) > 0;
}

void EntityManager::purge_all_telegrams() {
  storage_->telegrams.purge_all();
}

// Transaction implementation
EntityManager::Transaction::Transaction(EntityManager& em)
    : em_(&em), active_(true) {
  em_->storage_->db.begin_transaction();
  ++em_->active_transactions_;
}

EntityManager::Transaction::~Transaction() {
  if (active_) {
    rollback();
  }
}

EntityManager::Transaction::Transaction(Transaction&& other) noexcept
    : em_(other.em_), active_(std::exchange(other.active_, false)) {}

void EntityManager::Transaction::commit() {
  if (active_) {
    em_->storage_->db.commit();
    active_ = false;
    --em_->active_transactions_;
    em_->reclaim_retired_ships();
  }
}

void EntityManager::Transaction::rollback() {
  if (active_) {
    active_ = false;
    --em_->active_transactions_;
    em_->storage_->db.rollback();
    em_->clear_pending_ship_deletions();
    em_->pending_commod_deletions_.clear();
    em_->clear_cache();
  }
}

EntityManager::Transaction EntityManager::begin_transaction() {
  return Transaction(*this);
}

// DeferredWriteScope implementation
EntityManager::DeferredWriteScope::DeferredWriteScope(EntityManager& em)
    : em_(&em), committed_(false),
      uncaught_on_enter_(std::uncaught_exceptions()) {
  em_->deferred_write_depth_++;
}

EntityManager::DeferredWriteScope::~DeferredWriteScope() noexcept(false) {
  if (!committed_) {
    if (std::uncaught_exceptions() > uncaught_on_enter_) {
      rollback();
    } else {
      commit();
    }
  }
}

EntityManager::DeferredWriteScope::DeferredWriteScope(
    DeferredWriteScope&& other) noexcept
    : em_(other.em_), committed_(std::exchange(other.committed_, true)),
      uncaught_on_enter_(other.uncaught_on_enter_) {}

void EntityManager::DeferredWriteScope::commit() {
  if (!committed_) {
    committed_ = true;
    em_->deferred_write_depth_--;
    auto txn = em_->begin_transaction();
    em_->flush_all();
    txn.commit();
  }
}

void EntityManager::DeferredWriteScope::rollback() {
  if (!committed_) {
    committed_ = true;
    em_->deferred_write_depth_--;
    em_->clear_pending_ship_deletions();
    em_->pending_commod_deletions_.clear();
    em_->clear_cache();
  }
}

EntityManager::DeferredWriteScope EntityManager::create_deferred_write_scope() {
  return DeferredWriteScope(*this);
}

void EntityManager::drain_pending_deletions() {
  ensure_no_active_handles(pending_ship_deletions_, ship_refcount, "ship");
  ensure_no_active_handles(pending_commod_deletions_, commod_refcount,
                           "commodity");

  for (shipnum_t num : pending_ship_deletions_) {
    retire_cached_ship(num);
    if (!is_deferred_write()) {
      commit_ship_deletion(num);
    }
  }
  if (!is_deferred_write()) {
    clear_pending_ship_deletions();
  }

  for (commodnum_t id : pending_commod_deletions_) {
    commod_cache.erase(id);
    if (!is_deferred_write()) {
      storage_->commods.delete_commod(id);
      if (tracking_mutations_) {
        dirty_entities_.commods.erase(id);
        dirty_entities_.deleted_commods.insert(id);
      }
    }
  }
  if (!is_deferred_write()) {
    pending_commod_deletions_.clear();
  }
}

// DeletionBarrier implementation
EntityManager::DeletionBarrier::DeletionBarrier(EntityManager& em)
    : em_(&em), uncaught_on_enter_(std::uncaught_exceptions()) {
  if (em_->deletion_barrier_active_) {
    throw std::logic_error(
        "A DeletionBarrier is already active on this EntityManager; nested "
        "barriers are not permitted");
  }
  em_->deletion_barrier_active_ = true;
}

EntityManager::DeletionBarrier::~DeletionBarrier() noexcept(false) {
  if (em_) {
    em_->deletion_barrier_active_ = false;
    if (std::uncaught_exceptions() > uncaught_on_enter_) {
      em_->clear_pending_ship_deletions();
      em_->pending_commod_deletions_.clear();
    } else {
      em_->drain_pending_deletions();
    }
  }
}

EntityManager::DeletionBarrier::DeletionBarrier(
    DeletionBarrier&& other) noexcept
    : em_(std::exchange(other.em_, nullptr)),
      uncaught_on_enter_(other.uncaught_on_enter_) {}

EntityManager::DeletionBarrier EntityManager::create_deletion_barrier() {
  return DeletionBarrier(*this);
}

std::optional<UniverseCoordinates>
EntityManager::resolve_mirror_target_coordinates(
    const SpaceMirrorShip& mirror) {
  switch (mirror.aimed_level()) {
    case ScopeLevel::LEVEL_STAR:
      if (!mirror.aimed_star()) return std::nullopt;
      return peek_star(*mirror.aimed_star())->coordinates();
    case ScopeLevel::LEVEL_PLAN: {
      const auto star_opt = mirror.aimed_star();
      const auto planet_opt = mirror.aimed_planet();
      if (!star_opt || !planet_opt) return std::nullopt;
      const auto& star = *peek_star(*star_opt);
      const auto& planet = *peek_planet(*star_opt, *planet_opt);
      return planet.absolute_coordinates(star);
    }
    case ScopeLevel::LEVEL_SHIP: {
      if (!mirror.aimed_ship()) return std::nullopt;
      const auto& target_ship = *peek_ship(*mirror.aimed_ship());
      if (!target_ship.alive()) return std::nullopt;
      return target_ship.coordinates();
    }
    case ScopeLevel::LEVEL_UNIV:
      return std::nullopt;
  }
}

compass_octant_t
EntityManager::resolve_mirror_aim_direction(const SpaceMirrorShip& mirror) {
  const auto target_coords = resolve_mirror_target_coordinates(mirror);
  if (!target_coords) {
    return compass_octant_t{0};
  }
  return mirror.aim_direction(*target_coords);
}
