// SPDX-License-Identifier: Apache-2.0

/// \file entity_manager.cppm
/// \brief EntityManager service and RAII entity handles.

export module gb.services:services;

import dallib;
import gb.entities;
import std;

export using ::ReadOnlyError;

// Exception thrown when an entity is not found in the database
// This represents a programming error or data corruption, not an expected
// condition
export class EntityNotFoundError : public std::runtime_error {
public:
  explicit EntityNotFoundError(const std::string& msg)
      : std::runtime_error(msg) {}
};

// Exception thrown when an entity deletion is attempted without an active
// DeletionBarrier
export class DeletionBarrierRequiredError : public std::logic_error {
public:
  explicit DeletionBarrierRequiredError(const std::string& msg)
      : std::logic_error(msg) {}
};

// Exception thrown when attempting to delete an entity that still has active
// handles
export class EntityInUseError : public std::logic_error {
public:
  explicit EntityInUseError(const std::string& msg) : std::logic_error(msg) {}
};

/// \brief Errors that can occur during ship docking or mooring operations.
export enum class DockError : std::uint8_t {
  ShipNotFound,
  SelfDocking,
  NotSpaceborne,
  ScopeMismatch,
  CarrierFull,
  CycleDetected,
};

/// \brief Errors that can occur during ship undocking or unmooring operations.
export enum class UndockError : std::uint8_t {
  ShipNotFound,
  NotDocked,
  CarrierNotFound,
};

/// \brief Effective physical orbital frame of a ship after resolving any
/// enclosing carrier hierarchy (`LEVEL_UNIV`, `LEVEL_STAR`, or `LEVEL_PLAN`).
export struct ShipOrbit {
  ScopeLevel level{ScopeLevel::LEVEL_UNIV};
  starnum_t snum{0};
  planetnum_t pnum{0};

  /// Returns the enclosing star system ID (`LEVEL_STAR` or `LEVEL_PLAN`), or
  /// `std::nullopt` in deep space (`LEVEL_UNIV`).
  [[nodiscard]] constexpr std::optional<starnum_t>
  enclosing_star() const noexcept {
    return (level == ScopeLevel::LEVEL_UNIV) ? std::nullopt
                                             : std::optional<starnum_t>{snum};
  }

  constexpr bool operator==(const ShipOrbit&) const noexcept = default;
};

namespace entity_return_detail {

template <typename T>
struct IsSafeEntityReturn;

template <typename T>
constexpr bool check_safe_entity_return() noexcept {
  if constexpr (std::is_void_v<T>) {
    return true;
  } else if constexpr (std::is_reference_v<T>) {
    return false;
  } else {
    return IsSafeEntityReturn<std::remove_cv_t<T>>::value;
  }
}

// Require an iterator tag or reference-returning dereference so scalar wrappers
// that expose value_type, difference_type, unary operator*, and operator++
// (ID, Bounded, Modular) are not misclassified as iterators.
template <typename T>
concept IteratorLike =
    std::input_or_output_iterator<T> &&
    (requires { typename T::iterator_category; } ||
     requires { typename T::iterator_concept; } ||
     std::is_reference_v<std::iter_reference_t<T>>);

template <typename T>
struct IsSafeEntityReturn
    : std::bool_constant<!std::is_pointer_v<T> && !std::ranges::view<T> &&
                         !std::ranges::borrowed_range<T> && !IteratorLike<T>> {
};

template <typename CharT, typename Traits>
struct IsSafeEntityReturn<std::basic_string_view<CharT, Traits>>
    : std::false_type {};

template <typename T, std::size_t Extent>
struct IsSafeEntityReturn<std::span<T, Extent>> : std::false_type {};

template <typename T>
struct IsSafeEntityReturn<std::reference_wrapper<T>> : std::false_type {};

// Specialize std::optional explicitly so C++26 range/view support for optional
// does not reject owning values like std::optional<int>, while still rejecting
// std::optional<const T&>, std::optional<T*>, and std::optional<string_view>.
template <typename T>
struct IsSafeEntityReturn<std::optional<T>>
    : std::bool_constant<check_safe_entity_return<T>()> {};

template <typename T, typename E>
struct IsSafeEntityReturn<std::expected<T, E>>
    : std::bool_constant<check_safe_entity_return<T>() &&
                         check_safe_entity_return<E>()> {};

template <typename First, typename Second>
struct IsSafeEntityReturn<std::pair<First, Second>>
    : std::bool_constant<check_safe_entity_return<First>() &&
                         check_safe_entity_return<Second>()> {};

template <typename... Ts>
struct IsSafeEntityReturn<std::tuple<Ts...>>
    : std::bool_constant<(check_safe_entity_return<Ts>() && ...)> {};

template <typename... Ts>
struct IsSafeEntityReturn<std::variant<Ts...>>
    : std::bool_constant<(check_safe_entity_return<Ts>() && ...)> {};

template <typename T, std::size_t N>
struct IsSafeEntityReturn<std::array<T, N>>
    : std::bool_constant<check_safe_entity_return<T>()> {};

template <typename T, typename Alloc>
struct IsSafeEntityReturn<std::vector<T, Alloc>>
    : std::bool_constant<check_safe_entity_return<T>()> {};

}  // namespace entity_return_detail

/// \brief Concept satisfied by `with_*` / `mutate_*` callback return types
/// that do not directly borrow into a cached entity (forbidding references,
/// raw pointers, `std::reference_wrapper`, views, borrowed ranges, iterators,
/// and standard wrappers/containers carrying them).
export template <typename R>
concept SafeEntityReturn = entity_return_detail::check_safe_entity_return<R>();

/// \brief Concept satisfied by a callback invocable with `Args...` whose
/// return type satisfies `SafeEntityReturn`.
export template <typename Fn, typename... Args>
concept SafeEntityCallback =
    std::invocable<Fn, Args...> &&
    SafeEntityReturn<std::invoke_result_t<Fn, Args...>>;

// Forward declaration
export class EntityManager;

// RAII wrapper for entities - auto-saves on destruction if modified
export template <typename T>
class EntityHandle {
  EntityManager* manager;
  T* entity;
  std::function<void(T&)> save_fn;
  std::function<void()> release_fn;
  bool dirty = false;
  int uncaught_on_enter_ = std::uncaught_exceptions();

  void require_entity(std::string_view op) const {
    if (!entity) {
      throw std::logic_error(std::format(
          "EntityHandle::{}: dereferenced null or moved-from handle", op));
    }
  }

  void reset() {
    if (!entity) return;
    T* ent = std::exchange(entity, nullptr);
    const bool unwinding = std::uncaught_exceptions() > uncaught_on_enter_;
    const bool should_save = std::exchange(dirty, false) && !unwinding;
    const auto save = std::exchange(save_fn, {});
    struct ReleaseGuard {
      std::function<void()> fn;
      ~ReleaseGuard() noexcept(false) {
        if (fn) fn();
      }
    } guard{std::exchange(release_fn, {})};
    if (should_save) {
      save(*ent);
    }
  }

public:
  EntityHandle(EntityManager* mgr, T* ent, std::function<void(T&)> save,
               std::function<void()> release = {}, bool initial_dirty = false)
      : manager(mgr), entity(ent), save_fn(std::move(save)),
        release_fn(std::move(release)), dirty(ent != nullptr && initial_dirty),
        uncaught_on_enter_(std::uncaught_exceptions()) {}

  ~EntityHandle() noexcept(false) {
    reset();
  }

  // Delete copy, allow move with proper nulling of moved-from source
  EntityHandle(const EntityHandle&) = delete (
      "EntityHandle is an exclusive move-only RAII lock; use std::move "
      "or peek_*");
  EntityHandle& operator=(const EntityHandle&) = delete (
      "EntityHandle is an exclusive move-only RAII lock; use std::move "
      "or peek_*");
  EntityHandle(EntityHandle&& other) noexcept
      : manager(other.manager), entity(std::exchange(other.entity, nullptr)),
        save_fn(std::move(other.save_fn)),
        release_fn(std::move(other.release_fn)),
        dirty(std::exchange(other.dirty, false)),
        uncaught_on_enter_(other.uncaught_on_enter_) {}
  EntityHandle& operator=(EntityHandle&& other) {
    if (this != &other) {
      reset();
      manager = other.manager;
      entity = std::exchange(other.entity, nullptr);
      save_fn = std::move(other.save_fn);
      release_fn = std::move(other.release_fn);
      dirty = std::exchange(other.dirty, false);
      uncaught_on_enter_ = other.uncaught_on_enter_;
    }
    return *this;
  }

  // Non-const access marks entity as dirty
  T& operator*() [[clang::lifetimebound]] {
    require_entity("operator*");
    dirty = true;
    return *entity;
  }
  const T& operator*() const [[clang::lifetimebound]] {
    require_entity("operator*");
    return *entity;
  }

  T* operator->() [[clang::lifetimebound]] {
    require_entity("operator->");
    dirty = true;
    return entity;
  }
  const T* operator->() const [[clang::lifetimebound]] {
    require_entity("operator->");
    return entity;
  }

  T* get() [[clang::lifetimebound]] {
    if (entity) {
      dirty = true;
    }
    return entity;
  }
  [[nodiscard]] const T* get() const [[clang::lifetimebound]] {
    return entity;
  }

  // Explicit non-null check (doesn't mark dirty)
  [[nodiscard]] explicit operator bool() const noexcept {
    return entity != nullptr;
  }

  // Explicit read-only access (doesn't mark dirty)
  [[nodiscard]] const T& read() const [[clang::lifetimebound]] {
    require_entity("read");
    return *entity;
  }

  // Force save without waiting for destructor
  void save() {
    if (dirty) {
      save_fn(*entity);
      dirty = false;
    }
  }
};

export template <typename Entity>
struct EntityListTraits;

export class CommodList;
export class ShipList;

/// Last-known contact fields captured from a ship before deletion so JSON delta
/// rendering can filter deleted-ship tombstones under the same fog-of-war rules
/// used for live ships.
export struct ShipContactSnapshot {
  player_t owner{0};
  ScopeLevel level{ScopeLevel::LEVEL_UNIV};
  starnum_t snum{0};
  planetnum_t pnum{0};
  ShipType type{ShipType::STYPE_POD};
  bool landed{false};

  [[nodiscard]] static ShipContactSnapshot
  from_ship(const Ship& ship) noexcept {
    const ScopeLevel orbit_level = ship.whatorbits();
    const bool has_star = (orbit_level == ScopeLevel::LEVEL_STAR ||
                           orbit_level == ScopeLevel::LEVEL_PLAN);
    return ShipContactSnapshot{
        .owner = ship.owner(),
        .level = orbit_level,
        .snum = has_star ? ship.storbits() : starnum_t{0},
        .pnum = (orbit_level == ScopeLevel::LEVEL_PLAN) ? ship.pnumorbits()
                                                        : planetnum_t{0},
        .type = ship.type(),
        .landed = std::holds_alternative<Landed>(ship.location()),
    };
  }

  constexpr bool
  operator==(const ShipContactSnapshot&) const noexcept = default;
};

export struct DirtyEntitySet {
  std::flat_set<starnum_t> stars;
  std::flat_set<std::pair<starnum_t, planetnum_t>> planets;
  std::flat_map<std::pair<starnum_t, planetnum_t>, std::flat_set<Coordinates>>
      sectors;
  std::flat_set<shipnum_t> ships;
  std::flat_map<shipnum_t, ShipContactSnapshot> deleted_ships;
  std::flat_set<player_t> races;
  std::flat_set<player_t> blocks;
  std::flat_set<commodnum_t> commods;
  std::flat_set<commodnum_t> deleted_commods;
  bool universe_dirty = false;
  bool server_state_dirty = false;

  void clear() noexcept {
    stars.clear();
    planets.clear();
    sectors.clear();
    ships.clear();
    deleted_ships.clear();
    races.clear();
    blocks.clear();
    commods.clear();
    deleted_commods.clear();
    universe_dirty = false;
    server_state_dirty = false;
  }
};

// Entity manager with caching and lifecycle management
export class EntityManager {
  friend class DeferredWriteScope;
  friend class CommodList;
  friend class ShipList;
  template <typename Entity>
  friend struct EntityListTraits;

  struct Storage;
  std::unique_ptr<Storage> storage_;

  // In-memory cache (only one copy of each entity)
  std::unordered_map<player_t, std::unique_ptr<Race>> race_cache;
  std::unordered_map<shipnum_t, std::unique_ptr<Ship>> ship_cache;
  std::unordered_map<PlanetId, std::unique_ptr<Planet>> planet_cache;
  std::unordered_map<starnum_t, std::unique_ptr<Star>> star_cache;
  std::unordered_map<PlanetId, std::unique_ptr<SectorMap>> sectormap_cache;
  std::unordered_map<commodnum_t, std::unique_ptr<Commod>> commod_cache;
  std::unordered_map<player_t, std::unique_ptr<Block>> block_cache;
  std::unordered_map<player_t, std::unique_ptr<Power>> power_cache;
  std::unordered_map<ShipType, std::unique_ptr<ShipExam>> ship_exam_cache;
  std::unique_ptr<Universe> global_universe_cache;  // Singleton
  std::unique_ptr<ServerState> server_state_cache;  // Singleton

  // Reference counting for concurrent access
  std::unordered_map<player_t, int> race_refcount;
  std::unordered_map<shipnum_t, int> ship_refcount;
  std::unordered_map<PlanetId, int> planet_refcount;
  std::unordered_map<starnum_t, int> star_refcount;
  std::unordered_map<PlanetId, int> sectormap_refcount;
  std::unordered_map<commodnum_t, int> commod_refcount;
  std::unordered_map<player_t, int> block_refcount;
  std::unordered_map<player_t, int> power_refcount;
  std::unordered_map<ShipType, int> ship_exam_refcount;
  int global_universe_refcount = 0;
  int server_state_refcount = 0;
  int active_transactions_ = 0;
  int deferred_write_depth_ = 0;
  bool deletion_barrier_active_ = false;
  std::vector<shipnum_t> pending_ship_deletions_;
  std::unordered_map<shipnum_t, ShipContactSnapshot> pending_deleted_ships_;
  // Retains evicted Ship instances until all enclosing Transaction and
  // DeferredWriteScope scopes end so in-flight const Ship* reads cannot
  // use-after-free after destroy_ship().
  std::vector<std::unique_ptr<Ship>> retired_ships_;
  std::vector<commodnum_t> pending_commod_deletions_;
  bool tracking_mutations_{false};
  DirtyEntitySet dirty_entities_;

  // Internal handle access (used by mutate_* methods, EntityList, and
  // DeferredWriteScope) Throws EntityNotFoundError if entity not found
  [[nodiscard]] EntityHandle<Race> get_race(player_t player);
  [[nodiscard]] EntityHandle<Ship> get_ship(shipnum_t num);
  [[nodiscard]] EntityHandle<Planet> get_planet(PlanetId id);
  [[nodiscard]] EntityHandle<Star> get_star(starnum_t num);
  [[nodiscard]] EntityHandle<Commod> get_commod(commodnum_t id);
  [[nodiscard]] EntityHandle<Block> get_block(player_t id);
  [[nodiscard]] EntityHandle<Power> get_power(player_t id);
  [[nodiscard]] EntityHandle<Universe> get_universe();
  [[nodiscard]] EntityHandle<ServerState> get_server_state();
  [[nodiscard]] EntityHandle<ShipExam> get_ship_exam(ShipType ship_type);
  [[nodiscard]] EntityHandle<SectorMap> get_sectormap(PlanetId id);

public:
  explicit EntityManager(Database& database);
  ~EntityManager();
  EntityManager(const EntityManager&) = delete (
      "EntityManager owns entity caches and DB handles; pass by reference");
  EntityManager& operator=(const EntityManager&) = delete (
      "EntityManager owns entity caches and DB handles; pass by reference");

  // Non-throwing read-only lookups for untrusted user-supplied IDs or sparse
  // scans. Returns std::nullopt when absent (and for find_ship/find_commod,
  // when queued for deletion). Parse and SQLite errors still propagate.
  [[nodiscard]] std::optional<const Race&> find_race(player_t player)
      [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Ship&> find_ship(shipnum_t num)
      [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Star&> find_star(starnum_t num)
      [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Commod&> find_commod(commodnum_t id)
      [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Block&> find_block(player_t id)
      [[clang::lifetimebound]];
  [[nodiscard]] std::optional<const Power&> find_power(player_t id)
      [[clang::lifetimebound]];

  // Direct access for read-only operations (no RAII overhead)
  // Throws EntityNotFoundError if entity not found
  const Race* peek_race(player_t player);
  const Ship* peek_ship(shipnum_t num);
  const Planet* peek_planet(PlanetId id);
  const Planet* peek_planet(starnum_t star, planetnum_t pnum) {
    return peek_planet(PlanetId{star, pnum});
  }
  const Star* peek_star(starnum_t num);
  const Commod* peek_commod(commodnum_t id);
  const Block* peek_block(player_t id);
  const Power* peek_power(player_t id);
  const Universe* peek_universe();
  [[nodiscard]] int count_non_asteroid_planets();
  const ServerState* peek_server_state();
  const ShipExam* peek_ship_exam(ShipType ship_type);
  const SectorMap* peek_sectormap(PlanetId id);
  const SectorMap* peek_sectormap(starnum_t star, planetnum_t pnum) {
    return peek_sectormap(PlanetId{star, pnum});
  }

  // Scoped read-only access methods (with_* monadic helpers)
  template <SafeEntityCallback<const Race&> Fn>
  decltype(auto) with_race(player_t player, Fn&& fn) {
    const auto* race = peek_race(player);
    return std::forward<Fn>(fn)(*race);
  }

  template <SafeEntityCallback<const Ship&> Fn>
  decltype(auto) with_ship(shipnum_t num, Fn&& fn) {
    const auto* ship = peek_ship(num);
    return std::forward<Fn>(fn)(*ship);
  }

  template <SafeEntityCallback<const Planet&> Fn>
  decltype(auto) with_planet(PlanetId id, Fn&& fn) {
    const auto* planet = peek_planet(id);
    return std::forward<Fn>(fn)(*planet);
  }

  template <SafeEntityCallback<const Planet&> Fn>
  decltype(auto) with_planet(starnum_t star, planetnum_t pnum, Fn&& fn) {
    return with_planet(PlanetId{star, pnum}, std::forward<Fn>(fn));
  }

  template <SafeEntityCallback<const Star&> Fn>
  decltype(auto) with_star(starnum_t num, Fn&& fn) {
    const auto* star = peek_star(num);
    return std::forward<Fn>(fn)(*star);
  }

  template <SafeEntityCallback<const SectorMap&> Fn>
  decltype(auto) with_sectormap(PlanetId id, Fn&& fn) {
    const auto* smap = peek_sectormap(id);
    return std::forward<Fn>(fn)(*smap);
  }

  template <SafeEntityCallback<const SectorMap&> Fn>
  decltype(auto) with_sectormap(starnum_t star, planetnum_t pnum, Fn&& fn) {
    return with_sectormap(PlanetId{star, pnum}, std::forward<Fn>(fn));
  }

  template <SafeEntityCallback<const Planet&, const SectorMap&> Fn>
  decltype(auto) with_planet_and_sectors(PlanetId id, Fn&& fn) {
    const auto* planet = peek_planet(id);
    const auto* smap = peek_sectormap(id);
    return std::forward<Fn>(fn)(*planet, *smap);
  }

  template <SafeEntityCallback<const Planet&, const SectorMap&> Fn>
  decltype(auto) with_planet_and_sectors(starnum_t star, planetnum_t pnum,
                                         Fn&& fn) {
    return with_planet_and_sectors(PlanetId{star, pnum}, std::forward<Fn>(fn));
  }

  template <SafeEntityCallback<const Universe&> Fn>
  decltype(auto) with_universe(Fn&& fn) {
    const auto* u = peek_universe();
    return std::forward<Fn>(fn)(*u);
  }

  template <SafeEntityCallback<const ServerState&> Fn>
  decltype(auto) with_server_state(Fn&& fn) {
    const auto* ss = peek_server_state();
    return std::forward<Fn>(fn)(*ss);
  }

  template <SafeEntityCallback<const ShipExam&> Fn>
  decltype(auto) with_ship_exam(ShipType ship_type, Fn&& fn) {
    const auto* exam = peek_ship_exam(ship_type);
    return std::forward<Fn>(fn)(*exam);
  }

  template <SafeEntityCallback<const Commod&> Fn>
  decltype(auto) with_commod(commodnum_t id, Fn&& fn) {
    const auto* commod = peek_commod(id);
    return std::forward<Fn>(fn)(*commod);
  }

  template <SafeEntityCallback<const Block&> Fn>
  decltype(auto) with_block(player_t id, Fn&& fn) {
    const auto* b = peek_block(id);
    return std::forward<Fn>(fn)(*b);
  }

  template <SafeEntityCallback<const Power&> Fn>
  decltype(auto) with_power(player_t id, Fn&& fn) {
    const auto* p = peek_power(id);
    return std::forward<Fn>(fn)(*p);
  }

  // Scoped mutating access methods (mutate_* monadic helpers)
  template <SafeEntityCallback<Race&> Fn>
  decltype(auto) mutate_race(player_t player, Fn&& fn) {
    auto handle = get_race(player);
    return std::forward<Fn>(fn)(*handle);
  }

  template <SafeEntityCallback<Ship&> Fn>
  decltype(auto) mutate_ship(shipnum_t num, Fn&& fn) {
    auto handle = get_ship(num);
    return std::forward<Fn>(fn)(*handle);
  }

  template <typename Subclass, SafeEntityCallback<Subclass&> Fn>
  bool mutate_as(shipnum_t num, Fn&& fn) {
    auto handle = get_ship(num);
    if (handle.read().as<Subclass>() == nullptr) {
      return false;
    }
    std::forward<Fn>(fn)(*handle->as<Subclass>());
    return true;
  }

  template <typename Subclass, SafeEntityCallback<const Subclass&> Fn>
  bool peek_as(shipnum_t num, Fn&& fn) {
    const auto* ship = peek_ship(num);
    if (const auto* typed = ship->as<Subclass>()) {
      std::forward<Fn>(fn)(*typed);
      return true;
    }
    return false;
  }

  template <SafeEntityCallback<Planet&> Fn>
  decltype(auto) mutate_planet(PlanetId id, Fn&& fn) {
    auto handle = get_planet(id);
    return std::forward<Fn>(fn)(*handle);
  }

  template <SafeEntityCallback<Planet&> Fn>
  decltype(auto) mutate_planet(starnum_t star, planetnum_t pnum, Fn&& fn) {
    return mutate_planet(PlanetId{star, pnum}, std::forward<Fn>(fn));
  }

  template <SafeEntityCallback<Star&> Fn>
  decltype(auto) mutate_star(starnum_t num, Fn&& fn) {
    auto handle = get_star(num);
    return std::forward<Fn>(fn)(*handle);
  }

  template <SafeEntityCallback<SectorMap&> Fn>
  decltype(auto) mutate_sectormap(PlanetId id, Fn&& fn) {
    auto handle = get_sectormap(id);
    return std::forward<Fn>(fn)(*handle);
  }

  template <SafeEntityCallback<SectorMap&> Fn>
  decltype(auto) mutate_sectormap(starnum_t star, planetnum_t pnum, Fn&& fn) {
    return mutate_sectormap(PlanetId{star, pnum}, std::forward<Fn>(fn));
  }

  template <SafeEntityCallback<Planet&, SectorMap&> Fn>
  decltype(auto) mutate_planet_and_sectors(PlanetId id, Fn&& fn) {
    auto planet_handle = get_planet(id);
    auto smap_handle = get_sectormap(id);
    return std::forward<Fn>(fn)(*planet_handle, *smap_handle);
  }

  template <SafeEntityCallback<Planet&, SectorMap&> Fn>
  decltype(auto) mutate_planet_and_sectors(starnum_t star, planetnum_t pnum,
                                           Fn&& fn) {
    return mutate_planet_and_sectors(PlanetId{star, pnum},
                                     std::forward<Fn>(fn));
  }

  template <SafeEntityCallback<Commod&> Fn>
  decltype(auto) mutate_commod(commodnum_t id, Fn&& fn) {
    auto handle = get_commod(id);
    return std::forward<Fn>(fn)(*handle);
  }

  template <SafeEntityCallback<Block&> Fn>
  decltype(auto) mutate_block(player_t id, Fn&& fn) {
    auto handle = get_block(id);
    return std::forward<Fn>(fn)(*handle);
  }

  template <SafeEntityCallback<Power&> Fn>
  decltype(auto) mutate_power(player_t id, Fn&& fn) {
    auto handle = get_power(id);
    return std::forward<Fn>(fn)(*handle);
  }

  template <SafeEntityCallback<Universe&> Fn>
  decltype(auto) mutate_universe(Fn&& fn) {
    auto handle = get_universe();
    return std::forward<Fn>(fn)(*handle);
  }

  template <SafeEntityCallback<ServerState&> Fn>
  decltype(auto) mutate_server_state(Fn&& fn) {
    auto handle = get_server_state();
    return std::forward<Fn>(fn)(*handle);
  }

  template <SafeEntityCallback<ShipExam&> Fn>
  decltype(auto) mutate_ship_exam(ShipType ship_type, Fn&& fn) {
    auto handle = get_ship_exam(ship_type);
    return std::forward<Fn>(fn)(*handle);
  }

  // Create new entities
  EntityHandle<Race> create_race(const Race& race = {});
  EntityHandle<Star> create_star(const Star& star);
  EntityHandle<Planet> create_planet(Planet planet, SectorMap smap,
                                     std::string_view planet_name = {});
  void seed_universe(const Universe& universe);
  bool seed_ship_exams(const std::string& path);
  EntityHandle<Ship> create_ship(std::unique_ptr<Ship> ship);
  EntityHandle<Ship> create_ship(std::unique_ptr<SimulatedShip>) = delete (
      "SimulatedShip is a transient simulation clone and cannot be persisted");
  EntityHandle<Ship> create_ship(ShipType type, player_t owner = 1);
  void delete_ship(shipnum_t num);
  EntityHandle<Commod> create_commod(player_t owner, governor_t governor,
                                     CommodType type, resource_t amount,
                                     PlanetTarget origin);
  void delete_commod(commodnum_t id);
  commodnum_t next_available_commod_id();
  shipnum_t next_available_ship_number();
  starnum_t next_available_star_id();
  /// Returns the next monotonic 1-based player ID; throws std::overflow_error
  /// if the player_t range is exhausted.
  [[nodiscard]] player_t next_available_player_id();

  // Count and ID boundary methods (for queries and iteration)
  commodnum_t max_commod_id();
  player_t max_race_player();
  starnum_t num_stars();
  starnum_t max_star_id();
  shipnum_t num_ships();
  player_t max_block_id();
  player_t max_power_id();

  // Ship spatial query operations
  [[nodiscard]] std::vector<shipnum_t> ships_in_star_system(starnum_t star_id);
  [[nodiscard]] std::vector<shipnum_t> ships_in_star(starnum_t star_id);
  [[nodiscard]] std::vector<shipnum_t> ships_on_planet(starnum_t star_id,
                                                       planetnum_t planet_id);
  [[nodiscard]] std::vector<shipnum_t> ships_in_hangar(shipnum_t carrier_id);
  [[nodiscard]] std::vector<shipnum_t> ships_by_owner(player_t owner_id);
  [[nodiscard]] std::vector<shipnum_t> ships_at_scope(ScopeLevel scope);
  [[nodiscard]] std::vector<shipnum_t> ships_alive();
  [[nodiscard]] std::vector<shipnum_t> ships_all();
  [[nodiscard]] std::vector<commodnum_t> commods_all();

  // Business logic operations (service layer)
  std::optional<player_t> find_player_by_name(std::string_view name);
  void transfer_ship_ownership(Ship& ship, player_t new_owner,
                               governor_t new_gov);
  void destroy_ship(Ship& ship);
  [[nodiscard]] std::optional<UniverseCoordinates>
  resolve_mirror_target_coordinates(const SpaceMirrorShip& mirror);
  [[nodiscard]] compass_octant_t
  resolve_mirror_aim_direction(const SpaceMirrorShip& mirror);

  // Docking & Mooring operations (service layer)
  [[nodiscard]] std::vector<shipnum_t> ancestor_carriers(shipnum_t ship_id);
  [[nodiscard]] ShipOrbit effective_ship_orbit(const Ship& ship);
  void sync_carrier_descendants(const Ship& carrier);
  void propagate_ancestor_mass_delta(shipnum_t direct_carrier_id,
                                     double delta_mass);
  void propagate_carried_mass_delta(const Ship& ship, double delta_mass);
  [[nodiscard]] std::expected<void, DockError>
  dock_carrier(shipnum_t child_id, shipnum_t carrier_id);
  [[nodiscard]] std::expected<void, UndockError>
  undock_carrier(shipnum_t child_id,
                 ScopeLevel orbit_level = ScopeLevel::LEVEL_PLAN);
  [[nodiscard]] std::expected<void, DockError> moor_ships(shipnum_t ship1_id,
                                                          shipnum_t ship2_id);
  [[nodiscard]] std::expected<void, UndockError>
  unmoor_ships(shipnum_t ship_id);

  // News operations (service layer)
  news_id_t post_news(NewsType type, std::string_view message);
  std::vector<NewsItem> get_news_since(NewsType type,
                                       news_id_t since_id = news_id_t{0});
  void purge_all_news();

  // Telegram operations (service layer)
  telegram_id_t post_telegram(player_t player, governor_t governor,
                              std::string_view message);
  std::vector<TelegramItem> get_telegrams(player_t player, governor_t governor);
  void delete_telegrams(player_t player, governor_t governor);
  bool has_telegrams(player_t player, governor_t governor);
  void purge_all_telegrams();

  // Flush all dirty entities to database
  void flush_all();

  // Run database maintenance after turn processing
  void optimize();

  // Clear cache (for testing or after turn processing)
  void clear_cache();

  [[nodiscard]] bool is_deferred_write() const noexcept {
    return deferred_write_depth_ > 0;
  }
  [[nodiscard]] std::size_t retired_ship_count() const noexcept {
    return retired_ships_.size();
  }

  void begin_mutation_tracking() noexcept {
    tracking_mutations_ = true;
    dirty_entities_.clear();
  }
  void stop_mutation_tracking() noexcept {
    tracking_mutations_ = false;
  }
  void clear_dirty_entities() noexcept {
    dirty_entities_.clear();
  }
  [[nodiscard]] DirtyEntitySet take_dirty_entities() noexcept {
    return std::exchange(dirty_entities_, DirtyEntitySet{});
  }
  [[nodiscard]] bool is_tracking_mutations() const noexcept {
    return tracking_mutations_;
  }

  // Transaction Unit of Work for atomic commands
  class Transaction {
    EntityManager* em_{nullptr};
    bool active_{false};

  public:
    explicit Transaction(EntityManager& em);
    ~Transaction();

    Transaction(const Transaction&) = delete (
        "Transaction is an exclusive move-only RAII SQLite transaction guard");
    Transaction& operator=(const Transaction&) = delete (
        "Transaction is an exclusive move-only RAII SQLite transaction guard");
    Transaction(Transaction&& other) noexcept;
    Transaction& operator=(Transaction&&) = delete (
        "Transaction cannot be move-assigned while active; nest scopes "
        "lexically");

    void commit();
    void rollback();
    [[nodiscard]] bool is_active() const noexcept {
      return active_;
    }
  };

  [[nodiscard]] Transaction begin_transaction();

  // DeferredWriteScope RAII guard for batching turn writes
  class DeferredWriteScope {
    EntityManager* em_{nullptr};
    bool committed_{false};
    int uncaught_on_enter_{0};

  public:
    explicit DeferredWriteScope(EntityManager& em);
    ~DeferredWriteScope() noexcept(false);

    DeferredWriteScope(const DeferredWriteScope&) = delete (
        "DeferredWriteScope is an exclusive move-only RAII batch guard");
    DeferredWriteScope& operator=(const DeferredWriteScope&) = delete (
        "DeferredWriteScope is an exclusive move-only RAII batch guard");
    DeferredWriteScope(DeferredWriteScope&& other) noexcept;
    DeferredWriteScope& operator=(DeferredWriteScope&&) = delete (
        "DeferredWriteScope cannot be move-assigned while active; nest scopes "
        "lexically");

    void commit();
    void rollback();
    [[nodiscard]] bool is_committed() const noexcept {
      return committed_;
    }
  };

  [[nodiscard]] DeferredWriteScope create_deferred_write_scope();

  // DeletionBarrier RAII guard for safely deferring entity deletions
  class DeletionBarrier {
    EntityManager* em_{nullptr};
    int uncaught_on_enter_{0};

  public:
    explicit DeletionBarrier(EntityManager& em);
    ~DeletionBarrier() noexcept(false);

    DeletionBarrier(const DeletionBarrier&) = delete (
        "DeletionBarrier is an exclusive move-only RAII deletion guard");
    DeletionBarrier& operator=(const DeletionBarrier&) = delete (
        "DeletionBarrier is an exclusive move-only RAII deletion guard");
    DeletionBarrier(DeletionBarrier&& other) noexcept;
    DeletionBarrier& operator=(DeletionBarrier&&) = delete (
        "DeletionBarrier cannot be move-assigned while active; nest scopes "
        "lexically");
  };

  [[nodiscard]] DeletionBarrier create_deletion_barrier();
  [[nodiscard]] bool is_deletion_barrier_active() const noexcept {
    return deletion_barrier_active_;
  }

  // ReadOnlyScope RAII guard blocking all service and DAL mutations
  class ReadOnlyScope {
    EntityManager* em_{nullptr};

  public:
    explicit ReadOnlyScope(EntityManager& em) noexcept;
    ~ReadOnlyScope() noexcept;
    ReadOnlyScope(const ReadOnlyScope&) =
        delete ("ReadOnlyScope is a non-copyable RAII scope guard");
    ReadOnlyScope& operator=(const ReadOnlyScope&) =
        delete ("ReadOnlyScope is a non-copyable RAII scope guard");
    ReadOnlyScope(ReadOnlyScope&& other) noexcept;
    ReadOnlyScope& operator=(ReadOnlyScope&&) = delete (
        "ReadOnlyScope cannot be move-assigned while active; nest "
        "scopes lexically");
  };

  [[nodiscard]] ReadOnlyScope create_read_only_scope() noexcept {
    return ReadOnlyScope(*this);
  }
  [[nodiscard]] bool is_read_only() const noexcept;

private:
  // Release methods called by EntityHandle destructor
  void release_race(player_t player);
  void release_ship(shipnum_t num);
  void release_planet(PlanetId id);
  void release_star(starnum_t num);
  void release_commod(commodnum_t id);
  void release_block(player_t id);
  void release_power(player_t id);
  void release_universe();
  void release_server_state();
  void release_sectormap(PlanetId id);
  void release_ship_exam(ShipType ship_type);

  template <typename Pred>
  [[nodiscard]] std::vector<shipnum_t>
  reconcile_ship_query(std::vector<shipnum_t> ids, Pred&& matches) const;
  void commit_ship_deletion(shipnum_t num);
  void retire_cached_ship(shipnum_t num);
  void reclaim_retired_ships() noexcept;
  void clear_pending_ship_deletions() noexcept {
    pending_ship_deletions_.clear();
    pending_deleted_ships_.clear();
  }
  void drain_pending_deletions();
};
