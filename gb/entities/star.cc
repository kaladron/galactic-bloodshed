// SPDX-License-Identifier: Apache-2.0

/// \file star.cc
/// \brief Star class member functions.

module gb.entities;

namespace {

void hydrate_governors(const std::flat_map<player_t, governor_t>& in,
                       std::flat_map<player_t, governor_t>& out) {
  for (const auto [player, gov] : in) {
    entity_detail::require_positive(player, "Star governor player ID");
    entity_detail::require_positive(gov, "Star governor ID");
    if (gov != Race::leader_id) {
      out.emplace(player, gov);
    }
  }
}

void hydrate_ap(const std::flat_map<player_t, ap_t>& in,
                std::flat_map<player_t, ap_t>& out) {
  for (const auto [player, ap] : in) {
    entity_detail::require_positive(player, "Star AP player ID");
    entity_detail::require_non_negative(ap, "Star AP");
    if (ap > 0) {
      out.emplace(player, ap);
    }
  }
}

void hydrate_player_set(const std::flat_set<player_t>& in,
                        std::flat_set<player_t>& out, std::string_view field) {
  for (const player_t player : in) {
    entity_detail::require_positive(player,
                                    std::format("Star {} player ID", field));
    out.insert(player);
  }
}

void hydrate_ground_assaults(
    const std::flat_map<player_t, std::flat_map<player_t, std::uint32_t>>& in,
    std::flat_map<player_t, std::flat_map<player_t, std::uint32_t>>& out) {
  for (const auto [attacker, targets] : in) {
    entity_detail::require_positive(attacker,
                                    "Star ground_assaults attacker ID");
    std::flat_map<player_t, std::uint32_t> cleaned;
    for (const auto [defender, count] : targets) {
      entity_detail::require_positive(defender,
                                      "Star ground_assaults defender ID");
      if (count > 0) {
        cleaned.emplace(defender, count);
      }
    }
    if (!cleaned.empty()) {
      out.emplace(attacker, std::move(cleaned));
    }
  }
}

}  // namespace

Star::Star(const star_struct& in) {
  entity_detail::require_positive(in.star_id, "Star ID");
  entity_detail::require_finite_coords(in.coordinates, "Star coordinates");
  entity_detail::require_in_range(in.stability, 0, 100, "Star stability");
  entity_detail::require_non_negative(in.nova_stage, "Star nova_stage");
  entity_detail::require_non_negative(in.temperature, "Star temperature");
  entity_detail::require_finite_non_negative(in.gravity, "Star gravity");

  data_.star_id = in.star_id;
  data_.name = in.name;
  data_.coordinates = in.coordinates;
  data_.pnames = in.pnames;
  data_.stability = in.stability;
  data_.nova_stage = in.nova_stage;
  data_.temperature = in.temperature;
  data_.gravity = in.gravity;

  hydrate_governors(in.governor, data_.governor);
  hydrate_ap(in.AP, data_.AP);
  hydrate_player_set(in.explored, data_.explored, "explored");
  hydrate_player_set(in.inhabited, data_.inhabited, "inhabited");
  hydrate_ground_assaults(in.ground_assaults, data_.ground_assaults);
}

bool Star::control(player_t Playernum, governor_t Governor) const {
  entity_detail::require_id_in_range(Playernum, "Player ID");
  entity_detail::require_id_in_range(Governor, "Governor ID");
  return Race::is_leader(Governor) || governor(Playernum) == Governor;
}

bool Star::is_explored_by(player_t p) const noexcept {
  return data_.explored.contains(p);
}

void Star::mark_explored_by(player_t p) {
  entity_detail::require_id_in_range(p, "Player ID");
  data_.explored.insert(p);
}

void Star::clear_explored_by(player_t p) noexcept {
  data_.explored.erase(p);
}

bool Star::is_explored() const noexcept {
  return !data_.explored.empty();
}

void Star::clear_all_explored() noexcept {
  data_.explored.clear();
}

bool Star::is_inhabited_by(player_t p) const noexcept {
  return data_.inhabited.contains(p);
}

void Star::mark_inhabited_by(player_t p) {
  entity_detail::require_id_in_range(p, "Player ID");
  data_.inhabited.insert(p);
}

void Star::clear_inhabited_by(player_t p) noexcept {
  data_.inhabited.erase(p);
}

bool Star::is_inhabited() const noexcept {
  return !data_.inhabited.empty();
}

void Star::clear_all_inhabitants() noexcept {
  data_.inhabited.clear();
}

planetnum_t Star::get_random_planet_index() const {
  if (numplanets() == 0) {
    return planetnum_t{0};
  }
  return uniform_rand(planetnum_t::value_type{1}, numplanets());
}

NovaEvent Star::update_stability() {
  if (data_.nova_stage > 0) {
    if (data_.nova_stage > TERMINAL_NOVA_STAGE) {
      data_.stability = 20;
      data_.nova_stage = 0;
      return NovaEvent::Ended;
    }
    ++data_.nova_stage;
    return NovaEvent::None;
  }
  if (data_.stability > 20) {
    const int delta = uniform_rand(-1, 3);
    if (data_.stability + delta > 100) {
      data_.stability = 100;
      data_.nova_stage = 1;
      return NovaEvent::Started;
    }
    data_.stability += delta;
    return NovaEvent::None;
  }
  const int delta = uniform_rand(-1, 1);
  data_.stability = std::max(0, data_.stability + delta);
  return NovaEvent::None;
}
