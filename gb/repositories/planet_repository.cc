// SPDX-License-Identifier: Apache-2.0

/// \file planet_repository.cc
/// \brief Implementation of PlanetRepository and Glaze reflection metadata for
/// Planet entities.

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
struct meta<AtmosphericEffectKind> {
  using enum AtmosphericEffectKind;
  static constexpr auto value =
      enumerate("dust", Dust, "greenhouse", Greenhouse);
};

template <>
struct meta<atmospheric_effect_struct> {
  using T = atmospheric_effect_struct;
  static constexpr auto value = object("kind", &T::kind, "age", &T::age);
};

template <>
struct meta<planet_struct> {
  using T = planet_struct;
  static constexpr auto value =
      object("system_coordinates", &T::system_coordinates, "dimensions",
             &T::dimensions, "colonies", &T::colonies, "rtemp", &T::rtemp,
             "temp", &T::temp, "toxic", &T::toxic, "conditions", &T::conditions,
             "popn", &T::popn, "troops", &T::troops, "maxpopn", &T::maxpopn,
             "total_resources", &T::total_resources, "slaved_to", &T::slaved_to,
             "type", &T::type, "expltimer", &T::expltimer, "explored",
             &T::explored, "atmospheric_effects", &T::atmospheric_effects,
             "star_id", &T::star_id, "planet_order", &T::planet_order);
};

}  // namespace glz

PlanetRepository::PlanetRepository(JsonStore& store)
    : Repository<Planet>(store, "tbl_planet") {}

namespace {
struct RepoJsonOpts : glz::opts {
  bool escape_control_characters = true;
};
}  // namespace

std::optional<std::string>
PlanetRepository::serialize(const Planet& planet) const {
  std::string out;
  if (glz::write<RepoJsonOpts{}>(PlanetPersistence::to_struct(planet), out)) {
    return std::nullopt;
  }
  return out;
}

Planet PlanetRepository::deserialize(const std::string& json_str) const {
  planet_struct data{};
  if (const auto ec = glz::read_json(data, json_str)) {
    throw std::runtime_error(std::format("Failed to parse JSON row from {}: {}",
                                         table_name,
                                         glz::format_error(ec, json_str)));
  }
  return PlanetPersistence::from_struct(data);
}

std::optional<Planet> PlanetRepository::find_by_location(PlanetId id) {
  return find_multi({{"star_id", id.star()}, {"planet_order", id.planet()}});
}

bool PlanetRepository::save(const Planet& planet) {
  return save_planet_impl(planet, planet.id());
}

bool PlanetRepository::save_planet_impl(const Planet& planet, PlanetId id) {
  auto json = serialize(planet);
  if (!json) return false;

  return store.store_multi(
      table_name, {{"star_id", id.star()}, {"planet_order", id.planet()}},
      *json);
}
