// SPDX-License-Identifier: Apache-2.0

/// \file visibility.cc
/// \brief Planetary surface map rendering and sector character formatting.

module;

import std;

module gb.mechanics;

namespace {

char format_troop_sector_char(player_t playernum, const Race& r,
                              const Sector& s) {
  if (s.get_owner() == playernum) return CHAR_MY_TROOPS;
  if (r.is_allied_with(s.get_owner())) return CHAR_ALLIED_TROOPS;
  if (r.is_at_war_with(s.get_owner())) return CHAR_ATWAR_TROOPS;
  return CHAR_NEUTRAL_TROOPS;
}

std::optional<char> format_owned_sector_digit(const Race::gov& gov,
                                              const Sector& s) {
  if (s.get_owner() == 0 || gov.toggle.geography) {
    return std::nullopt;
  }
  if (gov.toggle.inverse && s.get_owner() == gov.toggle.highlight) {
    return std::nullopt;
  }
  const int owner_val = s.get_owner().value;
  if (!gov.toggle.double_digits || owner_val < 10 || (s.coords().x % 2) != 0) {
    return static_cast<char>((owner_val % 10) + '0');
  }
  return static_cast<char>((owner_val / 10) + '0');
}

struct LandedShipGrid {
  bool has_visual_iq{false};
  std::flat_map<Coordinates, char> shiplocs;

  [[nodiscard]] std::optional<char> ship_at(Coordinates c) const noexcept {
    if (const auto it = shiplocs.find(c); it != shiplocs.end()) {
      return it->second;
    }
    return std::nullopt;
  }
};

LandedShipGrid scan_planet_ships_for_map(EntityManager& em, starnum_t snum,
                                         planetnum_t pnum, const Planet& p,
                                         const SectorMap& smap,
                                         const ScopeContext& viewer,
                                         const Race& race) {
  LandedShipGrid grid{};
  if (race.governor(viewer.governor).toggle.geography) {
    return grid;
  }
  grid.has_visual_iq = viewer.can_see(p.colony(viewer.player).has_sectors());
  for (const Ship& s : ShipList::readonly_on_planet(em, PlanetId{snum, pnum})) {
    if (viewer.can_command_ship(s) && s.has_sight()) {
      grid.has_visual_iq = true;
    }
    if (const auto* landed = std::get_if<Landed>(&s.location());
        landed != nullptr && smap.in_bounds(landed->sector)) {
      grid.shiplocs[landed->sector] = s.type_letter();
    }
  }
  return grid;
}

PlanetMapCell build_map_sector_cell(player_t playernum, governor_t governor,
                                    const Race& race, const Sector& sector,
                                    std::optional<char> ship_glyph,
                                    bool has_visual_iq) {
  const auto& toggle = race.governor(governor).toggle;
  const char display_char = (ship_glyph && has_visual_iq)
                                ? *ship_glyph
                                : desshow(playernum, governor, race, sector);
  const bool inverse =
      (sector.get_owner() == toggle.highlight && toggle.inverse);
  return PlanetMapCell{
      .coords = sector.coords(),
      .owner = sector.get_owner(),
      .glyph = display_char,
      .inverse = inverse,
  };
}

std::vector<PlanetAlienPresence>
collect_planet_aliens(const Planet& p, const ScopeContext& viewer,
                      const Race& race) {
  std::vector<PlanetAlienPresence> aliens;
  if (!viewer.can_see(p.explored() || race.tech() >= TECH_EXPLORE)) {
    return aliens;
  }
  for (const auto [i, info] : p.colonies()) {
    if (info.has_sectors() && i != viewer.player) {
      aliens.push_back(PlanetAlienPresence{
          .player = i,
          .at_war = race.is_at_war_with(i),
      });
    }
  }
  return aliens;
}

}  // namespace

PlanetMapViewModel build_planet_map(EntityManager& em, const starnum_t snum,
                                    const planetnum_t pnum, const Planet& p,
                                    const player_t playernum,
                                    const governor_t governor, const Race& race,
                                    const bool god) {
  const ScopeContext viewer{
      .player = playernum,
      .governor = governor,
      .god = god || race.god(),
  };
  const auto& smap = *em.peek_sectormap(snum, pnum);
  const LandedShipGrid grid =
      scan_planet_ships_for_map(em, snum, pnum, p, smap, viewer, race);

  std::vector<PlanetMapCell> sectors;
  sectors.reserve(static_cast<std::size_t>(smap.num_sectors()));
  for (const Sector& sector : smap) {
    sectors.push_back(build_map_sector_cell(playernum, governor, race, sector,
                                            grid.ship_at(sector.coords()),
                                            grid.has_visual_iq));
  }

  const auto& star = *em.peek_star(snum);
  const auto& pinfo = p.colony(playernum);
  const Stockpile stock = pinfo.stockpile();
  const bool aliens_unknown =
      !viewer.can_see(p.explored() || race.tech() >= TECH_EXPLORE);
  const population_t effective_maxpopn = static_cast<population_t>(
      std::lround(p.toxic().complement().as_fraction() * p.maxpopn()));

  return PlanetMapViewModel{
      .planet_name = star.get_planet_name(pnum),
      .dimensions = p.dimensions(),
      .sectors = std::move(sectors),
      .planet_type_name = std::string(p.type_name()),
      .is_metamorph = race.metamorph(),
      .sectors_owned = pinfo.sectors_owned(),
      .aliens_unknown = aliens_unknown,
      .aliens = collect_planet_aliens(p, viewer, race),
      .guns = pinfo.guns(),
      .mob_points = pinfo.mob_points(),
      .comread = pinfo.combat_readiness(),
      .mob_set = pinfo.mob_set(),
      .compatibility = p.compatibility(race),
      .toxicity = p.toxic(),
      .resource_stockpile = stock.resources,
      .fuel_stockpile = stock.fuel,
      .destruct_cap = stock.destruct,
      .player_popn = pinfo.popn(),
      .total_popn = p.popn(),
      .effective_maxpopn = effective_maxpopn,
      .crystals = stock.crystals,
      .player_troops = pinfo.troops(),
      .total_troops = p.troops(),
      .total_resources = p.total_resources(),
      .tax = pinfo.tax(),
      .newtax = pinfo.newtax(),
      .estimated_capacity = pinfo.last_production().estimated_capacity,
      .slaved_to = p.slaved_to(),
      .primary_unstable = viewer.can_see(race.tech() >= TECH_SEE_STABILITY) &&
                          star.stability() > 50,
  };
}

char desshow(const player_t Playernum, const governor_t Governor, const Race& r,
             const Sector& s) {
  const auto& gov = r.governor(Governor);
  if (s.get_troops() && !gov.toggle.geography) {
    return format_troop_sector_char(Playernum, r, s);
  }
  if (const auto digit = format_owned_sector_digit(gov, s)) {
    return *digit;
  }
  if (s.get_crystals() && (r.discoveries().crystal || r.god())) {
    return CHAR_CRYSTAL;
  }
  return s.condition_symbol();
}

bool has_system_sight(EntityManager& em, const starnum_t snum,
                      const player_t player, const bool god) {
  if (god) return true;
  for (const Ship& s : ShipList::readonly(em, snum)) {
    if (s.owner() == player && s.has_sight()) return true;
  }
  return false;
}

bool has_planet_sight(EntityManager& em, const starnum_t snum,
                      const planetnum_t pnum, const player_t player,
                      const bool god) {
  if (god) return true;
  for (const Ship& s : ShipList::readonly_on_planet(em, PlanetId{snum, pnum})) {
    if (s.owner() == player && s.has_sight()) return true;
  }
  return false;
}

bool is_ship_contact_visible_to(const ShipContactSnapshot& contact,
                                const player_t viewer,
                                const bool has_sight_at_location) noexcept {
  if (contact.owner == viewer) return true;
  if (contact.type == ShipType::STYPE_MINE && !contact.landed) {
    return false;
  }
  if (contact.level == ScopeLevel::LEVEL_UNIV ||
      contact.level == ScopeLevel::LEVEL_SHIP) {
    return false;
  }
  return has_sight_at_location;
}

bool is_ship_visible_to(const Ship& ship, const player_t viewer, const bool god,
                        const bool has_sight_at_location) noexcept {
  if (!ship.alive()) return false;
  if (god) return true;
  return is_ship_contact_visible_to(ShipContactSnapshot::from_ship(ship),
                                    viewer, has_sight_at_location);
}
