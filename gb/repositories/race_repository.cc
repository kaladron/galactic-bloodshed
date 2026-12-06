// SPDX-License-Identifier: Apache-2.0

/// \file race_repository.cc
/// \brief Implementation of RaceRepository and Glaze reflection metadata for
/// Race entities.

module;

import strong_id;
import glaze.core;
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

struct RawGov {
  std::string name;
  std::string password;
  ScopeLevel deflevel{ScopeLevel::LEVEL_UNIV};
  starnum_t defsystem{0};
  planetnum_t defplanetnum{0};
  starnum_t homesystem{0};
  planetnum_t homeplanetnum{0};
  NewsValues<news_id_t> newspos{};
  toggletype toggle{};
  money_t money{0};
  money_t income{0};
  money_t maintain{0};
  money_t cost_tech{0};
  money_t cost_market{0};
  money_t profit_market{0};
  std::time_t login{0};
};

template <>
struct meta<RawGov> {
  using T = RawGov;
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
struct from<JSON, Race::gov> {
  template <auto Opts>
  static void op(Race::gov& gov, is_context auto&& ctx, auto&& it, auto&& end) {
    RawGov raw{};
    parse<JSON>::op<Opts>(raw, ctx, it, end);
    if (!bool(ctx.error)) {
      gov.name = std::move(raw.name);
      gov.password = std::move(raw.password);
      gov.homesystem = raw.homesystem;
      gov.homeplanetnum = raw.homeplanetnum;
      gov.newspos = raw.newspos;
      gov.toggle = raw.toggle;
      gov.login = raw.login;
      RacePersistence::restore_gov_scope(gov, raw.deflevel, raw.defsystem,
                                         raw.defplanetnum);
      RacePersistence::restore_gov_ledgers(gov, raw.income, raw.maintain,
                                           raw.cost_tech, raw.cost_market,
                                           raw.profit_market);
      RacePersistence::restore_gov_money(gov, raw.money);
    }
  }
};

template <>
struct to<JSON, Race::gov> {
  template <auto Opts>
  static void op(const Race::gov& gov, is_context auto&& ctx, auto&& buf,
                 auto&& ix) noexcept {
    RawGov raw{
        .name = gov.name,
        .password = gov.password,
        .deflevel = gov.default_level(),
        .defsystem = gov.default_star(),
        .defplanetnum = gov.default_planet(),
        .homesystem = gov.homesystem,
        .homeplanetnum = gov.homeplanetnum,
        .newspos = gov.newspos,
        .toggle = gov.toggle,
        .money = gov.money(),
        .income = gov.income(),
        .maintain = gov.maintain(),
        .cost_tech = gov.cost_tech(),
        .cost_market = gov.cost_market(),
        .profit_market = gov.profit_market(),
        .login = gov.login,
    };
    serialize<JSON>::op<Opts>(raw, ctx, buf, ix);
  }
};

inline constexpr auto read_governors =
    [](Race& race, std::flat_map<governor_t, Race::gov> govs) {
      RacePersistence::restore_governors(race, std::move(govs));
    };

inline constexpr auto write_governors = [](const Race& race) -> decltype(auto) {
  return RacePersistence::governors(race);
};

inline constexpr auto read_translate =
    [](Race& race, std::flat_map<player_t, Percentage> trans) {
      RacePersistence::assign_raw_translations(race, std::move(trans));
    };

inline constexpr auto write_translate = [](const Race& race) -> decltype(auto) {
  return RacePersistence::translations(race);
};

inline constexpr auto read_atwar = [](Race& race, std::flat_set<player_t> war) {
  RacePersistence::assign_raw_atwar(race, std::move(war));
};

inline constexpr auto write_atwar = [](const Race& race) -> decltype(auto) {
  return RacePersistence::atwar(race);
};

inline constexpr auto read_allied = [](Race& race,
                                       std::flat_set<player_t> allies) {
  RacePersistence::assign_raw_allied(race, std::move(allies));
};

inline constexpr auto write_allied = [](const Race& race) -> decltype(auto) {
  return RacePersistence::allied(race);
};

inline constexpr auto read_morale = [](Race& race, long morale) {
  race.set_morale(morale);
};
inline constexpr auto write_morale = [](const Race& race) {
  return race.morale();
};

inline constexpr auto read_controlled_planets = [](Race& race,
                                                   planet_count_t count) {
  race.set_controlled_planets(count);
};
inline constexpr auto write_controlled_planets = [](const Race& race) {
  return race.controlled_planets();
};

inline constexpr auto read_victory_turns = [](Race& race, turn_t turns) {
  race.set_victory_turns(turns);
};
inline constexpr auto write_victory_turns = [](const Race& race) {
  return race.victory_turns();
};

inline constexpr auto read_turn = [](Race& race, turn_t turn) {
  race.set_turn(turn);
};
inline constexpr auto write_turn = [](const Race& race) { return race.turn(); };

inline constexpr auto read_victory_score =
    [](Race& race, victory_score_t score) { race.set_victory_score(score); };
inline constexpr auto write_victory_score = [](const Race& race) {
  return race.victory_score();
};

inline constexpr auto read_votes = [](Race& race, bool vote_go) {
  race.set_vote(vote_go);
};
inline constexpr auto write_votes = [](const Race& race) {
  return race.votes();
};

inline constexpr auto read_planet_points = [](Race& race, ap_t points) {
  race.set_planet_points(points);
};
inline constexpr auto write_planet_points = [](const Race& race) {
  return race.planet_points();
};

inline constexpr auto read_tech = [](Race& race, double tech) {
  race.set_tech(tech);
};
inline constexpr auto write_tech = [](const Race& race) { return race.tech(); };

inline constexpr auto read_discoveries =
    [](Race& race, const TechDiscoveries& d) { race.set_discoveries(d); };
inline constexpr auto write_discoveries =
    [](const Race& race) -> const TechDiscoveries& {
  return race.discoveries();
};

inline constexpr auto read_playernum = [](Race& race, player_t id) {
  race.set_player_id(id);
};
inline constexpr auto write_playernum = [](const Race& race) {
  return race.player_id();
};

inline constexpr auto read_name = [](Race& race, std::string_view name) {
  race.set_name(name);
};
inline constexpr auto write_name = [](const Race& race) -> const std::string& {
  return race.name();
};

inline constexpr auto read_password = [](Race& race, std::string_view pw) {
  race.set_password(pw);
};
inline constexpr auto write_password =
    [](const Race& race) -> const std::string& { return race.password(); };

inline constexpr auto read_info = [](Race& race, std::string_view info) {
  race.set_info(info);
};
inline constexpr auto write_info = [](const Race& race) -> const std::string& {
  return race.info();
};

inline constexpr auto read_motto = [](Race& race, std::string_view motto) {
  race.set_motto(motto);
};
inline constexpr auto write_motto = [](const Race& race) -> const std::string& {
  return race.motto();
};

inline constexpr auto read_absorb = [](Race& race, bool absorb) {
  race.set_absorb(absorb);
};
inline constexpr auto write_absorb = [](const Race& race) {
  return race.absorb();
};

inline constexpr auto read_collective_iq = [](Race& race, bool collective_iq) {
  race.set_collective_iq(collective_iq);
};
inline constexpr auto write_collective_iq = [](const Race& race) {
  return race.collective_iq();
};

inline constexpr auto read_pods = [](Race& race, bool pods) {
  race.set_pods(pods);
};
inline constexpr auto write_pods = [](const Race& race) { return race.pods(); };

inline constexpr auto read_fighters = [](Race& race, fighters_t fighters) {
  race.set_fighters(fighters);
};
inline constexpr auto write_fighters = [](const Race& race) {
  return race.fighters();
};

inline constexpr auto read_iq = [](Race& race, iq_t iq) { race.set_iq(iq); };
inline constexpr auto write_iq = [](const Race& race) { return race.iq(); };

inline constexpr auto read_iq_limit = [](Race& race, iq_t iq_limit) {
  race.set_iq_limit(iq_limit);
};
inline constexpr auto write_iq_limit = [](const Race& race) {
  return race.iq_limit();
};

inline constexpr auto read_number_sexes = [](Race& race, sexes_t sexes) {
  race.set_number_sexes(sexes);
};
inline constexpr auto write_number_sexes = [](const Race& race) {
  return race.number_sexes();
};

inline constexpr auto read_fertilize = [](Race& race, fertilize_t fertilize) {
  race.set_fertilize(fertilize);
};
inline constexpr auto write_fertilize = [](const Race& race) {
  return race.fertilize();
};

inline constexpr auto read_adventurism = [](Race& race,
                                            adventurism_t adventurism) {
  race.set_adventurism(adventurism);
};
inline constexpr auto write_adventurism = [](const Race& race) {
  return race.adventurism();
};

inline constexpr auto read_birthrate = [](Race& race, birthrate_t birthrate) {
  race.set_birthrate(birthrate);
};
inline constexpr auto write_birthrate = [](const Race& race) {
  return race.birthrate();
};

inline constexpr auto read_mass = [](Race& race, mass_t mass) {
  race.set_mass(mass);
};
inline constexpr auto write_mass = [](const Race& race) { return race.mass(); };

inline constexpr auto read_metabolism = [](Race& race,
                                           metabolism_t metabolism) {
  race.set_metabolism(metabolism);
};
inline constexpr auto write_metabolism = [](const Race& race) {
  return race.metabolism();
};

inline constexpr auto read_temp = [](Race& race, temperature_t temp) {
  race.set_temp(temp);
};
inline constexpr auto write_temp = [](const Race& race) { return race.temp(); };

inline constexpr auto read_conditions = [](Race& race,
                                           const ConditionValues& conditions) {
  race.set_conditions(conditions);
};
inline constexpr auto write_conditions = [](const Race& race) {
  return race.conditions();
};

inline constexpr auto read_likes = [](Race& race,
                                      const SectorCompatibilities& likes) {
  race.set_likes(likes);
};
inline constexpr auto write_likes = [](const Race& race) {
  return race.likes();
};

inline constexpr auto read_likesbest = [](Race& race, SectorType likesbest) {
  race.set_likesbest(likesbest);
};
inline constexpr auto write_likesbest = [](const Race& race) {
  return race.likesbest();
};

inline constexpr auto read_god = [](Race& race, bool is_god) {
  if (is_god) {
    if (race.guest()) {
      throw std::invalid_argument("Race cannot be both God and Guest");
    }
    race.set_role(RaceRole::God);
  }
};
inline constexpr auto write_god = [](const Race& race) { return race.god(); };

inline constexpr auto read_guest = [](Race& race, bool is_guest) {
  if (is_guest) {
    if (race.god()) {
      throw std::invalid_argument("Race cannot be both God and Guest");
    }
    race.set_role(RaceRole::Guest);
  }
};
inline constexpr auto write_guest = [](const Race& race) {
  return race.guest();
};

inline constexpr auto read_dissolved = [](Race& race, bool dissolved) {
  race.set_dissolved(dissolved);
};
inline constexpr auto write_dissolved = [](const Race& race) {
  return race.dissolved();
};

inline constexpr auto read_metamorph = [](Race& race, bool metamorph) {
  race.set_metamorph(metamorph);
};
inline constexpr auto write_metamorph = [](const Race& race) {
  return race.metamorph();
};

inline constexpr auto read_gov_ship = [](Race& race,
                                         std::optional<shipnum_t> gov_ship) {
  race.set_gov_ship(gov_ship);
};
inline constexpr auto write_gov_ship = [](const Race& race) {
  return race.gov_ship();
};

template <>
struct meta<Race> {
  using T = Race;
  static constexpr auto value = object(
      "Playernum", custom<read_playernum, write_playernum>, "name",
      custom<read_name, write_name>, "password",
      custom<read_password, write_password>, "info",
      custom<read_info, write_info>, "motto", custom<read_motto, write_motto>,
      "absorb", custom<read_absorb, write_absorb>, "collective_iq",
      custom<read_collective_iq, write_collective_iq>, "pods",
      custom<read_pods, write_pods>, "fighters",
      custom<read_fighters, write_fighters>, "IQ", custom<read_iq, write_iq>,
      "IQ_limit", custom<read_iq_limit, write_iq_limit>, "number_sexes",
      custom<read_number_sexes, write_number_sexes>, "fertilize",
      custom<read_fertilize, write_fertilize>, "adventurism",
      custom<read_adventurism, write_adventurism>, "birthrate",
      custom<read_birthrate, write_birthrate>, "mass",
      custom<read_mass, write_mass>, "metabolism",
      custom<read_metabolism, write_metabolism>, "temp",
      custom<read_temp, write_temp>, "conditions",
      custom<read_conditions, write_conditions>, "likes",
      custom<read_likes, write_likes>, "likesbest",
      custom<read_likesbest, write_likesbest>, "dissolved",
      custom<read_dissolved, write_dissolved>, "God",
      custom<read_god, write_god>, "Guest", custom<read_guest, write_guest>,
      "Metamorph", custom<read_metamorph, write_metamorph>, "translate",
      custom<read_translate, write_translate>, "atwar",
      custom<read_atwar, write_atwar>, "allied",
      custom<read_allied, write_allied>, "Gov_ship",
      custom<read_gov_ship, write_gov_ship>, "morale",
      custom<read_morale, write_morale>, "controlled_planets",
      custom<read_controlled_planets, write_controlled_planets>,
      "victory_turns", custom<read_victory_turns, write_victory_turns>, "turn",
      custom<read_turn, write_turn>, "tech", custom<read_tech, write_tech>,
      "discoveries", custom<read_discoveries, write_discoveries>,
      "victory_score", custom<read_victory_score, write_victory_score>, "votes",
      custom<read_votes, write_votes>, "planet_points",
      custom<read_planet_points, write_planet_points>, "governor",
      custom<read_governors, write_governors>);
};

}  // namespace glz

RaceRepository::RaceRepository(JsonStore& store)
    : Repository<Race>(store, "tbl_race") {}

std::optional<std::string> RaceRepository::serialize(const Race& race) const {
  auto result = glz::write_json(race);
  if (result.has_value()) {
    return result.value();
  }
  return std::nullopt;
}

std::optional<Race>
RaceRepository::deserialize(const std::string& json_str) const {
  Race race{};
  auto result = glz::read_json(race, json_str);
  if (!result) {
    if (!Race::is_valid_password(race.password())) {
      throw std::invalid_argument(
          "Race password must be non-empty and contain no whitespace");
    }
    RacePersistence::validate_diplomacy_and_translations(race);
    if (!race.has_governor(Race::leader_id)) {
      race.init_leader();
    }
    return race;
  }
  return std::nullopt;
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
