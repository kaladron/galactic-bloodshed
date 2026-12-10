// SPDX-License-Identifier: Apache-2.0

/// \file universe_generator.cc
/// \brief Procedural universe generation engine.

module;

import glaze.core;
import glaze.json;
import std;
import dallib;
import gb.entities;
import gb.services;
import gb.repositories;

module gb.creator;

namespace GB::creator {

namespace {
constexpr double PLANET_DIST_MAX = 1900.0;
constexpr double PLANET_DIST_MIN = 100.0;

PlanetType roll_planet_type(int temperature) {
  int roll = uniform_rand(1, 100);
  if ((uniform_rand(1, 100) <= 10) || (temperature > 400)) {
    return PlanetType::ASTEROID;
  }
  if (temperature > 100) {
    return (roll <= 60) ? PlanetType::MARS : PlanetType::DESERT;
  }
  if (temperature > 30) {
    if (roll <= 25) return PlanetType::EARTH;
    if (roll <= 50) return PlanetType::WATER;
    if (roll <= 80) return PlanetType::FOREST;
    if (roll <= 90) return PlanetType::DESERT;
    return PlanetType::MARS;
  }
  if (temperature > -10) {
    if (roll <= 45) return PlanetType::EARTH;
    if (roll <= 70) return PlanetType::WATER;
    if (roll <= 95) return PlanetType::FOREST;
    return PlanetType::DESERT;
  }
  if (temperature > -50) {
    if (roll <= 30) return PlanetType::DESERT;
    if (roll <= 60) return PlanetType::ICEBALL;
    if (roll <= 90) return PlanetType::FOREST;
    return PlanetType::MARS;
  }
  if (temperature > -100) {
    if (roll <= 50) return PlanetType::GASGIANT;
    if (roll <= 80) return PlanetType::ICEBALL;
    return PlanetType::MARS;
  }
  return (roll <= 80) ? PlanetType::ICEBALL : PlanetType::GASGIANT;
}

void load_name_list_json(const std::filesystem::path& path,
                         std::vector<std::string>& names,
                         std::vector<std::size_t>& indices) {
  std::ifstream f(path);
  if (!f.is_open()) {
    throw std::runtime_error(std::format(
        "UniverseGenerator: failed to open name list '{}'", path.string()));
  }
  const std::string content((std::istreambuf_iterator<char>(f)),
                            std::istreambuf_iterator<char>());
  std::vector<std::string> parsed;
  if (const auto ec = glz::read_json(parsed, content)) {
    throw std::runtime_error(
        std::format("UniverseGenerator: invalid JSON in name list '{}': {}",
                    path.string(), glz::format_error(ec, content)));
  }
  if (parsed.empty()) {
    throw std::runtime_error(std::format(
        "UniverseGenerator: name list '{}' must not be empty", path.string()));
  }
  for (const auto& entry : parsed) {
    if (!is_valid_entity_name(entry)) {
      throw std::runtime_error(std::format(
          "UniverseGenerator: invalid entity name '{}' in '{}' (must be "
          "1..{} characters starting with alphanumeric and using only "
          "alphanumerics, spaces, '.', '-', or '\\'')",
          entry, path.string(), MAX_ENTITY_NAME_LEN));
    }
  }
  names = std::move(parsed);
  indices = shuffled_indices(names.size());
}
}  // namespace

UniverseGenerator::UniverseGenerator(UniverseConfig config)
    : config_(std::move(config)) {}

void UniverseGenerator::set_star_names(std::vector<std::string> names) {
  star_names_ = std::move(names);
  star_indices_ = shuffled_indices(star_names_.size());
  star_name_cursor_ = 0;
}

void UniverseGenerator::set_planet_names(std::vector<std::string> names) {
  planet_names_ = std::move(names);
  planet_indices_ = shuffled_indices(planet_names_.size());
  planet_name_cursor_ = 0;
}

// TODO(C++26): Replace runtime filesystem loading of PKG_DATA_DIR JSON
// catalogs with compile-time #embed + constexpr glz::read_json once Clang
// supports P1967R14 #embed in -std=c++26 without -Wc23-extensions.
void UniverseGenerator::load_name_lists() {
  if (star_names_.empty() && config_.auto_name_stars) {
    load_name_list_json(config_.star_names_file, star_names_, star_indices_);
  }
  if (planet_names_.empty() && config_.auto_name_planets) {
    load_name_list_json(config_.planet_names_file, planet_names_,
                        planet_indices_);
  }
}

std::string UniverseGenerator::next_star_name(starnum_t snum) {
  if (config_.auto_name_stars && star_name_cursor_ < star_indices_.size()) {
    return star_names_[star_indices_[star_name_cursor_++]];
  }
  return std::format("Star {}", snum.value);
}

std::string UniverseGenerator::next_planet_name(planetnum_t pnum) {
  if (config_.auto_name_planets &&
      planet_name_cursor_ < planet_indices_.size()) {
    return planet_names_[planet_indices_[planet_name_cursor_++]];
  }
  return std::format("{}", pnum.value);
}

void UniverseGenerator::place_star(Star& star) {
  constexpr auto to_grid_bin = [](double coord) noexcept -> std::size_t {
    const double normalized = (coord + UNIVSIZE) / (2.0 * UNIVSIZE);
    return static_cast<std::size_t>(std::clamp(normalized * 100.0, 0.0, 99.0));
  };

  while (true) {
    const UniverseCoordinates pos{uniform_rand(-UNIVSIZE, UNIVSIZE),
                                  uniform_rand(-UNIVSIZE, UNIVSIZE)};
    const std::size_t i = to_grid_bin(pos.x);
    const std::size_t j = to_grid_bin(pos.y);
    if (!star_grid_occupancy_[i][j]) {
      star_grid_occupancy_[i][j] = true;
      star.set_coordinates(pos);
      return;
    }
  }
}

Star UniverseGenerator::make_star_system(Database& db, starnum_t snum,
                                         UniverseGenerationResult& result) {
  Star star_entity{snum, next_star_name(snum)};
  const double gravity = uniform_rand(0, uniform_rand(0, 300)) +
                         uniform_rand(0, 300) + uniform_rand(100, 400) +
                         uniform_rand(0, 9) / 10.0;
  star_entity.set_gravity(gravity);
  star_entity.set_temperature(round_rand(gravity / 100.0));
  place_star(star_entity);

  if (config_.print_star_info) {
    std::println(std::cout, "Star {}: gravity {:.1f}, temp {}",
                 star_entity.get_name(), star_entity.gravity(),
                 star_entity.temperature());
  }

  int num_planets = uniform_rand(config_.min_planets, config_.max_planets);
  if (config_.planetless_chance_percent > 0 &&
      uniform_rand(1, 100) <= config_.planetless_chance_percent) {
    num_planets = 0;
  }
  for (planetnum_t pnum = 1; pnum <= num_planets; ++pnum) {
    star_entity.set_planet_name(pnum, next_planet_name(pnum));
  }

  JsonStore store(db);
  StarRepository(store).save(star_entity);

  double distmin = PLANET_DIST_MIN;
  for (planetnum_t pnum = 1; pnum <= num_planets; ++pnum) {
    double distsep =
        (PLANET_DIST_MAX - distmin) /
        static_cast<double>(num_planets - static_cast<int>(pnum.value) + 1);
    double distmax = distmin + distsep;
    double dist = uniform_rand(distmin, distmax);
    distmin = dist;

    int temperature = calculate_temperature(dist, star_entity.temperature());
    double angle = uniform_rand(0.0, 2.0 * std::numbers::pi);
    const SystemCoordinates sys_pos{dist * std::sin(angle),
                                    dist * std::cos(angle)};

    PlanetType type = roll_planet_type(temperature);

    std::optional<SectorMap> smap_opt;
    auto planet =
        makeplanet(dist, static_cast<short>(star_entity.temperature()), type,
                   snum, pnum, smap_opt);
    auto& smap = *smap_opt;

    planet.set_system_coordinates(sys_pos);
    planet.sync_demographics(smap);

    result.planets_by_type[type]++;

    if (config_.print_planet_info) {
      std::println(std::cout, "Planet {}: temp {}, type {} ({})",
                   star_entity.get_planet_name(pnum), planet.rtemp(),
                   planet.type_name(),
                   static_cast<unsigned int>(planet.type()));
      std::println(
          std::cout,
          "Position is ({:.0f},{:.0f}) relative to {}; distance {:.0f}.",
          planet.system_coordinates().x, planet.system_coordinates().y,
          star_entity.get_name(), dist);
      std::println(std::cout, "sect map({}x{}):", planet.dimensions().x,
                   planet.dimensions().y);
      for (const auto row : smap.rows()) {
        for (const auto& s : row) {
          std::cout << s.condition_symbol();
        }
        std::cout << '\n';
      }
      std::cout << '\n';
    }

    result.total_resources += planet.total_resources();

    PlanetRepository(store).save(planet);
    SectorRepository(store).save_map(smap);
  }

  return star_entity;
}

UniverseGenerationResult UniverseGenerator::generate(Database& db) {
  load_name_lists();
  initialize_schema(db);

  UniverseGenerationResult result{};
  result.num_stars = config_.num_stars;

  Universe universe_data{};

  JsonStore store(db);
  UniverseRepository universe_repo(store);
  universe_repo.save(universe_data);

  EntityManager entity_manager(db);
  EnrollmentService(entity_manager)
      .seed_deity(config_.deity_password, config_.deity_gov_password);

  std::vector<Star> stars;
  stars.reserve(config_.num_stars.value);

  for (starnum_t snum = 1; snum <= config_.num_stars; ++snum) {
    stars.push_back(make_star_system(db, snum, result));
  }

  result.planet_count = db.count_non_asteroid_planets();

  ShipExamRepository exam_repo(store);
  if (!exam_repo.seed_from_file(config_.exam_file)) {
    throw std::runtime_error(std::format(
        "UniverseGenerator: failed to seed ship exam descriptions from '{}'",
        config_.exam_file));
  }

  return result;
}

}  // namespace GB::creator
