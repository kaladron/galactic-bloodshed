// SPDX-License-Identifier: Apache-2.0

/// \file star_repository.cc
/// \brief Implementation of StarRepository and Glaze reflection metadata for
/// Star entities.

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
struct meta<star_struct> {
  using T = star_struct;
  static constexpr auto value = object(
      "name", &T::name, "governor", &T::governor, "AP", &T::AP, "explored",
      &T::explored, "inhabited", &T::inhabited, "coordinates", &T::coordinates,
      "pnames", &T::pnames, "stability", &T::stability, "nova_stage",
      &T::nova_stage, "temperature", &T::temperature, "gravity", &T::gravity,
      "star_id", &T::star_id, "ground_assaults", &T::ground_assaults);
};

}  // namespace glz

StarRepository::StarRepository(JsonStore& store)
    : Repository<Star>(store, "tbl_star") {}

namespace {
struct RepoJsonOpts : glz::opts {
  bool escape_control_characters = true;
};
}  // namespace

std::optional<std::string> StarRepository::serialize(const Star& star) const {
  std::string out;
  if (glz::write<RepoJsonOpts{}>(StarPersistence::to_struct(star), out)) {
    return std::nullopt;
  }
  return out;
}

Star StarRepository::deserialize(const std::string& json_str) const {
  star_struct data{};
  if (const auto ec = glz::read_json(data, json_str)) {
    throw std::runtime_error(std::format("Failed to parse JSON row from {}: {}",
                                         table_name,
                                         glz::format_error(ec, json_str)));
  }
  return StarPersistence::from_struct(data);
}

std::optional<Star> StarRepository::find_by_number(starnum_t num) {
  return find(num);
}

bool StarRepository::save(const Star& star) {
  return Repository<Star>::save(star.star_id(), star);
}
