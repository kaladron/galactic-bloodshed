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
};

export class Star {
public:
  Star(const star_struct& in) : data_(in) {
    if (data_.star_id < 1) {
      throw std::invalid_argument(
          std::format("Star ID must be >= 1 (got {})", data_.star_id));
    }
  }
  explicit Star(starnum_t id, std::string_view name = "",
                UniverseCoordinates coords = {}) {
    if (id < 1) {
      throw std::invalid_argument(
          std::format("Star ID must be >= 1 (got {})", id));
    }
    data_.star_id = id;
    data_.name = name;
    data_.coordinates = coords;
  }

  /// Records a ground assault by `attacker` against `defender` in this star
  /// system during the current turn.
  void record_ground_assault(player_t attacker, player_t defender,
                             std::uint32_t count = 1) {
    if (attacker < 1 || defender < 1) {
      throw std::out_of_range(
          std::format("Ground assault player IDs must be >= 1 (got {}, {})",
                      attacker.value, defender.value));
    }
    data_.ground_assaults[attacker][defender] += count;
  }

  /// Records a ground assault by `attacker` against `defender` in this star
  /// system during the current turn.
  void record_ground_assault(const Race& attacker, const Race& defender,
                             std::uint32_t count = 1) {
    record_ground_assault(attacker.Playernum, defender.Playernum, count);
  }

  /// Returns the number of ground assaults by `attacker` against `defender` in
  /// this star system during the current turn.
  [[nodiscard]] std::uint32_t ground_assault_count(player_t attacker,
                                                   player_t defender) const {
    if (attacker < 1 || defender < 1) {
      throw std::out_of_range(
          std::format("Ground assault player IDs must be >= 1 (got {}, {})",
                      attacker.value, defender.value));
    }
    const auto att_it = data_.ground_assaults.find(attacker);
    if (att_it == data_.ground_assaults.end()) return 0;
    const auto def_it = att_it->second.find(defender);
    return (def_it != att_it->second.end()) ? def_it->second : 0;
  }

  /// Returns the number of ground assaults by `attacker` against `defender` in
  /// this star system during the current turn.
  [[nodiscard]] std::uint32_t ground_assault_count(const Race& attacker,
                                                   const Race& defender) const {
    return ground_assault_count(attacker.Playernum, defender.Playernum);
  }

  /// Clears ground assault tallies between `attacker` and `defender` in this
  /// star system.
  void clear_ground_assaults(player_t attacker, player_t defender) {
    if (attacker < 1 || defender < 1) {
      throw std::out_of_range(
          std::format("Ground assault player IDs must be >= 1 (got {}, {})",
                      attacker.value, defender.value));
    }
    if (const auto att_it = data_.ground_assaults.find(attacker);
        att_it != data_.ground_assaults.end()) {
      att_it->second.erase(defender);
    }
  }

  /// Clears ground assault tallies between `attacker` and `defender` in this
  /// star system.
  void clear_ground_assaults(const Race& attacker, const Race& defender) {
    clear_ground_assaults(attacker.Playernum, defender.Playernum);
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

  std::flat_set<player_t>& explored() noexcept {
    return data_.explored;
  }
  [[nodiscard]] const std::flat_set<player_t>& explored() const noexcept {
    return data_.explored;
  }

  /// Returns whether this star system has been explored by the given player.
  [[nodiscard]] bool is_explored_by(player_t p) const noexcept;

  /// Marks the star system as explored by the given player.
  void mark_explored_by(player_t p) noexcept;

  /// Clears exploration status for the given player.
  void clear_explored_by(player_t p) noexcept;

  /// Returns whether any player has explored this star system.
  [[nodiscard]] bool is_explored() const noexcept;

  /// Clears exploration status across all players from this star system.
  void clear_all_explored() noexcept;

  std::flat_set<player_t>& inhabited() noexcept {
    return data_.inhabited;
  }
  [[nodiscard]] const std::flat_set<player_t>& inhabited() const noexcept {
    return data_.inhabited;
  }

  /// Returns whether this star system is inhabited by the given player.
  [[nodiscard]] bool is_inhabited_by(player_t p) const noexcept;

  /// Marks the star system as inhabited by the given player.
  void mark_inhabited_by(player_t p) noexcept;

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
  constexpr UniverseCoordinates& coordinates() noexcept {
    return data_.coordinates;
  }
  constexpr void set_coordinates(UniverseCoordinates coords) noexcept {
    data_.coordinates = coords;
  }

  // Action points (1-based player ID)
  ap_t& AP(player_t playernum) {
    validate_player_id(playernum);
    return data_.AP[playernum];
  }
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
    set_AP(playernum,
           std::max<ap_t>(
               0, std::add_sat(std::as_const(*this).AP(playernum), amount)));
  }
  /// \brief Adds action points with saturating arithmetic, capped at `cap`
  /// (defaults to `LIMIT_APs`) and floored at 0.
  void add_AP_capped(player_t playernum, ap_t amount, ap_t cap = LIMIT_APs) {
    set_AP(playernum,
           std::min(cap, std::max<ap_t>(
                             0, std::add_sat(std::as_const(*this).AP(playernum),
                                             amount))));
  }
  void deduct_AP(player_t playernum, ap_t amount) {
    set_AP(playernum,
           std::max<ap_t>(
               0, std::sub_sat(std::as_const(*this).AP(playernum), amount)));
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
    if (gov == Race::leader_id) {
      data_.governor.erase(playernum);
    } else {
      data_.governor[playernum] = gov;
    }
  }

  // how close to nova it is
  int& stability() {
    return data_.stability;
  }
  [[nodiscard]] int stability() const {
    return data_.stability;
  }

  // stage of nova
  int& nova_stage() {
    return data_.nova_stage;
  }
  [[nodiscard]] int nova_stage() const {
    return data_.nova_stage;
  }

  // factor which expresses how hot the star is
  int& temperature() {
    return data_.temperature;
  }
  [[nodiscard]] int temperature() const {
    return data_.temperature;
  }

  // attraction of star in "Standards".
  double& gravity() {
    return data_.gravity;
  }
  [[nodiscard]] double gravity() const {
    return data_.gravity;
  }

  /// Checks whether a player and governor have administrative control of this
  /// star system.
  [[nodiscard]] bool control(player_t, governor_t) const;

  [[nodiscard]] star_struct get_struct() const {
    return data_;
  }

  [[nodiscard]] starnum_t star_id() const {
    return data_.star_id;
  }

private:
  static void validate_player_id(player_t playernum) {
    if (playernum < 1) {
      throw std::out_of_range(std::format(
          "Player ID {} out of range (must be >= 1)", playernum.value));
    }
  }

  star_struct data_{};
};
