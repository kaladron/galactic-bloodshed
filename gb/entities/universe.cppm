// SPDX-License-Identifier: Apache-2.0

/// \file universe.cppm
/// \brief Module interface partition for Universe entity and game-wide
/// statistics.

export module gb.entities:universe;

import :types;
import :tweakables;
import std;

/// \brief Pure aggregate storage record for per-player Von Neumann retaliation
/// telemetry (for JSON/SQLite serialization).
export struct vn_target_struct {
  std::uint32_t hits{0};
  std::optional<starnum_t> primary_star;
  std::optional<starnum_t> secondary_star;

  [[nodiscard]] constexpr bool
  operator==(const vn_target_struct&) const noexcept = default;
};

/// \brief Encapsulated per-player Von Neumann retaliation telemetry stored in
/// the universe singleton.
///
/// Tracks the number of VN/Berserker machines destroyed by a player alongside
/// up to two valid (`>= 1`) star systems where those machines were destroyed.
export class VnTargetRecord {
public:
  constexpr VnTargetRecord() noexcept = default;

  explicit constexpr VnTargetRecord(
      std::uint32_t hits, std::optional<starnum_t> primary_star = std::nullopt,
      std::optional<starnum_t> secondary_star = std::nullopt)
      : hits_(hits), primary_star_(primary_star),
        secondary_star_(secondary_star) {
    if (primary_star_.has_value() && *primary_star_ < 1) {
      throw std::invalid_argument(
          "VnTargetRecord primary_star must be >= 1 when set");
    }
    if (secondary_star_.has_value() && *secondary_star_ < 1) {
      throw std::invalid_argument(
          "VnTargetRecord secondary_star must be >= 1 when set");
    }
  }

  [[nodiscard]] constexpr std::uint32_t hits() const noexcept {
    return hits_;
  }
  [[nodiscard]] constexpr std::optional<starnum_t>
  primary_star() const noexcept {
    return primary_star_;
  }
  [[nodiscard]] constexpr std::optional<starnum_t>
  secondary_star() const noexcept {
    return secondary_star_;
  }
  [[nodiscard]] constexpr bool empty() const noexcept {
    return hits_ == 0 && !primary_star_.has_value() &&
           !secondary_star_.has_value();
  }

  constexpr void set_hits(std::uint32_t hits) noexcept {
    hits_ = hits;
  }
  constexpr void increment_hits() noexcept {
    hits_ = std::add_sat<std::uint32_t>(hits_, 1);
  }
  constexpr void decrement_hits() noexcept {
    if (hits_ > 0) {
      --hits_;
    }
  }

  /// \brief Records a star system where a Von Neumann machine was destroyed.
  ///
  /// Populates `primary_star` first, then `secondary_star`. Once both slots
  /// are occupied, `replace_primary` selects which slot is overwritten.
  void record_destruction_star(starnum_t star, bool replace_primary = false) {
    if (star < 1) {
      throw std::out_of_range(
          std::format("Star ID {} out of range (must be >= 1)", star.value));
    }
    if (!primary_star_.has_value()) {
      primary_star_ = star;
    } else if (!secondary_star_.has_value()) {
      secondary_star_ = star;
    } else if (replace_primary) {
      primary_star_ = star;
    } else {
      secondary_star_ = star;
    }
  }

  /// \brief Selects a target star system for Berserker retaliation.
  ///
  /// Prefers `primary_star` when `prefer_primary` is true (falling back to
  /// `secondary_star`), or prefers `secondary_star` when `prefer_primary` is
  /// false (falling back to `primary_star`).
  [[nodiscard]] constexpr std::optional<starnum_t>
  select_retaliation_star(bool prefer_primary) const noexcept {
    if (prefer_primary) {
      return primary_star_.has_value() ? primary_star_ : secondary_star_;
    }
    return secondary_star_.has_value() ? secondary_star_ : primary_star_;
  }

  [[nodiscard]] constexpr bool
  operator==(const VnTargetRecord&) const noexcept = default;

private:
  friend class Universe;

  [[nodiscard]] static constexpr VnTargetRecord
  from_struct(const vn_target_struct& s) {
    return VnTargetRecord{s.hits, s.primary_star, s.secondary_star};
  }

  [[nodiscard]] constexpr vn_target_struct to_struct() const noexcept {
    return vn_target_struct{
        .hits = hits_,
        .primary_star = primary_star_,
        .secondary_star = secondary_star_,
    };
  }

  std::uint32_t hits_{0};
  std::optional<starnum_t> primary_star_;
  std::optional<starnum_t> secondary_star_;
};

// Internal struct holding raw universe data for serialization.
export struct universe_struct {
  std::flat_map<player_t, ap_t> AP;
  std::flat_map<player_t, vn_target_struct> vn_targets;
};

/// \brief Domain entity representing global universe-wide state (action points
/// and Von Neumann retaliation telemetry).
export class Universe {
public:
  Universe() = default;

  [[nodiscard]] ap_t get_AP(player_t p) const {
    if (p < 1) {
      throw std::out_of_range(
          std::format("Player ID {} out of range (must be >= 1)", p.value));
    }
    if (const auto it = AP_.find(p); it != AP_.end()) {
      return it->second;
    }
    return 0;
  }

  [[nodiscard]] ap_t AP(player_t p) const {
    return get_AP(p);
  }

  [[nodiscard]] bool has_AP(player_t p) const {
    if (p < 1) {
      throw std::out_of_range(
          std::format("Player ID {} out of range (must be >= 1)", p.value));
    }
    return AP_.contains(p);
  }

  [[nodiscard]] bool has_any_AP() const noexcept {
    return !AP_.empty();
  }

  void set_AP(player_t p, ap_t amount) {
    if (p < 1) {
      throw std::out_of_range(
          std::format("Player ID {} out of range (must be >= 1)", p.value));
    }
    if (amount <= 0) {
      AP_.erase(p);
    } else {
      AP_[p] = amount;
    }
  }

  void add_AP(player_t p, ap_t amount) {
    set_AP(p, std::max<ap_t>(0, std::add_sat(get_AP(p), amount)));
  }

  /// \brief Adds action points with saturating arithmetic, capped at `cap`
  /// (defaults to `LIMIT_APs`) and floored at 0.
  void add_AP_capped(player_t p, ap_t amount, ap_t cap = LIMIT_APs) {
    set_AP(p,
           std::min(cap, std::max<ap_t>(0, std::add_sat(get_AP(p), amount))));
  }

  void deduct_AP(player_t p, ap_t amount) {
    set_AP(p, std::max<ap_t>(0, std::sub_sat(get_AP(p), amount)));
  }

  [[nodiscard]] bool has_vn_target(player_t p) const {
    if (p < 1) {
      throw std::out_of_range(
          std::format("Player ID {} out of range (must be >= 1)", p.value));
    }
    return vn_targets_.contains(p);
  }

  [[nodiscard]] bool has_any_vn_targets() const noexcept {
    return !vn_targets_.empty();
  }

  [[nodiscard]] const VnTargetRecord& vn_target(player_t p) const {
    if (p < 1) {
      throw std::out_of_range(
          std::format("Player ID {} out of range (must be >= 1)", p.value));
    }
    static constexpr VnTargetRecord default_target{};
    if (const auto it = vn_targets_.find(p); it != vn_targets_.end()) {
      return it->second;
    }
    return default_target;
  }

  void set_vn_target(player_t p, const VnTargetRecord& record) {
    if (p < 1) {
      throw std::out_of_range(
          std::format("Player ID {} out of range (must be >= 1)", p.value));
    }
    if (record.empty()) {
      vn_targets_.erase(p);
    } else {
      vn_targets_[p] = record;
    }
  }

  [[nodiscard]] std::uint32_t vn_hits(player_t p) const {
    return vn_target(p).hits();
  }

  void set_vn_hits(player_t p, std::uint32_t hits) {
    if (p < 1) {
      throw std::out_of_range(
          std::format("Player ID {} out of range (must be >= 1)", p.value));
    }
    if (hits == 0) {
      if (auto it = vn_targets_.find(p); it != vn_targets_.end()) {
        it->second.set_hits(0);
        if (it->second.empty()) {
          vn_targets_.erase(it);
        }
      }
      return;
    }
    vn_targets_[p].set_hits(hits);
  }

  [[nodiscard]] std::optional<starnum_t> vn_primary_star(player_t p) const {
    return vn_target(p).primary_star();
  }

  [[nodiscard]] std::optional<starnum_t> vn_secondary_star(player_t p) const {
    return vn_target(p).secondary_star();
  }

  [[nodiscard]] std::optional<starnum_t>
  select_vn_retaliation_star(player_t p, bool prefer_primary) const {
    return vn_target(p).select_retaliation_star(prefer_primary);
  }

  void record_vn_kill(player_t killer,
                      std::optional<starnum_t> star = std::nullopt,
                      bool replace_primary = false) {
    if (killer < 1) {
      throw std::out_of_range(std::format(
          "Player ID {} out of range (must be >= 1)", killer.value));
    }
    if (star.has_value() && *star < 1) {
      throw std::out_of_range(
          std::format("Star ID {} out of range (must be >= 1)", star->value));
    }
    auto& record = vn_targets_[killer];
    record.increment_hits();
    if (star.has_value()) {
      record.record_destruction_star(*star, replace_primary);
    }
  }

  void decrement_vn_hits(player_t p) {
    if (p < 1) {
      throw std::out_of_range(
          std::format("Player ID {} out of range (must be >= 1)", p.value));
    }
    if (auto it = vn_targets_.find(p); it != vn_targets_.end()) {
      it->second.decrement_hits();
      if (it->second.empty()) {
        vn_targets_.erase(it);
      }
    }
  }

private:
  friend struct UniversePersistence;

  explicit Universe(const universe_struct& in) {
    for (const auto& [player, ap] : in.AP) {
      if (player < 1) {
        throw std::invalid_argument("Universe AP player ID must be >= 1");
      }
      if (ap < 0) {
        throw std::invalid_argument("Universe AP must be non-negative");
      }
      if (ap > 0) {
        AP_.emplace(player, ap);
      }
    }
    for (const auto& [player, raw] : in.vn_targets) {
      if (player < 1) {
        throw std::invalid_argument(
            "Universe VN target player ID must be >= 1");
      }
      VnTargetRecord record = VnTargetRecord::from_struct(raw);
      if (!record.empty()) {
        vn_targets_.emplace(player, record);
      }
    }
  }

  [[nodiscard]] universe_struct to_struct() const {
    universe_struct out{.AP = AP_};
    for (const auto& [player, record] : vn_targets_) {
      out.vn_targets.emplace(player, record.to_struct());
    }
    return out;
  }

  std::flat_map<player_t, ap_t> AP_;
  std::flat_map<player_t, VnTargetRecord> vn_targets_;
};

/// \brief Persistence hydration boundary between aggregate `universe_struct`
/// storage records (used by Glaze JSON reflection) and `Universe` entities.
export struct UniversePersistence {
  [[nodiscard]] static universe_struct to_struct(const Universe& universe) {
    return universe.to_struct();
  }
  [[nodiscard]] static Universe from_struct(const universe_struct& data) {
    return Universe{data};
  }
};
