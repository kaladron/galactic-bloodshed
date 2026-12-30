// SPDX-License-Identifier: Apache-2.0

/// \file race.cc
/// \brief Race and power bloc entity member functions.

module gb.entities;

namespace {

void validate_foreign_player_id(std::string_view context, player_t target,
                                player_t self) {
  entity_detail::require_positive(target, context);
  if (target == self) {
    throw std::invalid_argument(
        std::format("{} cannot target self (player {})", context, self));
  }
}

void add_ledger(money_t& field, std::string_view context, money_t amount) {
  entity_detail::require_non_negative(amount, context);
  field = std::add_sat(field, amount);
}

template <typename T>
void set_non_negative(std::string_view context, T& field, T value) {
  entity_detail::require_non_negative(value, context);
  field = value;
}

template <typename T>
void add_non_negative(std::string_view context, T& field, T delta) {
  entity_detail::require_non_negative(delta, context);
  field = std::add_sat(field, delta);
}

}  // namespace

Power::Power(player_t id) : data_{.id = id} {
  entity_detail::require_positive(id, "Power player ID");
}

void Power::set_id(player_t id) {
  entity_detail::require_positive(id, "Power player ID");
  data_.id = id;
}

void Power::set_troops(population_t troops) {
  set_non_negative("Power troops", data_.troops, troops);
}

void Power::add_troops(population_t delta) {
  add_non_negative("Power troops delta", data_.troops, delta);
}

void Power::set_popn(population_t popn) {
  set_non_negative("Power popn", data_.popn, popn);
}

void Power::add_popn(population_t delta) {
  add_non_negative("Power popn delta", data_.popn, delta);
}

void Power::set_resource(resource_t resource) {
  set_non_negative("Power resource", data_.resource, resource);
}

void Power::add_resource(resource_t delta) {
  add_non_negative("Power resource delta", data_.resource, delta);
}

void Power::set_fuel(resource_t fuel) {
  set_non_negative("Power fuel", data_.fuel, fuel);
}

void Power::add_fuel(resource_t delta) {
  add_non_negative("Power fuel delta", data_.fuel, delta);
}

void Power::set_destruct(resource_t destruct) {
  set_non_negative("Power destruct", data_.destruct, destruct);
}

void Power::add_destruct(resource_t delta) {
  add_non_negative("Power destruct delta", data_.destruct, delta);
}

void Power::set_planets_owned(planet_count_t planets_owned) {
  set_non_negative("Power planets_owned", data_.planets_owned, planets_owned);
}

void Power::increment_planets_owned(planet_count_t count) {
  add_non_negative("Power planets_owned delta", data_.planets_owned, count);
}

void Power::set_money(money_t money) {
  set_non_negative("Power money", data_.money, money);
}

void Power::validate(const power_struct& data) {
  entity_detail::require_positive(data.id, "Power player ID");
  entity_detail::require_non_negative(data.troops, "Power troops");
  entity_detail::require_non_negative(data.popn, "Power popn");
  entity_detail::require_non_negative(data.resource, "Power resource");
  entity_detail::require_non_negative(data.fuel, "Power fuel");
  entity_detail::require_non_negative(data.destruct, "Power destruct");
  entity_detail::require_non_negative(data.planets_owned,
                                      "Power planets_owned");
  entity_detail::require_non_negative(data.money, "Power money");
}

Block::Block(player_t id, std::string_view name)
    : data_{.Playernum = id, .name = std::string(name)} {
  entity_detail::require_positive(id, "Block player ID");
}

void Block::set_Playernum(player_t p) {
  entity_detail::require_positive(p, "Block player ID");
  data_.Playernum = p;
}

void Block::set_systems_owned(planet_count_t systems) {
  entity_detail::require_non_negative(systems, "Block systems_owned");
  data_.systems_owned = systems;
  data_.VPs = victory_score_t{10} * data_.systems_owned;
}

void Block::increment_systems_owned(planet_count_t delta) {
  entity_detail::require_non_negative(delta, "Block systems_owned delta");
  data_.systems_owned = std::add_sat(data_.systems_owned, delta);
  data_.VPs = victory_score_t{10} * data_.systems_owned;
}

void Block::validate(const block_struct& data) {
  entity_detail::require_positive(data.Playernum, "Block player ID");
  for (player_t p : data.invited) {
    entity_detail::require_positive(p, "Block invited player ID");
  }
  for (player_t p : data.pledged) {
    entity_detail::require_positive(p, "Block pledged player ID");
  }
  entity_detail::require_non_negative(data.popn, "Block popn");
  entity_detail::require_non_negative(data.resource, "Block resource");
  entity_detail::require_non_negative(data.fuel, "Block fuel");
  entity_detail::require_non_negative(data.destruct, "Block destruct");
  entity_detail::require_non_negative(data.systems_owned,
                                      "Block systems_owned");
  entity_detail::require_non_negative(data.VPs, "Block VPs");
  entity_detail::require_non_negative(data.money, "Block money");

  const auto expected_members =
      static_cast<std::uint32_t>(std::ranges::count_if(
          data.invited, [&](player_t p) { return data.pledged.contains(p); }));
  if (data.members != expected_members) {
    throw std::invalid_argument(
        std::format("Block members {} does not match active member count {}",
                    data.members, expected_members));
  }
  const victory_score_t expected_vps = victory_score_t{10} * data.systems_owned;
  if (data.VPs != expected_vps) {
    throw std::invalid_argument(
        std::format("Block VPs {} does not match 10 * systems_owned ({})",
                    data.VPs, expected_vps));
  }
}

void Race::set_translation(player_t other, Percentage pct) {
  validate_foreign_player_id("Race translation target", other, Playernum_);
  translate_[other] = pct;
}

void Race::increase_translation(player_t other, int amount) {
  validate_foreign_player_id("Race translation target", other, Playernum_);
  translate_[other].adjust(amount);
}

void Race::clear_translation(player_t other) noexcept {
  translate_.erase(other);
}

bool Race::is_allied_with(player_t p) const noexcept {
  return allied_.contains(p);
}

void Race::declare_alliance_with(player_t p) {
  validate_foreign_player_id("Race alliance target", p, Playernum_);
  atwar_.erase(p);
  allied_.insert(p);
}

void Race::rescind_alliance_with(player_t p) noexcept {
  allied_.erase(p);
}

bool Race::is_at_war_with(player_t p) const noexcept {
  return atwar_.contains(p);
}

void Race::declare_war_on(player_t p) {
  validate_foreign_player_id("Race war target", p, Playernum_);
  allied_.erase(p);
  atwar_.insert(p);
}

void Race::make_peace_with(player_t p) noexcept {
  atwar_.erase(p);
}

void Race::clear_diplomacy() noexcept {
  allied_.clear();
  atwar_.clear();
}

bool Block::is_member(player_t p) const noexcept {
  return is_pledged(p) && is_invited(p);
}

bool Block::is_invited(player_t p) const noexcept {
  return data_.invited.contains(p);
}

void Block::invite(player_t p) {
  entity_detail::require_positive(p, "Block invited player ID");
  data_.invited.insert(p);
  sync_members();
}

void Block::uninvite(player_t p) noexcept {
  data_.invited.erase(p);
  sync_members();
}

bool Block::is_pledged(player_t p) const noexcept {
  return data_.pledged.contains(p);
}

void Block::pledge(player_t p) {
  entity_detail::require_positive(p, "Block pledged player ID");
  data_.pledged.insert(p);
  sync_members();
}

void Block::unpledge(player_t p) noexcept {
  data_.pledged.erase(p);
  sync_members();
}

void RacePersistence::restore_governors(
    Race& race, std::flat_map<governor_t, Race::gov> govs) {
  for (const auto [id, _] : govs) {
    entity_detail::require_id_in_range(id, "Persisted Governor ID");
  }
  race.governors_ = std::move(govs);
  if (!race.governors_.contains(Race::leader_id)) {
    race.init_leader();
  }
}

void RacePersistence::restore_gov_scope(Race::gov& gov, ScopeLevel level,
                                        starnum_t star,
                                        planetnum_t planet) noexcept {
  gov.deflevel_ = level;
  gov.defsystem_ = star;
  gov.defplanetnum_ = planet;
}

void Race::gov::record_tax_income(money_t amount) {
  add_ledger(income_, "Governor tax income", amount);
}

void Race::gov::record_maintenance(money_t amount) {
  add_ledger(maintain_, "Governor maintenance cost", amount);
}

void Race::gov::record_tech_cost(money_t amount) {
  add_ledger(cost_tech_, "Governor tech cost", amount);
}

void Race::gov::record_market_cost(money_t amount) {
  add_ledger(cost_market_, "Governor market cost", amount);
}

void Race::gov::record_market_profit(money_t amount) {
  add_ledger(profit_market_, "Governor market profit", amount);
}

void Race::gov::reset_turn_ledgers() noexcept {
  income_ = 0;
  maintain_ = 0;
  cost_tech_ = 0;
  cost_market_ = 0;
  profit_market_ = 0;
}

void RacePersistence::restore_gov_ledgers(Race::gov& gov, money_t income,
                                          money_t maintain, money_t cost_tech,
                                          money_t cost_market,
                                          money_t profit_market) {
  entity_detail::require_non_negative(income, "Governor tax income");
  entity_detail::require_non_negative(maintain, "Governor maintenance cost");
  entity_detail::require_non_negative(cost_tech, "Governor tech cost");
  entity_detail::require_non_negative(cost_market, "Governor market cost");
  entity_detail::require_non_negative(profit_market, "Governor market profit");
  gov.income_ = income;
  gov.maintain_ = maintain;
  gov.cost_tech_ = cost_tech;
  gov.cost_market_ = cost_market;
  gov.profit_market_ = profit_market;
}

void Race::gov::set_money(money_t amount) {
  entity_detail::require_non_negative(amount, "Governor money");
  money_ = amount;
}

void Race::gov::credit_money(money_t amount) {
  add_ledger(money_, "Governor treasury credit", amount);
}

bool Race::gov::try_spend_money(money_t amount) {
  entity_detail::require_non_negative(amount, "Governor treasury debit");
  if (money_ < amount) {
    return false;
  }
  money_ -= amount;
  return true;
}

void Race::gov::adjust_money(money_t delta) noexcept {
  if (delta >= 0) {
    money_ = std::add_sat(money_, delta);
  } else {
    money_ -= std::min(money_, std::sub_sat<money_t>(0, delta));
  }
}

money_t Race::gov::transfer_money_to(gov& recipient,
                                     money_t requested) noexcept {
  if (this == &recipient) {
    return 0;
  }
  if (requested >= 0) {
    const money_t actual = std::min(requested, money_);
    money_ -= actual;
    recipient.money_ = std::add_sat(recipient.money_, actual);
    return actual;
  }
  const money_t clawback =
      std::min(std::sub_sat<money_t>(0, requested), recipient.money_);
  recipient.money_ -= clawback;
  money_ = std::add_sat(money_, clawback);
  return -clawback;
}

void RacePersistence::restore_gov_money(Race::gov& gov, money_t money) {
  gov.set_money(money);
}

namespace {

void check_diplomacy_and_translations(
    player_t self, const std::flat_set<player_t>& atwar,
    const std::flat_set<player_t>& allied,
    const std::flat_map<player_t, Percentage>& translate) {
  for (player_t p : atwar) {
    validate_foreign_player_id("Race war target", p, self);
    if (allied.contains(p)) {
      throw std::invalid_argument(std::format(
          "Race {} cannot be both allied and at war with player {}", self, p));
    }
  }
  for (player_t p : allied) {
    validate_foreign_player_id("Race alliance target", p, self);
  }
  for (const auto [other, _] : translate) {
    validate_foreign_player_id("Race translation target", other, self);
  }
}

}  // namespace

void RacePersistence::restore_diplomacy(Race& race,
                                        std::flat_set<player_t> atwar,
                                        std::flat_set<player_t> allied) {
  check_diplomacy_and_translations(race.Playernum_, atwar, allied,
                                   race.translate_);
  race.atwar_ = std::move(atwar);
  race.allied_ = std::move(allied);
}

void RacePersistence::restore_translations(
    Race& race, std::flat_map<player_t, Percentage> translate) {
  check_diplomacy_and_translations(race.Playernum_, race.atwar_, race.allied_,
                                   translate);
  race.translate_ = std::move(translate);
}

race_struct RacePersistence::to_struct(const Race& race) {
  race_struct out{
      .Playernum = race.Playernum_,
      .name = race.name_,
      .password = race.password_,
      .info = race.info_,
      .motto = race.motto_,
      .absorb = race.absorb_,
      .collective_iq = race.collective_iq_,
      .pods = race.pods_,
      .fighters = race.fighters_,
      .IQ = race.IQ_,
      .IQ_limit = race.IQ_limit_,
      .number_sexes = race.number_sexes_,
      .fertilize = race.fertilize_,
      .adventurism = race.adventurism_,
      .birthrate = race.birthrate_,
      .mass = race.mass_,
      .metabolism = race.metabolism_,
      .temp = race.temp_,
      .conditions = race.conditions_,
      .likes = race.likes_,
      .likesbest = race.likesbest_,
      .dissolved = race.dissolved_,
      .God = race.is_deity_race(),
      .Guest = race.guest(),
      .Metamorph = race.metamorph_,
      .translate = race.translate_,
      .atwar = race.atwar_,
      .allied = race.allied_,
      .Gov_ship = race.gov_ship_,
      .morale = race.morale_,
      .controlled_planets = race.controlled_planets_,
      .victory_turns = race.victory_turns_,
      .turn = race.turn_,
      .tech = race.tech_,
      .discoveries = race.discoveries_,
      .victory_score = race.victory_score_,
      .votes = race.votes_,
      .planet_points = race.planet_points_,
  };
  for (const auto [id, gov] : race.governors_) {
    out.governor.emplace(id, race_gov_struct{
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
                             });
  }
  return out;
}

Race RacePersistence::from_struct(race_struct data) {
  Race race{};
  race.set_player_id(data.Playernum);
  race.set_name(data.name);
  race.set_password(data.password);
  race.set_info(data.info);
  race.set_motto(data.motto);
  race.set_absorb(data.absorb);
  race.set_collective_iq(data.collective_iq);
  race.set_pods(data.pods);
  race.set_fighters(data.fighters);
  race.set_iq(data.IQ);
  race.set_iq_limit(data.IQ_limit);
  race.set_number_sexes(data.number_sexes);
  race.set_fertilize(data.fertilize);
  race.set_adventurism(data.adventurism);
  race.set_birthrate(data.birthrate);
  race.set_mass(data.mass);
  race.set_metabolism(data.metabolism);
  race.set_temp(data.temp);
  race.set_conditions(data.conditions);
  race.set_likes(data.likes);
  race.set_likesbest(data.likesbest);
  race.set_dissolved(data.dissolved);
  if (data.God && data.Guest) {
    throw std::invalid_argument("Race cannot be both God and Guest");
  }
  race.set_role(data.God ? RaceRole::God
                         : (data.Guest ? RaceRole::Guest : RaceRole::Mortal));
  race.set_metamorph(data.Metamorph);
  race.set_gov_ship(data.Gov_ship);
  race.set_morale(data.morale);
  race.set_tech(data.tech);
  race.set_discoveries(data.discoveries);
  restore_turn_state(race, data.controlled_planets, data.victory_turns,
                     data.turn, data.victory_score, data.votes,
                     data.planet_points);
  restore_diplomacy(race, std::move(data.atwar), std::move(data.allied));
  restore_translations(race, std::move(data.translate));
  std::flat_map<governor_t, Race::gov> govs;
  for (auto [id, raw] : data.governor) {
    Race::gov gov{};
    gov.name = std::move(raw.name);
    gov.password = std::move(raw.password);
    gov.homesystem = raw.homesystem;
    gov.homeplanetnum = raw.homeplanetnum;
    gov.newspos = raw.newspos;
    gov.toggle = raw.toggle;
    gov.login = raw.login;
    restore_gov_scope(gov, raw.deflevel, raw.defsystem, raw.defplanetnum);
    restore_gov_ledgers(gov, raw.income, raw.maintain, raw.cost_tech,
                        raw.cost_market, raw.profit_market);
    restore_gov_money(gov, raw.money);
    govs.emplace(id, std::move(gov));
  }
  restore_governors(race, std::move(govs));
  return race;
}

void Race::set_player_id(player_t id) {
  entity_detail::require_positive(id, "Race player ID");
  check_diplomacy_and_translations(id, atwar_, allied_, translate_);
  Playernum_ = id;
}

void Race::set_password(std::string_view password) {
  if (!is_valid_password(password)) {
    throw std::invalid_argument(
        "Race password must be non-empty and contain no whitespace");
  }
  password_ = std::string(password);
}

void Race::set_gov_ship(std::optional<shipnum_t> ship_id) {
  entity_detail::require_positive(ship_id, "Race gov_ship");
  gov_ship_ = ship_id;
}

void Race::set_controlled_planets(planet_count_t count) {
  entity_detail::require_non_negative(count, "Race controlled_planets");
  controlled_planets_ = count;
}

void Race::set_victory_turns(turn_t turns) {
  entity_detail::require_non_negative(turns, "Race victory_turns");
  victory_turns_ = turns;
}

void Race::set_turn(turn_t t) {
  entity_detail::require_non_negative(t, "Race turn");
  turn_ = t;
}

void Race::set_victory_score(victory_score_t score) {
  entity_detail::require_non_negative(score, "Race victory_score");
  victory_score_ = score;
}

void Race::set_planet_points(ap_t points) {
  entity_detail::require_non_negative(points, "Race planet_points");
  planet_points_ = points;
}

void Race::add_planet_points(ap_t points) {
  entity_detail::require_non_negative(points, "Race planet_points addition");
  planet_points_ = std::add_sat(planet_points_, points);
}

void Race::set_tech(double value) {
  entity_detail::require_finite_non_negative(value, "Race tech");
  tech_ = value;
}

void Race::add_tech(double delta) {
  entity_detail::require_finite_non_negative(delta, "Race tech increment");
  const double next = tech_ + delta;
  tech_ = std::isfinite(next) ? next : std::numeric_limits<double>::max();
}

void Race::adjust_tech(double delta) {
  entity_detail::require_finite(delta, "Race tech adjustment");
  const double next = tech_ + delta;
  tech_ = std::isfinite(next) ? std::max(0.0, next)
                              : std::numeric_limits<double>::max();
}

std::vector<std::string_view> Race::unlock_eligible_discoveries() {
  struct TechDiscoverySpec {
    bool TechDiscoveries::* flag;
    double threshold;
    std::string_view message;
  };

  static constexpr std::array<TechDiscoverySpec, 10> specs{{
      {&TechDiscoveries::hyperdrive, TECH_HYPER_DRIVE,
       "You have discovered HYPERDRIVE technology.\n"},
      {&TechDiscoveries::laser, TECH_LASER,
       "You have discovered LASER technology.\n"},
      {&TechDiscoveries::cew, TECH_CEW,
       "You have discovered CEW technology.\n"},
      {&TechDiscoveries::vn, TECH_VN, "You have discovered VN technology.\n"},
      {&TechDiscoveries::tractor_beam, TECH_TRACTOR_BEAM,
       "You have discovered TRACTOR BEAM technology.\n"},
      {&TechDiscoveries::transporter, TECH_TRANSPORTER,
       "You have discovered TRANSPORTER technology.\n"},
      {&TechDiscoveries::avpm, TECH_AVPM,
       "You have discovered AVPM technology.\n"},
      {&TechDiscoveries::cloak, TECH_CLOAK,
       "You have discovered CLOAK technology.\n"},
      {&TechDiscoveries::wormhole, TECH_WORMHOLE,
       "You have discovered WORMHOLE technology.\n"},
      {&TechDiscoveries::crystal, TECH_CRYSTAL,
       "You have discovered CRYSTAL technology.\n"},
  }};

  std::vector<std::string_view> unlocked;
  for (const auto& spec : specs) {
    if (!(discoveries_.*(spec.flag)) && tech_ >= spec.threshold) {
      discoveries_.*(spec.flag) = true;
      unlocked.push_back(spec.message);
    }
  }
  return unlocked;
}

void Race::set_fighters(fighters_t fighters) {
  entity_detail::require_non_negative(fighters, "Race fighters");
  fighters_ = fighters;
}

void Race::set_iq(iq_t iq) {
  entity_detail::require_non_negative(iq, "Race IQ");
  IQ_ = iq;
}

void Race::set_iq_limit(iq_t iq_limit) {
  entity_detail::require_non_negative(iq_limit, "Race IQ_limit");
  IQ_limit_ = iq_limit;
}

void Race::set_number_sexes(sexes_t sexes) {
  entity_detail::require_positive(sexes, "Race number_sexes");
  number_sexes_ = sexes;
}

void Race::set_likesbest(SectorType preferred) {
  if (!std::ranges::contains(settleable_sector_types, preferred)) {
    throw std::invalid_argument(
        std::format("Race likesbest must be a settleable SectorType (got {})",
                    std::to_underlying(preferred)));
  }
  likesbest_ = preferred;
}

void Race::set_adventurism(adventurism_t adventurism) {
  entity_detail::require_finite_non_negative(adventurism, "Race adventurism");
  adventurism_ = adventurism;
}

void Race::set_birthrate(birthrate_t birthrate) {
  entity_detail::require_finite_non_negative(birthrate, "Race birthrate");
  birthrate_ = birthrate;
}

void Race::set_mass(mass_t mass) {
  entity_detail::require_finite_non_negative(mass, "Race mass");
  mass_ = mass;
}

void Race::set_metabolism(metabolism_t metabolism) {
  entity_detail::require_finite_non_negative(metabolism, "Race metabolism");
  metabolism_ = metabolism;
}

void Race::set_likes(const SectorCompatibilities& likes) {
  for (SectorType st : all_sector_types) {
    entity_detail::require_in_range(likes[st], 0.0, 1.0,
                                    "Race sector compatibility");
  }
  likes_ = likes;
}

void Race::set_like(SectorType condition, double compatibility) {
  double& slot = likes_[condition];
  entity_detail::require_in_range(compatibility, 0.0, 1.0,
                                  "Race sector compatibility");
  slot = compatibility;
}

std::vector<std::string_view> Race::advance_turn(population_t population,
                                                 planet_count_t planets_owned) {
  update_collective_intelligence(population);
  if (IQ_ > 0) {
    add_tech(static_cast<double>(IQ_) / 100.0);
  }
  adjust_morale(planets_owned);
  increment_turn();
  auto unlocked = unlock_eligible_discoveries();
  if constexpr (MARKET) {
    deduct_all_maintenance();
  }
  return unlocked;
}

void RacePersistence::restore_turn_state(Race& race,
                                         planet_count_t controlled_planets,
                                         turn_t victory_turns, turn_t turn,
                                         victory_score_t victory_score,
                                         bool votes, ap_t planet_points) {
  entity_detail::require_non_negative(controlled_planets,
                                      "Race controlled_planets");
  entity_detail::require_non_negative(victory_turns, "Race victory_turns");
  entity_detail::require_non_negative(turn, "Race turn");
  entity_detail::require_non_negative(victory_score, "Race victory_score");
  entity_detail::require_non_negative(planet_points, "Race planet_points");
  race.controlled_planets_ = controlled_planets;
  race.victory_turns_ = victory_turns;
  race.turn_ = turn;
  race.victory_score_ = victory_score;
  race.votes_ = votes;
  race.planet_points_ = planet_points;
}
