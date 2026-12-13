// SPDX-License-Identifier: Apache-2.0

/// \file entitylists.cppm
/// \brief Entity list iterators for type-safe, RAII-based iteration over game
/// entities.

export module gb.services:entitylists;

import std;

import gb.entities;
import :gameobj;
import :services;

export [[nodiscard]] std::optional<std::pair<player_t, governor_t>>
getracenum(EntityManager&, std::string_view, std::string_view);
export player_t get_player(EntityManager&, const std::string&);

export template <typename Entity>
struct EntityListTraits;

export template <typename Derived>
class ReadonlyFactory {
public:
  template <typename... Args>
  [[nodiscard]] static const Derived readonly(Args&&... args) {
    return Derived(std::forward<Args>(args)...);
  }

protected:
  ReadonlyFactory() = default;
};

export template <>
struct EntityListTraits<Race> {
  using index_type = player_t;

  static index_type count(EntityManager& em) {
    return em.max_race_player();
  }

  static constexpr index_type first_index() {
    return index_type{1};
  }

  static index_type end_index(index_type count) {
    return index_type{count.value + 1};
  }

  static index_type next(index_type current) {
    ++current;
    return current;
  }

  static EntityHandle<Race> get(EntityManager& em, index_type index) {
    return em.get_race(index);
  }

  static const Race* peek(EntityManager& em, index_type index) {
    return em.peek_race(index);
  }

  static bool is_valid(const Race* entity) {
    return entity != nullptr;
  }
};

export template <>
struct EntityListTraits<Star> {
  using index_type = starnum_t;

  static index_type count(EntityManager& em) {
    return em.max_star_id();
  }

  static constexpr index_type first_index() {
    return index_type{1};
  }

  static index_type end_index(index_type count) {
    return index_type{count.value + 1};
  }

  static index_type next(index_type current) {
    ++current;
    return current;
  }

  static EntityHandle<Star> get(EntityManager& em, index_type index) {
    return em.get_star(index);
  }

  static const Star* peek(EntityManager& em, index_type index) {
    return em.peek_star(index);
  }

  static bool is_valid(const Star* entity) {
    return entity != nullptr;
  }
};

export template <>
struct EntityListTraits<Block> {
  using index_type = player_t;

  static index_type count(EntityManager& em) {
    return em.max_block_id();
  }

  static constexpr index_type first_index() {
    return index_type{1};
  }

  static index_type end_index(index_type count) {
    return index_type{count.value + 1};
  }

  static index_type next(index_type current) {
    ++current;
    return current;
  }

  static EntityHandle<Block> get(EntityManager& em, index_type index) {
    return em.get_block(index);
  }

  static const Block* peek(EntityManager& em, index_type index) {
    return em.peek_block(index);
  }

  static bool is_valid(const Block* entity) {
    return entity != nullptr;
  }
};

export template <>
struct EntityListTraits<Power> {
  using index_type = player_t;

  static index_type count(EntityManager& em) {
    return em.max_power_id();
  }

  static constexpr index_type first_index() {
    return index_type{1};
  }

  static index_type end_index(index_type count) {
    return index_type{count.value + 1};
  }

  static index_type next(index_type current) {
    ++current;
    return current;
  }

  static EntityHandle<Power> get(EntityManager& em, index_type index) {
    return em.get_power(index);
  }

  static const Power* peek(EntityManager& em, index_type index) {
    return em.peek_power(index);
  }

  static bool is_valid(const Power* entity) {
    return entity != nullptr;
  }
};

export template <>
struct EntityListTraits<Planet> {
  using primary_key_type = starnum_t;
  using index_type = planetnum_t;

  static constexpr index_type first_index() {
    return index_type{1};
  }

  static index_type end_index(index_type count) {
    return index_type{count.value + 1};
  }

  static index_type next(index_type current) {
    ++current;
    return current;
  }

  static EntityHandle<Planet> get(EntityManager& em, primary_key_type primary,
                                  index_type index) {
    return em.get_planet(primary, index);
  }

  static const Planet* peek(EntityManager& em, primary_key_type primary,
                            index_type index) {
    return em.peek_planet(primary, index);
  }

  static bool is_valid([[maybe_unused]] const Planet* entity) {
    return true;
  }
};

export template <typename Entity, typename Derived>
class SimpleEntityList : public ReadonlyFactory<Derived> {
public:
  using traits_type = EntityListTraits<Entity>;
  using index_type = typename traits_type::index_type;

protected:
  explicit SimpleEntityList(EntityManager& em)
      : em_(&em), count_(traits_type::count(em)) {}

public:
  class Iterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = EntityHandle<Entity>;
    using difference_type = std::ptrdiff_t;

    Iterator(EntityManager* em, index_type current, index_type end)
        : em_(em), current_(current), end_(end) {
      advance_to_valid();
    }

    value_type operator*() {
      return traits_type::get(*em_, current_);
    }

    Iterator& operator++() {
      current_ = traits_type::next(current_);
      advance_to_valid();
      return *this;
    }

    bool operator!=(const Iterator& other) const {
      return current_ != other.current_;
    }

    bool operator==(const Iterator& other) const {
      return current_ == other.current_;
    }

  private:
    void advance_to_valid() {
      while (current_ != end_) {
        try {
          if (traits_type::is_valid(traits_type::peek(*em_, current_))) {
            return;
          }
        } catch (const EntityNotFoundError&) {
          // Entity does not exist at this sparse ID, continue to next
        }
        current_ = traits_type::next(current_);
      }
    }

    EntityManager* em_;
    index_type current_;
    index_type end_;
  };

  class ConstIterator {
  public:
    using iterator_concept = std::forward_iterator_tag;
    using iterator_category = std::forward_iterator_tag;
    using value_type = Entity;
    using difference_type = std::ptrdiff_t;
    using pointer = const Entity*;
    using reference = const Entity&;

    ConstIterator() = default;
    ConstIterator(EntityManager* em, index_type current, index_type end)
        : em_(em), current_(current), end_(end) {
      advance_to_valid();
    }

    const Entity& operator*() const {
      return *traits_type::peek(*em_, current_);
    }

    const Entity* operator->() const {
      return traits_type::peek(*em_, current_);
    }

    ConstIterator& operator++() {
      current_ = traits_type::next(current_);
      advance_to_valid();
      return *this;
    }

    bool operator!=(const ConstIterator& other) const {
      return current_ != other.current_;
    }

    bool operator==(const ConstIterator& other) const {
      return current_ == other.current_;
    }

  private:
    void advance_to_valid() {
      while (current_ != end_) {
        try {
          if (traits_type::is_valid(traits_type::peek(*em_, current_))) {
            return;
          }
        } catch (const EntityNotFoundError&) {
          // Entity does not exist at this sparse ID, continue to next
        }
        current_ = traits_type::next(current_);
      }
    }

    EntityManager* em_;
    index_type current_;
    index_type end_;
  };

  Iterator begin() {
    return {em_, traits_type::first_index(), traits_type::end_index(count_)};
  }

  Iterator end() {
    const auto endIndex = traits_type::end_index(count_);
    return {em_, endIndex, endIndex};
  }

  [[nodiscard]] ConstIterator begin() const {
    return {em_, traits_type::first_index(), traits_type::end_index(count_)};
  }

  [[nodiscard]] ConstIterator end() const {
    const auto endIndex = traits_type::end_index(count_);
    return {em_, endIndex, endIndex};
  }

  [[nodiscard]] ConstIterator cbegin() const {
    return begin();
  }

  [[nodiscard]] ConstIterator cend() const {
    return end();
  }

protected:
  [[nodiscard]] EntityManager& entity_manager() const noexcept {
    return *em_;
  }
  [[nodiscard]] index_type count() const noexcept {
    return count_;
  }

private:
  EntityManager* em_;
  index_type count_;
};

export template <typename Entity, typename Derived>
class CompositeEntityList : public ReadonlyFactory<Derived> {
public:
  using traits_type = EntityListTraits<Entity>;
  using primary_key_type = typename traits_type::primary_key_type;
  using index_type = typename traits_type::index_type;

protected:
  CompositeEntityList(EntityManager& em, primary_key_type primary_key,
                      index_type count)
      : em_(&em), primary_key_(primary_key), count_(count) {}

public:
  class Iterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = EntityHandle<Entity>;
    using difference_type = std::ptrdiff_t;

    Iterator(EntityManager* em, primary_key_type primary_key,
             index_type current, index_type end)
        : em_(em), primary_key_(primary_key), current_(current), end_(end) {}

    value_type operator*() {
      return traits_type::get(*em_, primary_key_, current_);
    }

    Iterator& operator++() {
      current_ = traits_type::next(current_);
      return *this;
    }

    bool operator!=(const Iterator& other) const {
      return current_ != other.current_;
    }

    bool operator==(const Iterator& other) const {
      return current_ == other.current_;
    }

  private:
    EntityManager* em_;
    primary_key_type primary_key_;
    index_type current_;
    index_type end_;
  };

  class ConstIterator {
  public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = Entity;
    using difference_type = std::ptrdiff_t;
    using pointer = const Entity*;
    using reference = const Entity&;

    ConstIterator(EntityManager* em, primary_key_type primary_key,
                  index_type current, index_type end)
        : em_(em), primary_key_(primary_key), current_(current), end_(end) {}

    const Entity& operator*() const {
      return *traits_type::peek(*em_, primary_key_, current_);
    }

    const Entity* operator->() const {
      return traits_type::peek(*em_, primary_key_, current_);
    }

    ConstIterator& operator++() {
      current_ = traits_type::next(current_);
      return *this;
    }

    bool operator!=(const ConstIterator& other) const {
      return current_ != other.current_;
    }

    bool operator==(const ConstIterator& other) const {
      return current_ == other.current_;
    }

  private:
    EntityManager* em_;
    primary_key_type primary_key_;
    index_type current_;
    index_type end_;
  };

  Iterator begin() {
    return {em_, primary_key_, traits_type::first_index(),
            traits_type::end_index(count_)};
  }

  Iterator end() {
    const auto endIndex = traits_type::end_index(count_);
    return {em_, primary_key_, endIndex, endIndex};
  }

  [[nodiscard]] ConstIterator begin() const {
    return {em_, primary_key_, traits_type::first_index(),
            traits_type::end_index(count_)};
  }

  [[nodiscard]] ConstIterator end() const {
    const auto endIndex = traits_type::end_index(count_);
    return {em_, primary_key_, endIndex, endIndex};
  }

  [[nodiscard]] ConstIterator cbegin() const {
    return begin();
  }

  [[nodiscard]] ConstIterator cend() const {
    return end();
  }

protected:
  [[nodiscard]] EntityManager& entity_manager() const noexcept {
    return *em_;
  }
  [[nodiscard]] primary_key_type primary_key() const noexcept {
    return primary_key_;
  }
  [[nodiscard]] index_type count() const noexcept {
    return count_;
  }

private:
  EntityManager* em_;
  primary_key_type primary_key_;
  index_type count_;
};

/**
 * Iterator class for races (1-indexed up to max_race_player).
 * Returns EntityHandle<Race> for RAII auto-save behavior.
 *
 * Skips any race slots that don't exist (sparse iteration).
 */
export class RaceList : public SimpleEntityList<Race, RaceList> {
public:
  using Base = SimpleEntityList<Race, RaceList>;
  using Iterator = typename Base::Iterator;
  using ConstIterator = typename Base::ConstIterator;

  explicit RaceList(EntityManager& em) : Base(em) {}
};

/**
 * Iterator class for stars (1-indexed, 1..max_star_id).
 * Returns EntityHandle<Star> for RAII auto-save behavior.
 */
export class StarList : public SimpleEntityList<Star, StarList> {
public:
  using Base = SimpleEntityList<Star, StarList>;
  using Iterator = typename Base::Iterator;
  using ConstIterator = typename Base::ConstIterator;

  explicit StarList(EntityManager& em) : Base(em) {}

  template <typename URBG = std::mt19937_64>
  [[nodiscard]] static auto shuffle(EntityManager& em, URBG& g) {
    const auto max_star = em.max_star_id();
    std::vector<starnum_t> indices;
    indices.reserve(max_star.value);
    for (starnum_t s = 1; s <= max_star; ++s) {
      try {
        if (em.peek_star(s) != nullptr) {
          indices.push_back(s);
        }
      } catch (const EntityNotFoundError&) {
      }
    }
    std::ranges::shuffle(indices, g);

    return std::views::all(std::move(indices)) |
           std::views::transform(
               [&em](starnum_t s) -> const Star& { return *em.peek_star(s); });
  }

  [[nodiscard]] static auto shuffle(EntityManager& em) {
    return shuffle(em, game_rng());
  }

  template <typename URBG = std::mt19937_64>
  [[nodiscard]] auto shuffle(URBG& g) const {
    return shuffle(this->entity_manager(), g);
  }

  [[nodiscard]] auto shuffle() const {
    return shuffle(this->entity_manager(), game_rng());
  }
};

/**
 * Iterator class for planets of a star (1-indexed, 1..numplanets).
 * Returns EntityHandle<Planet> for RAII auto-save behavior.
 */
export class PlanetList : public CompositeEntityList<Planet, PlanetList> {
public:
  using Base = CompositeEntityList<Planet, PlanetList>;
  using Iterator = typename Base::Iterator;
  using ConstIterator = typename Base::ConstIterator;

  PlanetList(EntityManager& em, starnum_t star, planetnum_t numplanets)
      : Base(em, star, numplanets) {}

  PlanetList(EntityManager& em, starnum_t star, const Star& star_data)
      : Base(em, star, star_data.numplanets()) {}

  PlanetList(EntityManager& em, starnum_t star)
      : Base(em, star, em.peek_star(star)->numplanets()) {}

  template <typename URBG = std::mt19937_64>
  [[nodiscard]] static auto shuffle(EntityManager& em, starnum_t star,
                                    planetnum_t numplanets, URBG& g) {
    std::vector<planetnum_t> indices(
        static_cast<std::size_t>(numplanets.value));
    std::ranges::iota(indices, planetnum_t{1});
    std::ranges::shuffle(indices, g);

    return std::views::all(std::move(indices)) |
           std::views::transform([&em, star](planetnum_t p) -> const Planet& {
             return *em.peek_planet(star, p);
           });
  }

  [[nodiscard]] static auto shuffle(EntityManager& em, starnum_t star,
                                    planetnum_t numplanets) {
    return shuffle(em, star, numplanets, game_rng());
  }

  template <typename URBG = std::mt19937_64>
  [[nodiscard]] static auto shuffle(EntityManager& em, starnum_t star,
                                    const Star& star_data, URBG& g) {
    return shuffle(em, star, star_data.numplanets(), g);
  }

  [[nodiscard]] static auto shuffle(EntityManager& em, starnum_t star,
                                    const Star& star_data) {
    return shuffle(em, star, star_data.numplanets(), game_rng());
  }

  template <typename URBG = std::mt19937_64>
  [[nodiscard]] static auto shuffle(EntityManager& em, starnum_t star,
                                    URBG& g) {
    return shuffle(em, star, em.peek_star(star)->numplanets(), g);
  }

  [[nodiscard]] static auto shuffle(EntityManager& em, starnum_t star) {
    return shuffle(em, star, em.peek_star(star)->numplanets(), game_rng());
  }

  template <typename URBG = std::mt19937_64>
  [[nodiscard]] auto shuffle(URBG& g) const {
    return shuffle(this->entity_manager(), this->primary_key(), this->count(),
                   g);
  }

  [[nodiscard]] auto shuffle() const {
    return shuffle(this->entity_manager(), this->primary_key(), this->count(),
                   game_rng());
  }
};

/**
 * Live-ID iterator class for market commodities.
 * Materializes the live commodity IDs from SQLite (excluding pending
 * deletions) so iteration is O(live lots) even across sparse 64-bit monotonic
 * AUTOINCREMENT IDs. Returns EntityHandle<Commod> for mutable iteration and
 * const Commod& for CommodList::readonly().
 */
export class CommodList : public ReadonlyFactory<CommodList> {
public:
  explicit CommodList(EntityManager& em);

  class Iterator {
  public:
    using iterator_concept = std::input_iterator_tag;
    using iterator_category = std::input_iterator_tag;
    using value_type = EntityHandle<Commod>;
    using difference_type = std::ptrdiff_t;
    using pointer = EntityHandle<Commod>*;
    using reference = EntityHandle<Commod>;

    Iterator(EntityManager& em, std::vector<commodnum_t>::const_iterator it,
             std::vector<commodnum_t>::const_iterator end);

    Iterator& operator++();
    [[nodiscard]] EntityHandle<Commod> operator*() const;
    [[nodiscard]] bool operator==(const Iterator& other) const noexcept;

  private:
    void advance_to_valid();

    EntityManager* em_{nullptr};
    std::vector<commodnum_t>::const_iterator it_;
    std::vector<commodnum_t>::const_iterator end_;
  };

  class ConstIterator {
  public:
    using iterator_concept = std::forward_iterator_tag;
    using iterator_category = std::forward_iterator_tag;
    using value_type = Commod;
    using difference_type = std::ptrdiff_t;
    using pointer = const Commod*;
    using reference = const Commod&;

    ConstIterator() = default;
    ConstIterator(EntityManager& em,
                  std::vector<commodnum_t>::const_iterator it,
                  std::vector<commodnum_t>::const_iterator end);

    ConstIterator& operator++();
    [[nodiscard]] const Commod& operator*() const;
    [[nodiscard]] const Commod* operator->() const;
    [[nodiscard]] bool operator==(const ConstIterator& other) const noexcept;

  private:
    void advance_to_valid();

    EntityManager* em_{nullptr};
    std::vector<commodnum_t>::const_iterator it_;
    std::vector<commodnum_t>::const_iterator end_;
  };

  [[nodiscard]] Iterator begin();
  [[nodiscard]] Iterator end();
  [[nodiscard]] ConstIterator begin() const;
  [[nodiscard]] ConstIterator end() const;

private:
  EntityManager* em_{nullptr};
  std::vector<commodnum_t> commod_ids_;
};

/**
 * Iterator class for alliance blocks (1-indexed, 1..max_block_id).
 * Returns EntityHandle<Block> for RAII auto-save behavior.
 * Skips empty slots (sparse iteration).
 */
export class BlockList : public SimpleEntityList<Block, BlockList> {
public:
  using Base = SimpleEntityList<Block, BlockList>;
  using Iterator = typename Base::Iterator;
  using ConstIterator = typename Base::ConstIterator;

  explicit BlockList(EntityManager& em) : Base(em) {}
};

/**
 * Iterator class for player power statistics (1-indexed, 1..max_power_id).
 * Returns EntityHandle<Power> for RAII auto-save behavior.
 * Skips empty slots (sparse iteration).
 */
export class PowerList : public SimpleEntityList<Power, PowerList> {
public:
  using Base = SimpleEntityList<Power, PowerList>;
  using Iterator = typename Base::Iterator;
  using ConstIterator = typename Base::ConstIterator;

  explicit PowerList(EntityManager& em) : Base(em) {}
};

// ============================================================================
// Ship iteration classes
// ============================================================================

/**
 * RAII wrapper for mutable ship access.
 * Automatically saves changes when the wrapper goes out of scope.
 */
export class ShipHandle {
public:
  explicit ShipHandle(EntityHandle<Ship>&& handle)
      : handle_(std::move(handle)) {}
  ~ShipHandle() = default;

  ShipHandle(const ShipHandle&) =
      delete ("ShipHandle is an exclusive move-only RAII lock; use std::move");
  ShipHandle& operator=(const ShipHandle&) =
      delete ("ShipHandle is an exclusive move-only RAII lock; use std::move");
  ShipHandle(ShipHandle&&) noexcept = default;
  ShipHandle& operator=(ShipHandle&&) noexcept = default;

  Ship& operator*() {
    return *handle_;
  }
  const Ship& operator*() const {
    return *handle_;
  }
  Ship* operator->() {
    return handle_.operator->();
  }
  const Ship* operator->() const {
    return handle_.operator->();
  }
  Ship* get() {
    return handle_.get();
  }
  [[nodiscard]] const Ship* get() const {
    return handle_.get();
  }

  // Explicit read-only access (doesn't mark dirty)
  [[nodiscard]] const Ship& peek() const {
    return handle_.read();
  }

  // Force save without waiting for destructor
  void save() {
    handle_.save();
  }

private:
  EntityHandle<Ship> handle_;
};

/**
 * Modern ShipList class with EntityManager integration and RAII support.
 * Provides automatic save-on-scope-exit semantics through ShipHandle.
 *
 * Usage:
 *   // Read-only iteration
 *   auto ships = ShipList::readonly(g.entity_manager, g);
 *   for (const Ship* ship : ships) {
 *     g.out << ship->name() << "\n";  // Read-only, no modifications allowed
 *   }
 *
 *   // Mutable iteration (auto-saves on scope exit)
 *   ShipList ships(g.entity_manager, g);
 *   for (auto ship_handle : ships) {
 *     auto& s = *ship_handle;
 *     s.add_fuel(10);  // Marks dirty, will auto-save
 *   }
 */
export class ShipList : public ReadonlyFactory<ShipList> {
public:
  enum class IterationType {
    Scope,    ///< All ships at current scope (universe/star/planet/ship)
    All,      ///< All ships in game (1..num_ships), including dead
    AllAlive  ///< All alive ships in game (1..num_ships)
  };

  // Constructors
  ShipList(EntityManager& em, const ScopeContext& ctx,
           IterationType type = IterationType::Scope);
  ShipList(EntityManager& em, const GameObj& g,
           IterationType type = IterationType::Scope);
  explicit ShipList(const GameObj& g,
                    IterationType type = IterationType::Scope);
  ShipList(EntityManager& em, ScopeLevel scope);
  ShipList(EntityManager& em, starnum_t star_id);
  ShipList(EntityManager& em, starnum_t star_id, planetnum_t planet_id);
  ShipList(EntityManager& em, IterationType type);
  explicit ShipList(EntityManager& em, std::vector<shipnum_t> ship_ids,
                    bool alive_only = true);

  // Static factory methods for scoped iteration
  static ShipList in_star(EntityManager& em, starnum_t star_id) {
    return ShipList(em, star_id);
  }
  static ShipList on_planet(EntityManager& em, starnum_t star_id,
                            planetnum_t planet_id) {
    return ShipList(em, star_id, planet_id);
  }
  static ShipList in_carrier(EntityManager& em, shipnum_t carrier_id);

  static const ShipList readonly_in_star(EntityManager& em, starnum_t star_id) {
    return ShipList(em, star_id);
  }
  static const ShipList readonly_on_planet(EntityManager& em, starnum_t star_id,
                                           planetnum_t planet_id) {
    return ShipList(em, star_id, planet_id);
  }
  static const ShipList readonly_in_carrier(EntityManager& em,
                                            shipnum_t carrier_id);

  // Forward declaration for iterators
  class MutableIterator;
  class ConstIterator;

  // Iterator support - mutable version
  [[nodiscard]] MutableIterator begin();
  [[nodiscard]] MutableIterator end();

  // Iterator support - const version (read-only)
  [[nodiscard]] ConstIterator begin() const;
  [[nodiscard]] ConstIterator end() const;
  [[nodiscard]] ConstIterator cbegin() const;
  [[nodiscard]] ConstIterator cend() const;

  [[nodiscard]] bool empty() const noexcept {
    return ship_ids_.empty();
  }
  [[nodiscard]] std::size_t size() const noexcept {
    return ship_ids_.size();
  }

private:
  friend class ScopedCommandableShips;
  friend std::expected<ShipHandle, CommandableError>
  resolve_explicit_ship(EntityManager& em, const ScopeContext& ctx,
                        std::string_view filter, bool require_active);

  static ShipHandle acquire_handle(EntityManager& em, shipnum_t num);

  EntityManager* em_{nullptr};
  std::vector<shipnum_t> ship_ids_;
  bool alive_only_{true};
};

// Iterator classes
/**
 * Iterator for mutable ship access - returns ShipHandle
 * Provides RAII with automatic save-on-scope-exit.
 */
class ShipList::MutableIterator {
public:
  using iterator_concept = std::input_iterator_tag;
  using iterator_category = std::input_iterator_tag;
  using value_type = ShipHandle;
  using difference_type = std::ptrdiff_t;
  using pointer = ShipHandle*;
  using reference = ShipHandle;

  MutableIterator() = default;
  MutableIterator(EntityManager& em, std::vector<shipnum_t>::const_iterator it,
                  std::vector<shipnum_t>::const_iterator end, bool alive_only);

  MutableIterator& operator++();
  MutableIterator operator++(int);
  [[nodiscard]] ShipHandle operator*() const;
  [[nodiscard]] bool operator==(const MutableIterator& other) const;
  [[nodiscard]] bool operator!=(const MutableIterator& other) const;

private:
  void advance_to_valid();

  EntityManager* em_{nullptr};
  std::vector<shipnum_t>::const_iterator it_;
  std::vector<shipnum_t>::const_iterator end_;
  bool alive_only_{true};
};

/**
 * Iterator for const (read-only) ship access - returns const Ship&
 * Uses peek_ship() to avoid marking entities as dirty.
 * Provides compile-time guarantees against modification.
 */
class ShipList::ConstIterator {
public:
  using iterator_concept = std::forward_iterator_tag;
  using iterator_category = std::forward_iterator_tag;
  using value_type = Ship;
  using difference_type = std::ptrdiff_t;
  using pointer = const Ship*;
  using reference = const Ship&;

  ConstIterator() = default;
  ConstIterator(EntityManager& em, std::vector<shipnum_t>::const_iterator it,
                std::vector<shipnum_t>::const_iterator end, bool alive_only);

  ConstIterator& operator++();
  ConstIterator operator++(int);
  [[nodiscard]] const Ship& operator*() const;
  [[nodiscard]] const Ship* operator->() const;
  [[nodiscard]] bool operator==(const ConstIterator& other) const;
  [[nodiscard]] bool operator!=(const ConstIterator& other) const;

private:
  void advance_to_valid();

  EntityManager* em_{nullptr};
  std::vector<shipnum_t>::const_iterator it_;
  std::vector<shipnum_t>::const_iterator end_;
  bool alive_only_{true};
};

/// Resolves an explicit `#shipno` selection string into a commandable
/// `ShipHandle`.
///
/// If `require_active` is true (default), irradiated/inactive ships return
/// `CommandableError::ShipIrradiated`. If `require_active` is false, irradiated
/// ships are permitted as long as ownership, governor authorization, and
/// liveness checks pass.
export [[nodiscard]] std::expected<ShipHandle, CommandableError>
resolve_explicit_ship(EntityManager& em, const ScopeContext& ctx,
                      std::string_view filter, bool require_active = true);

/**
 * Lazy range over ships in the caller's scope that match a ship filter
 * (`*`, type letters, or `#shipno`) and are commandable by the caller's
 * `(player, governor)` (or `god`).
 *
 * Uses `peek_ship()` during filtering so non-matching, foreign, or dead ships
 * are silently skipped without marking their handles dirty, and early-exits
 * after yielding the matching ship when `filter` is an explicit `#shipno`.
 */
export class ScopedCommandableShips
    : public ReadonlyFactory<ScopedCommandableShips> {
public:
  ScopedCommandableShips(EntityManager& em, const ScopeContext& ctx,
                         std::string_view filter, bool require_active = false);
  ScopedCommandableShips(GameObj& g, std::string_view filter,
                         bool require_active = false);

  class Iterator {
  public:
    using iterator_concept = std::input_iterator_tag;
    using iterator_category = std::input_iterator_tag;
    using value_type = ShipHandle;
    using difference_type = std::ptrdiff_t;
    using pointer = ShipHandle*;
    using reference = ShipHandle;

    Iterator() = default;
    Iterator(EntityManager& em, const ScopeContext& ctx,
             std::string_view filter, bool require_active,
             std::vector<shipnum_t>::const_iterator it,
             std::vector<shipnum_t>::const_iterator end);

    Iterator& operator++();
    Iterator operator++(int);
    [[nodiscard]] ShipHandle operator*() const;
    [[nodiscard]] const Ship& peek() const;
    [[nodiscard]] bool operator==(const Iterator& other) const;
    [[nodiscard]] bool operator!=(const Iterator& other) const;

  private:
    void advance_to_valid();

    EntityManager* em_{nullptr};
    ScopeContext ctx_{};
    std::string_view filter_;
    bool require_active_{false};
    std::vector<shipnum_t>::const_iterator it_;
    std::vector<shipnum_t>::const_iterator end_;
  };

  class ReadonlyIterator {
  public:
    explicit ReadonlyIterator(Iterator it) : it_(it) {}
    ReadonlyIterator& operator++() {
      ++it_;
      return *this;
    }
    [[nodiscard]] const Ship& operator*() const {
      return it_.peek();
    }
    [[nodiscard]] bool operator==(const ReadonlyIterator& other) const {
      return it_ == other.it_;
    }

  private:
    Iterator it_;
  };

  [[nodiscard]] Iterator begin();
  [[nodiscard]] Iterator end();
  [[nodiscard]] ReadonlyIterator begin() const;
  [[nodiscard]] ReadonlyIterator end() const;

private:
  EntityManager* em_{nullptr};
  ScopeContext ctx_{};
  std::string filter_;
  bool require_active_{false};
  std::vector<shipnum_t> ship_ids_;
};
