// SPDX-License-Identifier: Apache-2.0

/// \file shootblast.cc
/// \brief Ship-to-ship, planet-to-ship, and orbital bombardment combat
/// resolution.

module;

import std;

module gb.mechanics;

struct SalvoHitRoll {
  hit_count_t hits{0};
  hit_odds_t probability{0};
};

static std::pair<radiation_t, radiation_t> do_radiation(Ship& ship, double tech,
                                                        hit_count_t hits);
static ShipShotResult
do_damage(EntityManager& em, ShipShotAttackerKind attacker_kind,
          std::optional<player_t> who, std::string attacker_display, Ship& ship,
          double tech, weapon_power_t strength, hit_count_t hits,
          armor_t defense, guntype_t caliber, double range,
          ShipShotWeaponKind weapon, hit_odds_t hit_probability);

static std::tuple<bool, speed_t, ship_size_t>
ship_disposition(const Ship& ship);
static SalvoHitRoll roll_cew_hits(double dist, weapon_power_t cew_strength,
                                  CewRange cew_range);
static SalvoHitRoll roll_salvo_hits(double dist, bool focus,
                                    weapon_power_t guns, double tech,
                                    damage_t fdam, bool fevade, bool tevade,
                                    speed_t fspeed, speed_t tspeed,
                                    ship_size_t tbody, guntype_t caliber,
                                    armor_t defense);
static hit_odds_t cew_hit_odds(double dist, CewRange cew_range);
static CriticalHitResult do_critical_hits(hit_count_t penetrate, Ship& ship,
                                          guntype_t caliber);

std::optional<ShipShotResult>
shoot_ship_to_ship(EntityManager& em, const Ship& attacker, Ship& target,
                   const weapon_power_t cew_strength,
                   const weapon_range_t range, const bool ignore) {
  if (cew_strength <= 0) return std::nullopt;

  if (!attacker.alive() && !ignore) return std::nullopt;
  if (!target.alive()) return std::nullopt;
  const auto attacker_star =
      unberthed_frame(attacker.location()).and_then(enclosing_star);
  const auto target_star =
      unberthed_frame(target.location()).and_then(enclosing_star);
  if (!attacker_star || !target_star || *attacker_star != *target_star) {
    return std::nullopt;
  }
  if (attacker.has_switch() && !attacker.on()) return std::nullopt;

  /* compute caliber: CEWs fire equivalent destruct units (LIGHT caliber) */
  const auto caliber =
      (range != 0) ? guntype_t::LIGHT : attacker.current_caliber();

  double dist = [&attacker, &target]() -> double {
    if (attacker.type() ==
        ShipType::STYPE_MISSILE) /* missiles hit at point blank range */
      return 0.0;

    double dist = attacker.coordinates().distance_to(target.coordinates());
    if (attacker.type() ==
        ShipType::STYPE_MINE) { /* compute the effective range */
      dist *= dist / 200.0;     /* mines are very effective inside 200 */
    }
    return dist;
  }();

  if (dist > attacker.gun_range()) return std::nullopt;

  /* attack parameters */
  auto [fevade, fspeed, fbody] = ship_disposition(attacker);
  auto [tevade, tspeed, tbody] = ship_disposition(target);
  auto defense = getdefense(em, target);

  bool focus = attacker.is_laser_on() && attacker.focus();

  const auto [hits, hit_probability] =
      (range != 0) ? roll_cew_hits(dist, cew_strength, attacker.cew_range())
                   : roll_salvo_hits(dist, focus, cew_strength, attacker.tech(),
                                     attacker.damage(), fevade, tevade, fspeed,
                                     tspeed, tbody, caliber, defense);

  // mode is whether a ship has been set to radiative with the orders command.
  if (attacker.mode()) {
    const auto [dosage, total_rad] =
        do_radiation(target, attacker.tech(), hits);
    return ShipShotResult{
        .attacker_kind = ShipShotAttackerKind::Ship,
        .attacker_player = attacker.owner().value_or(player_t{0}),
        .attacker_display = std::format("{}", attacker),
        .target_location_display = dispshiploc(em, target),
        .target_display = std::format("{}", target),
        .target_alive = target.alive(),
        .weapon = ShipShotWeaponKind::Radiation,
        .strength = cew_strength,
        .range = dist,
        .hits = hits,
        .hit_probability = hit_probability,
        .damage = dosage,
        .total_damage = target.damage(),
        .radiation_dosage = dosage,
        .total_radiation = total_rad,
    };
  }

  if (caliber == guntype_t::NONE) return std::nullopt;

  // CEW, destruct, lasers
  const auto weapon = [range, &attacker, caliber]() -> ShipShotWeaponKind {
    if (range != 0) return ShipShotWeaponKind::Cew;

    if (attacker.is_laser_on()) {
      return attacker.focus() ? ShipShotWeaponKind::FocusedLaser
                              : ShipShotWeaponKind::Laser;
    }

    switch (caliber) {
      case guntype_t::LIGHT:
      case guntype_t::NONE:
        return ShipShotWeaponKind::LightGuns;
      case guntype_t::MEDIUM:
        return ShipShotWeaponKind::MediumGuns;
      case guntype_t::HEAVY:
        return ShipShotWeaponKind::HeavyGuns;
    }
  }();

  return do_damage(em, ShipShotAttackerKind::Ship, attacker.owner(),
                   std::format("{}", attacker), target, attacker.tech(),
                   cew_strength, hits, defense, caliber, dist, weapon,
                   hit_probability);
}

std::optional<ShipShotResult> shoot_planet_to_ship(EntityManager& em,
                                                   const Race& race, Ship& ship,
                                                   weapon_power_t strength) {
  if (strength <= 0) return std::nullopt;
  if (!ship.alive()) return std::nullopt;
  if (!unberthed_frame(ship.location()).and_then(enclosing_planet)) {
    return std::nullopt;
  }

  auto [evade, speed, body] = ship_disposition(ship);

  const auto [hits, hit_probability] =
      roll_salvo_hits(0.0, false, strength, race.tech(), 0, evade, false, speed,
                      0, body, guntype_t::MEDIUM, 1);

  return do_damage(em, ShipShotAttackerKind::Planet, race.player_id(), {}, ship,
                   race.tech(), strength, hits, 0, guntype_t::MEDIUM, 0.0,
                   ShipShotWeaponKind::MediumGuns, hit_probability);
}

/**
 * @return Result containing number of sectors destroyed and which players were
 * hit.
 */
std::optional<BombardResult>
shoot_ship_to_planet(EntityManager& em, const Ship& ship, Planet& pl,
                     weapon_power_t strength, Coordinates target_sector,
                     SectorMap& smap, bool ignore, guntype_t caliber) {
  if (strength <= 0) return std::nullopt;
  if (!ship.alive() && !ignore) return std::nullopt;
  if (ship.has_switch() && !ship.on()) return std::nullopt;
  if (!unberthed_frame(ship.location()).and_then(enclosing_planet)) {
    return std::nullopt;
  }
  if (!pl.is_valid(target_sector)) return std::nullopt;

  sector_count_t numdest{0};
  std::flat_set<player_t> nuked{};

  double r = .4 * strength;
  if (caliber == guntype_t::NONE) {
    /* figure out the appropriate gun caliber if not given*/
    if (ship.fire_laser()) {
      caliber = guntype_t::LIGHT;
    } else {
      const auto* battery = ship.active_gun_battery();
      caliber = battery ? battery->caliber() : guntype_t::LIGHT;
    }
  }

  auto& target = smap.get(target_sector);
  player_t oldowner = target.get_owner();

  for (auto& s : smap) {
    const double d = pl.cylindrical_distance(s.coords(), target_sector);

    if (d <= r) {
      double fac = SECTOR_DAMAGE * static_cast<double>(strength) *
                   static_cast<double>(gun_caliber(caliber)) / (d + 1.);

      const player_t sector_owner = s.get_owner();
      if (sector_owner != 0) {
        const auto clamp_to_popn = [](double x) -> population_t {
          return x > 0.0 ? saturate_trunc<population_t>(x) : 0;
        };
        if (s.get_popn()) {
          const population_t max_civ_kills =
              clamp_to_popn((fac / 10.0) * static_cast<double>(s.get_popn()));
          const population_t kills =
              uniform_rand<population_t>(0, max_civ_kills) /
              (1 + s.is_plated());
          s.subtract_popn(kills);
        }
        // Entrenched troops are sheltered unless blast intensity exceeds
        // TROOP_BOMBARD_FORTIFICATION_SCALE times the sector defense bonus.
        if (s.get_troops() &&
            (fac > TROOP_BOMBARD_FORTIFICATION_SCALE *
                       static_cast<double>(s.defense_bonus()))) {
          const population_t max_mil_kills =
              clamp_to_popn((fac / 20.0) * static_cast<double>(s.get_troops()));
          const population_t kills =
              uniform_rand<population_t>(0, max_mil_kills) /
              (1 + s.is_plated());
          s.set_troops(kills >= s.get_troops() ? 0 : s.get_troops() - kills);
        }

        s.clear_owner_if_empty();
      }

      // High-intensity blasts can strip surface terraforming back to the
      // sector's underlying geological type.
      if (fac >= TERRAFORM_STRIP_BLAST_THRESHOLD && !uniform_rand(0, 10)) {
        if (uniform_rand(0, 6) >= s.defense_bonus())
          s.set_condition(s.get_type());
      }

      if (round_rand(fac) > s.defense_bonus() * uniform_rand(0, 10)) {
        if (sector_owner != 0) nuked.insert(sector_owner);
        s.clear_popn();
        s.set_troops(uniform_rand(0, s.get_troops()));
        s.clear_owner_if_empty(); /* troops may survive this */
        s.clear_efficiency();
        s.set_resource(s.get_resource() / (static_cast<int>(fac) + 1));
        s.set_mobilization(0);
        s.set_fert(0); /*all is lost !*/
        s.set_crystals(uniform_rand(0, s.get_crystals()));
        s.set_condition(SectorType::SEC_WASTED);
        numdest++;
      } else {
        const int blast_loss = static_cast<int>(std::min(fac, 100.0));
        s.adjust_fertility(-blast_loss);
        s.degrade_efficiency(
            static_cast<int>(std::clamp(std::lround(fac), 0L, 100L)));
        s.adjust_mobilization(-blast_loss);
        s.deplete_resource(std::lround(fac));
      }
    }
  }
  pl.recalculate_mobilization(smap);
  const auto num_sectors = pl.num_sectors();

  /* planet toxicity goes up a bit */
  pl.adjust_toxicity(static_cast<int>(
      pl.toxic().complement().as_double() *
      (static_cast<double>(numdest) / static_cast<double>(num_sectors))));

  return BombardResult{
      .ship_display = std::format("{}", ship),
      .location_display = dispshiploc(em, ship),
      .previous_sector_owner = oldowner,
      .sectors_destroyed = numdest,
      .nuked_players = std::move(nuked),
  };
}

static std::pair<radiation_t, radiation_t> do_radiation(Ship& ship, double tech,
                                                        hit_count_t hits) {
  const double fac = p_factor(tech, ship.tech());

  const hit_count_t armor_reduction = hits / HITS_PER_ARMOR_PENETRATION;
  const armor_t arm = ship.effective_armor() - armor_reduction;
  const auto body = std::max<ship_size_t>(1, ship.shipbody());

  const double r = std::pow(fac, arm.as_double());
  const hit_count_t penetrate = binomial_rand(hits, r);

  const radiation_t dosage =
      radiation_t::clamped(round_rand(40LL * penetrate, body));

  ship.apply_radiation(dosage);
  if (success(ship.rad())) ship.set_active(false);

  // Radiation does not kill crew immediately upon impact; instead, irradiated
  // ships suffer 20% crew/troop attrition per turn update in
  // process_ship_radiation() (help/ships.md).
  return {dosage, ship.rad()};
}

static ShipShotResult
do_damage(EntityManager& em, ShipShotAttackerKind attacker_kind,
          std::optional<player_t> who, std::string attacker_display, Ship& ship,
          double tech, weapon_power_t strength, hit_count_t hits,
          armor_t defense, guntype_t caliber, double range,
          ShipShotWeaponKind weapon, hit_odds_t hit_probability) {
  std::optional<armor_t> armor_reduced_to = std::nullopt;
  /* ship may lose some armor */
  if (ship.armor() > 0 && success(hits * gun_caliber(caliber))) {
    ship.set_armor(ship.armor() - 1);
    armor_reduced_to = ship.armor();
  }

  const double fac = p_factor(tech, ship.tech());
  // Keep combined armor + terrain defense and salvo saturation in plain int so
  // max-armor ships on defended sectors (up to 108) are not clamped to 100 and
  // large salvos do not overflow armor_t.
  const std::int32_t total_defense =
      ship.effective_armor().value() + defense.value();
  const hit_count_t saturation = hits / HITS_PER_ARMOR_PENETRATION;
  const std::int32_t arm =
      std::max<std::int32_t>(0, total_defense - saturation);
  const auto body_size = std::max<ship_size_t>(1, ship.shipbody());
  const double body = std::sqrt(0.1 * static_cast<double>(body_size));

  const double r = std::pow(fac, arm);
  const hit_count_t penetrate = binomial_rand(hits, r);

  damage_t damage = Percentage::clamped(
      round_rand(gun_caliber(caliber) * penetrate, SHIP_DAMAGE / body));

  const auto crit = do_critical_hits(penetrate, ship, caliber);

  if (crit.count > 0) damage += crit.damage.value();

  const auto damage_result = ship.apply_damage(damage);

  const auto ship_owner = ship.owner();
  const double race_mass = ship_owner ? em.peek_race(*ship_owner)->mass() : 1.0;
  const auto collateral = do_collateral(ship, damage, race_mass);

  /* set laser strength for ships to maximum safe limit */
  if (ship.fire_laser()) {
    const weapon_power_t safe = ship.max_safe_laser_strength();
    if (ship.fire_laser() > safe) ship.set_fire_laser(safe);
  }

  const damage_t total_damage = ship.damage();
  if (damage_result.destroyed) kill_ship(em, who, ship);
  ship.set_build_cost(cost(ship));

  return ShipShotResult{
      .attacker_kind = attacker_kind,
      .attacker_player = who.value_or(player_t{0}),
      .attacker_display = std::move(attacker_display),
      .target_location_display = dispshiploc(em, ship),
      .target_display = std::format("{}", ship),
      .target_alive = ship.alive(),
      .weapon = weapon,
      .strength = strength,
      .range = range,
      .hits = hits,
      .hit_probability = hit_probability,
      .damage = damage,
      .total_damage = total_damage,
      .armor_reduced_to = armor_reduced_to,
      .penetrations = penetrate,
      .effective_armor = arm,
      .defense = defense,
      .penetration_probability = r,
      .critical = crit,
      .collateral = collateral,
  };
}

/**
 * @brief Determines the disposition of a ship.
 *
 * This function calculates the values of evade, speed, and body based on the
 * given ship.
 *
 * @param ship The ship for which the disposition is being determined.
 * @return A tuple containing the evade value, speed, and body size of the ship.
 */
static std::tuple<bool, speed_t, ship_size_t>
ship_disposition(const Ship& ship) {
  bool evade = false;
  speed_t speed = 0;
  ship_size_t body = ship.size();
  if (ship.active() && std::holds_alternative<Spaceborne>(ship.location()) &&
      (ship.has_destination() || ship.navigation_course().has_value())) {
    evade = ship.protect().evade;
    speed = ship.speed();
  }
  return {evade, speed, body};
}

static SalvoHitRoll roll_cew_hits(double dist, weapon_power_t cew_strength,
                                  CewRange cew_range) {
  const hit_odds_t prob = cew_hit_odds(dist, cew_range);
  return {
      .hits = success(prob) ? cew_strength : 0,
      .probability = prob,
  };
}

static SalvoHitRoll roll_salvo_hits(double dist, bool focus,
                                    weapon_power_t guns, double tech,
                                    damage_t fdam, bool fev, bool tev,
                                    speed_t fspeed, speed_t tspeed,
                                    ship_size_t body, guntype_t caliber,
                                    armor_t defense) {
  auto [prob, factor] = hit_odds(dist, tech, fdam, fev, tev, fspeed, tspeed,
                                 body, caliber, defense);

  hit_count_t hits = 0;
  hit_odds_t hit_probability = 0;
  if (focus) {
    hit_probability = quadratic_hit_odds(prob);
    if (success(hit_probability)) hits = guns;
  } else {
    hits = binomial_rand<hit_count_t>(guns, prob.as_fraction());
    hit_probability = prob;
  }

  return {
      .hits = hits,
      .probability = hit_probability,
  };
}

/**
 * @brief Calculates the odds of hitting a target and a range factor based on
 * combat parameters.
 *
 * This function computes the probability (odds) of a successful hit and a range
 * factor for a shot, given various parameters such as weapon technology,
 * damage, speeds, body size, gun caliber, and target defense.
 *
 * @param range     The distance to the target.
 * @param tech      The technology level of the shooter.
 * @param fdam      The damage factor of the firing entity (percentage, 0-100).
 * @param fev       The evasion state of the firing entity.
 * @param tev       The evasion state of the target entity.
 * @param fspeed    The speed of the firing entity.
 * @param tspeed    The speed of the target entity.
 * @param body      The body size of the target.
 * @param caliber   The caliber of the gun (guntype_t).
 * @param defense   The defense factor of the target (percentage, 0-100).
 * @return std::pair<hit_odds_t, weapon_range_t> A pair where the first element
 * is the hit odds (percentage), and the second element is the computed range
 * factor.
 */
std::pair<hit_odds_t, weapon_range_t>
hit_odds(double range, double tech, damage_t fdam, bool fev, bool tev,
         speed_t fspeed, speed_t tspeed, ship_size_t body, guntype_t caliber,
         armor_t defense) {
  if (caliber == guntype_t::NONE) {
    return {0, 0};
  }

  if (!(tech > 0.0)) tech = 0.0;
  constexpr double max_tech = std::numeric_limits<double>::max() / 2.0;
  if (tech > max_tech) tech = max_tech;

  const double fev_d = fev ? 1.0 : 0.0;
  const double tev_d = tev ? 1.0 : 0.0;
  const double a = std::log1p(std::max(0.0, tech)) * std::numbers::log10e *
                   80.0 * std::cbrt(static_cast<double>(body));
  const double b = 72.0 / ((2.0 + tev_d) * (2.0 + fev_d) *
                           (18.0 + tspeed.as_double() + fspeed.as_double()));
  const double raw_factor =
      (a * b / static_cast<double>(gun_caliber(caliber))) *
      fdam.complement().as_fraction();
  const weapon_range_t factor = raw_factor > 0.0
                                    ? saturate_trunc<weapon_range_t>(raw_factor)
                                    : 0; /* 50% hit range */
  hit_odds_t odds = 0;
  if (factor > 0) {
    const double raw_odds =
        (static_cast<double>(factor) * 100.0) /
        (static_cast<double>(factor) + std::max(0.0, range));
    const double mitigated =
        raw_odds * std::max(0.0, 1.0 - 0.1 * defense.as_double());
    odds = Percentage::clamped(
        static_cast<int>(std::clamp(mitigated, 0.0, 100.0)));
  }
  return {odds, factor};
}

static hit_odds_t cew_hit_odds(double range, CewRange cew_range) {
  const double factor =
      (range + 1.0) / (cew_range.as_double() + 1.0); /* maximum chance */
  const double raw_odds =
      100.0 * std::exp(-50.0 * (factor - 1.0) * (factor - 1.0));
  return Percentage::clamped(
      static_cast<int>(std::clamp(raw_odds, 0.0, 100.0)));
}

static CriticalHitResult do_critical_hits(hit_count_t penetrate, Ship& ship,
                                          guntype_t caliber) {
  damage_t critdam = 0;
  const int caliber_val = std::max(1, gun_caliber(caliber));
  const auto eff_size = std::max<ship_size_t>(1, ship.shipbody() / caliber_val);
  const hit_count_t crithits =
      binomial_rand(penetrate, 1.0 / static_cast<double>(eff_size));
  for (hit_count_t i = 0; i < crithits && critdam < 100; ++i) {
    critdam += uniform_rand(0, 100);
  }

  CriticalHitSystemsDamage systems{};
  if (ship.cew() > 0 && success(critdam)) {
    systems.cew_destroyed = true;
    ship.destroy_cew();
  }
  if (ship.laser() && success(critdam)) {
    systems.laser_destroyed = true;
    ship.destroy_laser();
  }
  if (ship.cloak() && success(critdam)) {
    systems.cloak_destroyed = true;
    ship.destroy_cloak();
  }
  if (ship.hyper_drive().has && success(critdam)) {
    systems.hyper_drive_destroyed = true;
    ship.destroy_hyperdrive();
  }
  if (ship.max_speed() > 0 && success(critdam)) {
    ship.set_speed(speed_t{0});
    ship.set_max_speed(uniform_rand(0, ship.max_speed().value() - 1));
    systems.reduced_max_speed = ship.max_speed();
  }
  if (ship.armor() > 0 && success(critdam)) {
    ship.set_armor(uniform_rand(0, ship.armor().value() - 1));
    systems.reduced_armor = ship.armor();
  }
  return {
      .count = crithits,
      .damage = critdam,
      .systems = systems,
  };
}

CollateralDamage do_collateral(Ship& ship, damage_t damage, double race_mass) {
  /* compute crew/troop casualties */
  const double p = damage.as_fraction();
  const population_t casualties = binomial_rand(ship.popn(), p);
  const population_t casualties1 = binomial_rand(ship.troops(), p);
  auto applied = ship.apply_casualties(casualties, casualties1, race_mass);
  const auto primgundamage = gun_count_t::clamped(
      binomial_rand(ship.primary_battery().count().value(), p));
  const auto prim_lost = ship.damage_primary_guns(primgundamage);
  const auto secgundamage = gun_count_t::clamped(
      binomial_rand(ship.secondary_battery().count().value(), p));
  const auto sec_lost = ship.damage_secondary_guns(secgundamage);
  return {
      .civilian_casualties = applied.crew,
      .military_casualties = applied.troops,
      .primary_guns_lost = prim_lost,
      .secondary_guns_lost = sec_lost,
  };
}

double p_factor(double attacker_tech, double defender_tech) {
  return (2.0 * std::numbers::inv_pi) *
         std::atan(TECH_PENETRATION_SCALE *
                   ((attacker_tech + 1.0) / (defender_tech + 1.0)));
}

static std::optional<ShipList>
readonly_ships_in_celestial_frame(EntityManager& em, const ShipLocation& loc) {
  const auto frame = unberthed_frame(loc);
  if (!frame) {
    return std::nullopt;
  }
  return std::visit(
      overloaded{
          [&](const InStar& in_star) -> std::optional<ShipList> {
            return ShipList::readonly_in_star(em, in_star.star);
          },
          [&](const OrbitingPlanet& orbiting) -> std::optional<ShipList> {
            return ShipList::readonly_on_planet(em, orbiting.planet);
          },
          [](const DeepSpace&) -> std::optional<ShipList> {
            return std::nullopt;
          },
      },
      *frame);
}

bool check_mine_proximity_trigger(const Ship& mine,
                                  EntityManager& entity_manager) {
  if (mine.type() != ShipType::STYPE_MINE || !mine.alive() || !mine.on()) {
    return false;
  }
  const auto scoped_ships =
      readonly_ships_in_celestial_frame(entity_manager, mine.location());
  if (!scoped_ships) {
    return false;
  }

  const auto& mine_data = *mine.as<MineShip>();
  const auto& race = *entity_manager.peek_race(
      mine.require_owner("check_mine_proximity_trigger"));
  for (const auto& s : *scoped_ships) {
    if (s.number() == mine.number()) {
      continue;
    }
    const auto s_owner = s.owner();
    if (same_owner(s, mine) || (s_owner && race.is_allied_with(*s_owner))) {
      continue;
    }
    double range = mine.coordinates().distance_to(s.coordinates());
    if (range <= static_cast<double>(mine_data.trigger_radius())) {
      return true;
    }
  }
  return false;
}

std::vector<MineShipVictimReport>
detonate_mine_against_ships(Ship& mine, EntityManager& entity_manager) {
  std::vector<MineShipVictimReport> victim_reports;
  std::vector<shipnum_t> victims;
  const auto scoped_ships =
      readonly_ships_in_celestial_frame(entity_manager, mine.location());
  if (!scoped_ships) {
    return victim_reports;
  }

  for (const auto& s : *scoped_ships) {
    if (s.number() != mine.number()) {
      victims.push_back(s.number());
    }
  }

  for (shipnum_t victim_num : victims) {
    if (auto report = entity_manager.mutate_ship(
            victim_num, [&](Ship& s) -> std::optional<MineShipVictimReport> {
              const std::optional<Recipient> victim = s.commander();
              auto s2sresult = shoot_ship_to_ship(
                  entity_manager, mine, s, mine.destruct_power(), 0, false);
              if (!s2sresult) {
                return std::nullopt;
              }
              return MineShipVictimReport{
                  .victim = victim,
                  .shot = std::move(*s2sresult),
              };
            })) {
      victim_reports.push_back(std::move(*report));
    }
  }
  return victim_reports;
}

std::optional<BombardResult>
detonate_mine_against_planet(Ship& mine, EntityManager& entity_manager) {
  const auto planet_id =
      unberthed_frame(mine.location()).and_then(enclosing_planet);
  if (!planet_id) {
    return std::nullopt;
  }

  /* pick a random sector to nuke */
  return entity_manager.mutate_planet(*planet_id, [&](Planet& planet) {
    return entity_manager.mutate_sectormap(*planet_id, [&](SectorMap& smap) {
      const auto* landed = std::get_if<Landed>(&mine.location());
      const Coordinates target_coords =
          landed != nullptr ? landed->sector : smap.get_random().coords();

      return shoot_ship_to_planet(entity_manager, mine, planet,
                                  mine.destruct_power(), target_coords, smap,
                                  false, guntype_t::LIGHT);
    });
  });
}

std::optional<MineDetonationReport> domine(Ship& ship, bool detonate,
                                           EntityManager& entity_manager) {
  if (ship.type() != ShipType::STYPE_MINE || !ship.alive()) {
    return std::nullopt;
  }

  /* check around and see if we should explode. */
  if (!ship.on() && !detonate) {
    return std::nullopt;
  }

  if (!unberthed_frame(ship.location()).and_then(enclosing_star)) {
    return std::nullopt;
  }

  if (!detonate && !check_mine_proximity_trigger(ship, entity_manager)) {
    return std::nullopt;
  }

  MineDetonationReport report{
      .ship_display = std::format("{}", ship),
      .orbit_display = prin_ship_orbits(entity_manager, ship),
      .ship_victims = detonate_mine_against_ships(ship, entity_manager),
      .planet_strike = detonate_mine_against_planet(ship, entity_manager),
  };

  kill_ship(entity_manager, ship.owner(), ship);
  return report;
}

std::expected<MineDetonationReport, DetonateError>
detonate_ship_mine(EntityManager& entity_manager, Ship& ship) {
  if (ship.type() != ShipType::STYPE_MINE) {
    return std::unexpected(DetonateError::NotAMine);
  }
  if (!ship.on()) {
    return std::unexpected(DetonateError::NotActivated);
  }
  if (!std::holds_alternative<Spaceborne>(ship.location())) {
    return std::unexpected(DetonateError::DockedOrLanded);
  }
  auto report = domine(ship, /*detonate=*/true, entity_manager);
  if (!report) {
    return std::unexpected(DetonateError::DetonationFailed);
  }
  return *report;
}

namespace {
constexpr bool is_morale_exempt_ship(ShipType type) noexcept {
  return type == ShipType::STYPE_POD || type == ShipType::OTYPE_FACTORY;
}

constexpr void require_valid_destroyer(std::optional<player_t> destroyer) {
  if (destroyer && *destroyer < 1) {
    throw std::invalid_argument(std::format(
        "Destroyer player ID must be >= 1 (got {})", destroyer->value));
  }
}

void apply_kill_ship_mechanics_recursive(EntityManager& em,
                                         std::optional<player_t> destroyer,
                                         Ship& ship) {
  record_autonomous_ship_kill(em, destroyer, ship);
  apply_ship_kill_morale(em, destroyer, ship);
  apply_toxic_waste_fallout(em, ship);
  if (ship.number() != 0) {
    for (auto child_handle : ShipList::in_carrier(em, ship.number())) {
      apply_kill_ship_mechanics_recursive(em, destroyer, *child_handle);
    }
  }
}
}  // namespace

void record_autonomous_ship_kill(EntityManager& em,
                                 std::optional<player_t> destroyer,
                                 Ship& ship) {
  require_valid_destroyer(destroyer);
  auto* auto_ship = ship.as<AutonomousShip>();
  if (!auto_ship) return;
  if (destroyer) {
    auto_ship->set_who_killed(*destroyer);
  }
  if (const auto killer = auto_ship->who_killed()) {
    em.mutate_universe([&](Universe& universe) {
      universe.record_vn_kill(*killer, ship.orbited_star(),
                              uniform_rand(0, 1) == 0);
    });
  }
}

void apply_ship_kill_morale(EntityManager& em,
                            std::optional<player_t> destroyer,
                            const Ship& ship) {
  require_valid_destroyer(destroyer);
  const auto owner = ship.owner();
  if (!owner || is_morale_exempt_ship(ship.type())) {
    return;
  }
  if (destroyer != owner) {
    if (!destroyer || is_autonomous_ship_type(ship.type())) {
      return;
    }
    em.mutate_race(*owner, [&](Race& victim) {
      em.mutate_race(*destroyer, [&](Race& killer) {
        killer.adjust_morale(victim,
                             std::saturate_cast<int>(ship.build_cost()));
      });
    });
    return;
  }
  if (std::holds_alternative<Spaceborne>(ship.location()) &&
      ship.max_crew_capacity()) {
    em.mutate_race(*owner, [&](Race& victim) {
      const auto loss =
          std::mul_sat<long>(2, std::saturate_cast<long>(ship.build_cost()));
      victim.adjust_morale(-loss);
    });
  }
}

void apply_toxic_waste_fallout(EntityManager& em, const Ship& ship) {
  const auto* tox = ship.as<ToxicWasteShip>();
  if (!tox) return;

  const auto target_planet = resolve_ship_planet_orbit(em, ship);
  if (!target_planet) return;

  em.mutate_planet(*target_planet, [&](Planet& planet) {
    planet.adjust_toxicity(tox->toxic_level().value());
  });
}

void kill_ship(EntityManager& em, std::optional<player_t> destroyer,
               Ship& ship) {
  if (em.is_read_only()) {
    throw ReadOnlyError("ReadOnlyScope blocked kill_ship");
  }
  apply_kill_ship_mechanics_recursive(em, destroyer, ship);
  em.destroy_ship(ship);
}
