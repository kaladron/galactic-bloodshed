// SPDX-License-Identifier: Apache-2.0

/// \file star.cppm
/// \brief Module interface partition for Star entity and system models.

export module gb.entities:star;

import :race;
import :types;
import :tweakables;
import std;

export struct star_struct {
  std::string name; /* name of star */
  std::flat_map<player_t, governor_t>
      governor{}; /* governor managing the system for each empire (defaults to
                     Race::leader_id) */
  std::flat_map<player_t, ap_t> AP{};  /* action pts alotted */
  std::flat_set<player_t> explored{};  /* who's been here */
  std::flat_set<player_t> inhabited{}; /* who lives here now */
  UniverseCoordinates coordinates{};

  std::vector<std::string>
      pnames; /* names of planets (vector size = numplanets) */

  int stability{0};    /* how close to nova it is */
  int nova_stage{0};   /* stage of nova */
  int temperature{0};  /* factor which expresses how hot the star is*/
  double gravity{0.0}; /* attraction of star in "Standards". */

  starnum_t star_id{};
  std::flat_map<player_t, std::flat_map<player_t, std::uint32_t>>
      ground_assaults{}; /* per-turn ground assault tallies [attacker][defender]
                          */

  [[nodiscard]] bool operator==(const star_struct&) const noexcept = default;
};

/// \brief Transition outcome reported by `Star::update_stability()`.
export enum class NovaEvent {
  None,
  Started,
  Ended
};

export class Star {
public:
  Star() = delete;

  explicit Star(starnum_t id, std::string_view name = "",
                UniverseCoordinates coords = {}) {
    if (id < 1) {
      throw std::invalid_argument(
          std::format("Star ID must be >= 1 (got {})", id));
    }
    validate_coordinates(coords);
    data_.star_id = id;
    data_.name = name;
    data_.coordinates = coords;
  }

  /// Records a ground assault by `attacker` against `defender` in this star
  /// system during the current turn.
  void record_ground_assault(player_t attacker, player_t defender,
                             std::uint32_t count = 1) {
    validate_player_id(attacker);
    validate_player_id(defender);
    if (count == 0) {
      return;
    }
    auto& tally = data_.ground_assaults[attacker][defender];
    tally = std::add_sat<std::uint32_t>(tally, count);
  }

  /// Records a ground assault by `attacker` against `defender` in this star
  /// system during the current turn.
  void record_ground_assault(const Race& attacker, const Race& defender,
                             std::uint32_t count = 1) {
    record_ground_assault(attacker.player_id(), defender.player_id(), count);
  }

  /// Returns the number of ground assaults by `attacker` against `defender` in
  /// this star system during the current turn.
  [[nodiscard]] std::uint32_t ground_assault_count(player_t attacker,
                                                   player_t defender) const {
    validate_player_id(attacker);
    validate_player_id(defender);
    const auto att_it = data_.ground_assaults.find(attacker);
    if (att_it == data_.ground_assaults.end()) return 0;
    const auto def_it = att_it->second.find(defender);
    return (def_it != att_it->second.end()) ? def_it->second : 0;
  }

  /// Returns the number of ground assaults by `attacker` against `defender` in
  /// this star system during the current turn.
  [[nodiscard]] std::uint32_t ground_assault_count(const Race& attacker,
                                                   const Race& defender) const {
    return ground_assault_count(attacker.player_id(), defender.player_id());
  }

  /// Clears ground assault tallies between `attacker` and `defender` in this
  /// star system.
  void clear_ground_assaults(player_t attacker, player_t defender) {
    validate_player_id(attacker);
    validate_player_id(defender);
    if (const auto att_it = data_.ground_assaults.find(attacker);
        att_it != data_.ground_assaults.end()) {
      att_it->second.erase(defender);
      if (att_it->second.empty()) {
        data_.ground_assaults.erase(att_it);
      }
    }
  }

  /// Clears ground assault tallies between `attacker` and `defender` in this
  /// star system.
  void clear_ground_assaults(const Race& attacker, const Race& defender) {
    clear_ground_assaults(attacker.player_id(), defender.player_id());
  }

  /// Resets all ground assault tallies in this star system to zero.
  void clear_all_ground_assaults() noexcept {
    data_.ground_assaults.clear();
  }

  [[nodiscard]] std::string get_name() const {
    return data_.name;
  }
  void set_name(std::string_view name) {
    data_.name = name;
  }

  [[nodiscard]] const std::string& get_planet_name(planetnum_t pnum) const {
    if (pnum.value < 1 || std::cmp_greater(pnum.value, data_.pnames.size())) {
      throw std::runtime_error(
          std::format("Planet number {} out of range for star '{}' (has {} "
                      "planets)",
                      pnum, data_.name, data_.pnames.size()));
    }
    return data_.pnames[pnum.value - 1];
  }
  void set_planet_name(planetnum_t pnum, std::string_view name) {
    if (pnum.value < 1) {
      throw std::runtime_error(std::format(
          "Planet number {} out of range for star '{}' (must be >= 1)", pnum,
          data_.name));
    }
    // Resize vector if necessary to accommodate the 1-based planet number
    if (std::cmp_greater(pnum.value, data_.pnames.size())) {
      data_.pnames.resize(pnum.value);
    }
    data_.pnames[pnum.value - 1] = name;
  }
  [[nodiscard]] bool planet_name_isset(planetnum_t pnum) const {
    if (pnum.value < 1 || std::cmp_greater(pnum.value, data_.pnames.size())) {
      throw std::runtime_error(
          std::format("Planet number {} out of range for star '{}' (has {} "
                      "planets)",
                      pnum, data_.name, data_.pnames.size()));
    }
    return !data_.pnames[pnum.value - 1].empty();
  }

  [[nodiscard]] const std::vector<std::string>& planet_names() const noexcept {
    return data_.pnames;
  }

  [[nodiscard]] const std::flat_set<player_t>& explored() const noexcept {
    return data_.explored;
  }

  /// Returns whether this star system has been explored by the given player.
  [[nodiscard]] bool is_explored_by(player_t p) const noexcept;

  /// Marks the star system as explored by the given player.
  void mark_explored_by(player_t p);

  /// Clears exploration status for the given player.
  void clear_explored_by(player_t p) noexcept;

  /// Returns whether any player has explored this star system.
  [[nodiscard]] bool is_explored() const noexcept;

  /// Clears exploration status across all players from this star system.
  void clear_all_explored() noexcept;

  [[nodiscard]] const std::flat_set<player_t>& inhabited() const noexcept {
    return data_.inhabited;
  }

  /// Returns whether this star system is inhabited by the given player.
  [[nodiscard]] bool is_inhabited_by(player_t p) const noexcept;

  /// Marks the star system as inhabited by the given player.
  void mark_inhabited_by(player_t p);

  /// Clears habitation status for the given player.
  void clear_inhabited_by(player_t p) noexcept;

  /// Returns whether any player currently inhabits this star system.
  [[nodiscard]] bool is_inhabited() const noexcept;

  /// Clears all planetary inhabitants across all players from this star system.
  void clear_all_inhabitants() noexcept;

  [[nodiscard]] int numplanets() const {
    return std::saturate_cast<int>(data_.pnames.size());
  }

  /// \brief Returns a random 1-based planet index (1..numplanets).
  [[nodiscard]] planetnum_t get_random_planet_index() const;

  [[nodiscard]] constexpr UniverseCoordinates coordinates() const noexcept {
    return data_.coordinates;
  }
  void set_coordinates(UniverseCoordinates coords) {
    validate_coordinates(coords);
    data_.coordinates = coords;
  }

  // Action points (1-based player ID)
  [[nodiscard]] ap_t AP(player_t playernum) const {
    validate_player_id(playernum);
    const auto it = data_.AP.find(playernum);
    return (it != data_.AP.end()) ? it->second : 0;
  }
  [[nodiscard]] bool has_AP(player_t playernum) const {
    validate_player_id(playernum);
    return data_.AP.contains(playernum);
  }
  [[nodiscard]] bool has_any_AP() const noexcept {
    return !data_.AP.empty();
  }
  void set_AP(player_t playernum, ap_t amount) {
    validate_player_id(playernum);
    if (amount <= 0) {
      data_.AP.erase(playernum);
    } else {
      data_.AP[playernum] = amount;
    }
  }
  void add_AP(player_t playernum, ap_t amount) {
    set_AP(playernum, std::max<ap_t>(0, std::add_sat(AP(playernum), amount)));
  }
  /// \brief Adds action points with saturating arithmetic, capped at `cap`
  /// (defaults to `LIMIT_APs`) and floored at 0.
  void add_AP_capped(player_t playernum, ap_t amount, ap_t cap = LIMIT_APs) {
    set_AP(
        playernum,
        std::min(cap, std::max<ap_t>(0, std::add_sat(AP(playernum), amount))));
  }
  void deduct_AP(player_t playernum, ap_t amount) {
    set_AP(playernum, std::max<ap_t>(0, std::sub_sat(AP(playernum), amount)));
  }

  // Governor managing the system for each empire (1-based player ID, defaults
  // to Race::leader_id)
  [[nodiscard]] governor_t governor(player_t playernum) const {
    validate_player_id(playernum);
    const auto it = data_.governor.find(playernum);
    return (it != data_.governor.end()) ? it->second : Race::leader_id;
  }
  void set_governor(player_t playernum, governor_t gov) {
    validate_player_id(playernum);
    validate_governor_id(gov);
    if (gov == Race::leader_id) {
      data_.governor.erase(playernum);
    } else {
      data_.governor[playernum] = gov;
    }
  }

  // how close to nova it is (0..100)
  [[nodiscard]] int stability() const noexcept {
    return data_.stability;
  }
  void set_stability(int stability) {
    validate_stability(stability);
    data_.stability = stability;
  }

  /// \brief Advances stellar stability and nova progression by one turn update.
  [[nodiscard]] NovaEvent update_stability();

  /// \brief Increases stellar instability by `delta` (clamped at 100) when not
  /// already undergoing a nova.
  void destabilize(int delta) {
    if (delta < 0) {
      throw std::invalid_argument(
          std::format("Star destabilize delta must be >= 0 (got {})", delta));
    }
    if (data_.nova_stage == 0 && delta > 0) {
      data_.stability = std::min(100, std::add_sat(data_.stability, delta));
    }
  }

  // stage of nova (>= 0)
  [[nodiscard]] int nova_stage() const noexcept {
    return data_.nova_stage;
  }
  void set_nova_stage(int stage) {
    validate_nova_stage(stage);
    data_.nova_stage = stage;
  }

  // factor which expresses how hot the star is (>= 0)
  [[nodiscard]] int temperature() const noexcept {
    return data_.temperature;
  }
  void set_temperature(int temp) {
    validate_temperature(temp);
    data_.temperature = temp;
  }

  // attraction of star in "Standards" (finite, >= 0.0).
  [[nodiscard]] double gravity() const noexcept {
    return data_.gravity;
  }
  void set_gravity(double grav) {
    validate_gravity(grav);
    data_.gravity = grav;
  }

  /// Checks whether a player and governor have administrative control of this
  /// star system.
  [[nodiscard]] bool control(player_t, governor_t) const;

  [[nodiscard]] starnum_t star_id() const {
    return data_.star_id;
  }

  [[nodiscard]] bool operator==(const Star&) const noexcept = default;

private:
  friend struct StarPersistence;

  explicit Star(const star_struct& in);

  [[nodiscard]] const star_struct& get_struct() const noexcept {
    return data_;
  }

  static void validate_player_id(player_t playernum) {
    if (playernum < 1) {
      throw std::out_of_range(std::format(
          "Player ID {} out of range (must be >= 1)", playernum.value));
    }
  }
  static void validate_governor_id(governor_t gov) {
    if (gov < 1) {
      throw std::out_of_range(
          std::format("Governor ID {} out of range (must be >= 1)", gov.value));
    }
  }
  static void validate_coordinates(UniverseCoordinates coords) {
    if (!std::isfinite(coords.x) || !std::isfinite(coords.y)) {
      throw std::invalid_argument("Star coordinates must be finite");
    }
  }
  static void validate_stability(int stability) {
    if (stability < 0 || stability > 100) {
      throw std::invalid_argument(std::format(
          "Star stability must be in [0, 100] (got {})", stability));
    }
  }
  static void validate_nova_stage(int stage) {
    if (stage < 0) {
      throw std::invalid_argument(
          std::format("Star nova_stage must be >= 0 (got {})", stage));
    }
  }
  static void validate_temperature(int temp) {
    if (temp < 0) {
      throw std::invalid_argument(
          std::format("Star temperature must be >= 0 (got {})", temp));
    }
  }
  static void validate_gravity(double grav) {
    if (!std::isfinite(grav) || grav < 0.0) {
      throw std::invalid_argument(
          std::format("Star gravity must be finite and >= 0 (got {})", grav));
    }
  }

  star_struct data_{};
};

/// \brief Persistence hydration boundary between aggregate `star_struct`
/// storage records (used by Glaze JSON reflection) and `Star` entities.
export struct StarPersistence {
  [[nodiscard]] static const star_struct& to_struct(const Star& star) noexcept {
    return star.get_struct();
  }
  [[nodiscard]] static Star from_struct(const star_struct& data) {
    return Star{data};
  }
};
