// SPDX-License-Identifier: Apache-2.0

/// \file ship_subclasses.cc
/// \brief Specialized Ship domain subclass methods.

module;

import std;

module gb.entities;

/// \brief Computes the 8-octant compass heading (0..7) toward the given
/// target coordinates.
///
/// The 8 compass directions correspond to:
/// - 0: North (0 deg)
/// - 1: North-East (45 deg)
/// - 2: East (90 deg)
/// - 3: South-East (135 deg)
/// - 4: South (180 deg)
/// - 5: South-West (225 deg)
/// - 6: West (270 deg)
/// - 7: North-West (315 deg)
///
/// Quantizes the clockwise bearing angle `atan2(dx, -dy)` into 45-degree
/// (`pi / 4`) sectors, returning North (`0`) when the target coincides with
/// the mirror's own coordinates.
///
/// \param target_coords Absolute universe coordinates of the target.
/// \return Compass direction heading index (0..7).
compass_octant_t SpaceMirrorShip::aim_direction(
    UniverseCoordinates target_coords) const noexcept {
  const SystemCoordinates delta = target_coords - coordinates();
  if (delta.x == 0.0 && delta.y == 0.0) {
    return compass_octant_t{0};
  }
  constexpr double OCTANTS_PER_RADIAN = 4.0 * std::numbers::inv_pi;
  const double angle = std::atan2(delta.x, -delta.y);
  const int sector = static_cast<int>(std::lround(angle * OCTANTS_PER_RADIAN));
  return compass_octant_t{sector};
}

bool Ship::can_aim() const noexcept {
  return ShipTypeTraits<SpaceMirrorShip>::matches(type());
}

DamageResult SpaceMirrorShip::strike_ship(Ship& target) const {
  const double range = coordinates().distance_to(target.coordinates());
  const auto body = std::max<ship_size_t>(1, target.shipbody());
  const auto max_dmg =
      round_rand((2.0 / static_cast<double>(body)) * intensity().as_double() /
                 (range / PLORBITSIZE + 1.0));
  return target.apply_damage(uniform_rand(0, max_dmg));
}

int SpaceMirrorShip::heat_planet_delta(
    UniverseCoordinates planet_coords) const {
  const double range = coordinates().distance_to(planet_coords);
  const int temp_increase =
      range > PLORBITSIZE
          ? static_cast<int>(PLORBITSIZE * intensity().as_double() / range)
          : intensity().value();
  return round_rand(hull_efficiency() * static_cast<double>(temp_increase));
}

bool SporePodShip::warm(int star_temp, segments_t segments) {
  if (temperature() < POD_THRESHOLD) {
    if (segments > 0) {
      set_temperature(temperature() + round_rand(star_temp, segments));
    }
    return true;
  }
  return false;
}

bool SporePodShip::tick_decay(segments_t segments) {
  if (decay() < POD_DECAY) {
    if (segments > 0) {
      set_decay(decay() + round_rand(1, segments));
    }
    return true;
  }
  return false;
}

std::expected<GroundStepOutcome, GroundMovementError>
TerraformerShip::step_ground_order(const Planet& planet) {
  std::string& orders = data_.shipclass;
  if (orders.empty()) {
    power_off();
    return std::unexpected(GroundMovementError::EmptyOrders);
  }
  if (index() >= orders.size()) {
    power_off();
    return std::unexpected(GroundMovementError::InvalidIndex);
  }
  if (orders[index()] == 's') {
    power_off();
    return std::unexpected(GroundMovementError::Stopped);
  }
  if (orders[index()] == 'c') {
    set_index(0);
    if (orders.starts_with('c')) {
      power_off();
      return std::unexpected(GroundMovementError::EmptyOrders);
    }
    if (orders.starts_with('s')) {
      power_off();
      return std::unexpected(GroundMovementError::Stopped);
    }
  }

  const char order = orders[index()];
  const auto [destination, bounced] =
      calculate_ground_step(planet, order, land_coords());

  bool out_of_orders = false;
  const std::size_t next_idx = index() + 1;
  if (next_idx < orders.size()) {
    set_index(next_idx);
    if (next_idx + 1 >= orders.size() && !notified()) {
      set_notified(true);
      out_of_orders = true;
    }
  } else if (bounced) {
    orders[index()] = reflect_polar_order(orders[index()]);
  }
  set_land_coords(destination);
  return GroundStepOutcome{.destination = destination,
                           .out_of_orders = out_of_orders};
}

SimulatedShip::SimulatedShip(const Ship& base)
    : Ship(ShipPersistence::to_struct(base)),
      source_ship_number_(base.number()) {
  data_.number = 0;  // Neutralize entity identity: cannot match or overwrite
                     // real entities
}

std::unique_ptr<Ship> Ship::clone() const {
  return ShipFactory::create(to_struct());
}

namespace {

template <typename Payload>
void require_special(const SpecialData& special, std::string_view ship_name) {
  if (!std::holds_alternative<Payload>(special)) {
    throw std::invalid_argument(
        std::format("{} payload variant mismatch", ship_name));
  }
}

}  // namespace

std::unique_ptr<Ship> ShipFactory::create(ship_struct data) {
  validate_ship_type(data.type);
  validate_ship_type(data.build_type, "Ship build_type");
  std::unique_ptr<Ship> ship;
  // All other validated ship types construct the base Ship class.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wswitch-enum"
  switch (data.type) {
    case ShipType::OTYPE_VN:
      ship.reset(new VonNeumannShip(std::move(data)));
      break;
    case ShipType::OTYPE_BERS:
      ship.reset(new BerserkerShip(std::move(data)));
      break;
    case ShipType::STYPE_MIRROR:
    case ShipType::OTYPE_STELE:
    case ShipType::OTYPE_GTELE:
    case ShipType::OTYPE_TRACT:
      ship.reset(new SpaceMirrorShip(std::move(data)));
      break;
    case ShipType::STYPE_POD:
      ship.reset(new SporePodShip(std::move(data)));
      break;
    case ShipType::OTYPE_CANIST:
    case ShipType::OTYPE_GREEN:
      ship.reset(new CanisterShip(std::move(data)));
      break;
    case ShipType::STYPE_MISSILE:
      ship.reset(new MissileShip(std::move(data)));
      break;
    case ShipType::STYPE_MINE:
      ship.reset(new MineShip(std::move(data)));
      break;
    case ShipType::OTYPE_TERRA:
      ship.reset(new TerraformerShip(std::move(data)));
      break;
    case ShipType::OTYPE_PLOW:
      ship.reset(new GroundPlowShip(std::move(data)));
      break;
    case ShipType::OTYPE_TRANSDEV:
      ship.reset(new TransporterShip(std::move(data)));
      break;
    case ShipType::OTYPE_TOXWC:
      ship.reset(new ToxicWasteShip(std::move(data)));
      break;
    case ShipType::OTYPE_FACTORY:
      ship.reset(new FactoryShip(std::move(data)));
      break;
    case ShipType::STYPE_SHUTTLE:
      ship.reset(new ShuttleShip(std::move(data)));
      break;
    default:
      ship.reset(new Ship(std::move(data)));
      break;
  }
#pragma clang diagnostic pop
  ship->validate_invariants();
  return ship;
}

void AutonomousShip::validate_subclass_invariants() const {
  require_special<MindData>(data_.special, "AutonomousShip");
  const auto& m = std::get<MindData>(data_.special);
  if (m.progenitor && *m.progenitor < 1) {
    throw std::invalid_argument("AutonomousShip progenitor must be >= 1");
  }
  if ((m.target_player && *m.target_player < 1) ||
      (m.who_killed && *m.who_killed < 1)) {
    throw std::invalid_argument(
        "AutonomousShip player references must be >= 1");
  }
}

void SpaceMirrorShip::validate_subclass_invariants() const {
  require_special<AimedAtData>(data_.special, "SpaceMirrorShip");
  const auto& a = std::get<AimedAtData>(data_.special);
  ship_detail::validate_scope_target(a.level, a.snum, a.pnum, a.shipno,
                                     "SpaceMirrorShip aim");
}

void SporePodShip::validate_subclass_invariants() const {
  require_special<PodData>(data_.special, "SporePodShip");
  const auto& p = std::get<PodData>(data_.special);
  ship_detail::require_non_negative(p.decay, "pod decay");
  ship_detail::require_non_negative(p.temperature, "pod temperature");
}

void MissileShip::validate_subclass_invariants() const {
  require_special<ImpactData>(data_.special, "MissileShip");
}

void MineShip::validate_subclass_invariants() const {
  require_special<TriggerData>(data_.special, "MineShip");
  ship_detail::require_non_negative(std::get<TriggerData>(data_.special).radius,
                                    "mine radius");
}

void TerraformerShip::validate_subclass_invariants() const {
  require_special<TerraformData>(data_.special, "TerraformerShip");
}

void TransporterShip::validate_subclass_invariants() const {
  require_special<TransportData>(data_.special, "TransporterShip");
  if (const auto target = std::get<TransportData>(data_.special).target_ship;
      target && *target == 0) {
    throw std::invalid_argument("TransporterShip target_ship must be >= 1");
  }
}

void ToxicWasteShip::validate_subclass_invariants() const {
  require_special<WasteData>(data_.special, "ToxicWasteShip");
}

void FactoryShip::validate_subclass_invariants() const {
  require_special<FactoryBlueprint>(data_.special, "FactoryShip");
  const auto& bp = std::get<FactoryBlueprint>(data_.special);
  validate_ship_type(bp.build_type, "Ship blueprint.build_type");
  for (const auto& [value, name] :
       std::array<std::pair<double, std::string_view>, 3>{
           {{bp.max_fuel, "blueprint.max_fuel"},
            {bp.base_mass, "blueprint.base_mass"},
            {bp.complexity, "blueprint.complexity"}}}) {
    ship_detail::require_finite_non_negative(value, name);
  }
  for (const auto& [value, name] :
       std::array<std::pair<std::int64_t, std::string_view>, 8>{
           {{bp.armor, "blueprint.armor"},
            {bp.max_crew, "blueprint.max_crew"},
            {bp.max_resource, "blueprint.max_resource"},
            {bp.max_destruct, "blueprint.max_destruct"},
            {bp.max_hangar, "blueprint.max_hangar"},
            {bp.cew, "blueprint.cew"},
            {bp.cew_range, "blueprint.cew_range"},
            {bp.build_cost, "blueprint.build_cost"}}}) {
    ship_detail::require_non_negative(value, name);
  }
  ship_detail::validate_gun_battery(bp.primary_battery,
                                    "blueprint.primary_battery");
  ship_detail::validate_gun_battery(bp.secondary_battery,
                                    "blueprint.secondary_battery");
}

void FactoryShip::configure_blueprint(ShipType build_type, const Race* race,
                                      std::string_view shipclass) {
  validate_ship_type(build_type, "Ship blueprint.build_type");
  const auto& itmpl = ship_template(build_type);
  const bool can_crystal = !race || race->discoveries().crystal;
  const bool can_hyper = !race || race->discoveries().hyperdrive;
  const bool can_laser = !race || race->discoveries().laser;
  blueprint_mut() = FactoryBlueprint{
      .build_type = build_type,
      .shipclass = std::string(shipclass),
      .armor = itmpl.base_armor,
      .max_crew = itmpl.max_crew,
      .max_resource = itmpl.max_resource,
      .max_destruct = itmpl.max_destruct,
      .max_fuel = itmpl.max_fuel,
      .max_speed = itmpl.base_speed,
      .max_hangar = itmpl.max_hangar,
      .mount = itmpl.can_mount && can_crystal,
      .has_hyperdrive = itmpl.can_hyperjump && can_hyper,
      .cew = 0,
      .cew_range = 0,
      .cloak = itmpl.can_cloak,
      .laser = itmpl.can_mount_laser && can_laser,
      .primary_battery =
          GunBattery::create(itmpl.max_guns, shipdata_primary(build_type)),
      .secondary_battery =
          GunBattery::create(itmpl.max_guns, shipdata_secondary(build_type)),
  };
  const bool free_build = race ? race->god() : false;
  recalculate_blueprint_stats(free_build);
}

void FactoryShip::restore_blueprint(FactoryBlueprint bp) {
  validate_ship_type(bp.build_type, "Ship blueprint.build_type");
  bp.armor = std::max<armor_t>(0, bp.armor);
  bp.max_crew = std::max<population_t>(0, bp.max_crew);
  bp.max_resource = std::max<resource_t>(0, bp.max_resource);
  bp.max_destruct = std::max<resource_t>(0, bp.max_destruct);
  bp.max_fuel = ship_detail::sanitize_non_negative_double(bp.max_fuel);
  bp.max_hangar = std::max<hangar_t>(0, bp.max_hangar);
  bp.cew = std::max<weapon_power_t>(0, bp.cew);
  bp.cew_range = std::max<weapon_range_t>(0, bp.cew_range);
  bp.build_cost = std::max<resource_t>(0, bp.build_cost);
  bp.base_mass = ship_detail::sanitize_non_negative_double(bp.base_mass);
  bp.complexity = ship_detail::sanitize_non_negative_double(bp.complexity);
  blueprint_mut() = std::move(bp);
}

void AutonomousShip::deploy_replicated_hull(std::string_view offspring_name,
                                            const AutonomousShip& parent,
                                            armor_t armor_bonus,
                                            double tech_bonus,
                                            double fuel_multiplier,
                                            PlanetId planet) {
  set_name(offspring_name);
  set_coordinates(parent.coordinates());
  set_armor(parent.armor() + armor_bonus);
  set_tech(parent.tech() + tech_bonus);
  recalculate_hull_stats();
  add_fuel(fuel_multiplier * parent.fuel());
  place_on_planet(planet, parent.land_coords());
}

void VonNeumannShip::initialize_replicated_from(const AutonomousShip& parent,
                                                PlanetId planet) {
  deploy_replicated_hull(generate_binary_name(), parent,
                         VN_REPLICATION_ARMOR_BONUS, VN_REPLICATION_TECH_BONUS,
                         VN_REPLICATION_FUEL_SHARE, planet);
  inherit_vn_mind_from(parent);
}

void BerserkerShip::initialize_replicated_from(
    const AutonomousShip& parent, PlanetId planet,
    std::optional<player_t> target_player) {
  power_on();
  set_planet_defense(true);
  set_auto_retaliate(true);
  install_crystal_mount();
  mount_crystal();
  install_hyperdrive();
  charge_hyperdrive();
  set_bombard(true);
  const int target_id = target_player ? target_player->value : 0;
  deploy_replicated_hull(std::format("{:x}", target_id), parent,
                         BERSERKER_REPLICATION_ARMOR_BONUS,
                         BERSERKER_REPLICATION_TECH_BONUS,
                         BERSERKER_REPLICATION_FUEL_MULTIPLIER, planet);
  add_destruct(BERSERKER_INITIAL_DESTRUCT);
  inherit_berserker_mind_from(parent, target_player);
}

ship_size_t FactoryShip::recalculate_blueprint_stats(bool free_build) {
  auto proto = instantiate_blueprint();
  auto& bp = blueprint_mut();
  bp.base_mass = proto->base_mass();
  bp.complexity = ::complexity(*proto);
  bp.build_cost = free_build ? 0 : ::cost(*proto);
  return proto->size();
}

ship_size_t FactoryShip::blueprint_size() const noexcept {
  const auto& bp = blueprint();
  return ship_detail::calculate_hull_size({
      .primary_guns = bp.primary_battery.count(),
      .secondary_guns = bp.secondary_battery.count(),
      .max_crew = bp.max_crew,
      .max_resource = bp.max_resource,
      .max_fuel = bp.max_fuel,
      .max_destruct = bp.max_destruct,
      .max_hangar = bp.max_hangar,
  });
}

std::unique_ptr<Ship> FactoryShip::instantiate_blueprint() const {
  const auto& bp = blueprint();
  ActiveBattery active_guns = ActiveBattery::NONE;
  if (bp.primary_battery.has_guns()) {
    active_guns = ActiveBattery::PRIMARY;
  } else if (bp.secondary_battery.has_guns()) {
    active_guns = ActiveBattery::SECONDARY;
  }
  std::string ship_class = bp.shipclass;
  if (bp.build_type == ShipType::OTYPE_TERRA ||
      bp.build_type == ShipType::OTYPE_PLOW) {
    ship_class.clear();
  }
  ship_struct proto_data{
      .owner = data_.owner,
      .governor = data_.governor,
      .shipclass = std::move(ship_class),
      .armor = bp.armor,
      .max_crew = bp.max_crew,
      .max_resource = bp.max_resource,
      .max_destruct = bp.max_destruct,
      .max_fuel = bp.max_fuel,
      .max_speed = bp.max_speed,
      .build_type = bp.build_type,
      .build_cost = bp.build_cost,
      .special = default_special_data(bp.build_type, data_.owner),
      .mount = bp.mount,
      .hyper_drive = {.has = bp.has_hyperdrive},
      .cew = bp.cew,
      .cew_range = bp.cew_range,
      .cloak = bp.cloak,
      .laser = bp.laser,
      .type = bp.build_type,
      .guns = active_guns,
      .primary_battery = bp.primary_battery,
      .secondary_battery = bp.secondary_battery,
      .max_hangar = bp.max_hangar,
  };
  auto proto = ShipFactory::create(std::move(proto_data));
  proto->recalculate_hull_stats();
  proto->set_build_cost(bp.build_cost);
  return proto;
}

namespace {

std::unique_ptr<Ship> build_from_template(ShipType type,
                                          std::optional<Recipient> commander) {
  validate_ship_type(type);
  const auto& tmpl = ship_template(type);
  const auto primary =
      GunBattery::create(tmpl.max_guns, shipdata_primary(type));
  const auto secondary =
      GunBattery::create(tmpl.max_guns, shipdata_secondary(type));
  const ActiveBattery active_guns =
      primary.has_guns() ? ActiveBattery::PRIMARY
                         : (secondary.has_guns() ? ActiveBattery::SECONDARY
                                                 : ActiveBattery::NONE);
  const std::optional<player_t> owner =
      commander ? std::optional{commander->player} : std::nullopt;
  ship_struct data{
      .owner = owner,
      .governor = commander ? commander->governor : governor_t{1},
      .name = std::string(tmpl.name),
      .armor = tmpl.base_armor,
      .max_crew = tmpl.max_crew,
      .max_resource = tmpl.max_resource,
      .max_destruct = tmpl.max_destruct,
      .max_fuel = tmpl.max_fuel,
      .max_speed = tmpl.base_speed,
      .build_type = type,
      .build_cost = tmpl.build_cost,
      .special = default_special_data(type, owner),
      .retaliate = primary.has_guns() ? primary.count() : secondary.count(),
      .type = type,
      .speed = tmpl.base_speed,
      .active = true,
      .alive = true,
      .guns = active_guns,
      .primary_battery = primary,
      .secondary_battery = secondary,
      .max_hangar = tmpl.max_hangar,
  };

  auto ship = ShipPersistence::from_struct(std::move(data));
  ship->recalculate_hull_stats();
  return ship;
}

}  // namespace

std::unique_ptr<Ship> ShipFactory::create_from_template(ShipType type,
                                                        Recipient commander) {
  return build_from_template(type, commander);
}

std::unique_ptr<Ship> ShipFactory::create_autonomous(ShipType type) {
  return build_from_template(type, std::nullopt);
}

std::expected<char, GroundMovementError> get_ground_order(const Ship& ship,
                                                          std::size_t index) {
  const auto* terraform = ship.as<TerraformerShip>();
  if (!terraform) {
    return std::unexpected(GroundMovementError::NotTerraformVehicle);
  }
  const auto& orders = ship.shipclass();
  if (orders.empty()) {
    return std::unexpected(GroundMovementError::EmptyOrders);
  }
  if (index >= orders.size()) {
    return std::unexpected(GroundMovementError::InvalidIndex);
  }
  const char order = orders[index];
  if (order == '\0') {
    return std::unexpected(GroundMovementError::EmptyOrders);
  }
  if (order == 's') {
    return std::unexpected(GroundMovementError::Stopped);
  }
  return order;
}

GroundStepResult calculate_ground_step(const Planet& planet, char order,
                                       Coordinates from) noexcept {
  Coordinates target = get_move(planet, order, from);
  bool bounced = false;

  if (target.y >= planet.dimensions().y) {
    bounced = true;
    target.y -= 2; /* bounce off of south pole! */
  } else if (target.y < 0) {
    target.y = 1;
    bounced = true; /* bounce off of north pole! */
  }
  if (planet.dimensions().y == 1) {
    target.y = 0;
  }

  return GroundStepResult{.destination = target, .bounced = bounced};
}

resource_t AutonomousShip::mine_sector(Sector& sector) {
  const resource_t oldres = sector.get_resource();
  if (oldres <= 0) {
    return 0;
  }

  const auto newres = static_cast<resource_t>(oldres * VN_RES_TAKE);
  // Guarantee at least 1 resource is extracted to prevent infinite loops on
  // low-resource sectors
  const resource_t prod = (newres == oldres) ? 1 : (oldres - newres);
  sector.set_resource(oldres - prod);
  if (type() == ShipType::OTYPE_VN) {
    accumulate_replication_resources(prod);
  } else if (type() == ShipType::OTYPE_BERS) {
    add_destruct(5 * prod);
  }
  add_fuel(prod);
  return prod;
}

Coordinates AutonomousShip::roam_to_adjacent_sector(const Planet& planet) {
  const Coordinates new_coords =
      planet.random_adjacent_coordinates(land_coords());
  set_land_coords(new_coords);
  return new_coords;
}

std::string AutonomousShip::generate_binary_name() {
  const int len = uniform_rand(3, std::min(10, SHIP_NAMESIZE));
  std::string name;
  name.reserve(len);
  for (int i = 0; i < len; ++i) {
    name.push_back(bool_rand() ? '1' : '0');
  }
  return name;
}
