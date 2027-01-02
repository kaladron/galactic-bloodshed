// SPDX-License-Identifier: Apache-2.0

/// \file glaze_schemas.cppm
/// \brief Internal module partition providing shared Glaze JSON serialization
/// traits for strong IDs, bounded/modular values, and coordinates.

export module gb.repositories.glaze;

import strong_id;
import glaze.json;
import gb.entities;
import std;

export namespace glz {

template <FixedString Tag, typename T>
struct from<JSON, ID<Tag, T>> {
  template <auto Opts>
  static void op(ID<Tag, T>& id, is_context auto&& ctx, auto&& it, auto&& end) {
    T val{};
    parse<JSON>::op<Opts>(val, ctx, it, end);
    if (bool(ctx.error)) return;
    id = ID<Tag, T>{val};
  }
};

template <FixedString Tag, typename T>
struct to<JSON, ID<Tag, T>> {
  template <auto Opts>
  static void op(const ID<Tag, T>& id, is_context auto&& ctx, auto&& b,
                 auto&& ix) noexcept {
    serialize<JSON>::op<Opts>(id.value, ctx, b, ix);
  }
};

template <FixedString Tag, typename T, T Min, T Max>
struct from<JSON, Bounded<Tag, T, Min, Max>> {
  template <auto Opts>
  static void op(Bounded<Tag, T, Min, Max>& b, is_context auto&& ctx, auto&& it,
                 auto&& end) {
    T val{};
    parse<JSON>::op<Opts>(val, ctx, it, end);
    if (bool(ctx.error)) return;
    const auto parsed = Bounded<Tag, T, Min, Max>::try_from(val);
    if (!parsed) {
      ctx.error = error_code::constraint_violated;
      return;
    }
    b = *parsed;
  }
};

template <FixedString Tag, typename T, T Min, T Max>
struct to<JSON, Bounded<Tag, T, Min, Max>> {
  template <auto Opts>
  static void op(const Bounded<Tag, T, Min, Max>& b, is_context auto&& ctx,
                 auto&& buf, auto&& ix) noexcept {
    const T val = b.value();
    serialize<JSON>::op<Opts>(val, ctx, buf, ix);
  }
};

template <>
struct from<JSON, Percentage> {
  template <auto Opts>
  static void op(Percentage& p, is_context auto&& ctx, auto&& it, auto&& end) {
    int val{};
    parse<JSON>::op<Opts>(val, ctx, it, end);
    if (bool(ctx.error)) return;
    const auto parsed = Percentage::try_from(val);
    if (!parsed) {
      ctx.error = error_code::constraint_violated;
      return;
    }
    p = *parsed;
  }
};

template <>
struct to<JSON, Percentage> {
  template <auto Opts>
  static void op(const Percentage& p, is_context auto&& ctx, auto&& buf,
                 auto&& ix) {
    const int val = p.value();
    serialize<JSON>::op<Opts>(val, ctx, buf, ix);
  }
};

template <>
struct from<JSON, Temperature> {
  template <auto Opts>
  static void op(Temperature& t, is_context auto&& ctx, auto&& it, auto&& end) {
    int val{};
    parse<JSON>::op<Opts>(val, ctx, it, end);
    if (bool(ctx.error)) return;
    const auto parsed = Temperature::try_from(val);
    if (!parsed) {
      ctx.error = error_code::constraint_violated;
      return;
    }
    t = *parsed;
  }
};

template <>
struct to<JSON, Temperature> {
  template <auto Opts>
  static void op(const Temperature& t, is_context auto&& ctx, auto&& buf,
                 auto&& ix) {
    const int val = t.value();
    serialize<JSON>::op<Opts>(val, ctx, buf, ix);
  }
};

template <FixedString Tag, typename T, T Modulus>
struct from<JSON, Modular<Tag, T, Modulus>> {
  template <auto Opts>
  static void op(Modular<Tag, T, Modulus>& m, is_context auto&& ctx, auto&& it,
                 auto&& end) {
    T val{};
    parse<JSON>::op<Opts>(val, ctx, it, end);
    if (bool(ctx.error)) return;
    m = Modular<Tag, T, Modulus>{val};
  }
};

template <FixedString Tag, typename T, T Modulus>
struct to<JSON, Modular<Tag, T, Modulus>> {
  template <auto Opts>
  static void op(const Modular<Tag, T, Modulus>& m, is_context auto&& ctx,
                 auto&& buf, auto&& ix) noexcept {
    const T val = m.value();
    serialize<JSON>::op<Opts>(val, ctx, buf, ix);
  }
};

template <>
struct meta<Coordinates> {
  using T = Coordinates;
  static constexpr auto value = object("x", &T::x, "y", &T::y);
};

template <>
struct meta<UniverseCoordinates> {
  using T = UniverseCoordinates;
  static constexpr auto value = object("x", &T::x, "y", &T::y);
};

template <>
struct meta<SystemCoordinates> {
  using T = SystemCoordinates;
  static constexpr auto value = object("x", &T::x, "y", &T::y);
};

template <>
struct meta<toggletype> {
  using T = toggletype;
  static constexpr auto value =
      object("invisible", &T::invisible, "gag", &T::gag, "double_digits",
             &T::double_digits, "inverse", &T::inverse, "geography",
             &T::geography, "autoload", &T::autoload, "highlight",
             &T::highlight, "compat", &T::compat);
};

template <>
struct meta<SectorCompatibilities> {
  using T = SectorCompatibilities;
  static constexpr auto value =
      object("sea", &T::sea, "land", &T::land, "mount", &T::mount, "gas",
             &T::gas, "ice", &T::ice, "forest", &T::forest, "desert",
             &T::desert, "plated", &T::plated, "wasted", &T::wasted);
};

template <>
struct meta<ConditionValues> {
  using T = ConditionValues;
  static constexpr auto value =
      object("methane", &T::methane, "oxygen", &T::oxygen, "co2", &T::co2,
             "hydrogen", &T::hydrogen, "nitrogen", &T::nitrogen, "sulfur",
             &T::sulfur, "helium", &T::helium, "other", &T::other);
};

template <>
struct meta<AimedAtData> {
  using T = AimedAtData;
  static constexpr auto value =
      object("shipno", &T::shipno, "snum", &T::snum, "intensity", &T::intensity,
             "pnum", &T::pnum, "level", &T::level);
};

template <>
struct meta<MindData> {
  using T = MindData;
  static constexpr auto value =
      object("progenitor", &T::progenitor, "target_player", &T::target_player,
             "generation", &T::generation, "busy", &T::busy, "tampered",
             &T::tampered, "who_killed", &T::who_killed);
};

template <>
struct meta<PodData> {
  using T = PodData;
  static constexpr auto value =
      object("decay", &T::decay, "temperature", &T::temperature);
};

template <>
struct meta<ImpactData> {
  using T = ImpactData;
  static constexpr auto value =
      object("coords", &T::coords, "scatter", &T::scatter);
};

template <>
struct meta<TriggerData> {
  using T = TriggerData;
  static constexpr auto value = object("radius", &T::radius);
};

template <>
struct meta<TerraformData> {
  using T = TerraformData;
  static constexpr auto value = object("index", &T::index);
};

template <>
struct meta<TransportData> {
  using T = TransportData;
  static constexpr auto value = object("target_ship", &T::target_ship);
};

template <>
struct meta<WasteData> {
  using T = WasteData;
  static constexpr auto value = object("toxic", &T::toxic);
};

template <>
struct meta<FactoryBlueprint> {
  using T = FactoryBlueprint;
  static constexpr auto value = object(
      "build_type", &T::build_type, "shipclass", &T::shipclass, "armor",
      &T::armor, "max_crew", &T::max_crew, "max_resource", &T::max_resource,
      "max_destruct", &T::max_destruct, "max_fuel", &T::max_fuel, "max_speed",
      &T::max_speed, "max_hangar", &T::max_hangar, "mount", &T::mount,
      "has_hyperdrive", &T::has_hyperdrive, "cew", &T::cew, "cew_range",
      &T::cew_range, "cloak", &T::cloak, "laser", &T::laser, "primary_battery",
      &T::primary_battery, "secondary_battery", &T::secondary_battery,
      "build_cost", &T::build_cost, "base_mass", &T::base_mass, "complexity",
      &T::complexity);
};

template <>
struct meta<SpecialData> {
  static constexpr std::string_view tag = "kind";
  static constexpr auto ids =
      std::array{"none",    "aimed_at",  "mind",      "pod",   "impact",
                 "trigger", "terraform", "transport", "waste", "factory"};
};

template <>
struct meta<NavigateCourse> {
  using T = NavigateCourse;
  static constexpr auto value =
      object("bearing", &T::bearing, "turns", &T::turns);
};

template <>
struct meta<ProtectData> {
  using T = ProtectData;
  static constexpr auto value =
      object("planet", &T::planet, "retaliate", &T::retaliate, "evade",
             &T::evade, "ship", &T::ship);
};

template <>
struct meta<HyperDriveData> {
  using T = HyperDriveData;
  static constexpr auto value =
      object("charge", &T::charge, "on", &T::on, "has", &T::has);
};

struct RawGunBattery {
  gun_count_t count{0};
  guntype_t caliber{guntype_t::NONE};
};

template <>
struct meta<RawGunBattery> {
  using T = RawGunBattery;
  static constexpr auto value =
      object("count", &T::count, "caliber", &T::caliber);
};

template <>
struct from<JSON, GunBattery> {
  template <auto Opts>
  static void op(GunBattery& b, is_context auto&& ctx, auto&& it, auto&& end) {
    RawGunBattery raw{};
    parse<JSON>::op<Opts>(raw, ctx, it, end);
    if (!bool(ctx.error)) {
      b = GunBattery::create(raw.count, raw.caliber);
    }
  }
};

template <>
struct to<JSON, GunBattery> {
  template <auto Opts>
  static void op(const GunBattery& b, is_context auto&& ctx, auto&& buf,
                 auto&& ix) {
    RawGunBattery raw{.count = b.count(), .caliber = b.caliber()};
    serialize<JSON>::op<Opts>(raw, ctx, buf, ix);
  }
};

template <>
struct meta<planet_target_struct> {
  using T = planet_target_struct;
  static constexpr auto value = object("star", &T::star, "planet", &T::planet);
};

template <>
struct from<JSON, std::optional<PlanetId>> {
  template <auto Opts>
  static void op(std::optional<PlanetId>& out, is_context auto&& ctx, auto&& it,
                 auto&& end) {
    std::optional<planet_target_struct> raw{};
    parse<JSON>::op<Opts>(raw, ctx, it, end);
    if (bool(ctx.error)) return;
    if (!raw) {
      out.reset();
      return;
    }
    const auto parsed = PlanetId::try_from(raw->star, raw->planet);
    if (!parsed) {
      ctx.error = error_code::constraint_violated;
      return;
    }
    out = *parsed;
  }
};

template <>
struct to<JSON, std::optional<PlanetId>> {
  template <auto Opts>
  static void op(const std::optional<PlanetId>& value, is_context auto&& ctx,
                 auto&& buf, auto&& ix) {
    const std::optional<planet_target_struct> raw =
        value ? std::optional{value->to_struct()} : std::nullopt;
    serialize<JSON>::op<Opts>(raw, ctx, buf, ix);
  }
};

// Default-constructible wire DTOs for OrbitalFrame, FlightOrder, and
// ShipLocation (`PlanetId` and the 1-based spatial/destination ID wrappers
// delete their default constructors; raw fields default to `0` / `(0, 0)` so
// omitted JSON fields fail validation with `constraint_violated`).
template <>
struct meta<DeepSpace> {
  static constexpr auto value = object();
};

struct RawInStar {
  starnum_t star{0};
};

template <>
struct meta<RawInStar> {
  using T = RawInStar;
  static constexpr auto value = object("star", &T::star);
};

struct RawOrbitingPlanet {
  planet_target_struct planet{};
};

template <>
struct meta<RawOrbitingPlanet> {
  using T = RawOrbitingPlanet;
  static constexpr auto value = object("planet", &T::planet);
};

using RawOrbitalFrame = std::variant<DeepSpace, RawInStar, RawOrbitingPlanet>;

template <>
struct meta<RawOrbitalFrame> {
  static constexpr std::string_view tag = "kind";
  static constexpr auto ids =
      std::array{"deep_space", "in_star", "orbiting_planet"};
};

template <>
struct meta<Spaceborne> {
  using T = Spaceborne;
  static constexpr auto value = object("frame", &T::frame, "order", &T::order);
};

struct RawMoored {
  OrbitalFrame frame{DeepSpace{}};
  shipnum_t partner{0};
};

template <>
struct meta<RawMoored> {
  using T = RawMoored;
  static constexpr auto value =
      object("frame", &T::frame, "partner", &T::partner);
};

struct RawLanded {
  planet_target_struct planet{};
  Coordinates sector;
};

template <>
struct meta<RawLanded> {
  using T = RawLanded;
  static constexpr auto value =
      object("planet", &T::planet, "sector", &T::sector);
};

struct RawBerthed {
  shipnum_t carrier{0};
};

template <>
struct meta<RawBerthed> {
  using T = RawBerthed;
  static constexpr auto value = object("carrier", &T::carrier);
};

using RawShipLocation =
    std::variant<Spaceborne, RawMoored, RawLanded, RawBerthed>;

template <>
struct meta<RawShipLocation> {
  static constexpr std::string_view tag = "kind";
  static constexpr auto ids =
      std::array{"spaceborne", "moored", "landed", "berthed"};
};

template <>
struct meta<NoDestination> {
  static constexpr auto value = object();
};

struct RawStarDestination {
  starnum_t star{0};
};

template <>
struct meta<RawStarDestination> {
  using T = RawStarDestination;
  static constexpr auto value = object("star", &T::star);
};

struct RawPlanetDestination {
  planet_target_struct planet{};
};

template <>
struct meta<RawPlanetDestination> {
  using T = RawPlanetDestination;
  static constexpr auto value = object("planet", &T::planet);
};

struct RawShipTarget {
  shipnum_t ship{0};
};

template <>
struct meta<RawShipTarget> {
  using T = RawShipTarget;
  static constexpr auto value = object("ship", &T::ship);
};

using RawFlightOrder =
    std::variant<NoDestination, RawStarDestination, RawPlanetDestination,
                 RawShipTarget, NavigateCourse>;

template <>
struct meta<RawFlightOrder> {
  static constexpr std::string_view tag = "kind";
  static constexpr auto ids =
      std::array{"none", "star", "planet", "ship", "course"};
};

[[nodiscard]] inline RawOrbitalFrame
to_raw_orbital_frame(const OrbitalFrame& frame) noexcept {
  return visit_nothrow(
      overloaded{
          [](const DeepSpace& d) -> RawOrbitalFrame { return d; },
          [](const InStar& s) -> RawOrbitalFrame { return RawInStar{s.star}; },
          [](const OrbitingPlanet& p) -> RawOrbitalFrame {
            return RawOrbitingPlanet{p.planet.to_struct()};
          },
      },
      frame);
}

[[nodiscard]] inline std::optional<OrbitalFrame>
from_raw_orbital_frame(const RawOrbitalFrame& frame) noexcept {
  return visit_nothrow(
      overloaded{
          [](const DeepSpace& d) -> std::optional<OrbitalFrame> {
            return OrbitalFrame{d};
          },
          [](const RawInStar& s) -> std::optional<OrbitalFrame> {
            const auto parsed = InStar::try_from(s.star);
            if (!parsed) return std::nullopt;
            return OrbitalFrame{*parsed};
          },
          [](const RawOrbitingPlanet& p) -> std::optional<OrbitalFrame> {
            const auto id = PlanetId::try_from(p.planet.star, p.planet.planet);
            if (!id) return std::nullopt;
            return OrbitalFrame{OrbitingPlanet{*id}};
          },
      },
      frame);
}

template <>
struct from<JSON, OrbitalFrame> {
  template <auto Opts>
  static void op(OrbitalFrame& out, is_context auto&& ctx, auto&& it,
                 auto&& end) {
    RawOrbitalFrame raw{};
    parse<JSON>::op<Opts>(raw, ctx, it, end);
    if (bool(ctx.error)) return;
    const auto parsed = from_raw_orbital_frame(raw);
    if (!parsed) {
      ctx.error = error_code::constraint_violated;
      return;
    }
    out = *parsed;
  }
};

template <>
struct to<JSON, OrbitalFrame> {
  template <auto Opts>
  static void op(const OrbitalFrame& frame, is_context auto&& ctx, auto&& buf,
                 auto&& ix) {
    const RawOrbitalFrame raw = to_raw_orbital_frame(frame);
    serialize<JSON>::op<Opts>(raw, ctx, buf, ix);
  }
};

template <>
struct from<JSON, FlightOrder> {
  template <auto Opts>
  static void op(FlightOrder& out, is_context auto&& ctx, auto&& it,
                 auto&& end) {
    RawFlightOrder raw{};
    parse<JSON>::op<Opts>(raw, ctx, it, end);
    if (bool(ctx.error)) return;
    const auto parsed = visit_nothrow(
        overloaded{
            [](const NoDestination& n) -> std::optional<FlightOrder> {
              return FlightOrder{n};
            },
            [](const RawStarDestination& s) -> std::optional<FlightOrder> {
              const auto parsed = StarDestination::try_from(s.star);
              if (!parsed) return std::nullopt;
              return FlightOrder{*parsed};
            },
            [](const RawPlanetDestination& p) -> std::optional<FlightOrder> {
              const auto id =
                  PlanetId::try_from(p.planet.star, p.planet.planet);
              if (!id) return std::nullopt;
              return FlightOrder{PlanetDestination{*id}};
            },
            [](const RawShipTarget& t) -> std::optional<FlightOrder> {
              const auto parsed = ShipTarget::try_from(t.ship);
              if (!parsed) return std::nullopt;
              return FlightOrder{*parsed};
            },
            [](const NavigateCourse& c) -> std::optional<FlightOrder> {
              return FlightOrder{c};
            },
        },
        raw);
    if (!parsed) {
      ctx.error = error_code::constraint_violated;
      return;
    }
    out = *parsed;
  }
};

template <>
struct to<JSON, FlightOrder> {
  template <auto Opts>
  static void op(const FlightOrder& order, is_context auto&& ctx, auto&& buf,
                 auto&& ix) {
    const RawFlightOrder raw = visit_nothrow(
        overloaded{
            [](const NoDestination& n) -> RawFlightOrder { return n; },
            [](const StarDestination& s) -> RawFlightOrder {
              return RawStarDestination{s.star};
            },
            [](const PlanetDestination& p) -> RawFlightOrder {
              return RawPlanetDestination{p.planet.to_struct()};
            },
            [](const ShipTarget& t) -> RawFlightOrder {
              return RawShipTarget{t.ship};
            },
            [](const NavigateCourse& c) -> RawFlightOrder { return c; },
        },
        order);
    serialize<JSON>::op<Opts>(raw, ctx, buf, ix);
  }
};

template <>
struct from<JSON, ShipLocation> {
  template <auto Opts>
  static void op(ShipLocation& out, is_context auto&& ctx, auto&& it,
                 auto&& end) {
    RawShipLocation raw{};
    parse<JSON>::op<Opts>(raw, ctx, it, end);
    if (bool(ctx.error)) return;
    const auto parsed = visit_nothrow(
        overloaded{
            [](const Spaceborne& s) -> std::optional<ShipLocation> {
              return ShipLocation{s};
            },
            [](const RawMoored& m) -> std::optional<ShipLocation> {
              const auto parsed = Moored::try_from(m.frame, m.partner);
              if (!parsed) return std::nullopt;
              return ShipLocation{*parsed};
            },
            [](const RawLanded& l) -> std::optional<ShipLocation> {
              const auto id =
                  PlanetId::try_from(l.planet.star, l.planet.planet);
              if (!id) return std::nullopt;
              return ShipLocation{Landed{.planet = *id, .sector = l.sector}};
            },
            [](const RawBerthed& b) -> std::optional<ShipLocation> {
              const auto parsed = Berthed::try_from(b.carrier);
              if (!parsed) return std::nullopt;
              return ShipLocation{*parsed};
            },
        },
        raw);
    if (!parsed) {
      ctx.error = error_code::constraint_violated;
      return;
    }
    out = *parsed;
  }
};

template <>
struct to<JSON, ShipLocation> {
  template <auto Opts>
  static void op(const ShipLocation& location, is_context auto&& ctx,
                 auto&& buf, auto&& ix) {
    const RawShipLocation raw = visit_nothrow(
        overloaded{
            [](const Spaceborne& s) -> RawShipLocation { return s; },
            [](const Moored& m) -> RawShipLocation {
              return RawMoored{.frame = m.frame, .partner = m.partner};
            },
            [](const Landed& l) -> RawShipLocation {
              return RawLanded{.planet = l.planet.to_struct(),
                               .sector = l.sector};
            },
            [](const Berthed& b) -> RawShipLocation {
              return RawBerthed{b.carrier};
            },
        },
        location);
    serialize<JSON>::op<Opts>(raw, ctx, buf, ix);
  }
};

}  // namespace glz
