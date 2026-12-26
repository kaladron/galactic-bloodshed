// SPDX-License-Identifier: Apache-2.0

/// \file race.cppm
/// \brief Module interface partition for Race entity and governance models.

export module gb.entities:race;

import :types;
import :tweakables;
import std;

export struct toggletype {
  bool invisible{false};
  bool gag{false};
  bool double_digits{false};
  bool inverse{false};
  bool geography{false};
  bool autoload{false};
  player_t highlight{0}; /* which race to highlight */
  bool compat{false};

  [[nodiscard]] bool operator==(const toggletype&) const noexcept = default;
};

/// Technology discoveries and breakthrough unlocks achieved by a race.
export struct TechDiscoveries {
  bool hyperdrive{
      false};         ///< Capable of constructing faster-than-light hyperdrives
  bool laser{false};  ///< Capable of constructing combat laser weaponry
  bool cew{
      false};  ///< Capable of constructing Concentrated Energy Weapons (CEWs)
  bool vn{
      false};  ///< Capable of building self-replicating Von Neumann machines
  bool tractor_beam{
      false};  ///< Capable of constructing long-range tractor/repulsor beams
  bool transporter{
      false};  ///< Capable of operating planetary matter transporters
  bool avpm{
      false};  ///< Capable of building Anti-Vehicle Planetary Missiles (AVPM)
  bool cloak{false};  ///< Capable of constructing starship cloaking devices
  bool wormhole{
      false};  ///< Capable of detecting and traversing artificial wormholes
  bool crystal{false};  ///< Capable of synthesizing alien power crystals

  [[nodiscard]] bool
  operator==(const TechDiscoveries&) const noexcept = default;
};

export enum class RaceRole : std::uint8_t {
  Mortal = 0,
  God = 1,
  Guest = 2,
};

/// \brief Pure aggregate storage record for a Race governor entry (used for
/// Glaze JSON serialization via `RacePersistence`).
export struct race_gov_struct {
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

  [[nodiscard]] constexpr bool
  operator==(const race_gov_struct&) const noexcept = default;
};

/// \brief Pure aggregate storage record for a Race entity (used for Glaze JSON
/// serialization via `RacePersistence`).
export struct race_struct {
  player_t Playernum{0};
  std::string name;
  std::string password;
  std::string info;
  std::string motto;
  bool absorb{false};
  bool collective_iq{false};
  bool pods{false};
  fighters_t fighters{0};
  iq_t IQ{0};
  iq_t IQ_limit{0};
  sexes_t number_sexes{1};
  fertilize_t fertilize{0};
  adventurism_t adventurism{0.0};
  birthrate_t birthrate{0.0};
  mass_t mass{0.0};
  metabolism_t metabolism{0.0};
  temperature_t temp{0};
  ConditionValues conditions{};
  SectorCompatibilities likes{};
  SectorType likesbest{SectorType::SEC_LAND};
  bool dissolved{false};
  bool God{false};
  bool Guest{false};
  bool Metamorph{false};
  std::flat_map<player_t, Percentage> translate;
  std::flat_set<player_t> atwar;
  std::flat_set<player_t> allied;
  std::optional<shipnum_t> Gov_ship{std::nullopt};
  long morale{0};
  planet_count_t controlled_planets{0};
  turn_t victory_turns{0};
  turn_t turn{0};
  double tech{0.0};
  TechDiscoveries discoveries{};
  victory_score_t victory_score{0};
  bool votes{false};
  ap_t planet_points{0};
  std::flat_map<governor_t, race_gov_struct> governor;

  [[nodiscard]] constexpr bool
  operator==(const race_struct&) const noexcept = default;
};

export struct RacePersistence;

export class Race {
  friend struct RacePersistence;

public:
  /// Returns this race's unique 1-based player ID (`0` before assignment).
  [[nodiscard]] constexpr player_t player_id() const noexcept {
    return Playernum_;
  }
  /// Sets this race's 1-based player ID. Throws `std::invalid_argument` if
  /// `id < 1` or conflicts with existing diplomacy or translation targets.
  void set_player_id(player_t id);

  /// Returns the race's display name.
  [[nodiscard]] const std::string& name() const noexcept
      [[clang::lifetimebound]] {
    return name_;
  }
  /// Sets the race's display name.
  void set_name(std::string_view name) {
    name_ = std::string(name);
  }

  /// Returns the race login password.
  [[nodiscard]] const std::string& password() const noexcept
      [[clang::lifetimebound]] {
    return password_;
  }
  /// Sets the race login password. Throws `std::invalid_argument` if empty or
  /// containing whitespace.
  void set_password(std::string_view password);

  /// Returns the race's personal information description.
  [[nodiscard]] const std::string& info() const noexcept
      [[clang::lifetimebound]] {
    return info_;
  }
  /// Sets the race's personal information description.
  void set_info(std::string_view info) {
    info_ = std::string(info);
  }

  /// Returns the legacy race motto string.
  [[nodiscard]] const std::string& motto() const noexcept
      [[clang::lifetimebound]] {
    return motto_;
  }
  /// Sets the legacy race motto string.
  void set_motto(std::string_view motto) {
    motto_ = std::string(motto);
  }

  /// Returns whether this race absorbs enemy bodies in ground combat.
  [[nodiscard]] constexpr bool absorb() const noexcept {
    return absorb_;
  }
  /// Sets whether this race absorbs enemy bodies in ground combat.
  constexpr void set_absorb(bool absorb) noexcept {
    absorb_ = absorb;
  }

  /// Returns whether this race derives IQ from collective population.
  [[nodiscard]] constexpr bool collective_iq() const noexcept {
    return collective_iq_;
  }
  /// Sets whether this race has collective intelligence.
  constexpr void set_collective_iq(bool collective_iq) noexcept {
    collective_iq_ = collective_iq;
  }

  /// Returns whether this race can construct spore pods.
  [[nodiscard]] constexpr bool pods() const noexcept {
    return pods_;
  }
  /// Sets whether this race can construct spore pods.
  constexpr void set_pods(bool pods) noexcept {
    pods_ = pods;
  }
  /// Returns the military combat capability rating of this race.
  [[nodiscard]] constexpr fighters_t fighters() const noexcept {
    return fighters_;
  }
  /// Sets the fight rating of this race. Throws `std::invalid_argument` if
  /// `fighters < 0`.
  void set_fighters(fighters_t fighters);

  /// Returns the race's current intelligence rating.
  [[nodiscard]] constexpr iq_t iq() const noexcept {
    return IQ_;
  }
  /// Sets the race's intelligence rating. Throws `std::invalid_argument` if
  /// `iq < 0`.
  void set_iq(iq_t iq);

  /// Returns the asymptotic IQ cap for collective-IQ races.
  [[nodiscard]] constexpr iq_t iq_limit() const noexcept {
    return IQ_limit_;
  }
  /// Sets the asymptotic IQ cap for collective-IQ races. Throws
  /// `std::invalid_argument` if `iq_limit < 0`.
  void set_iq_limit(iq_t iq_limit);

  /// Returns the number of reproductive sexes required for breeding (>= 1).
  [[nodiscard]] constexpr sexes_t number_sexes() const noexcept {
    return number_sexes_;
  }
  /// Sets the number of reproductive sexes. Throws `std::invalid_argument` if
  /// `sexes < 1`.
  void set_number_sexes(sexes_t sexes);

  /// Returns the chance (%) that this race increases sector fertility by 1 each
  /// update.
  [[nodiscard]] constexpr fertilize_t fertilize() const noexcept {
    return fertilize_;
  }
  /// Sets the chance (%) that this race increases sector fertility by 1 each
  /// update.
  constexpr void set_fertilize(fertilize_t fertilize) noexcept {
    fertilize_ = fertilize;
  }

  /// Returns the race's adventurism / exploration propensity.
  [[nodiscard]] constexpr adventurism_t adventurism() const noexcept {
    return adventurism_;
  }
  /// Sets the race's adventurism propensity. Throws `std::invalid_argument` if
  /// non-finite or `< 0.0`.
  void set_adventurism(adventurism_t adventurism);

  /// Returns the race's natural reproduction rate multiplier.
  [[nodiscard]] constexpr birthrate_t birthrate() const noexcept {
    return birthrate_;
  }
  /// Sets the race's reproduction rate multiplier. Throws
  /// `std::invalid_argument` if non-finite or `< 0.0`.
  void set_birthrate(birthrate_t birthrate);

  /// Returns the biological mass per colonist unit.
  [[nodiscard]] constexpr mass_t mass() const noexcept {
    return mass_;
  }
  /// Sets the biological mass per colonist unit. Throws `std::invalid_argument`
  /// if non-finite or `< 0.0`.
  void set_mass(mass_t mass);

  /// Returns the race's metabolic resource consumption / production multiplier.
  [[nodiscard]] constexpr metabolism_t metabolism() const noexcept {
    return metabolism_;
  }
  /// Sets the race's metabolic multiplier. Throws `std::invalid_argument` if
  /// non-finite or `< 0.0`.
  void set_metabolism(metabolism_t metabolism);
  /// Returns this race's ideal planetary temperature in Celsius.
  [[nodiscard]] constexpr temperature_t temp() const noexcept {
    return temp_;
  }
  /// Sets this race's ideal planetary temperature in Celsius.
  constexpr void set_temp(temperature_t value) noexcept {
    temp_ = value;
  }

  /// Returns this race's preferred atmospheric gas percentages.
  [[nodiscard]] constexpr const ConditionValues& conditions() const noexcept {
    return conditions_;
  }
  /// Sets this race's preferred atmospheric gas percentages.
  constexpr void set_conditions(const ConditionValues& values) noexcept {
    conditions_ = values;
  }
  /// Returns the preferred percentage for atmospheric gas `cond`.
  [[nodiscard]] constexpr Percentage
  conditions(AtmosphereConditions cond) const noexcept {
    return conditions_[cond];
  }
  /// Sets the preferred percentage for atmospheric gas `cond`.
  constexpr void set_condition(AtmosphereConditions cond,
                               Percentage value) noexcept {
    conditions_[cond] = value;
  }
  /// Returns this race's compatibility ratings `[0.0, 1.0]` across sector
  /// types.
  [[nodiscard]] constexpr const SectorCompatibilities& likes() const noexcept {
    return likes_;
  }
  /// Sets all sector compatibility ratings. Throws `std::invalid_argument` if
  /// any rating is non-finite or outside `[0.0, 1.0]`.
  void set_likes(const SectorCompatibilities& likes);
  /// Sets the compatibility rating for `condition`. Throws `std::out_of_range`
  /// if `condition` is invalid, or `std::invalid_argument` if `compatibility`
  /// is non-finite or outside `[0.0, 1.0]`.
  void set_like(SectorType condition, double compatibility);

  /// Returns the 100% compatible preferred sector terrain for this race.
  [[nodiscard]] constexpr SectorType likesbest() const noexcept {
    return likesbest_;
  }
  /// Sets the preferred sector terrain for this race. Throws
  /// `std::invalid_argument` if `preferred` is wasted or invalid.
  void set_likesbest(SectorType preferred);

  /// Returns this race's compatibility [0.0, 1.0] with the given sector
  /// condition. Throws `std::out_of_range` if `condition` is out of bounds.
  [[nodiscard]] constexpr double
  sector_compatibility(const SectorType condition) const {
    return likes_[condition];
  }

  /// Returns this race's compatibility [0.0, 1.0] with the given sector's
  /// current surface condition.
  [[nodiscard]] constexpr double
  sector_compatibility(const class Sector& sect) const;

  /// Returns whether this race can inhabit or traverse a sector with the given
  /// surface condition (`sector_compatibility(condition) > 0.0`).
  [[nodiscard]] constexpr bool
  tolerates_sector(const SectorType condition) const {
    return sector_compatibility(condition) > 0.0;
  }

  /// Returns whether this race can inhabit or traverse the given sector
  /// (`sector_compatibility(sect) > 0.0`).
  [[nodiscard]] constexpr bool tolerates_sector(const class Sector& sect) const;

  /// Returns this race's combat effectiveness multiplier [1.0, 2.0] on the
  /// given sector (`1.0 + sector_compatibility(sect)`).
  [[nodiscard]] constexpr double
  sector_combat_factor(const class Sector& sect) const;

  /// Returns the privilege role of this race (Mortal, God, or Guest).
  [[nodiscard]] constexpr RaceRole role() const noexcept {
    return role_;
  }
  /// Sets the privilege role of this race.
  constexpr void set_role(RaceRole role) noexcept {
    role_ = role;
  }
  /// Returns whether this race is a Deity (God) race.
  [[nodiscard]] constexpr bool god() const noexcept {
    return role_ == RaceRole::God;
  }
  /// Returns whether this race is a Guest observer race.
  [[nodiscard]] constexpr bool guest() const noexcept {
    return role_ == RaceRole::Guest;
  }

  /// Returns whether this race has dissolved (quit).
  [[nodiscard]] constexpr bool dissolved() const noexcept {
    return dissolved_;
  }
  /// Sets whether this race has dissolved.
  constexpr void set_dissolved(bool dissolved) noexcept {
    dissolved_ = dissolved;
  }

  /// Returns whether this race is a Metamorph species.
  [[nodiscard]] constexpr bool metamorph() const noexcept {
    return metamorph_;
  }
  /// Sets whether this race is a Metamorph species.
  constexpr void set_metamorph(bool metamorph) noexcept {
    metamorph_ = metamorph;
  }

  /// Returns whether this race is an active mortal empire (neither a Deity,
  /// Guest observer, nor dissolved).
  [[nodiscard]] constexpr bool is_active_mortal() const noexcept {
    return role_ == RaceRole::Mortal && !dissolved_;
  }

  /// Returns a read-only view of this race's foreign translation levels.
  [[nodiscard]] const std::flat_map<player_t, Percentage>&
  translations() const noexcept {
    return translate_;
  }

  /// Returns this race's translation knowledge [0, 100] toward `other`.
  [[nodiscard]] Percentage translation_for(player_t other) const noexcept {
    if (god() || other == Playernum_) {
      return Percentage::clamped(100);
    }
    const auto it = translate_.find(other);
    return (it != translate_.end()) ? it->second : Percentage{};
  }

  /// Returns this race's translation knowledge [0, 100] toward `other`.
  [[nodiscard]] Percentage translation_for(const Race& other) const noexcept {
    return translation_for(other.Playernum_);
  }

  /// Sets this race's translation knowledge of `other` to `pct`.
  /// Throws `std::invalid_argument` if `other < 1` or `other == player_id()`.
  void set_translation(player_t other, Percentage pct);

  /// Increases this race's translation knowledge of `other` by `amount`,
  /// clamped to [0, 100]. Throws `std::invalid_argument` if `other < 1` or
  /// `other == player_id()`.
  void increase_translation(player_t other, int amount = 5);

  /// Clears stored translation progress toward `other` if present.
  void clear_translation(player_t other) noexcept;

  /// Returns a read-only view of players this race is at war with.
  [[nodiscard]] const std::flat_set<player_t>& at_war_players() const noexcept {
    return atwar_;
  }

  /// Returns a read-only view of players this race is allied with.
  [[nodiscard]] const std::flat_set<player_t>& allied_players() const noexcept {
    return allied_;
  }

  /// Returns whether this race is allied with the given player.
  [[nodiscard]] bool is_allied_with(player_t p) const noexcept;

  /// Declares a diplomatic alliance with `p`, clearing any prior war state
  /// with `p`. Throws `std::invalid_argument` if `p < 1` or `p == player_id()`.
  void declare_alliance_with(player_t p);

  /// Rescinds a diplomatic alliance with the given player.
  void rescind_alliance_with(player_t p) noexcept;

  /// Returns whether this race is at war with the given player.
  [[nodiscard]] bool is_at_war_with(player_t p) const noexcept;

  /// Declares war on `p`, clearing any prior alliance with `p`.
  /// Throws `std::invalid_argument` if `p < 1` or `p == player_id()`.
  void declare_war_on(player_t p);

  /// Makes peace with the given player, clearing the at-war state.
  void make_peace_with(player_t p) noexcept;

  /// Clears all alliance and war entries.
  void clear_diplomacy() noexcept;

  /// Returns the government center ship ID if one is designated.
  [[nodiscard]] constexpr std::optional<shipnum_t> gov_ship() const noexcept {
    return gov_ship_;
  }
  [[nodiscard]] constexpr bool has_government_center() const noexcept {
    return gov_ship_.has_value();
  }
  /// Sets the government center ship ID (or clears it with `std::nullopt`).
  /// Throws `std::invalid_argument` if a value `< 1` is provided.
  void set_gov_ship(std::optional<shipnum_t> ship_id);
  /// Clears the designated government center ship.
  constexpr void clear_gov_ship() noexcept {
    gov_ship_ = std::nullopt;
  }
  /// Returns the race's unbounded signed morale score.
  [[nodiscard]] constexpr long morale() const noexcept {
    return morale_;
  }

  /// Sets the race's morale score.
  constexpr void set_morale(long value) noexcept {
    morale_ = value;
  }

  /// Applies a signed morale delta with saturating arithmetic.
  constexpr void adjust_morale(long delta) noexcept {
    morale_ = std::add_sat(morale_, delta);
  }

  /// Adjusts morale following a combat victory over loser.
  constexpr void adjust_morale(Race& loser, int amount) noexcept {
    if (this == &loser) {
      return;
    }
    const auto delta = std::saturate_cast<decltype(morale_)>(amount);
    morale_ = std::add_sat(morale_, delta);
    loser.morale_ = std::sub_sat(loser.morale_, delta);
  }
  /// Returns the number of non-asteroid majority-controlled planets.
  [[nodiscard]] constexpr planet_count_t controlled_planets() const noexcept {
    return controlled_planets_;
  }
  /// Sets controlled planets tally. Throws `std::invalid_argument` if `< 0`.
  void set_controlled_planets(planet_count_t count);
  /// Increments controlled planet tally by 1 (saturating).
  void record_controlled_planet() noexcept {
    controlled_planets_ = std::add_sat<planet_count_t>(controlled_planets_, 1);
  }

  /// Returns consecutive updates meeting the planetary victory threshold.
  [[nodiscard]] constexpr turn_t victory_turns() const noexcept {
    return victory_turns_;
  }
  /// Sets consecutive victory turns. Throws `std::invalid_argument` if `< 0`.
  void set_victory_turns(turn_t turns);
  /// Updates consecutive victory turn counter against `threshold` (>= 1).
  void update_victory_progress(planet_count_t threshold) noexcept {
    const planet_count_t required = std::max<planet_count_t>(1, threshold);
    victory_turns_ = (controlled_planets_ >= required)
                         ? std::add_sat<turn_t>(victory_turns_, 1)
                         : 0;
  }

  /// Returns the number of update turns this race has participated in.
  [[nodiscard]] constexpr turn_t turn() const noexcept {
    return turn_;
  }
  /// Sets the turn counter. Throws `std::invalid_argument` if `< 0`.
  void set_turn(turn_t t);
  /// Increments the race turn counter by 1 (saturating).
  void increment_turn() noexcept {
    turn_ = std::add_sat<turn_t>(turn_, 1);
  }

  /// Returns this race's non-negative engineering technology level.
  [[nodiscard]] constexpr double tech() const noexcept {
    return tech_;
  }
  /// Sets this race's technology level. Throws `std::invalid_argument` if
  /// non-finite or negative.
  void set_tech(double value);
  /// Adds a non-negative finite technology increment. Throws
  /// `std::invalid_argument` if `delta` is non-finite or negative.
  void add_tech(double delta);
  /// Applies a signed finite technology adjustment (e.g. deity blessing),
  /// clamping downward at zero. Throws `std::invalid_argument` if `delta` is
  /// non-finite.
  void adjust_tech(double delta);

  /// Returns this race's unlocked technology discoveries.
  [[nodiscard]] constexpr const TechDiscoveries& discoveries() const noexcept {
    return discoveries_;
  }
  /// Replaces this race's technology discovery flags.
  constexpr void set_discoveries(const TechDiscoveries& d) noexcept {
    discoveries_ = d;
  }
  /// Sets or clears an individual discovery flag in `TechDiscoveries`.
  constexpr void set_discovery(bool TechDiscoveries::* flag,
                               bool unlocked = true) noexcept {
    discoveries_.*flag = unlocked;
  }
  /// Unlocks all eligible discoveries for current `tech` that were not already
  /// unlocked, returning telegram notification messages for newly gained techs.
  [[nodiscard]] std::vector<std::string_view> unlock_eligible_discoveries();

  /// \brief Returns the maximum effective range of this race's planetary
  /// defense guns.
  [[nodiscard]] constexpr double gun_range() const noexcept {
    return ::gun_range(tech_);
  }

  /// Returns this race's victory score tally.
  [[nodiscard]] constexpr victory_score_t victory_score() const noexcept {
    return victory_score_;
  }
  /// Sets victory score. Throws `std::invalid_argument` if `< 0`.
  void set_victory_score(victory_score_t score);

  /// Returns whether this race has voted 'go' on the next turn update.
  [[nodiscard]] constexpr bool votes() const noexcept {
    return votes_;
  }
  /// Sets this race's turn update readiness vote.
  void set_vote(bool vote_go) noexcept {
    votes_ = vote_go;
  }

  /// Returns global AP points accrued from owned planets this turn.
  [[nodiscard]] constexpr ap_t planet_points() const noexcept {
    return planet_points_;
  }
  /// Sets global planet AP points. Throws `std::invalid_argument` if `< 0`.
  void set_planet_points(ap_t points);
  /// Adds non-negative planet AP points (saturating). Throws
  /// `std::invalid_argument` if `points < 0`.
  void add_planet_points(ap_t points);

  struct gov {
    friend class Race;
    friend struct RacePersistence;

    std::string name;
    std::string password;
    starnum_t homesystem{0};
    planetnum_t homeplanetnum{0}; /* home place */
    NewsValues<news_id_t>
        newspos{}; /* last-read news database IDs per NewsType */
    toggletype toggle{};
    std::time_t login{0}; /* last login for this governor */

    [[nodiscard]] constexpr money_t money() const noexcept {
      return money_;
    }

    [[nodiscard]] constexpr ScopeLevel default_level() const noexcept {
      return deflevel_;
    }
    [[nodiscard]] constexpr starnum_t default_star() const noexcept {
      return defsystem_;
    }
    [[nodiscard]] constexpr planetnum_t default_planet() const noexcept {
      return defplanetnum_;
    }

    [[nodiscard]] constexpr money_t income() const noexcept {
      return income_;
    }
    [[nodiscard]] constexpr money_t maintain() const noexcept {
      return maintain_;
    }
    [[nodiscard]] constexpr money_t cost_tech() const noexcept {
      return cost_tech_;
    }
    [[nodiscard]] constexpr money_t cost_market() const noexcept {
      return cost_market_;
    }
    [[nodiscard]] constexpr money_t profit_market() const noexcept {
      return profit_market_;
    }
    [[nodiscard]] constexpr money_t total_income() const noexcept {
      return std::add_sat(income_, profit_market_);
    }
    [[nodiscard]] constexpr money_t total_costs() const noexcept {
      return std::add_sat(std::add_sat(maintain_, cost_tech_), cost_market_);
    }

    /// Sets this governor's default scope to universe (`/`), zeroing child
    /// star and planet coordinates.
    void set_default_scope_univ() noexcept {
      deflevel_ = ScopeLevel::LEVEL_UNIV;
      defsystem_ = 0;
      defplanetnum_ = 0;
    }

    /// Sets this governor's default scope to `star`, zeroing child planet
    /// coordinates. Throws `std::invalid_argument` if `star <= 0`.
    void set_default_scope_star(starnum_t star) {
      if (star <= 0) {
        throw std::invalid_argument(
            "set_default_scope_star requires positive star ID");
      }
      deflevel_ = ScopeLevel::LEVEL_STAR;
      defsystem_ = star;
      defplanetnum_ = 0;
    }

    /// Sets this governor's default scope to `(star, planet)`. Throws
    /// `std::invalid_argument` if `star <= 0` or `planet <= 0`.
    void set_default_scope_planet(starnum_t star, planetnum_t planet) {
      if (star <= 0 || planet <= 0) {
        throw std::invalid_argument(
            "set_default_scope_planet requires positive star and planet IDs");
      }
      deflevel_ = ScopeLevel::LEVEL_PLAN;
      defsystem_ = star;
      defplanetnum_ = planet;
    }

    /// Records non-negative planetary tax revenue for the current turn.
    void record_tax_income(money_t amount);
    /// Records non-negative ship or troop maintenance cost for the current
    /// turn.
    void record_maintenance(money_t amount);
    /// Records non-negative planetary technology investment for the current
    /// turn.
    void record_tech_cost(money_t amount);
    /// Records non-negative commodity market purchase cost (including shipping)
    /// for the current turn.
    void record_market_cost(money_t amount);
    /// Records non-negative commodity market sale revenue for the current turn.
    void record_market_profit(money_t amount);
    /// Resets all per-turn income and expense ledgers to zero.
    void reset_turn_ledgers() noexcept;

    /// Sets this governor's treasury balance. Throws `std::invalid_argument`
    /// if `amount < 0`.
    void set_money(money_t amount);
    /// Credits a non-negative amount to treasury with 64-bit saturation.
    /// Throws `std::invalid_argument` if `amount < 0`.
    void credit_money(money_t amount);
    /// Deducts a non-negative amount if sufficient funds exist, returning true
    /// on success. Throws `std::invalid_argument` if `amount < 0`.
    [[nodiscard]] bool try_spend_money(money_t amount);
    /// Applies a signed administrative treasury adjustment (e.g. deity
    /// blessing), saturating upward and clamping downward at zero.
    void adjust_money(money_t delta) noexcept;
    /// Transfers up to `requested` money to `recipient` (or claws back from
    /// `recipient` if negative), clamping to available balance and saturating
    /// on credit; returns the actual net signed amount transferred.
    money_t transfer_money_to(gov& recipient, money_t requested) noexcept;

  private:
    ScopeLevel deflevel_{ScopeLevel::LEVEL_UNIV};
    starnum_t defsystem_{0};
    planetnum_t defplanetnum_{0}; /* current default */
    money_t money_{0};
    money_t income_{0};
    money_t maintain_{0};
    money_t cost_tech_{0};
    money_t cost_market_{0};
    money_t profit_market_{0};
  };
  /// Canonical governor ID of the race leader.
  static constexpr governor_t leader_id{1};

  /// Returns true if `token` is a valid login or command password token
  /// (non-empty and containing no ASCII whitespace).
  [[nodiscard]] static constexpr bool
  is_valid_password(std::string_view token) noexcept {
    return !token.empty() &&
           token.find_first_of(" \t\n\r\v\f") == std::string_view::npos;
  }

  /// Returns true if the given governor ID is the race leader.
  [[nodiscard]] static constexpr bool is_leader(governor_t id) noexcept {
    return id == leader_id;
  }

  /// Returns a mutable reference to the race leader's governor entry.
  [[nodiscard]] gov& leader() [[clang::lifetimebound]] {
    return governors_.at(leader_id);
  }

  /// Returns a read-only reference to the race leader's governor entry.
  [[nodiscard]] const gov& leader() const [[clang::lifetimebound]] {
    return governors_.at(leader_id);
  }

  /// Returns whether the given governor ID is appointed for this race.
  [[nodiscard]] bool has_governor(governor_t id) const noexcept {
    return governors_.contains(id);
  }

  /// Returns a mutable reference to the governor entry for `id`.
  /// Throws `std::out_of_range` if `id` is not appointed for this race.
  [[nodiscard]] gov& governor(governor_t id) [[clang::lifetimebound]] {
    auto it = governors_.find(id);
    if (it == governors_.end()) {
      throw std::out_of_range(
          std::format("Governor ID {} out of range", id.value));
    }
    return it->second;
  }

  /// Returns a read-only reference to the governor entry for `id`.
  /// Throws `std::out_of_range` if `id` is not appointed for this race.
  [[nodiscard]] const gov& governor(governor_t id) const
      [[clang::lifetimebound]] {
    auto it = governors_.find(id);
    if (it == governors_.end()) {
      throw std::out_of_range(
          std::format("Governor ID {} out of range", id.value));
    }
    return it->second;
  }

  /// Specification for appointing or configuring a governor via designated
  /// initializers.
  struct GovernorSpec {
    std::string name;
    std::string password;
    money_t money{0};
    std::optional<toggletype> toggle{std::nullopt};
  };

  /// \brief Returns the lowest unassigned subordinate governor ID in
  /// `[2, MAX_GOVERNOR_ID]`, or `std::nullopt` if the race is already at
  /// `MAX_GOVERNORS` or no ID in that range is free.
  [[nodiscard]] std::optional<governor_t>
  next_available_governor_id() const noexcept {
    if (governors_.size() >= MAX_GOVERNORS) {
      return std::nullopt;
    }
    for (governor_t::value_type candidate = leader_id.value + 1;
         candidate <= MAX_GOVERNOR_ID; ++candidate) {
      const governor_t id{candidate};
      if (!governors_.contains(id)) {
        return id;
      }
    }
    return std::nullopt;
  }

  /// \brief Appoints a new governor at the lowest available ID in
  /// `[2, MAX_GOVERNOR_ID]` with default settings, returning the assigned ID.
  /// Throws `std::out_of_range` if the race is already at `MAX_GOVERNORS` or
  /// no ID is free.
  governor_t appoint_governor() {
    return appoint_governor(GovernorSpec{});
  }

  /// \brief Appoints a new governor at the lowest available ID in
  /// `[2, MAX_GOVERNOR_ID]`, inheriting default home scope from the race
  /// leader, and returns the assigned governor ID.
  /// Throws `std::out_of_range` if the race is already at `MAX_GOVERNORS` or
  /// no ID is free.
  governor_t appoint_governor(GovernorSpec spec) {
    const auto next_id = next_available_governor_id();
    if (!next_id) {
      throw std::out_of_range(
          std::format("Cannot exceed maximum of {} governors", MAX_GOVERNORS));
    }
    appoint_governor(*next_id, std::move(spec));
    return *next_id;
  }

  /// \brief Appoints and activates a governor slot with default settings,
  /// inheriting default home scope from the race leader.
  /// Throws `std::out_of_range` if `id` is outside `[1, MAX_GOVERNOR_ID]` or
  /// inserting a new governor would exceed `MAX_GOVERNORS`, or
  /// `std::invalid_argument` if `is_leader(id)`.
  gov& appoint_governor(governor_t id) {
    return appoint_governor(id, GovernorSpec{});
  }

  /// \brief Appoints and activates a governor slot, inheriting default and home
  /// scope from the race leader.
  /// Throws `std::out_of_range` if `id` is outside `[1, MAX_GOVERNOR_ID]` or
  /// inserting a new governor would exceed `MAX_GOVERNORS`, or
  /// `std::invalid_argument` if `is_leader(id)` or `spec.money < 0`.
  gov& appoint_governor(governor_t id, GovernorSpec spec) {
    if (id.value < 1 || id.value > MAX_GOVERNOR_ID) {
      throw std::out_of_range(
          std::format("Governor ID {} out of range", id.value));
    }
    if (is_leader(id)) {
      throw std::invalid_argument("Cannot appoint the race leader slot");
    }
    if (!governors_.contains(id) && governors_.size() >= MAX_GOVERNORS) {
      throw std::out_of_range(
          std::format("Cannot exceed maximum of {} governors", MAX_GOVERNORS));
    }
    if (spec.money < 0) {
      throw std::invalid_argument(
          std::format("Governor money must be >= 0 (got {})", spec.money));
    }
    const auto ldr = leader();
    auto& target = governors_[id];
    target = gov{};
    target.name = std::move(spec.name);
    target.password = std::move(spec.password);
    target.money_ = spec.money;
    target.deflevel_ = ldr.deflevel_;
    target.defsystem_ = ldr.defsystem_;
    target.defplanetnum_ = ldr.defplanetnum_;
    target.homesystem = ldr.homesystem;
    target.homeplanetnum = ldr.homeplanetnum;
    if (spec.toggle) {
      target.toggle = *spec.toggle;
    } else {
      target.toggle.highlight = Playernum_;
      target.toggle.inverse = true;
    }
    return target;
  }

  /// \brief Revokes a governor slot, transferring its treasury to `tgt_id` and
  /// removing the revoked governor entry.
  /// Throws `std::invalid_argument` if `is_leader(src_id)` or `src_id ==
  /// tgt_id`, or `std::out_of_range` if `src_id` or `tgt_id` is not an active
  /// governor.
  /// \return The amount of money transferred to `tgt_id`.
  money_t revoke_governor(governor_t src_id, governor_t tgt_id = leader_id) {
    if (is_leader(src_id)) {
      throw std::invalid_argument("Cannot revoke the race leader");
    }
    if (src_id == tgt_id) {
      throw std::invalid_argument(
          "Cannot transfer revoked governor treasury to itself");
    }
    auto& src = governor(src_id);
    auto& tgt = governor(tgt_id);
    const money_t transferred = src.money_;
    tgt.credit_money(transferred);
    governors_.erase(src_id);
    return transferred;
  }

  /// \brief Initializes a disembodied Deity Race Leader at universe scope
  /// (`/`).
  void init_deity_leader(std::string gov_password = "") {
    auto& ldr = governors_[leader_id];
    ldr.name = "Leader";
    ldr.password = std::move(gov_password);
    ldr.homesystem = 0;
    ldr.homeplanetnum = 0;
    ldr.set_default_scope_univ();
    ldr.toggle.highlight = Playernum_;
    ldr.toggle.inverse = true;
  }

  /// \brief Initializes the Race Leader with 1-based home/default planet
  /// coordinates.
  void init_leader(starnum_t home_star = 1, planetnum_t home_planet = 1,
                   std::string gov_password = "") {
    auto& ldr = governors_[leader_id];
    ldr.name = "Leader";
    ldr.password = std::move(gov_password);
    ldr.homesystem = home_star;
    ldr.homeplanetnum = home_planet;
    ldr.set_default_scope_planet(home_star, home_planet);
    ldr.toggle.highlight = Playernum_;
    ldr.toggle.inverse = true;
  }

  Race() {
    init_leader();
  }

  /// \brief Resets turn-level economic accounting ledgers, controlled planet
  /// tallies, and player update votes at the start of a turn update.
  void reset_turn_accounting() noexcept {
    controlled_planets_ = 0;
    planet_points_ = 0;
    votes_ = false;
    for (auto [_, gov] : governors_) {
      gov.reset_turn_ledgers();
    }
  }

  /// \brief Deducts treasury funds for maintenance costs, subtracting 1 morale
  /// point per 10 deficit (with saturating arithmetic) if treasury funds are
  /// insufficient.
  void deduct_maintenance(governor_t gov_num, money_t amount) {
    deduct_maintenance(governor(gov_num), amount);
  }

  /// \brief Deducts treasury funds for maintenance costs, subtracting 1 morale
  /// point per 10 deficit (with saturating arithmetic) if treasury funds are
  /// insufficient.
  void deduct_maintenance(gov& gov_ref, money_t amount) noexcept {
    if (amount <= 0) {
      return;
    }
    if (gov_ref.money_ >= amount) {
      gov_ref.money_ -= amount;
    } else {
      const money_t deficit = std::sub_sat(amount, gov_ref.money_);
      const auto morale_penalty =
          std::saturate_cast<decltype(morale_)>(deficit / 10);
      morale_ = std::sub_sat(morale_, morale_penalty);
      gov_ref.money_ = 0;
    }
  }

  /// \brief Deducts accumulated maintenance costs for all active governors.
  void deduct_all_maintenance() noexcept {
    for (auto [_, gov] : governors_) {
      deduct_maintenance(gov, gov.maintain());
    }
  }

  /// \brief Advances per-turn race state: collective IQ, IQ tech gain, morale,
  /// turn count, eligible discoveries (returning notification messages), and
  /// market maintenance deductions.
  [[nodiscard]] std::vector<std::string_view>
  advance_turn(population_t population, planet_count_t planets_owned);

  /// \brief Returns the sum of all active governors' treasury balances
  /// (saturating at `std::numeric_limits<money_t>::max()`).
  [[nodiscard]] money_t total_treasury() const noexcept {
    return std::ranges::fold_left(
        governors_, money_t{0}, [](money_t sum, const auto& entry) {
          return std::add_sat(sum, entry.second.money());
        });
  }

  /// \brief Updates race IQ based on collective population scaling if the race
  /// possesses collective intelligence traits.
  void update_collective_intelligence(population_t total_popn) noexcept {
    if (collective_iq_) {
      const double x =
          (2.0 * std::numbers::inv_pi) *
          std::atan(static_cast<double>(total_popn) / MESO_POP_SCALE);
      IQ_ = static_cast<iq_t>(static_cast<double>(IQ_limit_) * x * x);
    }
  }

  /// \brief Returns a read-only view of all active governors.
  [[nodiscard]] const std::flat_map<governor_t, gov>&
  active_governors() const noexcept [[clang::lifetimebound]] {
    return governors_;
  }

  /**
   * Returns a quantized numeric estimate of `data` based on this race's
   * translation capability toward `target`, or `std::nullopt` when
   * translation is 10% or lower.
   */
  template <typename T>
    requires((std::integral<T> || std::convertible_to<T, int> ||
              std::same_as<T, Percentage> || std::same_as<T, Temperature>) &&
             !std::floating_point<T>)
  [[nodiscard]] std::optional<std::int64_t>
  estimate_value(const T data, const player_t target) const noexcept {
    if constexpr (std::same_as<T, Percentage> || std::same_as<T, Temperature>) {
      return estimate_int64(data.value(), target);
    } else {
      return estimate_int64(static_cast<std::int64_t>(data), target);
    }
  }

  template <std::floating_point T>
  [[nodiscard]] std::optional<double>
  estimate_value(const T data, const player_t target) const noexcept {
    return estimate_double(static_cast<double>(data), target);
  }

  template <typename T>
    requires(std::is_arithmetic_v<T> || std::convertible_to<T, int> ||
             std::same_as<T, Percentage> || std::same_as<T, Temperature>)
  [[nodiscard]] auto estimate_value(const T data,
                                    const Race& target) const noexcept {
    return estimate_value(data, target.Playernum_);
  }

  /**
   * Provides translated estimates of numeric values based on this race's
   * translation capability toward `target`. Values are rounded based on
   * translation level and formatted with K (thousands) or M (millions)
   * suffixes for readability.
   */
  template <typename T>
    requires(std::is_arithmetic_v<T> || std::convertible_to<T, int> ||
             std::same_as<T, Percentage> || std::same_as<T, Temperature>)
  [[nodiscard]] std::string estimate(const T data,
                                     const player_t target) const {
    if constexpr (std::same_as<T, Percentage> || std::same_as<T, Temperature>) {
      return format_estimate_int64(data.value(), target);
    } else {
      return format_estimate_int64(static_cast<std::int64_t>(data), target);
    }
  }

  template <typename T>
    requires(std::is_arithmetic_v<T> || std::convertible_to<T, int> ||
             std::same_as<T, Percentage> || std::same_as<T, Temperature>)
  [[nodiscard]] std::string estimate(const T data, const Race& target) const {
    return estimate(data, target.Playernum_);
  }

private:
  [[nodiscard]] std::optional<std::int64_t>
  estimate_int64(const std::int64_t data,
                 const player_t target) const noexcept {
    const int trans = translation_for(target).value();
    if (trans <= 10) {
      return std::nullopt;
    }
    const std::int64_t k = 101 - std::min(trans, 100);
    return (std::abs(data) / k) * k;
  }

  [[nodiscard]] std::optional<double>
  estimate_double(const double data, const player_t target) const noexcept {
    const int trans = translation_for(target).value();
    if (trans <= 10) {
      return std::nullopt;
    }
    const double mag = std::abs(data);
    const int k = 101 - std::min(trans, 100);
    if (k == 1) {
      return std::round(mag * 100.0) / 100.0;
    }
    const double step =
        (mag < 10.0) ? (static_cast<double>(k) * 0.01) : static_cast<double>(k);
    return std::round((std::floor(mag / step) * step) * 100.0) / 100.0;
  }

  [[nodiscard]] std::string format_estimate_int64(const std::int64_t data,
                                                  const player_t target) const {
    const auto est_opt = estimate_int64(data, target);
    if (!est_opt) {
      return "?";
    }
    const std::int64_t est = *est_opt;
    if (est < 1000) return std::format("{}", est);
    if (est < 10000) {
      return std::format("{:.1f}K", static_cast<double>(est) / 1000.);
    }
    if (est < 1000000) {
      return std::format("{:.0f}K", static_cast<double>(est) / 1000.);
    }

    return std::format("{:.1f}M", static_cast<double>(est) / 1000000.);
  }

  player_t Playernum_{0};
  std::string name_;
  std::string password_;
  std::string info_;
  std::string motto_;
  bool absorb_{false};
  bool collective_iq_{false};
  bool pods_{false};
  fighters_t fighters_{0};
  iq_t IQ_{0};
  iq_t IQ_limit_{0};
  sexes_t number_sexes_{1};
  fertilize_t fertilize_{0};
  adventurism_t adventurism_{0.0};
  birthrate_t birthrate_{0.0};
  mass_t mass_{0.0};
  metabolism_t metabolism_{0.0};
  temperature_t temp_{0};
  ConditionValues conditions_{};
  SectorCompatibilities likes_{};
  SectorType likesbest_{SectorType::SEC_LAND};
  RaceRole role_{RaceRole::Mortal};
  bool dissolved_{false};
  bool metamorph_{false};
  std::optional<shipnum_t> gov_ship_{std::nullopt};
  long morale_{0};
  planet_count_t controlled_planets_{0};
  turn_t victory_turns_{0};
  turn_t turn_{0};
  victory_score_t victory_score_{0};
  bool votes_{false};
  ap_t planet_points_{0};
  double tech_{0.0};
  TechDiscoveries discoveries_{};
  std::flat_map<player_t, Percentage> translate_;
  std::flat_set<player_t> atwar_;
  std::flat_set<player_t> allied_;
  std::flat_map<governor_t, gov> governors_;
};

/// \brief Controlled persistence hydration boundary between aggregate
/// `race_struct` storage records (used by Glaze JSON reflection) and `Race` /
/// `Race::gov` domain entities.
export struct RacePersistence {
  [[nodiscard]] static race_struct to_struct(const Race& race);
  [[nodiscard]] static Race from_struct(race_struct data);
  static void restore_governors(Race& race,
                                std::flat_map<governor_t, Race::gov> govs);
  static void restore_gov_scope(Race::gov& gov, ScopeLevel level,
                                starnum_t star, planetnum_t planet) noexcept;
  static void restore_gov_ledgers(Race::gov& gov, money_t income,
                                  money_t maintain, money_t cost_tech,
                                  money_t cost_market, money_t profit_market);
  static void restore_gov_money(Race::gov& gov, money_t money);
  static void restore_diplomacy(Race& race, std::flat_set<player_t> atwar,
                                std::flat_set<player_t> allied);
  static void
  restore_translations(Race& race,
                       std::flat_map<player_t, Percentage> translate);
  static void restore_turn_state(Race& race, planet_count_t controlled_planets,
                                 turn_t victory_turns, turn_t turn,
                                 victory_score_t victory_score, bool votes,
                                 ap_t planet_points);
};

/// \brief Serialization and designated-initializer data structure for a
/// player's power report.
export struct power_struct {
  player_t id{0};
  population_t troops{0};
  population_t popn{0};
  resource_t resource{0};
  resource_t fuel{0};
  resource_t destruct{0};
  std::uint32_t ships_owned{0};
  planet_count_t planets_owned{0};
  money_t money{0};

  [[nodiscard]] constexpr bool
  operator==(const power_struct&) const noexcept = default;
};

/// \brief Domain entity representing a player's aggregated empire power
/// statistics.
export class Power {
public:
  Power() = delete ("Power requires a player ID");

  explicit Power(player_t id);

  [[nodiscard]] player_t id() const noexcept {
    return data_.id;
  }

  void set_id(player_t id);

  [[nodiscard]] population_t troops() const noexcept {
    return data_.troops;
  }

  void set_troops(population_t troops);
  void add_troops(population_t delta);

  [[nodiscard]] population_t popn() const noexcept {
    return data_.popn;
  }

  void set_popn(population_t popn);
  void add_popn(population_t delta);

  [[nodiscard]] resource_t resource() const noexcept {
    return data_.resource;
  }

  void set_resource(resource_t resource);
  void add_resource(resource_t delta);

  [[nodiscard]] resource_t fuel() const noexcept {
    return data_.fuel;
  }

  void set_fuel(resource_t fuel);
  void add_fuel(resource_t delta);

  [[nodiscard]] resource_t destruct() const noexcept {
    return data_.destruct;
  }

  void set_destruct(resource_t destruct);
  void add_destruct(resource_t delta);

  [[nodiscard]] std::uint32_t ships_owned() const noexcept {
    return data_.ships_owned;
  }

  void set_ships_owned(std::uint32_t ships_owned) noexcept {
    data_.ships_owned = ships_owned;
  }

  void increment_ships_owned(std::uint32_t count = 1) noexcept {
    data_.ships_owned = std::add_sat(data_.ships_owned, count);
  }

  [[nodiscard]] planet_count_t planets_owned() const noexcept {
    return data_.planets_owned;
  }

  void set_planets_owned(planet_count_t planets_owned);
  void increment_planets_owned(planet_count_t count = 1);

  [[nodiscard]] money_t money() const noexcept {
    return data_.money;
  }

  void set_money(money_t money);

  [[nodiscard]] constexpr bool
  operator==(const Power&) const noexcept = default;

private:
  friend struct PowerPersistence;

  explicit Power(const power_struct& in) : data_(in) {
    validate(data_);
  }

  [[nodiscard]] const power_struct& get_struct() const noexcept {
    return data_;
  }

  static void validate(const power_struct& data);

  power_struct data_{};
};

/// \brief Persistence hydration boundary between aggregate `power_struct`
/// storage records (used by Glaze JSON reflection) and `Power` entities.
export struct PowerPersistence {
  [[nodiscard]] static const power_struct&
  to_struct(const Power& power) noexcept {
    return power.get_struct();
  }
  [[nodiscard]] static Power from_struct(const power_struct& data) {
    return Power{data};
  }
};

export struct block_struct {
  player_t Playernum{0};
  std::string name;
  std::string motto;
  std::flat_set<player_t> invited;
  std::flat_set<player_t> pledged;
  std::uint32_t members{0};
  population_t popn{0};         /* total population */
  resource_t resource{0};       /* total resource in stock */
  resource_t fuel{0};           /* total fuel in stock */
  resource_t destruct{0};       /* total dest in stock */
  std::uint32_t ships_owned{0}; /* # of ships owned */
  planet_count_t systems_owned{0};
  victory_score_t VPs{0};
  money_t money{0};

  [[nodiscard]] constexpr bool
  operator==(const block_struct&) const noexcept = default;
};

export class Block {
public:
  Block() = delete ("Block requires a player ID");

  explicit Block(player_t id, std::string_view name = {});

  [[nodiscard]] player_t Playernum() const noexcept {
    return data_.Playernum;
  }

  void set_Playernum(player_t p);

  [[nodiscard]] const std::string& name() const noexcept
      [[clang::lifetimebound]] {
    return data_.name;
  }

  void set_name(std::string_view name) {
    data_.name = std::string(name);
  }

  [[nodiscard]] const std::string& motto() const noexcept
      [[clang::lifetimebound]] {
    return data_.motto;
  }

  void set_motto(std::string_view motto) {
    data_.motto = std::string(motto);
  }

  [[nodiscard]] const std::flat_set<player_t>& invited() const noexcept {
    return data_.invited;
  }

  [[nodiscard]] const std::flat_set<player_t>& pledged() const noexcept {
    return data_.pledged;
  }

  [[nodiscard]] std::uint32_t members() const noexcept {
    return data_.members;
  }

  [[nodiscard]] population_t popn() const noexcept {
    return data_.popn;
  }

  [[nodiscard]] resource_t resource() const noexcept {
    return data_.resource;
  }

  [[nodiscard]] resource_t fuel() const noexcept {
    return data_.fuel;
  }

  [[nodiscard]] resource_t destruct() const noexcept {
    return data_.destruct;
  }

  [[nodiscard]] std::uint32_t ships_owned() const noexcept {
    return data_.ships_owned;
  }

  [[nodiscard]] planet_count_t systems_owned() const noexcept {
    return data_.systems_owned;
  }

  void set_systems_owned(planet_count_t systems);

  void increment_systems_owned(planet_count_t delta = 1);

  [[nodiscard]] victory_score_t VPs() const noexcept {
    return data_.VPs;
  }

  [[nodiscard]] money_t money() const noexcept {
    return data_.money;
  }

  /// Clears all invitations and pledges and resets active member count.
  void clear_membership() noexcept {
    data_.invited.clear();
    data_.pledged.clear();
    data_.members = 0;
  }

  /// Resets aggregated member power statistics prior to recomputation.
  void clear_power_stats() noexcept {
    sync_members();
    data_.popn = 0;
    data_.resource = 0;
    data_.fuel = 0;
    data_.destruct = 0;
    data_.ships_owned = 0;
    data_.money = 0;
  }

  /// Accumulates a member race's power report into this bloc's totals.
  void accumulate_member_power(const Power& p) noexcept {
    data_.popn = std::add_sat(data_.popn, p.popn());
    data_.resource = std::add_sat(data_.resource, p.resource());
    data_.fuel = std::add_sat(data_.fuel, p.fuel());
    data_.destruct = std::add_sat(data_.destruct, p.destruct());
    data_.ships_owned = std::add_sat(data_.ships_owned, p.ships_owned());
    data_.money = std::add_sat(data_.money, p.money());
  }

  /// Adds a player as a full member (both invited and pledged).
  void add_member(player_t p) {
    invite(p);
    pledge(p);
  }

  /// Returns whether the given player is a member of this bloc (both invited
  /// and pledged).
  [[nodiscard]] bool is_member(player_t p) const noexcept;

  /// Returns the set of all members (players that are both invited and
  /// pledged).
  [[nodiscard]] std::flat_set<player_t> active_members() const {
    std::flat_set<player_t> result;
    std::ranges::set_intersection(data_.invited, data_.pledged,
                                  std::inserter(result, result.end()));
    return result;
  }

  /// Returns whether the given player is invited to this bloc.
  [[nodiscard]] bool is_invited(player_t p) const noexcept;

  /// Invites the given player to this bloc.
  void invite(player_t p);

  /// Uninvites the given player from this bloc.
  void uninvite(player_t p) noexcept;

  /// Returns whether the given player is pledged to this bloc.
  [[nodiscard]] bool is_pledged(player_t p) const noexcept;

  /// Pledges the given player to this bloc.
  void pledge(player_t p);

  /// Unpledges the given player from this bloc.
  void unpledge(player_t p) noexcept;

  [[nodiscard]] constexpr bool
  operator==(const Block&) const noexcept = default;

private:
  friend struct BlockPersistence;

  explicit Block(const block_struct& in) : data_(in) {
    validate(data_);
  }

  [[nodiscard]] const block_struct& get_struct() const noexcept {
    return data_;
  }

  void sync_members() noexcept {
    const auto count =
        std::ranges::count_if(data_.invited, [&](player_t p) noexcept {
          return data_.pledged.contains(p);
        });
    data_.members = static_cast<std::uint32_t>(count);
  }

  static void validate(const block_struct& data);

  block_struct data_{};
};

/// \brief Persistence hydration boundary between aggregate `block_struct`
/// storage records (used by Glaze JSON reflection) and `Block` entities.
export struct BlockPersistence {
  [[nodiscard]] static const block_struct&
  to_struct(const Block& block) noexcept {
    return block.get_struct();
  }
  [[nodiscard]] static Block from_struct(const block_struct& data) {
    return Block{data};
  }
};

export constexpr double TECH_HYPER_DRIVE = 50.0;
export constexpr double TECH_LASER = 100.0;
export constexpr double TECH_CEW = 150.0;
export constexpr double TECH_VN = 100.0;
export constexpr double TECH_TRACTOR_BEAM = 999.0;
export constexpr double TECH_TRANSPORTER = 999.0;
export constexpr double TECH_AVPM = 250.0;
export constexpr double TECH_CLOAK = 999.0;
export constexpr double TECH_WORMHOLE = 999.0;
export constexpr double TECH_CRYSTAL = 50.0;