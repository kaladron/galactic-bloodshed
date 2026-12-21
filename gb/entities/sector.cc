// SPDX-License-Identifier: Apache-2.0

/// \file sector.cc
/// \brief Sector domain object implementations.

module;

import std;

module gb.entities;

// Population operation implementations with invariant protection
namespace {
// Reasonable maximum population per sector
constexpr population_t max_population_per_sector = 10'000'000;

template <typename T>
[[nodiscard]] T clamp_non_negative(T val, std::string_view field) noexcept {
  if (val < 0) {
    log_invariant_violation("Sector", field, val, T{0});
    return T{0};
  }
  return val;
}

[[nodiscard]] Percentage clamp_percentage(int val,
                                          std::string_view field) noexcept {
  const Percentage clamped = Percentage::clamped(val);
  if (val != clamped.value()) {
    log_invariant_violation("Sector", field, val, clamped.value());
  }
  return clamped;
}
}  // namespace

void Sector::set_popn_exact(population_t val) noexcept {
  data_.popn = clamp_non_negative(val, "popn");
}

void Sector::set_troops_exact(population_t val) noexcept {
  data_.troops = clamp_non_negative(val, "troops");
}

void Sector::set_crystals(resource_t val) noexcept {
  data_.crystals = clamp_non_negative(val, "crystals");
}

void Sector::set_resource(resource_t val) noexcept {
  data_.resource = clamp_non_negative(val, "resource");
}

void Sector::add_popn(population_t amount) noexcept {
  if (amount == 0) return;

  const population_t sum = std::add_sat(data_.popn, amount);
  if (sum > max_population_per_sector) {
    log_invariant_violation("Sector", "popn",
                            std::format("{} + {}", data_.popn, amount),
                            max_population_per_sector);
    data_.popn = max_population_per_sector;
  } else {
    data_.popn = std::max<population_t>(0, sum);
  }
}

void Sector::subtract_popn(population_t amount) noexcept {
  if (amount == 0) return;

  if (amount < 0) {
    log_invariant_violation("Sector", "popn",
                            std::format("subtract {}", amount),
                            "negative amount ignored");
    return;
  }

  // Log if trying to subtract more than available
  if (amount > data_.popn) {
    log_invariant_violation("Sector", "popn",
                            std::format("subtract {}", amount), "clamped to 0");
    data_.popn = 0;
  } else {
    data_.popn -= amount;
  }
}

void Sector::transfer_popn_to(Sector& dest, population_t amount) noexcept {
  if (amount == 0 || &dest == this) return;

  if (amount < 0) {
    log_invariant_violation("Sector", "transfer_popn",
                            std::format("transfer {}", amount),
                            "negative amount ignored");
    return;
  }

  // Check if transfer amount exceeds source
  if (amount > data_.popn) {
    log_invariant_violation(
        "Sector", "transfer_popn",
        std::format("transfer {} from sector with {}", amount, data_.popn),
        "clamped to available");
    amount = data_.popn;
  }

  // Perform atomic transfer
  data_.popn -= amount;
  dest.add_popn(amount);
  if (!dest.is_owned() && dest.data_.popn > 0 && data_.owner.has_value()) {
    dest.claim(*data_.owner);
  }
}

void Sector::add_troops(population_t amount) noexcept {
  if (amount == 0) return;

  const population_t sum = std::add_sat(data_.troops, amount);
  if (sum > max_population_per_sector) {
    log_invariant_violation("Sector", "troops",
                            std::format("{} + {}", data_.troops, amount),
                            max_population_per_sector);
    data_.troops = max_population_per_sector;
  } else {
    data_.troops = std::max<population_t>(0, sum);
  }
}

void Sector::subtract_troops(population_t amount) noexcept {
  if (amount == 0) return;

  if (amount < 0) {
    log_invariant_violation("Sector", "troops",
                            std::format("subtract {}", amount),
                            "negative amount ignored");
    return;
  }

  if (amount > data_.troops) {
    log_invariant_violation("Sector", "troops",
                            std::format("subtract {}", amount), "clamped to 0");
    data_.troops = 0;
  } else {
    data_.troops -= amount;
  }
}

void Sector::adjust_mobilization(int delta) noexcept {
  data_.mobilization.adjust(delta);
}

void Sector::set_mobilization_bounded(int val) noexcept {
  data_.mobilization = clamp_percentage(val, "mobilization");
}

// Resource operation implementations
void Sector::add_resource(resource_t amount) noexcept {
  if (amount == 0) return;

  if (amount < 0) {
    log_invariant_violation("Sector", "resource", std::format("add {}", amount),
                            "negative amount ignored");
    return;
  }

  data_.resource = std::add_sat(data_.resource, amount);
}

void Sector::subtract_resource(resource_t amount) noexcept {
  if (amount == 0) return;

  if (amount < 0) {
    log_invariant_violation("Sector", "resource",
                            std::format("subtract {}", amount),
                            "negative amount ignored");
    return;
  }

  // Log if trying to subtract more than available
  if (amount > data_.resource) {
    log_invariant_violation("Sector", "resource",
                            std::format("subtract {}", amount), "clamped to 0");
    data_.resource = 0;
  } else {
    data_.resource -= amount;
  }
}

resource_t Sector::deplete_resource(resource_t amount) noexcept {
  if (amount <= 0) return 0;

  const resource_t actual = std::min(amount, data_.resource);
  data_.resource -= actual;
  return actual;
}

// Efficiency and fertility operation implementations (0-100 bounds)
void Sector::set_fert(int val) noexcept {
  data_.fert = clamp_percentage(val, "fert");
}

void Sector::set_efficiency_bounded(int eff) noexcept {
  data_.eff = clamp_percentage(eff, "eff");
}

void Sector::improve_efficiency(int delta) noexcept {
  if (delta == 0) return;

  if (delta < 0) {
    log_invariant_violation(
        "Sector", "eff",
        std::format("improve_efficiency with negative delta {}", delta),
        "use degrade_efficiency instead");
    return;
  }

  data_.eff.adjust(delta);
}

void Sector::degrade_efficiency(int delta) noexcept {
  if (delta == 0) return;

  if (delta < 0) {
    log_invariant_violation(
        "Sector", "eff",
        std::format("degrade_efficiency with negative delta {}", delta),
        "use improve_efficiency instead");
    return;
  }

  // Normal operation: degrade by delta, clamping to zero
  // Don't log if delta exceeds current eff - this is expected in combat
  data_.eff.adjust(-delta);
}

void Sector::apply_supernova(int stage) noexcept {
  // Heavy element nucleosynthesis from stellar radiation deposits mineral
  // resources.
  data_.resource =
      std::add_sat<resource_t>(data_.resource, NOVA_RESOURCE_DEPOSIT);

  // Intense thermal and ionizing radiation degrades planetary agricultural
  // fertility.
  data_.fert -= (data_.fert.value() * NOVA_FERTILITY_LOSS.value()) / 100;

  // Stage 14 represents the terminal stellar explosion, completely incinerating
  // all life and surface infrastructure.
  if (stage >= TERMINAL_NOVA_STAGE) {
    clear_colony();
  } else {
    // Active nova radiation: kills approximately 50% of the living population
    // per turn.
    auto deaths =
        round_rand(data_.popn, NOVA_RADIATION_CASUALTY_RATE.as_fraction());
    subtract_popn(deaths);
  }

  clear_owner_if_empty();
}

void Sector::recover_fertility(const Race& race) noexcept {
  if (!is_wasted() && race.fertilize() > 0 && data_.fert < 100 &&
      success(race.fertilize().value())) {
    ++data_.fert;
  }

  if (is_wasted() && success(NATURAL_REPAIR)) {
    data_.condition = data_.type;
  }
}

void Sector::update_efficiency(const Race& race,
                               const Planet& planet) noexcept {
  if (!data_.owner) return;

  if (data_.eff < 100) {
    const int chance =
        round_rand(planet.colony(*data_.owner).tax().complement().value(),
                   race.sector_compatibility(*this));
    if (success(chance)) {
      improve_efficiency(round_rand(race.metabolism()));
      if (data_.eff >= 100) {
        plate();
      }
    }
  } else {
    plate();
  }
}

Stockpile Sector::produce_resources(const Race& race) noexcept {
  if (!is_owned() || data_.resource <= 0 || !success(data_.eff)) {
    return {};
  }

  const double eff_scale =
      uniform_rand(1.0, std::max(1.0, data_.eff.as_double()));
  auto prod = round_rand<resource_t>(race.metabolism() * eff_scale);
  prod = std::clamp(prod, resource_t{0}, data_.resource);
  if (prod == 0) return {};

  data_.resource -= prod;

  const auto pfuel = prod * (1 + (data_.condition == SectorType::SEC_GAS));

  if (success(static_cast<int>(data_.mobilization))) {
    return Stockpile{.destruct = prod, .fuel = pfuel};
  }
  return Stockpile{.resources = prod, .fuel = pfuel};
}

bool Sector::mine_crystals(const Race& race) noexcept {
  if (!is_owned() || data_.crystals == 0 || !race.discoveries().crystal ||
      !success(static_cast<int>(data_.eff))) {
    return false;
  }
  --data_.crystals;
  return true;
}

population_t calculate_migrating_colonists(const Race& race,
                                           double compatibility,
                                           const Sector& target,
                                           population_t available_migrants) {
  if (available_migrants <= 0 || target.is_owned()) {
    return 0;
  }
  const double likes_factor = race.sector_compatibility(target);
  const double move_calc = static_cast<double>(available_migrants) *
                           compatibility * likes_factor / 100.0;
  return std::clamp(std::lround(move_calc), population_t{0},
                    available_migrants);
}

population_t calculate_population_change(const Race& race, const Sector& s,
                                         population_t maxsup) {
  const population_t popn = s.get_popn();
  if (popn <= 0) {
    return 0;
  }

  const population_t diff = popn - maxsup;

  if (diff < 0) {
    if (popn >= race.number_sexes()) {
      return round_rand(-diff, race.birthrate());
    }
    return 0;
  }

  if (diff == 0) {
    return 0;
  }

  // Overpopulation starvation die-off: range [0, min(2 * diff, popn)]
  const population_t max_die_off = std::min(
      std::mul_sat<population_t>(OVERPOPULATION_DIE_OFF_MULTIPLIER, diff),
      popn);
  return -uniform_rand(0, max_die_off);
}
