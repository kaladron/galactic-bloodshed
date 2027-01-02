// SPDX-License-Identifier: Apache-2.0

/// \file ship_repository.cc
/// \brief Implementation of ShipRepository and Glaze reflection metadata for
/// Ship entities.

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
struct meta<ship_struct> {
  using T = ship_struct;
  static constexpr auto value = object(
      "number", &T::number, "owner", &T::owner, "governor", &T::governor,
      "name", &T::name, "shipclass", &T::shipclass, "coordinates",
      &T::coordinates, "fuel", &T::fuel, "crew_mass", &T::crew_mass,
      "carried_mass", &T::carried_mass, "land_coords", &T::land_coords, "armor",
      &T::armor, "size", &T::size, "max_crew", &T::max_crew, "max_resource",
      &T::max_resource, "max_destruct", &T::max_destruct, "max_fuel",
      &T::max_fuel, "max_speed", &T::max_speed, "build_type", &T::build_type,
      "build_cost", &T::build_cost, "base_mass", &T::base_mass, "tech",
      &T::tech, "complexity", &T::complexity, "destruct", &T::destruct,
      "resource", &T::resource, "popn", &T::popn, "troops", &T::troops,
      "crystals", &T::crystals, "special", &T::special, "protect", &T::protect,
      "mount", &T::mount, "hyper_drive", &T::hyper_drive, "cew", &T::cew,
      "cew_range", &T::cew_range, "cloak", &T::cloak, "laser", &T::laser,
      "focus", &T::focus, "fire_laser", &T::fire_laser, "location",
      &T::location, "damage", &T::damage, "rad", &T::rad, "retaliate",
      &T::retaliate, "type", &T::type, "speed", &T::speed, "active", &T::active,
      "alive", &T::alive, "mode", &T::mode, "bombard", &T::bombard, "mounted",
      &T::mounted, "notified", &T::notified, "examined", &T::examined, "on",
      &T::on, "merchant", &T::merchant, "guns", &T::guns, "primary_battery",
      &T::primary_battery, "secondary_battery", &T::secondary_battery, "hangar",
      &T::hangar, "max_hangar", &T::max_hangar);
};

}  // namespace glz

namespace {

static_assert(
    std::to_underlying(ShipType::STYPE_POD) == 0 &&
        std::to_underlying(ShipType::STYPE_LANDER) == 45 && NUMSTYPES == 46,
    "Keep in sync with tbl_ship and tbl_ship_exam CHECK constraints in "
    "gb/dal/schema.cc");

[[nodiscard]] std::unique_ptr<Ship>
deserialize_ship(std::string_view table_name, const std::string& json_str) {
  ship_struct data{};
  if (const auto ec = glz::read_json(data, json_str)) {
    throw std::runtime_error(std::format("Failed to parse JSON row from {}: {}",
                                         table_name,
                                         glz::format_error(ec, json_str)));
  }
  return ShipPersistence::from_struct(std::move(data));
}

struct RepoJsonOpts : glz::opts {
  bool escape_control_characters = true;
};

}  // namespace

ShipRepository::ShipRepository(JsonStore& js) : store(js) {}

std::optional<std::string> ShipRepository::serialize(const Ship& ship) const {
  std::string out;
  if (glz::write<RepoJsonOpts{}>(ShipPersistence::to_struct(ship), out)) {
    return std::nullopt;
  }
  return out;
}

std::unique_ptr<Ship> ShipRepository::find_ship(shipnum_t num) {
  if (auto json = store.retrieve(table_name, num)) {
    return deserialize_ship(table_name, *json);
  }
  return nullptr;
}

bool ShipRepository::save(const Ship& ship) {
  if (ship.is_simulation()) {
    throw std::logic_error(
        "Attempted to persist a SimulatedShip to the database!");
  }
  if (ship.number() == 0) {
    throw std::logic_error("Attempted to persist an unnumbered Ship (number == "
                           "0) to the database!");
  }
  if (!ship.alive()) {
    throw std::logic_error("Attempted to persist a dead Ship to the database!");
  }
  if (auto json = serialize(ship)) {
    return store.store(table_name, ship.number(), *json);
  }
  return false;
}

void ShipRepository::delete_ship(shipnum_t num) {
  store.remove(table_name, num);
}

std::int64_t ShipRepository::next_available_id() {
  return store.find_next_available_id(table_name);
}

shipnum_t ShipRepository::next_ship_number() {
  return static_cast<shipnum_t>(next_available_id());
}

namespace {

[[nodiscard]] std::vector<shipnum_t>
to_ship_ids(const std::vector<std::int64_t>& ids) {
  return ids | std::views::transform([](std::int64_t id) noexcept {
           return shipnum_t{static_cast<shipnum_t::value_type>(id)};
         }) |
         std::ranges::to<std::vector>();
}

}  // namespace

std::vector<std::int64_t> ShipRepository::list_ids() {
  return store.list_ids(table_name);
}

shipnum_t ShipRepository::count_all_ships() {
  return shipnum_t{
      static_cast<shipnum_t::value_type>(store.count_where(table_name))};
}

std::vector<shipnum_t> ShipRepository::find_in_star_system(starnum_t star_id) {
  const std::array<KeyValue, 1> params{star_id.value};
  return to_ship_ids(store.query_ids_recursive(table_name, "orbit_star = ?",
                                               "carrier_id", "", params));
}

std::vector<shipnum_t> ShipRepository::find_in_star(starnum_t star_id) {
  const std::string where =
      "orbit_star = ? AND orbit_planet IS NULL AND frame_kind = 'in_star' "
      "ORDER BY id";
  const std::vector<KeyValue> params{star_id.value};
  return to_ship_ids(store.query_ids(table_name, where, params));
}

std::vector<shipnum_t> ShipRepository::find_on_planet(PlanetId planet) {
  const std::string where = "orbit_star = ? AND orbit_planet = ? AND "
                            "location_kind != 'berthed' ORDER BY id";
  const std::vector<KeyValue> params{planet.star().value,
                                     planet.planet().value};
  return to_ship_ids(store.query_ids(table_name, where, params));
}

std::vector<shipnum_t> ShipRepository::find_in_hangar(shipnum_t carrier_id) {
  const std::string where = "carrier_id = ? ORDER BY id";
  const std::vector<KeyValue> params{carrier_id.value};
  return to_ship_ids(store.query_ids(table_name, where, params));
}

std::vector<shipnum_t> ShipRepository::find_by_owner(player_t owner_id) {
  const std::string where = "owner = ? ORDER BY id";
  const std::vector<KeyValue> params{owner_id.value};
  return to_ship_ids(store.query_ids(table_name, where, params));
}

std::vector<shipnum_t> ShipRepository::find_at_scope(ScopeLevel scope) {
  const std::string_view where = [scope]() -> std::string_view {
    switch (scope) {
      case ScopeLevel::LEVEL_UNIV:
        return "frame_kind = 'deep_space' ORDER BY id";
      case ScopeLevel::LEVEL_STAR:
        return "frame_kind = 'in_star' ORDER BY id";
      case ScopeLevel::LEVEL_PLAN:
        return "(frame_kind = 'orbiting_planet' OR location_kind = 'landed') "
               "ORDER BY id";
      case ScopeLevel::LEVEL_SHIP:
        return "location_kind = 'berthed' ORDER BY id";
    }
    return {};
  }();
  if (where.empty()) {
    return {};
  }
  return to_ship_ids(store.query_ids(table_name, where, {}));
}

std::vector<shipnum_t> ShipRepository::find_alive() {
  return to_ship_ids(store.list_ids(table_name));
}
