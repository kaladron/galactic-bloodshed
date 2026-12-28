// SPDX-License-Identifier: Apache-2.0

/// \file place.cppm
/// \brief Module interface partition for Place coordinate resolution and entity
/// referencing.

export module gb.services:place;

import gb.entities;
import :entitylists;
import :gameobj;
import :services;

export enum class PlaceErrorKind {
  CantGoHigher,
  ShipNotFound,
  StarUnexplored,
  NoSuchStar,
  PlanetUnexplored,
  NoSuchPlanet,
  CantDescend,
  DontOwnShip,
};

export struct PlaceError {
  PlaceErrorKind kind;
  std::string target;
};

export [[nodiscard]] std::string format_place_error(const PlaceError& error) {
  const auto& [kind, target] = error;
  switch (kind) {
    case PlaceErrorKind::CantGoHigher:
      return "Can't go higher.\n";
    case PlaceErrorKind::ShipNotFound:
      return "Ship not found.\n";
    case PlaceErrorKind::StarUnexplored:
    case PlaceErrorKind::PlanetUnexplored:
      return std::format("You have not explored {} yet.\n", target);
    case PlaceErrorKind::NoSuchStar:
      return std::format("No such star {}.\n", target);
    case PlaceErrorKind::NoSuchPlanet:
      return std::format("No such planet {}.\n", target);
    case PlaceErrorKind::CantDescend:
      return std::format("Can't descend to {}.\n", target);
    case PlaceErrorKind::DontOwnShip:
      return std::format("You don't own ship #{}.\n", target);
  }
  return {};
}

export class Place { /* used in function return for finding place */
public:
  Place() = default;

  Place(ScopeLevel level_, starnum_t snum_, planetnum_t pnum_,
        shipnum_t shipno_ = 0)
      : level(level_), snum(snum_), pnum(pnum_), shipno(shipno_) {}

  [[nodiscard]] static constexpr Place universe() noexcept {
    return Place{ScopeLevel::LEVEL_UNIV, 0, 0, 0};
  }

  [[nodiscard]] static constexpr Place star(starnum_t s) {
    if (s <= 0) {
      throw std::invalid_argument("Place::star requires positive star ID");
    }
    return Place{ScopeLevel::LEVEL_STAR, s, 0, 0};
  }

  [[nodiscard]] static constexpr Place planet(starnum_t s, planetnum_t p) {
    if (s <= 0 || p <= 0) {
      throw std::invalid_argument(
          "Place::planet requires positive star and planet IDs");
    }
    return Place{ScopeLevel::LEVEL_PLAN, s, p, 0};
  }

  [[nodiscard]] static constexpr Place ship(shipnum_t id, starnum_t s = 0,
                                            planetnum_t p = 0) {
    if (id <= 0) {
      throw std::invalid_argument("Place::ship requires positive ship ID");
    }
    return Place{ScopeLevel::LEVEL_SHIP, s, p, id};
  }

  /// Returns the enclosing star system ID when this place is inside a star
  /// system (`LEVEL_STAR`, `LEVEL_PLAN`, or an in-system `LEVEL_SHIP`), or
  /// `std::nullopt` at `LEVEL_UNIV` / deep space.
  [[nodiscard]] constexpr std::optional<starnum_t>
  enclosing_star() const noexcept {
    return (snum > 0) ? std::optional<starnum_t>{snum} : std::nullopt;
  }

  /// Resolves `string` enforcing both exploration visibility and ship ownership
  /// (deity contexts bypass both).
  [[nodiscard]] static std::expected<Place, PlaceError>
  resolve_visible(EntityManager& em, const ScopeContext& ctx,
                  std::string_view string);

  /// Resolves `string` allowing unexplored stars and planets while still
  /// enforcing ship ownership (deity contexts bypass both).
  [[nodiscard]] static std::expected<Place, PlaceError>
  resolve_star_or_destination(EntityManager& em, const ScopeContext& ctx,
                              std::string_view string);

  /// Resolves `string` allowing both unexplored celestial bodies and live
  /// foreign ships, strictly for callers that immediately apply their own
  /// range, ownership, or visibility checks (deity contexts bypass both).
  [[nodiscard]] static std::expected<Place, PlaceError>
  resolve_any_target(EntityManager& em, const ScopeContext& ctx,
                     std::string_view string);

  ScopeLevel level{ScopeLevel::LEVEL_UNIV};
  starnum_t snum{0};
  planetnum_t pnum{0};
  shipnum_t shipno{0};
  [[nodiscard]] std::string to_string(EntityManager& em) const;

private:
  enum class Exploration : std::uint8_t {
    RequireExplored,
    AllowUnexplored,
  };

  enum class ShipAccess : std::uint8_t {
    RequireOwned,
    AllowForeign,
  };

  struct Policy {
    Exploration exploration;
    ShipAccess ship_access;
  };

  [[nodiscard]] static constexpr bool
  should_check_exploration(const ScopeContext& ctx, Policy policy) noexcept {
    return !ctx.god && policy.exploration == Exploration::RequireExplored;
  }

  [[nodiscard]] static std::expected<void, PlaceError>
  validate_ship_access(const Ship& ship, const ScopeContext& ctx,
                       Policy policy);

  [[nodiscard]] static std::expected<Place, PlaceError>
  resolve_with(EntityManager& em, const ScopeContext& ctx,
               std::string_view string, Policy policy);

  std::expected<void, PlaceError> resolve_ship_place(EntityManager& em,
                                                     const ScopeContext& ctx,
                                                     std::string_view string,
                                                     Policy policy);
  std::expected<void, PlaceError> ascend_parent_scope(EntityManager& em,
                                                      const ScopeContext& ctx,
                                                      std::string_view string,
                                                      Policy policy);
  std::expected<void, PlaceError>
  descend_from_universe(EntityManager& em, const ScopeContext& ctx,
                        std::string_view star_name, std::string_view remaining,
                        Policy policy);
  std::expected<void, PlaceError>
  descend_from_star(EntityManager& em, const ScopeContext& ctx,
                    std::string_view planet_name, std::string_view remaining,
                    Policy policy);
  std::expected<void, PlaceError> getplace2(EntityManager& em,
                                            const ScopeContext& ctx,
                                            std::string_view string,
                                            Policy policy);
};

std::expected<void, PlaceError>
Place::validate_ship_access(const Ship& ship, const ScopeContext& ctx,
                            const Policy policy) {
  if (!ship.alive()) {
    return std::unexpected(PlaceError{
        .kind = PlaceErrorKind::DontOwnShip,
        .target = std::format("{}", ship.number()),
    });
  }
  if (ctx.god) return {};
  if (policy.ship_access == ShipAccess::RequireOwned &&
      ship.owner() != ctx.player) {
    return std::unexpected(PlaceError{
        .kind = PlaceErrorKind::DontOwnShip,
        .target = std::format("{}", ship.number()),
    });
  }
  return {};
}

std::expected<void, PlaceError>
Place::ascend_parent_scope(EntityManager& em, const ScopeContext& ctx,
                           std::string_view remaining, const Policy policy) {
  switch (level) {
    case ScopeLevel::LEVEL_UNIV:
      return std::unexpected(
          PlaceError{.kind = PlaceErrorKind::CantGoHigher, .target = {}});
    case ScopeLevel::LEVEL_SHIP: {
      const auto ship = em.find_ship(shipno);
      if (!ship) {
        return std::unexpected(
            PlaceError{.kind = PlaceErrorKind::ShipNotFound, .target = {}});
      }
      if (const auto* berthed = std::get_if<Berthed>(&ship->location())) {
        level = ScopeLevel::LEVEL_SHIP;
        shipno = berthed->carrier;
        const auto parent = em.find_ship(shipno);
        if (!parent) {
          return std::unexpected(
              PlaceError{.kind = PlaceErrorKind::ShipNotFound, .target = {}});
        }
        if (const auto ok = validate_ship_access(*parent, ctx, policy); !ok) {
          return std::unexpected(ok.error());
        }
        const OrbitalFrame parent_orbit = em.effective_ship_orbit(*parent);
        const auto parent_planet = enclosing_planet(parent_orbit);
        snum = ::enclosing_star(parent_orbit).value_or(starnum_t{0});
        pnum = parent_planet ? parent_planet->planet() : planetnum_t{0};
      } else {
        const OrbitalFrame frame =
            unberthed_frame(ship->location()).value_or(DeepSpace{});
        const auto star_opt = ::enclosing_star(frame);
        const auto planet_opt = enclosing_planet(frame);
        level = frame_scope(frame);
        snum = star_opt.value_or(starnum_t{0});
        pnum = planet_opt ? planet_opt->planet() : planetnum_t{0};
        shipno = 0;
        if (should_check_exploration(ctx, policy)) {
          if (planet_opt) {
            const auto& star = *em.peek_star(planet_opt->star());
            const auto& planet = *em.peek_planet(*planet_opt);
            if (!planet.is_explored_by(ctx.player)) {
              return std::unexpected(PlaceError{
                  .kind = PlaceErrorKind::PlanetUnexplored,
                  .target = star.get_planet_name(planet_opt->planet()),
              });
            }
          } else if (star_opt) {
            const auto& star = *em.peek_star(*star_opt);
            if (!star.is_explored_by(ctx.player)) {
              return std::unexpected(PlaceError{
                  .kind = PlaceErrorKind::StarUnexplored,
                  .target = star.get_name(),
              });
            }
          }
        }
      }
      break;
    }
    case ScopeLevel::LEVEL_STAR:
      level = ScopeLevel::LEVEL_UNIV;
      snum = 0;
      pnum = 0;
      break;
    case ScopeLevel::LEVEL_PLAN:
      level = ScopeLevel::LEVEL_STAR;
      pnum = 0;
      break;
  }
  while (remaining.starts_with('/')) {
    remaining.remove_prefix(1);
  }
  return getplace2(em, ctx, remaining, policy);
}

std::expected<void, PlaceError>
Place::descend_from_universe(EntityManager& em, const ScopeContext& ctx,
                             std::string_view star_name,
                             std::string_view remaining, const Policy policy) {
  for (const Star& star : StarList::readonly(em)) {
    if (star_name != star.get_name()) continue;
    level = ScopeLevel::LEVEL_STAR;
    snum = star.star_id();
    if (should_check_exploration(ctx, policy)) {
      if (!star.is_explored_by(ctx.player)) {
        return std::unexpected(PlaceError{
            .kind = PlaceErrorKind::StarUnexplored,
            .target = star.get_name(),
        });
      }
    }
    if (remaining.starts_with('/')) remaining.remove_prefix(1);
    return getplace2(em, ctx, remaining, policy);
  }
  return std::unexpected(PlaceError{
      .kind = PlaceErrorKind::NoSuchStar,
      .target = std::string(star_name),
  });
}

std::expected<void, PlaceError>
Place::descend_from_star(EntityManager& em, const ScopeContext& ctx,
                         std::string_view planet_name,
                         std::string_view remaining, const Policy policy) {
  const auto& star = *em.peek_star(snum);
  for (const Planet& planet : PlanetList::readonly(em, snum, star)) {
    const planetnum_t i = planet.planet_order();
    if (planet_name != star.get_planet_name(i)) continue;
    level = ScopeLevel::LEVEL_PLAN;
    pnum = i;
    if (should_check_exploration(ctx, policy)) {
      if (!planet.is_explored_by(ctx.player)) {
        return std::unexpected(PlaceError{
            .kind = PlaceErrorKind::PlanetUnexplored,
            .target = star.get_planet_name(i),
        });
      }
    }
    if (remaining.starts_with('/')) remaining.remove_prefix(1);
    return getplace2(em, ctx, remaining, policy);
  }
  return std::unexpected(PlaceError{
      .kind = PlaceErrorKind::NoSuchPlanet,
      .target = std::string(planet_name),
  });
}

std::expected<void, PlaceError> Place::getplace2(EntityManager& em,
                                                 const ScopeContext& ctx,
                                                 std::string_view string,
                                                 const Policy policy) {
  if (string.empty()) return {};

  // Extract path component up to the next '/'
  const auto slash_pos = string.find_first_of('/');
  const std::string_view substr = string.substr(0, slash_pos);
  std::string_view remaining =
      (slash_pos == std::string_view::npos) ? "" : string.substr(slash_pos);
  while (remaining.starts_with('/')) {
    remaining.remove_prefix(1);
  }

  if (substr == ".") {
    if (level == ScopeLevel::LEVEL_SHIP) {
      if (const auto ship = em.find_ship(shipno); !ship || !ship->alive()) {
        return std::unexpected(PlaceError{
            .kind = PlaceErrorKind::ShipNotFound,
            .target = {},
        });
      }
    }
    return getplace2(em, ctx, remaining, policy);
  }

  if (substr == "..") {
    return ascend_parent_scope(em, ctx, remaining, policy);
  }

  switch (level) {
    case ScopeLevel::LEVEL_UNIV:
      return descend_from_universe(em, ctx, substr, remaining, policy);
    case ScopeLevel::LEVEL_STAR:
      return descend_from_star(em, ctx, substr, remaining, policy);
    case ScopeLevel::LEVEL_PLAN:
    case ScopeLevel::LEVEL_SHIP:
      return std::unexpected(PlaceError{
          .kind = PlaceErrorKind::CantDescend,
          .target = std::string(substr),
      });
  }
}

std::string Place::to_string(EntityManager& em) const {
  std::string result;
  switch (level) {
    case ScopeLevel::LEVEL_STAR: {
      const auto& star = *em.peek_star(snum);
      result = std::format("/{}", star.get_name());
      break;
    }
    case ScopeLevel::LEVEL_PLAN: {
      const auto& star = *em.peek_star(snum);
      result =
          std::format("/{}/{}", star.get_name(), star.get_planet_name(pnum));
      break;
    }
    case ScopeLevel::LEVEL_SHIP:
      result = std::format("#{}", shipno);
      break;
    case ScopeLevel::LEVEL_UNIV:
      result = "/";
      break;
  }
  return result;
}

std::expected<void, PlaceError>
Place::resolve_ship_place(EntityManager& em, const ScopeContext& ctx,
                          std::string_view string, const Policy policy) {
  const auto shipnum = string_to_shipnum(string);
  if (!shipnum) {
    const std::string_view raw_target =
        string.starts_with('#') ? string.substr(1) : string;
    return std::unexpected(PlaceError{
        .kind = PlaceErrorKind::DontOwnShip,
        .target = std::string(raw_target),
    });
  }
  const auto ship = em.find_ship(*shipnum);
  if (!ship) {
    return std::unexpected(PlaceError{
        .kind = PlaceErrorKind::DontOwnShip,
        .target = std::format("{}", *shipnum),
    });
  }
  if (const auto ok = validate_ship_access(*ship, ctx, policy); !ok) {
    return std::unexpected(ok.error());
  }
  level = ScopeLevel::LEVEL_SHIP;
  shipno = ship->number();
  const OrbitalFrame ship_orbit = em.effective_ship_orbit(*ship);
  const auto ship_planet = enclosing_planet(ship_orbit);
  snum = ::enclosing_star(ship_orbit).value_or(starnum_t{0});
  pnum = ship_planet ? ship_planet->planet() : planetnum_t{0};
  return {};
}

std::expected<Place, PlaceError> Place::resolve_visible(EntityManager& em,
                                                        const ScopeContext& ctx,
                                                        std::string_view str) {
  return resolve_with(em, ctx, str,
                      Policy{
                          .exploration = Exploration::RequireExplored,
                          .ship_access = ShipAccess::RequireOwned,
                      });
}

std::expected<Place, PlaceError>
Place::resolve_star_or_destination(EntityManager& em, const ScopeContext& ctx,
                                   std::string_view str) {
  return resolve_with(em, ctx, str,
                      Policy{
                          .exploration = Exploration::AllowUnexplored,
                          .ship_access = ShipAccess::RequireOwned,
                      });
}

std::expected<Place, PlaceError>
Place::resolve_any_target(EntityManager& em, const ScopeContext& ctx,
                          std::string_view str) {
  return resolve_with(em, ctx, str,
                      Policy{
                          .exploration = Exploration::AllowUnexplored,
                          .ship_access = ShipAccess::AllowForeign,
                      });
}

std::expected<Place, PlaceError> Place::resolve_with(EntityManager& em,
                                                     const ScopeContext& ctx,
                                                     std::string_view string,
                                                     const Policy policy) {
  Place place(ctx.level, ctx.snum, ctx.pnum, ctx.shipno);

  if (string.empty()) {
    return place;
  }

  std::expected<void, PlaceError> step;
  switch (string.front()) {
    case ':':
      if (place.level == ScopeLevel::LEVEL_SHIP) {
        if (const auto ship = em.find_ship(place.shipno);
            !ship || !ship->alive()) {
          step = std::unexpected(PlaceError{
              .kind = PlaceErrorKind::ShipNotFound,
              .target = {},
          });
        }
      }
      break;
    case '/':
      place.level = ScopeLevel::LEVEL_UNIV;
      place.snum = 0;
      place.pnum = 0;
      place.shipno = 0;
      while (string.starts_with('/')) {
        string.remove_prefix(1);
      }
      step = place.getplace2(em, ctx, string, policy);
      break;
    case '#':
      step = place.resolve_ship_place(em, ctx, string, policy);
      break;
    case '-':
      place.level = ScopeLevel::LEVEL_UNIV;
      place.snum = 0;
      place.pnum = 0;
      place.shipno = 0;
      break;
    default:
      step = place.getplace2(em, ctx, string, policy);
      break;
  }

  if (!step) {
    return std::unexpected(step.error());
  }
  return place;
}
