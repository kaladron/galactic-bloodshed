// SPDX-License-Identifier: Apache-2.0

/// \file commod.cppm
/// \brief Module interface partition for Commod market lot entity.

export module gb.entities:commod;

import :types;
import :tweakables;
import std;

/// \brief Pure aggregate storage record for an active market bid.
export struct market_bid_struct {
  player_t bidder{0};
  governor_t governor{1};
  money_t amount{0};
  planet_target_struct destination{};

  [[nodiscard]] constexpr bool
  operator==(const market_bid_struct&) const noexcept = default;
};

/// \brief Validated active market bid (`bidder >= 1`, `governor >= 1`,
/// `amount >= 1`, valid `PlanetTarget` destination).
export class MarketBid {
public:
  MarketBid() = delete;

  constexpr MarketBid(player_t bidder, governor_t governor, money_t amount,
                      PlanetTarget destination)
      : data_{.bidder = bidder,
              .governor = governor,
              .amount = amount,
              .destination = destination.to_struct()} {
    if (bidder < 1) {
      throw std::invalid_argument(
          std::format("MarketBid bidder must be >= 1 (got {})", bidder));
    }
    if (governor < 1) {
      throw std::invalid_argument(
          std::format("MarketBid governor must be >= 1 (got {})", governor));
    }
    if (amount < 1) {
      throw std::invalid_argument(
          std::format("MarketBid amount must be >= 1 (got {})", amount));
    }
  }

  explicit constexpr MarketBid(const market_bid_struct& in)
      : MarketBid(in.bidder, in.governor, in.amount,
                  PlanetTarget{in.destination}) {}

  [[nodiscard]] constexpr player_t bidder() const noexcept {
    return data_.bidder;
  }

  [[nodiscard]] constexpr governor_t governor() const noexcept {
    return data_.governor;
  }

  [[nodiscard]] constexpr money_t amount() const noexcept {
    return data_.amount;
  }

  [[nodiscard]] constexpr PlanetTarget destination() const noexcept {
    return PlanetTarget{data_.destination};
  }

  [[nodiscard]] constexpr const market_bid_struct& to_struct() const noexcept {
    return data_;
  }

  [[nodiscard]] constexpr bool
  operator==(const MarketBid&) const noexcept = default;

private:
  market_bid_struct data_{};
};

/// \brief Serialization and designated-initializer data structure for a market
/// commodity lot.
export struct commod_struct {
  commodnum_t id{0};
  player_t owner{0};
  governor_t governor{1};
  CommodType type{CommodType::RESOURCE};
  resource_t amount{0};
  bool deliver{false};
  money_t bid{0};
  std::optional<player_t> bidder{std::nullopt};
  governor_t bidder_gov{1};
  starnum_t star_from{0};
  planetnum_t planet_from{0};
  std::optional<starnum_t> star_to{std::nullopt};
  std::optional<planetnum_t> planet_to{std::nullopt};
};

/// \brief Domain entity representing a commodity lot listed on the market.
export class Commod {
public:
  Commod() = delete;

  Commod(commodnum_t id, player_t owner, governor_t governor, CommodType type,
         resource_t amount, PlanetTarget origin)
      : data_{.id = id,
              .owner = owner,
              .governor = governor,
              .type = type,
              .amount = amount,
              .deliver = false,
              .bid = 0,
              .bidder = std::nullopt,
              .bidder_gov = governor_t{1},
              .star_from = origin.star(),
              .planet_from = origin.planet(),
              .star_to = std::nullopt,
              .planet_to = std::nullopt} {
    validate_listing(data_.id, data_.owner, data_.governor, data_.type,
                     data_.amount);
  }

  Commod(const commod_struct& in) : data_(in) {
    validate(data_);
  }

  [[nodiscard]] commodnum_t id() const noexcept {
    return data_.id;
  }

  [[nodiscard]] player_t owner() const noexcept {
    return data_.owner;
  }

  [[nodiscard]] governor_t governor() const noexcept {
    return data_.governor;
  }

  [[nodiscard]] CommodType type() const noexcept {
    return data_.type;
  }

  [[nodiscard]] resource_t amount() const noexcept {
    return data_.amount;
  }

  void set_amount(resource_t amount) {
    if (amount < 1) {
      throw std::invalid_argument(
          std::format("Commod amount must be >= 1 (got {})", amount));
    }
    data_.amount = amount;
  }

  [[nodiscard]] bool deliver() const noexcept {
    return data_.deliver;
  }

  void mark_ready_for_delivery() noexcept {
    data_.deliver = true;
  }

  [[nodiscard]] money_t bid() const noexcept {
    return data_.bid;
  }

  void set_bid(money_t bid) {
    if (bid < 0) {
      throw std::invalid_argument(
          std::format("Commod bid must be >= 0 (got {})", bid));
    }
    data_.bid = bid;
  }

  [[nodiscard]] std::optional<player_t> bidder() const noexcept {
    return data_.bidder;
  }

  [[nodiscard]] governor_t bidder_gov() const noexcept {
    return data_.bidder_gov;
  }

  [[nodiscard]] starnum_t star_from() const noexcept {
    return data_.star_from;
  }

  [[nodiscard]] planetnum_t planet_from() const noexcept {
    return data_.planet_from;
  }

  void set_origin(starnum_t star, planetnum_t planet) noexcept {
    data_.star_from = star;
    data_.planet_from = planet;
  }

  [[nodiscard]] constexpr PlanetTarget origin() const noexcept {
    return PlanetTarget{data_.star_from, data_.planet_from};
  }

  [[nodiscard]] std::optional<starnum_t> star_to() const noexcept {
    return data_.star_to;
  }

  [[nodiscard]] std::optional<planetnum_t> planet_to() const noexcept {
    return data_.planet_to;
  }

  /// Returns the active bid on this commodity lot, if any.
  [[nodiscard]] constexpr std::optional<MarketBid> active_bid() const noexcept {
    if (!data_.bidder) {
      return std::nullopt;
    }
    return MarketBid{*data_.bidder, data_.bidder_gov, data_.bid,
                     PlanetTarget{data_.star_to.value_or(starnum_t{1}),
                                  data_.planet_to.value_or(planetnum_t{1})}};
  }

  /// Returns whether this commodity lot originated from `target`.
  [[nodiscard]] constexpr bool is_origin(PlanetTarget target) const noexcept {
    return origin() == target;
  }

  /// Returns whether this commodity lot originated from `(star, planet)`.
  [[nodiscard]] constexpr bool is_origin(starnum_t star,
                                         planetnum_t planet) const noexcept {
    return data_.star_from == star && data_.planet_from == planet;
  }

  /// Returns whether this commodity lot has a complete active bid.
  [[nodiscard]] constexpr bool has_bid() const noexcept {
    return data_.bidder.has_value();
  }

  /// Returns the current bid price per unit of commodity.
  [[nodiscard]] constexpr double cost_per_unit() const noexcept {
    return static_cast<double>(data_.bid) / static_cast<double>(data_.amount);
  }

  /// Returns the minimum bid required to outbid the current price.
  [[nodiscard]] money_t min_next_bid() const noexcept {
    if (data_.bid <= 0) {
      return 0;
    }
    const double scaled =
        std::floor(static_cast<double>(data_.bid) * (1.0 + UP_BID));
    if (scaled >= std::ldexp(1.0, 63)) {
      return std::numeric_limits<money_t>::max();
    }
    return static_cast<money_t>(scaled);
  }

  /// Places or raises an active bid on this commodity lot, enforcing the
  /// minimum next-bid increment.
  void place_bid(const MarketBid& bid) {
    const money_t min_bid = min_next_bid();
    if (bid.amount() < min_bid) {
      throw std::invalid_argument(
          std::format("Commod bid {} must be >= minimum next bid {}",
                      bid.amount(), min_bid));
    }
    data_.bid = bid.amount();
    data_.bidder = bid.bidder();
    data_.bidder_gov = bid.governor();
    data_.star_to = bid.destination().star();
    data_.planet_to = bid.destination().planet();
  }

  /// Places or raises a bid on this commodity lot, atomically recording the
  /// bidder, governor, bid amount, and destination planet.
  void place_bid(player_t new_bidder, governor_t gov, money_t amount,
                 starnum_t dest_star, planetnum_t dest_planet) {
    place_bid(MarketBid{new_bidder, gov, amount,
                        PlanetTarget{dest_star, dest_planet}});
  }

  /// Clears any active bid and destination on this commodity lot.
  constexpr void clear_bid() noexcept {
    data_.bid = 0;
    data_.bidder = std::nullopt;
    data_.bidder_gov = 1;
    data_.star_to = std::nullopt;
    data_.planet_to = std::nullopt;
  }

  /// Reassigns ownership or active bid jurisdiction from `src_gov` to `tgt_gov`
  /// for `player`.
  void transfer_governor(player_t player, governor_t src_gov,
                         governor_t tgt_gov) {
    if (tgt_gov < 1) {
      throw std::invalid_argument(
          std::format("Commod target governor must be >= 1 (got {})", tgt_gov));
    }
    if (data_.owner == player && data_.governor == src_gov) {
      data_.governor = tgt_gov;
    }
    if (data_.bidder == player && data_.bidder_gov == src_gov) {
      data_.bidder_gov = tgt_gov;
    }
  }

  // For repository serialization only.
  [[nodiscard]] const commod_struct& get_struct() const noexcept {
    return data_;
  }

private:
  static void validate_listing(commodnum_t id, player_t owner,
                               governor_t governor, CommodType type,
                               resource_t amount) {
    if (id < 1) {
      throw std::invalid_argument(
          std::format("Commod id must be >= 1 (got {})", id));
    }
    if (owner < 1) {
      throw std::invalid_argument(
          std::format("Commod owner must be >= 1 (got {})", owner));
    }
    if (governor < 1) {
      throw std::invalid_argument(
          std::format("Commod governor must be >= 1 (got {})", governor));
    }
    switch (type) {
      case CommodType::RESOURCE:
      case CommodType::DESTRUCT:
      case CommodType::FUEL:
      case CommodType::CRYSTAL:
        break;
      default:
        throw std::invalid_argument(
            std::format("Commod type must be a valid CommodType (got {})",
                        std::to_underlying(type)));
    }
    if (amount < 1) {
      throw std::invalid_argument(
          std::format("Commod amount must be >= 1 (got {})", amount));
    }
  }

  static void validate(const commod_struct& d) {
    if (d.id < 1) {
      throw std::invalid_argument(
          std::format("Commod id must be >= 1 (got {})", d.id));
    }
  }

  commod_struct data_{};
};
