// SPDX-License-Identifier: Apache-2.0

/// \file star.cc
/// \brief Star class member functions.

module gb.entities;

bool Star::control(player_t Playernum, governor_t Governor) const {
  return Race::is_leader(Governor) || governor(Playernum) == Governor;
}

bool Star::is_explored_by(player_t p) const noexcept {
  return data_.explored.contains(p);
}

void Star::mark_explored_by(player_t p) noexcept {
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

void Star::mark_inhabited_by(player_t p) noexcept {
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
  if (numplanets() <= 0) {
    return planetnum_t{0};
  }
  return uniform_rand(1, numplanets());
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
