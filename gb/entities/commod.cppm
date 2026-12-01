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

/// \brief Pure aggregate storage record for a market commodity lot (used for
/// Glaze JSON serialization via `CommodPersistence`).
export struct commod_struct {
  commodnum_t id{0};
  player_t owner{0};
  governor_t governor{1};
  CommodType type{CommodType::RESOURCE};
  resource_t amount{0};
  bool deliver{false};
  planet_target_struct origin{};
  std::optional<market_bid_struct> active_bid{std::nullopt};
};

export struct CommodPersistence;

/// \brief Domain entity representing a commodity lot listed on the market.
export class Commod {
  friend struct CommodPersistence;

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
              .origin = origin.to_struct(),
              .active_bid = std::nullopt} {
    validate_listing(data_.id, data_.owner, data_.governor, data_.type,
                     data_.amount);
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

  [[nodiscard]] bool deliver() const noexcept {
    return data_.deliver;
  }

  void mark_ready_for_delivery() noexcept {
    data_.deliver = true;
  }

  [[nodiscard]] money_t bid() const noexcept {
    return data_.active_bid ? data_.active_bid->amount : money_t{0};
  }

  [[nodiscard]] std::optional<player_t> bidder() const noexcept {
    if (!data_.active_bid) {
      return std::nullopt;
    }
    return data_.active_bid->bidder;
  }

  [[nodiscard]] constexpr PlanetTarget origin() const noexcept {
    return PlanetTarget{data_.origin};
  }

  /// Returns the active bid on this commodity lot, if any.
  [[nodiscard]] constexpr std::optional<MarketBid> active_bid() const noexcept {
    if (!data_.active_bid) {
      return std::nullopt;
    }
    return MarketBid{*data_.active_bid};
  }

  /// Returns whether this commodity lot originated from `target`.
  [[nodiscard]] constexpr bool is_origin(PlanetTarget target) const noexcept {
    return origin() == target;
  }

  /// Returns whether this commodity lot has an active bid.
  [[nodiscard]] constexpr bool has_bid() const noexcept {
    return data_.active_bid.has_value();
  }

  /// Returns the current bid price per unit of commodity.
  [[nodiscard]] constexpr double cost_per_unit() const noexcept {
    return static_cast<double>(bid()) / static_cast<double>(data_.amount);
  }

  /// Returns the minimum bid required to outbid the current price, or
  /// `std::nullopt` when the current bid cannot be outbid without exceeding
  /// the maximum representable treasury amount.
  [[nodiscard]] constexpr std::optional<money_t> min_next_bid() const noexcept {
    if (!data_.active_bid) {
      return money_t{1};
    }
    const money_t current = data_.active_bid->amount;
    constexpr auto pct = static_cast<money_t>(UP_BID.value());
    const money_t pct_increment =
        (current / 100) * pct + ((current % 100) * pct) / 100;
    const money_t increment = std::max<money_t>(1, pct_increment);
    if (current > std::numeric_limits<money_t>::max() - increment) {
      return std::nullopt;
    }
    return current + increment;
  }

  /// Places or raises an active bid on this commodity lot, enforcing the
  /// minimum next-bid increment.
  void place_bid(const MarketBid& bid) {
    const auto min_bid = min_next_bid();
    if (!min_bid) {
      throw std::invalid_argument(
          "Commod lot is already at the maximum bid and cannot be outbid");
    }
    if (bid.amount() < *min_bid) {
      throw std::invalid_argument(
          std::format("Commod bid {} must be >= minimum next bid {}",
                      bid.amount(), *min_bid));
    }
    data_.active_bid = bid.to_struct();
  }

  /// Clears any active bid and destination on this commodity lot.
  constexpr void clear_bid() noexcept {
    data_.active_bid = std::nullopt;
  }

  /// Returns whether `player`'s `gov` is either the seller or the active
  /// bidder on this commodity lot.
  [[nodiscard]] constexpr bool
  involves_governor(player_t player, governor_t gov) const noexcept {
    if (data_.owner == player && data_.governor == gov) {
      return true;
    }
    return data_.active_bid && data_.active_bid->bidder == player &&
           data_.active_bid->governor == gov;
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
    if (data_.active_bid && data_.active_bid->bidder == player &&
        data_.active_bid->governor == src_gov) {
      data_.active_bid->governor = tgt_gov;
    }
  }

private:
  explicit Commod(const commod_struct& in) : data_(in) {
    validate(data_);
  }

  [[nodiscard]] const commod_struct& to_struct() const noexcept {
    return data_;
  }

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
    validate_listing(d.id, d.owner, d.governor, d.type, d.amount);
    (void)PlanetTarget{d.origin};
    if (d.active_bid) {
      (void)MarketBid{*d.active_bid};
    }
  }

  commod_struct data_{};
};

/// \brief Persistence hydration boundary between aggregate `commod_struct`
/// storage records (used by Glaze JSON reflection) and `Commod` entities.
export struct CommodPersistence {
  [[nodiscard]] static Commod from_struct(const commod_struct& data) {
    return Commod{data};
  }
  [[nodiscard]] static const commod_struct&
  to_struct(const Commod& commod) noexcept {
    return commod.to_struct();
  }
};
