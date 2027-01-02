// SPDX-License-Identifier: Apache-2.0

/// \file race_repository.cc
/// \brief Implementation of RaceRepository and Glaze reflection metadata for
/// Race entities.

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
struct meta<TechDiscoveries> {
  using T = TechDiscoveries;
  static constexpr auto value =
      object("hyperdrive", &T::hyperdrive, "laser", &T::laser, "cew", &T::cew,
             "vn", &T::vn, "tractor_beam", &T::tractor_beam, "transporter",
             &T::transporter, "avpm", &T::avpm, "cloak", &T::cloak, "wormhole",
             &T::wormhole, "crystal", &T::crystal);
};

template <typename Val>
struct meta<NewsValues<Val>> {
  using T = NewsValues<Val>;
  static constexpr auto value =
      object("announce", &T::announce, "combat", &T::combat, "declaration",
             &T::declaration, "transfer", &T::transfer);
};

template <>
struct meta<race_gov_struct> {
  using T = race_gov_struct;
  static constexpr auto value =
      object("name", &T::name, "password", &T::password, "deflevel",
             &T::deflevel, "defsystem", &T::defsystem, "defplanetnum",
             &T::defplanetnum, "homesystem", &T::homesystem, "homeplanetnum",
             &T::homeplanetnum, "newspos", &T::newspos, "toggle", &T::toggle,
             "money", &T::money, "income", &T::income, "maintain", &T::maintain,
             "cost_tech", &T::cost_tech, "cost_market", &T::cost_market,
             "profit_market", &T::profit_market, "login", &T::login);
};

template <>
struct meta<race_struct> {
  using T = race_struct;
  static constexpr auto value = object(
      "Playernum", &T::Playernum, "name", &T::name, "password", &T::password,
      "info", &T::info, "motto", &T::motto, "absorb", &T::absorb,
      "collective_iq", &T::collective_iq, "pods", &T::pods, "fighters",
      &T::fighters, "IQ", &T::IQ, "IQ_limit", &T::IQ_limit, "number_sexes",
      &T::number_sexes, "fertilize", &T::fertilize, "adventurism",
      &T::adventurism, "birthrate", &T::birthrate, "mass", &T::mass,
      "metabolism", &T::metabolism, "temp", &T::temp, "conditions",
      &T::conditions, "likes", &T::likes, "likesbest", &T::likesbest,
      "dissolved", &T::dissolved, "God", &T::God, "Guest", &T::Guest,
      "Metamorph", &T::Metamorph, "translate", &T::translate, "atwar",
      &T::atwar, "allied", &T::allied, "Gov_ship", &T::Gov_ship, "morale",
      &T::morale, "controlled_planets", &T::controlled_planets, "victory_turns",
      &T::victory_turns, "turn", &T::turn, "tech", &T::tech, "discoveries",
      &T::discoveries, "victory_score", &T::victory_score, "votes", &T::votes,
      "planet_points", &T::planet_points, "governor", &T::governor);
};

}  // namespace glz

RaceRepository::RaceRepository(JsonStore& store)
    : Repository<Race>(store, "tbl_race") {}

namespace {
struct RepoJsonOpts : glz::opts {
  bool escape_control_characters = true;
};
}  // namespace

std::optional<std::string> RaceRepository::serialize(const Race& race) const {
  std::string out;
  if (glz::write<RepoJsonOpts{}>(RacePersistence::to_struct(race), out)) {
    return std::nullopt;
  }
  return out;
}

Race RaceRepository::deserialize(const std::string& json_str) const {
  race_struct data{};
  if (const auto ec = glz::read_json(data, json_str)) {
    throw std::runtime_error(std::format("Failed to parse JSON row from {}: {}",
                                         table_name,
                                         glz::format_error(ec, json_str)));
  }
  return RacePersistence::from_struct(std::move(data));
}

std::optional<Race> RaceRepository::find_by_player(player_t player) {
  return find(player.value);
}

bool RaceRepository::save(const Race& race) {
  if (!Race::is_valid_password(race.password())) {
    throw std::invalid_argument(
        "Race password must be non-empty and contain no whitespace");
  }
  return Repository<Race>::save(race.player_id().value, race);
}
