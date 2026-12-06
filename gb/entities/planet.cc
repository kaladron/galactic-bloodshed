// SPDX-License-Identifier: Apache-2.0

/// \file planet.cc
/// \brief Planet domain object implementations.

module;

import std;

module gb.entities;

/**
 * @brief Determines if two coordinates are adjacent on a planet.
 *
 * This function checks if two coordinates on a planet are adjacent to each
 * other. Adjacency is defined as having a maximum difference of 1 in both the x
 * and y coordinates. Additionally, the function handles the case where the
 * coordinates wrap around the planet's boundaries.
 *
 * @param from The starting coordinates.
 * @param to The target coordinates.
 * @return True if the coordinates are adjacent, false otherwise.
 */
bool Planet::is_adjacent(const Coordinates from,
                         const Coordinates to) const noexcept {
  if (std::abs(from.y - to.y) > 1) return false;
  const int dx = std::abs(from.x - to.x);
  if (dx <= 1) return true;
  return dx == dimensions().x - 1;
}

double Planet::cylindrical_distance(Coordinates a,
                                    Coordinates b) const noexcept {
  const int raw_dx = std::abs(a.x - b.x);
  const int dx =
      dimensions().x > 0 ? std::min(raw_dx, dimensions().x - raw_dx) : raw_dx;
  const int dy = std::abs(a.y - b.y);
  return std::hypot(static_cast<double>(dx), static_cast<double>(dy));
}

std::vector<Coordinates> Planet::adjacent_coordinates(Coordinates from) const {
  std::vector<Coordinates> neighbors;
  if (dimensions().x <= 0 || dimensions().y <= 0) {
    return neighbors;
  }
  neighbors.reserve(8);
  for (int dy = -1; dy <= 1; ++dy) {
    const int new_y = from.y + dy;
    if (new_y < 0 || new_y >= dimensions().y) {
      continue;
    }
    for (int dx = -1; dx <= 1; ++dx) {
      if (dx == 0 && dy == 0) {
        continue;
      }
      neighbors.push_back(wrap(Coordinates{from.x + dx, new_y}));
    }
  }
  return neighbors;
}

Coordinates Planet::random_adjacent_coordinates(Coordinates from) const {
  const auto neighbors = adjacent_coordinates(from);
  if (neighbors.empty()) {
    return from;
  }
  return neighbors[uniform_rand(0, neighbors.size() - 1)];
}

void Planet::update_climate(int temp_variance) noexcept {
  data_.temp =
      data_.rtemp + temp_variance +
      uniform_rand(-PLANET_TEMP_RANDOM_VARIANCE, PLANET_TEMP_RANDOM_VARIANCE);
}

SystemCoordinates Planet::advance_orbit(double star_gravity) {
  const auto sys_coords = data_.system_coordinates;
  const double dist = sys_coords.distance_to({0.0, 0.0});
  if (!std::isfinite(dist) || dist <= 0.0 || !std::isfinite(star_gravity) ||
      star_gravity <= 0.0) {
    throw std::domain_error(
        "Invalid orbital radius or stellar gravity in advance_orbit");
  }
  const double phase = std::atan2(sys_coords.y, sys_coords.x);
  const double period =
      dist * std::sqrt(dist / (SYSTEMGRAVCONST * star_gravity));
  if (period == 0.0) {
    throw std::domain_error("Degenerate orbital period in advance_orbit");
  }

  const SystemCoordinates new_coords{
      dist * std::cos((-1.0 / period) + phase),
      dist * std::sin((-1.0 / period) + phase),
  };
  const SystemCoordinates delta = new_coords - sys_coords;
  data_.system_coordinates = new_coords;
  return delta;
}

void Planet::shift_atmosphere_toward(const ConditionValues& target,
                                     double factor) noexcept {
  if (!std::isfinite(factor) || factor <= 0.0) {
    return;
  }
  const double clamped_factor = std::min(factor, 1.0);
  for (AtmosphereConditions cond : all_atmosphere_conditions) {
    const int delta = round_rand(
        clamped_factor * static_cast<double>(target[cond].value() -
                                             data_.conditions[cond].value()));
    if (delta != 0) {
      data_.conditions[cond].adjust(delta);
    }
  }
}

money_t Colony::collect_tax(Race::gov& gov, const Race& race) noexcept {
  if (!race.has_government_center()) {
    last_production_.money = 0;
    return 0;
  }
  last_production_.money = round_rand(popn_ * tax_.value(), INCOME_FACTOR);
  gov.money += last_production_.money;
  gov.record_tax_income(last_production_.money);
  tax_ += std::min(newtax_.value() - tax_.value(), MAX_TAX_STEP_PER_UPDATE);
  return last_production_.money;
}

double Colony::invest_tech(Race::gov& gov, Race& race) noexcept {
  if (!race.has_government_center() || tech_invest_ <= 0 ||
      gov.money < tech_invest_) {
    last_production_.tech = 0.0;
    return 0.0;
  }
  last_production_.tech = tech_prod(tech_invest_, popn_);
  gov.money -= tech_invest_;
  gov.record_tech_cost(tech_invest_);
  race.tech += last_production_.tech;
  return last_production_.tech;
}

void Colony::update_combat_readiness(std::uint32_t total_mob_points) noexcept {
  mob_points_ = total_mob_points;
  if (numsectsowned_ > 0) {
    comread_ = total_mob_points / numsectsowned_;
  } else {
    comread_ = 0;
  }
  guns_ = planet_guns(mob_points_);
}

UniverseCoordinates
Planet::absolute_coordinates(const Star& star) const noexcept {
  return star.coordinates() + system_coordinates();
}

void Planet::apply_sector_civ_delta(Sector& sect, player_t owner,
                                    population_t civ_delta) noexcept {
  if (civ_delta > 0) {
    sect.add_popn(civ_delta);
    data_.popn += civ_delta;
    if (owner != 0) {
      colonies_[owner].popn_ += civ_delta;
    }
  } else if (civ_delta < 0) {
    const population_t loss = std::min(sect.get_popn(), -civ_delta);
    sect.subtract_popn(loss);
    data_.popn = (data_.popn >= loss) ? (data_.popn - loss) : 0;
    if (owner != 0) {
      auto& pinfo = colonies_[owner];
      pinfo.popn_ = (pinfo.popn_ >= loss) ? (pinfo.popn_ - loss) : 0;
    }
  }
}

void Planet::apply_sector_mil_delta(Sector& sect, player_t owner,
                                    population_t mil_delta) noexcept {
  if (mil_delta > 0) {
    sect.add_troops(mil_delta);
    data_.troops += mil_delta;
    if (owner != 0) {
      colonies_[owner].troops_ += mil_delta;
    }
  } else if (mil_delta < 0) {
    const population_t loss = std::min(sect.get_troops(), -mil_delta);
    sect.subtract_troops(loss);
    data_.troops = (data_.troops >= loss) ? (data_.troops - loss) : 0;
    if (owner != 0) {
      auto& pinfo = colonies_[owner];
      pinfo.troops_ = (pinfo.troops_ >= loss) ? (pinfo.troops_ - loss) : 0;
    }
  }
}

void Planet::abandon_sector_if_empty(Sector& sect, player_t owner) noexcept {
  if (owner == 0 || !sect.is_empty()) {
    return;
  }
  sect.clear_owner();
  auto& pinfo = colonies_[owner];
  if (pinfo.numsectsowned_ > 0) {
    pinfo.numsectsowned_ -= 1;
  }
  const auto sect_mob =
      static_cast<std::uint32_t>(sect.get_mobilization().value());
  pinfo.mob_points_ = std::sub_sat(pinfo.mob_points_, sect_mob);
}

void Planet::adjust_sector_population(Sector& sect, player_t player,
                                      population_t civ_delta,
                                      population_t mil_delta) noexcept {
  // Colonization transition: unowned sector gains population
  if (!sect.is_owned() && player != 0 && (civ_delta > 0 || mil_delta > 0)) {
    sect.claim(player);
    colonies_[player].numsectsowned_ += 1;
    colonies_[player].mob_points_ += sect.get_mobilization();
  }

  const player_t owner = sect.get_owner();
  apply_sector_civ_delta(sect, owner, civ_delta);
  apply_sector_mil_delta(sect, owner, mil_delta);
  abandon_sector_if_empty(sect, owner);
}

void Planet::move_sector_population(Sector& from, Sector& to, player_t player,
                                    population_t amount,
                                    PopulationType type) noexcept {
  if (amount <= 0) {
    return;
  }
  if (type == PopulationType::CIV) {
    adjust_sector_population(from, from.get_owner(), -amount, 0);
    adjust_sector_population(to, player, amount, 0);
  } else if (type == PopulationType::MIL) {
    adjust_sector_population(from, from.get_owner(), 0, -amount);
    adjust_sector_population(to, player, 0, amount);
  }
}

void Planet::infect_sector(Sector& sect, player_t new_owner,
                           population_t spores, SectorType new_condition) {
  validate_player_id(new_owner);
  if (spores <= 0) {
    return;
  }
  // Clear any existing garrison, population, and ownership on the sector
  // before seeding spores so planet and colony census totals stay exact.
  adjust_sector_population(sect, sect.get_owner(), -sect.get_popn(),
                           -sect.get_troops());
  sect.set_condition(new_condition);
  adjust_sector_population(sect, new_owner, spores, 0);
}

void Planet::enlist_troops(Sector& sect, population_t amount) noexcept {
  const population_t converted = std::min(sect.get_popn(), amount);
  if (!sect.is_owned() || converted <= 0) {
    return;
  }
  adjust_sector_population(sect, sect.get_owner(), -converted, converted);
}

void Planet::demobilize_troops(Sector& sect, population_t amount) noexcept {
  const population_t converted = std::min(sect.get_troops(), amount);
  if (!sect.is_owned() || converted <= 0) {
    return;
  }
  adjust_sector_population(sect, sect.get_owner(), converted, -converted);
}

void Planet::sync_demographics(const SectorMap& smap) noexcept {
  data_.popn = 0;
  data_.troops = 0;
  data_.total_resources = 0;
  for (auto [_, pinfo] : colonies_) {
    pinfo.popn_ = 0;
    pinfo.troops_ = 0;
    pinfo.numsectsowned_ = 0;
    pinfo.mob_points_ = 0;
  }

  for (const Sector& s : smap) {
    data_.popn += s.get_popn();
    data_.troops += s.get_troops();
    data_.total_resources += s.get_resource();
    if (s.is_owned()) {
      const player_t owner = s.get_owner();
      colonies_[owner].popn_ += s.get_popn();
      colonies_[owner].troops_ += s.get_troops();
      colonies_[owner].numsectsowned_ += 1;
      colonies_[owner].mob_points_ += s.get_mobilization();
    }
  }
}

void Planet::recalculate_mobilization(const SectorMap& smap) noexcept {
  sync_demographics(smap);
  for (auto [_, col] : colonies_) {
    col.update_combat_readiness(col.mob_points_);
  }
}

void Planet::reset_turn_state() noexcept {
  data_.maxpopn = 0;
  data_.popn = 0;
  data_.troops = 0;
  data_.total_resources = 0;
  for (auto [_, col] : colonies_) {
    col.numsectsowned_ = 0;
    col.troops_ = 0;
    col.popn_ = 0;
    col.last_production_.estimated_capacity = 0.0;
  }
}

int Planet::revolt(SectorMap& smap, const Race& victim_race,
                   const player_t agent) {
  const player_t victim = victim_race.Playernum;
  int revolted_sectors = 0;
  for (Sector& s : smap.filter([victim](const Sector& s) noexcept {
         return s.is_owned_by(victim) && s.get_popn() > 0;
       })) {
    // Revolt rate is a function of tax rate.
    if (!success(colony(victim).tax())) continue;

    const auto defense_cap = std::mul_sat<population_t>(
        std::mul_sat<population_t>(10, victim_race.fighters), s.get_troops());
    if (uniform_rand(1, s.get_popn()) <= defense_cap) {
      continue;
    }

    // Revolt successful: sector transfers to agent, some civilians die, and
    // defending troops are eliminated.
    s.set_owner(agent);
    s.subtract_popn(uniform_rand(0, s.get_popn() - 1));
    s.set_troops(0);
    revolted_sectors++;
  }
  if (revolted_sectors > 0) {
    sync_demographics(smap);
  }

  return revolted_sectors;
}

std::expected<PlunderDistribution, PlunderError>
calculate_plunder_distribution(Stockpile total_loot,
                               std::span<const player_t> conquerors) {
  if (conquerors.empty()) {
    return std::unexpected(PlunderError::NoConquerors);
  }
  if (total_loot.empty()) {
    return std::unexpected(PlunderError::EmptyLoot);
  }

  const std::size_t shares_count = conquerors.size();
  Stockpile remaining = total_loot;
  std::vector<PlayerLootShare> shares;
  shares.reserve(shares_count);

  for (const player_t conqueror : conquerors.first(shares_count - 1)) {
    const Stockpile allocated =
        total_loot.split_share(shares_count).clamp_to(remaining);
    remaining -= allocated;
    shares.push_back(PlayerLootShare{.player = conqueror, .share = allocated});
  }

  // Last conqueror gets all leftovers
  shares.push_back(
      PlayerLootShare{.player = conquerors.back(), .share = remaining});

  return PlunderDistribution{
      .shares = std::move(shares),
      .total_loot = total_loot,
  };
}

namespace {

Coordinates validated_exploration_dimensions(Coordinates dims) {
  if (dims.x < 0 || dims.y < 0 ||
      std::int64_t{dims.x} * dims.y > std::numeric_limits<int>::max()) {
    throw std::invalid_argument(
        std::format("Invalid PlanetExplorationContext dimensions ({}, {})",
                    dims.x, dims.y));
  }
  return dims;
}

}  // namespace

PlanetExplorationContext::PlanetExplorationContext(Coordinates dimensions)
    : dimensions_(validated_exploration_dimensions(dimensions)),
      explored_(static_cast<std::size_t>(dimensions_.x) *
                static_cast<std::size_t>(dimensions_.y)) {}

PlanetExplorationContext::PlanetExplorationContext(const Planet& planet)
    : PlanetExplorationContext(planet.dimensions()) {}

bool PlanetExplorationContext::in_bounds(Coordinates c) const noexcept {
  return c.x >= 0 && c.y >= 0 && c.x < dimensions_.x && c.y < dimensions_.y;
}

bool PlanetExplorationContext::is_explored(Coordinates c,
                                           player_t player) const {
  return explored_[index(c)].contains(player);
}

bool PlanetExplorationContext::is_explored(Coordinates c) const {
  return !explored_[index(c)].empty();
}

void PlanetExplorationContext::set_explored(Coordinates c, player_t player) {
  explored_[index(c)].insert(player);
}

void PlanetExplorationContext::clear_explored(Coordinates c, player_t player) {
  explored_[index(c)].erase(player);
}

bool PlanetExplorationContext::all_explored(player_t player) const {
  return std::ranges::all_of(explored_, [player](const auto& players) {
    return players.contains(player);
  });
}

bool PlanetExplorationContext::all_explored() const {
  return std::ranges::all_of(
      explored_, [](const auto& players) { return !players.empty(); });
}

void PlanetExplorationContext::explore_sector(const Planet& planet,
                                              const Sector& s, player_t p) {
  const Coordinates c = s.coords();
  if (is_explored(c, p)) {
    for (const auto& neighbor : planet.adjacent_coordinates(c)) {
      set_explored(neighbor, p);
    }
  } else if (s.get_owner() == p) {
    set_explored(c, p);
  }
}

std::optional<Coordinates>
Planet::process_toxic_environmental_damage(SectorMap& smap) {
  if (toxic() <= ENVIR_DAMAGE_TOX) {
    return std::nullopt;
  }
  auto& p = smap.get_random();
  p.devastate();
  sync_demographics(smap);
  return p.coords();
}

std::optional<player_t> Planet::select_victim_to_steal_from(
    std::span<const player_t> race_order) const {
  for (player_t candidate : race_order) {
    if (colony(candidate).commodity(CommodType::RESOURCE) > 0) {
      return candidate;
    }
  }
  return std::nullopt;
}

namespace {

// TODO(C++26): Use std::inplace_vector when it lands in libc++ and make
// constexpr when P3372 (constexpr containers and adaptors) lands.
const std::flat_map<char, Coordinates> direction_mappings{
    {'1', {-1, 1}},  {'b', {-1, 1}},   // Southwest
    {'2', {0, 1}},   {'k', {0, 1}},    // South
    {'3', {1, 1}},   {'n', {1, 1}},    // Southeast
    {'4', {-1, 0}},  {'h', {-1, 0}},   // West
    {'6', {1, 0}},   {'l', {1, 0}},    // East
    {'7', {-1, -1}}, {'y', {-1, -1}},  // Northwest
    {'8', {0, -1}},  {'j', {0, -1}},   // North
    {'9', {1, -1}},  {'u', {1, -1}},   // Northeast
};

}  // namespace

Coordinates get_move(const Planet& planet, const char direction,
                     const Coordinates from) {
  if (const auto it = direction_mappings.find(direction);
      it != direction_mappings.end()) {
    return planet.wrap(from + it->second);
  }
  return from;
}
