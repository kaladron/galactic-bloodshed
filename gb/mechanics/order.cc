// SPDX-License-Identifier: Apache-2.0

/// \file order.cc
/// \brief Give orders to ships and format standing ship order reports.

module;

import std;

module gb.mechanics;

namespace {

std::string format_aim_target(EntityManager& em,
                              const SpaceMirrorShip& mirror) {
  switch (mirror.aimed_level()) {
    case ScopeLevel::LEVEL_UNIV:
      return "";
    case ScopeLevel::LEVEL_STAR: {
      const auto star_opt = mirror.aimed_star();
      if (!star_opt) return "";
      const auto* star = em.peek_star(*star_opt);
      return std::format("/{}", star->get_name());
    }
    case ScopeLevel::LEVEL_PLAN: {
      const auto star_opt = mirror.aimed_star();
      const auto planet_opt = mirror.aimed_planet();
      if (!star_opt || !planet_opt) return "";
      const auto* star = em.peek_star(*star_opt);
      return std::format("/{}/{}", star->get_name(),
                         star->get_planet_name(*planet_opt));
    }
    case ScopeLevel::LEVEL_SHIP:
      return std::format("#{}", mirror.aimed_ship().value_or(0));
  }
  return "";
}

struct TelescopeSurveyResult {
  TelescopeSurveyOutcome outcome{TelescopeSurveyOutcome::None};
  double distance{0.0};
};

/*
 * mark wherever the ship is aimed at, as explored by the owning player.
 */
TelescopeSurveyResult survey_aim_target(EntityManager& em, player_t player,
                                        const SpaceMirrorShip& mirror) {
  const auto coords = mirror.coordinates();

  switch (mirror.aimed_level()) {
    case ScopeLevel::LEVEL_UNIV:
      return TelescopeSurveyResult{
          .outcome = TelescopeSurveyOutcome::NothingAtUniv,
      };
    case ScopeLevel::LEVEL_STAR: {
      if (!mirror.aimed_star()) {
        return TelescopeSurveyResult{
            .outcome = TelescopeSurveyOutcome::NothingAtUniv,
        };
      }
      const starnum_t aimed_star = *mirror.aimed_star();
      const auto& str = *em.peek_star(aimed_star);
      const double dist = coords.distance_to(str.coordinates());
      if (dist <= mirror.tele_range()) {
        em.mutate_star(aimed_star,
                       [&](Star& star) { star.mark_explored_by(player); });
        return TelescopeSurveyResult{
            .outcome = TelescopeSurveyOutcome::StarSurveyed,
            .distance = dist,
        };
      }
      return TelescopeSurveyResult{
          .outcome = TelescopeSurveyOutcome::StarTooFar,
          .distance = dist,
      };
    }
    case ScopeLevel::LEVEL_PLAN: {
      const auto star_opt = mirror.aimed_star();
      const auto planet_opt = mirror.aimed_planet();
      if (!star_opt || !planet_opt) {
        return TelescopeSurveyResult{
            .outcome = TelescopeSurveyOutcome::NothingAtUniv,
        };
      }
      const PlanetId aimed{*star_opt, *planet_opt};
      const auto& str = *em.peek_star(aimed.star());
      const auto& p = *em.peek_planet(aimed);
      const double dist = coords.distance_to(p.absolute_coordinates(str));
      if (dist <= mirror.tele_range()) {
        em.mutate_star(aimed.star(),
                       [&](Star& star) { star.mark_explored_by(player); });
        em.mutate_planet(
            aimed, [&](Planet& planet) { planet.mark_explored_by(player); });
        return TelescopeSurveyResult{
            .outcome = TelescopeSurveyOutcome::PlanetSurveyed,
            .distance = dist,
        };
      }
      return TelescopeSurveyResult{
          .outcome = TelescopeSurveyOutcome::PlanetTooFar,
          .distance = dist,
      };
    }
    case ScopeLevel::LEVEL_SHIP:
      return TelescopeSurveyResult{
          .outcome = TelescopeSurveyOutcome::NothingOfUseAtShip,
      };
  }
  return TelescopeSurveyResult{};
}

std::expected<OrderUpdate, OrderError> order_defense(bool enabled, Ship& ship) {
  if (!ship.can_bombard()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::CannotBeAssignedOrders,
    });
  }
  ship.set_planet_defense(enabled);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_scatter(Ship& ship) {
  auto* missile = ship.as<MissileShip>();
  if (!missile) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::OnlyMissilesCanScatter,
    });
  }
  missile->set_scatter();
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_impact(const ImpactOrder& order,
                                                    Ship& ship) {
  auto* missile = ship.as<MissileShip>();
  if (!missile) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::OnlyMissilesCanBeDesignated,
    });
  }
  missile->set_impact_coords(order.coords);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_jump(bool enabled, Ship& ship) {
  if (!std::holds_alternative<Spaceborne>(ship.location())) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipDockedUseLaunchOrUndock,
    });
  }
  if (!ship.hyper_drive().has) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NoHyperDriveCapability,
    });
  }
  if (!enabled) {
    ship.disengage_hyperdrive();
    return OrderUpdate{};
  }
  if (!ship.has_celestial_destination()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::DestinationMustBeStarOrPlanet,
    });
  }
  ship.engage_hyperdrive();
  return OrderUpdate{};
}

bool is_live_ship(EntityManager& em, shipnum_t id) {
  const auto ship = em.find_ship(id);
  return ship && ship->alive();
}

std::expected<OrderUpdate, OrderError>
order_protect(EntityManager& em, const ProtectOrder& order, Ship& ship) {
  if (order.target == ship.number()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::CannotProtectSelf,
    });
  }
  if (!ship.can_bombard()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::CannotProtect,
    });
  }
  if (!order.target) {
    ship.clear_protect_ship();
    return OrderUpdate{};
  }
  if (!is_live_ship(em, *order.target)) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::TargetShipNotFound,
    });
  }
  (void)ship.set_protect_ship(*order.target);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError>
order_navigate(const NavigateOrder& order, Ship& ship) {
  if (!ship.can_navigate()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::CannotBeAssignedOrders,
    });
  }
  if (!std::holds_alternative<Spaceborne>(ship.location())) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipDockedUndockOrLaunchFirst,
    });
  }
  if (order.course) {
    ship.set_navigation_course(order.course->bearing, order.course->turns);
    return OrderUpdate{};
  }
  ship.clear_navigation();
  ship.disengage_hyperdrive();
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_switch(Ship& ship) {
  if (ship.type() == ShipType::OTYPE_FACTORY) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::UseOnForFactory,
    });
  }
  if (!ship.has_switch()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NoSwitchSetting,
    });
  }
  if (std::holds_alternative<Berthed>(ship.location())) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipBeingTransported,
    });
  }
  if (!ship.on() && ship.damage() > 0) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::DamagedShipsCannotBeActivated,
    });
  }
  const bool powered_on = ship.toggle_power();
  OrderUpdateNotice notice = OrderUpdateNotice::None;
  if (ship.type() == ShipType::STYPE_MINE) {
    notice = powered_on ? OrderUpdateNotice::MineArmed
                        : OrderUpdateNotice::MineDisarmed;
  } else if (ship.type() == ShipType::OTYPE_TRANSDEV) {
    notice = powered_on ? OrderUpdateNotice::TransporterReady
                        : OrderUpdateNotice::TransporterStopped;
  }
  return OrderUpdate{
      .notice = notice,
  };
}

std::expected<OrderUpdate, OrderError>
set_ship_follow_destination(EntityManager& em, Ship& ship,
                            shipnum_t target_ship) {
  if (!followable(em, ship, *em.peek_ship(target_ship))) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::TargetShipOutOfRange,
    });
  }
  ship.set_ship_destination(target_ship);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError>
set_planet_order_destination(EntityManager& em, Ship& ship, PlanetId planet) {
  /* to foil cheaters */
  if (ship.orbited_star() != planet.star()) {
    const auto owner = ship.owner();
    const bool explored =
        owner && em.peek_star(planet.star())->is_explored_by(*owner);
    if (!explored) {
      return std::unexpected(OrderError{
          .reason = OrderErrorReason::SystemUnexplored,
      });
    }
  }
  ship.set_destination(PlanetDestination{planet});
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError>
order_destination(EntityManager& em, const ScopeContext& scope_ctx,
                  const DestinationOrder& order, Ship& ship) {
  if (ship.max_speed_capacity() == 0) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::CannotBeLaunched,
    });
  }
  if (!std::holds_alternative<Spaceborne>(ship.location())) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipDockedUndockOrLaunchFirst,
    });
  }
  auto where = Place::resolve_any_target(em, scope_ctx, order.target);
  if (!where) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::InvalidPlace,
        .place_error = where.error(),
    });
  }
  switch (where->level) {
    case ScopeLevel::LEVEL_UNIV:
      ship.clear_destination();
      break;
    case ScopeLevel::LEVEL_STAR:
      ship.set_star_destination(where->snum);
      break;
    case ScopeLevel::LEVEL_PLAN:
      return set_planet_order_destination(em, ship,
                                          PlanetId{where->snum, where->pnum});
    case ScopeLevel::LEVEL_SHIP:
      return set_ship_follow_destination(em, ship, where->shipno);
  }
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_evade(bool enabled, Ship& ship) {
  if (!ship.max_crew_capacity() || ship.max_speed_capacity() == 0) {
    return OrderUpdate{.modified = false};
  }
  ship.set_evade(enabled);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_bombard(bool enabled, Ship& ship) {
  if (ship.type() == ShipType::OTYPE_OMCL) {
    return OrderUpdate{.modified = false};
  }
  if (!ship.can_bombard()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipTypeCannotRetaliate,
    });
  }
  ship.set_bombard(enabled);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_retaliate(bool enabled,
                                                       Ship& ship) {
  if (ship.type() == ShipType::OTYPE_OMCL) {
    return OrderUpdate{.modified = false};
  }
  if (!ship.can_bombard()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipTypeCannotRetaliate,
    });
  }
  ship.set_auto_retaliate(enabled);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_focus(bool enabled, Ship& ship) {
  if (!ship.laser()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NoLaser,
    });
  }
  ship.set_focus(enabled);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_laser(const LaserOrder& order,
                                                   Ship& ship) {
  if (!ship.laser()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NotEquippedWithCombatLasers,
    });
  }
  if (!ship.can_bombard()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipTypeCannotRetaliate,
    });
  }
  if (!ship.mounted()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NoCrystalMounted,
    });
  }
  ship.set_fire_laser(order.strength);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError>
order_merchant(const MerchantOrder& order, Ship& ship) {
  if (!ship.can_land()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NotEquippedToLand,
    });
  }
  (void)ship.set_merchant_route(order.route);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_speed(const SpeedOrder& order,
                                                   Ship& ship) {
  const speed_t max_speed = ship.max_speed_capacity();
  if (max_speed == 0) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NoSpeedRating,
    });
  }
  const auto* requested = std::get_if<speed_t>(&order.target);
  if (!requested) {
    ship.set_speed(max_speed);
    return OrderUpdate{};
  }
  ship.set_speed(*requested);
  if (*requested > max_speed) {
    return OrderUpdate{
        .notice = OrderUpdateNotice::SpeedClamped,
        .ship_display = std::format("{}", ship),
        .requested_speed = *requested,
        .effective_speed = ship.speed(),
    };
  }
  return OrderUpdate{};
}

OrderUpdate apply_salvo_order(Ship& ship, const GunOrderTarget& arg) {
  const auto* requested = std::get_if<gun_count_t>(&arg);
  if (!requested) {
    ship.set_retaliate(ship.active_guns());
    return OrderUpdate{};
  }
  const gun_count_t max_guns = ship.active_guns();
  ship.set_retaliate(*requested);
  if (*requested > max_guns) {
    return OrderUpdate{
        .notice = OrderUpdateNotice::SalvoClamped,
        .ship_display = std::format("{}", ship),
        .requested_salvo = *requested,
        .effective_salvo = ship.retaliate(),
    };
  }
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_salvo(const SalvoOrder& order,
                                                   Ship& ship) {
  if (!ship.can_bombard()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipCannotRetaliate,
    });
  }
  return apply_salvo_order(ship, order.target);
}

std::expected<OrderUpdate, OrderError> order_battery(const BatteryOrder& order,
                                                     Ship& ship) {
  const auto& battery = (order.mode == PRIMARY) ? ship.primary_battery()
                                                : ship.secondary_battery();
  if (!battery.has_guns()) {
    return std::unexpected(OrderError{
        .reason = (order.mode == PRIMARY) ? OrderErrorReason::NoPrimaryGuns
                                          : OrderErrorReason::NoSecondaryGuns,
    });
  }
  ship.set_active_battery(order.mode);
  return apply_salvo_order(ship, order.salvo.value_or(ship.retaliate()));
}

std::expected<OrderUpdate, OrderError> order_explosive(Ship& ship) {
  if (auto* mine = ship.as<MineShip>()) {
    mine->set_radiative(false);
  } else if (ship.type() == ShipType::OTYPE_GR) {
    ship.set_radiative_mode(false);
  }
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_radiative(Ship& ship) {
  if (auto* mine = ship.as<MineShip>()) {
    mine->set_radiative(true);
  } else if (ship.type() == ShipType::OTYPE_GR) {
    ship.set_radiative_mode(true);
  }
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError>
validate_move_sequence(std::string& moveseq) {
  for (std::size_t i = 0; i < moveseq.size(); ++i) {
    if (i == SHIP_NAMESIZE - 1) {
      moveseq.resize(i);
      return OrderUpdate{
          .notice = OrderUpdateNotice::MoveTruncatedLength,
          .max_moves = SHIP_NAMESIZE - 1,
      };
    }
    if (moveseq[i] == 'c' || moveseq[i] == 's') {
      if (i == 0 && moveseq[0] == 'c') {
        return std::unexpected(OrderError{
            .reason = OrderErrorReason::EmptyCyclingMoveOrders,
        });
      }
      if (i + 1 < moveseq.size()) {
        const char mode_char = moveseq[i];
        moveseq.resize(i + 1);
        return OrderUpdate{
            .notice = OrderUpdateNotice::MoveTruncatedAfterModeChar,
            .truncated_after_char = mode_char,
        };
      }
    } else if (moveseq[i] < '1' || moveseq[i] > '9') {
      return std::unexpected(OrderError{
          .reason = OrderErrorReason::InvalidMoveDirection,
          .invalid_move_char = moveseq[i],
      });
    }
  }
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_move(const MoveOrder& order,
                                                  Ship& ship) {
  auto* terraform = ship.as<TerraformerShip>();
  if (!terraform) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NotTerraformerOrPlow,
    });
  }
  std::string moveseq = order.sequence;
  auto res = validate_move_sequence(moveseq);
  if (!res) {
    return res;
  }
  terraform->set_shipclass(moveseq);
  terraform->set_index(0);
  return res;
}

std::expected<OrderUpdate, OrderError> order_trigger(const TriggerOrder& order,
                                                     Ship& ship) {
  auto* mine = ship.as<MineShip>();
  if (!mine) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::CannotAssignTriggerRadius,
    });
  }
  mine->set_trigger_radius(order.radius);
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError>
order_transport(EntityManager& em, const TransportOrder& order, Ship& ship) {
  auto* transporter = ship.as<TransporterShip>();
  if (!transporter) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NotATransporter,
    });
  }
  if (order.target == ship.number()) {
    transporter->set_target_ship(std::nullopt);
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::CannotTransportToSelf,
    });
  }
  if (order.target && !is_live_ship(em, *order.target)) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::TargetShipNotFound,
    });
  }
  transporter->set_target_ship(order.target);
  return OrderUpdate{
      .notice = OrderUpdateNotice::TransportTargetSet,
      .target_ship = order.target.value_or(0),
  };
}

bool requires_maneuver_fuel_to_aim(const Ship& ship) {
  return ship.type() != ShipType::OTYPE_GTELE &&
         ship.type() != ShipType::OTYPE_TRACT;
}

std::expected<OrderUpdate, OrderError> order_aim(EntityManager& em,
                                                 const ScopeContext& scope_ctx,
                                                 const AimOrder& order,
                                                 Ship& ship) {
  auto* mirror = ship.as<SpaceMirrorShip>();
  if (!mirror) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::CannotAimShip,
    });
  }
  if (requires_maneuver_fuel_to_aim(ship) && ship.fuel() < FUEL_MANEUVER) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NotEnoughManeuveringFuel,
        .required_fuel = FUEL_MANEUVER,
    });
  }
  if (ship.type() == ShipType::STYPE_MIRROR &&
      !std::holds_alternative<Spaceborne>(ship.location())) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::MirrorDocked,
    });
  }
  auto pl = Place::resolve_any_target(em, scope_ctx, order.target);
  if (!pl) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::AimPlaceError,
        .place_error = pl.error(),
    });
  }
  switch (pl->level) {
    case ScopeLevel::LEVEL_UNIV:
      mirror->clear_aim();
      break;
    case ScopeLevel::LEVEL_STAR:
      mirror->aim_at_star(pl->snum);
      break;
    case ScopeLevel::LEVEL_PLAN:
      mirror->aim_at_planet(PlanetId{pl->snum, pl->pnum});
      break;
    case ScopeLevel::LEVEL_SHIP:
      mirror->aim_at_ship(pl->shipno);
      break;
  }
  if (requires_maneuver_fuel_to_aim(ship)) {
    ship.consume_fuel(FUEL_MANEUVER);
  }
  TelescopeSurveyResult survey{};
  if (ship.type() == ShipType::OTYPE_GTELE ||
      ship.type() == ShipType::OTYPE_STELE) {
    survey = survey_aim_target(em, scope_ctx.player, *mirror);
  }
  return OrderUpdate{
      .notice = OrderUpdateNotice::Aimed,
      .aim_target = format_aim_target(em, *mirror),
      .survey_outcome = survey.outcome,
      .survey_distance = survey.distance,
      .tele_range = ship.tele_range(),
  };
}

std::expected<OrderUpdate, OrderError>
order_intensity(const IntensityOrder& order, Ship& ship) {
  if (ship.type() != ShipType::STYPE_MIRROR) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::NotASpaceMirror,
    });
  }
  ship.as<SpaceMirrorShip>()->set_intensity(order.intensity.value());
  return OrderUpdate{};
}

std::expected<resource_t, OrderError>
activate_factory_on_habitat(EntityManager& em, FactoryShip& factory,
                            const shipnum_t carrier_no) {
  return em.mutate_ship(
      carrier_no, [&](Ship& habitat) -> std::expected<resource_t, OrderError> {
        if (habitat.type() != ShipType::STYPE_HABITAT) {
          return std::unexpected(OrderError{
              .reason = OrderErrorReason::FactoryBeingTransported,
          });
        }
        if (!ship_template(factory.blueprint().build_type).has_engines()) {
          return std::unexpected(OrderError{
              .reason = OrderErrorReason::GroundUnitInHabitatFactory,
          });
        }
        const resource_t oncost =
            HAB_FACT_ON_COST * factory.blueprint().build_cost;
        if (habitat.resource() < oncost) {
          return std::unexpected(OrderError{
              .reason =
                  OrderErrorReason::InsufficientHabitatResourcesForFactory,
              .required_resources = oncost,
              .habitat_ship = carrier_no,
          });
        }
        const ship_size_t new_size = factory.online_habitat_size();
        const int hangar_needed =
            new_size -
            ((habitat.max_hangar().value() - habitat.hangar().value()) +
             factory.size());
        if (hangar_needed > 0) {
          return std::unexpected(OrderError{
              .reason = OrderErrorReason::InsufficientHabitatHangarForFactory,
              .habitat_ship = carrier_no,
              .hangar_needed = hangar_needed,
          });
        }
        const double old_hab_mass = habitat.mass();
        const double old_fact_mass = factory.mass();
        habitat.consume_resource(oncost);
        habitat.adjust_hangar(-factory.size());
        factory.set_size(new_size);
        habitat.adjust_hangar(factory.size());
        habitat.adjust_carried_mass(factory.mass() - old_fact_mass);
        em.propagate_carried_mass_delta(habitat, habitat.mass() - old_hab_mass);
        return oncost;
      });
}

std::expected<resource_t, OrderError>
activate_factory_on_planet(EntityManager& em, player_t player,
                           const FactoryShip& factory) {
  const auto planet_id = factory.orbited_planet_id();
  if (!planet_id) {
    throw std::logic_error(
        "activate_factory_on_planet requires a planet-located factory");
  }
  return em.mutate_planet(
      *planet_id, [&](Planet& planet) -> std::expected<resource_t, OrderError> {
        if (planet.is_enslaved_to_foreign(player)) {
          return std::unexpected(OrderError{
              .reason = OrderErrorReason::PlanetEnslaved,
              .enslaving_player = *planet.slaved_to(),
          });
        }
        const resource_t oncost =
            PLAN_FACT_ON_COST * factory.blueprint().build_cost;
        auto col = planet.find_colony_mut(player);
        if (!col || !col->try_withdraw(CommodType::RESOURCE, oncost)) {
          return std::unexpected(OrderError{
              .reason = OrderErrorReason::InsufficientPlanetResourcesForFactory,
              .required_resources = oncost,
          });
        }
        return oncost;
      });
}

std::expected<OrderUpdate, OrderError> order_on(EntityManager& em,
                                                player_t player, Ship& ship) {
  if (!ship.has_switch()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ThisShipHasNoSwitch,
    });
  }
  auto* factory = ship.as<FactoryShip>();
  if (ship.damage() > 0 && !factory) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::DamagedShipsCannotBeActivated,
    });
  }
  if (ship.on()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipAlreadyActivated,
    });
  }
  if (std::holds_alternative<Berthed>(ship.location()) &&
      !ship.can_be_activated_in_hangar()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::ShipBeingTransported,
    });
  }
  if (factory) {
    if (!factory->has_design()) {
      return std::unexpected(OrderError{
          .reason = OrderErrorReason::FactoryNoDesign,
      });
    }
    const std::expected<resource_t, OrderError> oncost = std::visit(
        overloaded{
            [&](const Berthed& berthed) {
              return activate_factory_on_habitat(em, *factory, berthed.carrier);
            },
            [&](const Landed&) {
              return activate_factory_on_planet(em, player, *factory);
            },
            [](const Spaceborne&) -> std::expected<resource_t, OrderError> {
              return std::unexpected(OrderError{
                  .reason = OrderErrorReason::CannotActivateFactoryHere,
              });
            },
            [](const Moored&) -> std::expected<resource_t, OrderError> {
              return std::unexpected(OrderError{
                  .reason = OrderErrorReason::CannotActivateFactoryHere,
              });
            },
        },
        factory->location());
    if (!oncost) {
      return std::unexpected(oncost.error());
    }
    factory->power_on();
    return OrderUpdate{
        .notice = OrderUpdateNotice::FactoryActivated,
        .factory_activation_cost = *oncost,
    };
  }
  ship.power_on();
  return OrderUpdate{};
}

std::expected<OrderUpdate, OrderError> order_off(Ship& ship) {
  if (ship.type() == ShipType::OTYPE_FACTORY && ship.on()) {
    return std::unexpected(OrderError{
        .reason = OrderErrorReason::CannotDeactivateFactory,
    });
  }
  ship.power_off();
  return OrderUpdate{};
}

std::string format_ship_destination(EntityManager& em, const Ship& ship) {
  return std::visit(
      overloaded{
          [&](const Spaceborne&) { return format_ship_dest(em, ship); },
          [](const Berthed& b) { return std::format("D#{}", b.carrier); },
          [](const Moored& m) { return std::format("D#{}", m.partner); },
          [](const Landed& l) {
            return std::format("L{:2d},{:2d}", l.sector.x, l.sector.y);
          },
      },
      ship.location());
}

std::string format_active_battery_option(const Ship& ship) {
  if (ship.guns() == ActiveBattery::NONE) {
    return "";
  }
  const auto* battery = ship.active_gun_battery();
  if (!battery) {
    return "/none";
  }
  std::string_view cal_prefix;
  switch (battery->caliber()) {
    case guntype_t::LIGHT:
      cal_prefix = "/lgt ";
      break;
    case guntype_t::MEDIUM:
      cal_prefix = "/med ";
      break;
    case guntype_t::HEAVY:
      cal_prefix = "/hvy ";
      break;
    case guntype_t::NONE:
      break;
  }
  std::string_view bat_name =
      (ship.guns() == PRIMARY)
          ? "primary"
          : ((battery->caliber() == guntype_t::LIGHT) ? "secondary"
                                                      : "secndry");
  return std::format("{}{}", cal_prefix, bat_name);
}

std::string format_combat_options(const Ship& ship) {
  std::string out;
  if (ship.hyper_drive().on) {
    out += std::format("/jump {} {}",
                       (ship.hyper_drive().is_ready() ? "ready" : "charging"),
                       ship.hyper_drive().charge);
  }
  if (ship.protect().retaliate) out += "/retal";
  out += format_active_battery_option(ship);
  if (ship.fire_laser()) out += std::format("/laser {}", ship.fire_laser());
  if (ship.focus()) out += "/focus";
  if (ship.retaliate() > 0) out += std::format("/salvo {}", ship.retaliate());
  if (ship.protect().planet) out += "/defense";
  if (ship.protect().ship) {
    out += std::format("/prot {}", *ship.protect().ship);
  }
  return out;
}

std::string format_navigation_and_switch_options(const Ship& ship) {
  std::string out;
  if (const auto course = ship.navigation_course()) {
    out += std::format("/nav {} ({})", course->bearing, course->turns);
  }
  if (const auto route = ship.merchant()) {
    out += std::format("/merchant {}", *route);
  }
  if (ship.has_switch()) {
    out += ship.on() ? "/on" : "/off";
  }
  if (ship.protect().evade) out += "/evade";
  return out;
}

std::string format_specialty_options(EntityManager& em, const Ship& ship) {
  std::string out;
  if (const auto* mine = ship.as<MineShip>()) {
    out += mine->mode() ? "/radiate" : "/explode";
    out += std::format("/trigger {}", mine->trigger_radius());
  } else if (ship.type() == ShipType::OTYPE_GR) {
    out += ship.mode() ? "/radiate" : "/explode";
  }

  if (const auto* terraform = ship.as<TerraformerShip>()) {
    const std::string_view moves = terraform->shipclass();
    const std::size_t idx =
        std::min<std::size_t>(terraform->index(), moves.size());
    const std::string_view remaining = moves.substr(idx);
    out += std::format("/move {}", remaining);
    if (remaining.ends_with('c')) {
      out += std::format("{}c", moves.substr(0, idx));
    }
  }

  if (const auto* missile = ship.as<MissileShip>()) {
    if (std::holds_alternative<PlanetDestination>(missile->destination())) {
      out += missile->is_scatter()
                 ? "/scatter"
                 : std::format("/impact {},{}", missile->impact_coords().x,
                               missile->impact_coords().y);
    }
  }

  if (const auto* trans = ship.as<TransporterShip>()) {
    out += std::format("/target {}", trans->target_ship().value_or(0));
  }

  if (const auto* mirror = ship.as<SpaceMirrorShip>()) {
    out += std::format("/aim {}/int {}", format_aim_target(em, *mirror),
                       mirror->intensity());
  }
  return out;
}

struct HyperdriveJumpInfo {
  bool active{false};
  double distance{0.0};
  double fuel_cost{0.0};
  bool insufficient_capacity{false};
};

HyperdriveJumpInfo compute_hyperdrive_jump_info(EntityManager& em,
                                                const Ship& ship) {
  const auto dest_star_id = destination_star(ship.destination());
  if (!ship.hyper_drive().on || !dest_star_id) {
    return HyperdriveJumpInfo{};
  }
  const auto& dest_star = *em.peek_star(*dest_star_id);
  const double dist = ship.coordinates().distance_to(dest_star.coordinates());
  const double fuse = compute_hyperjump_fuel(ship, dist);

  return HyperdriveJumpInfo{
      .active = true,
      .distance = dist,
      .fuel_cost = fuse,
      .insufficient_capacity = (ship.max_fuel_capacity() < fuse),
  };
}

std::optional<OrderError> check_ship_orderable(const Ship& ship) {
  if (!ship.active()) {
    return OrderError{
        .reason = OrderErrorReason::ShipIrradiated,
        .ship_display = std::format("{}", ship),
        .radiation = ship.rad(),
    };
  }
  if (ship.type() != ShipType::OTYPE_TRANSDEV && !ship.popn() &&
      ship.max_crew_capacity()) {
    return OrderError{
        .reason = OrderErrorReason::ShipHasNoCrew,
        .ship_display = std::format("{}", ship),
    };
  }
  return std::nullopt;
}

std::expected<OrderUpdate, OrderError> apply_simple_order(EntityManager& em,
                                                          player_t player,
                                                          SimpleShipOrder order,
                                                          Ship& ship) {
  switch (order) {
    case SimpleShipOrder::Scatter:
      return order_scatter(ship);
    case SimpleShipOrder::Switch:
      return order_switch(ship);
    case SimpleShipOrder::Explosive:
      return order_explosive(ship);
    case SimpleShipOrder::Radiative:
      return order_radiative(ship);
    case SimpleShipOrder::PowerOn:
      return order_on(em, player, ship);
    case SimpleShipOrder::PowerOff:
      return order_off(ship);
  }
  std::unreachable();
}

std::expected<OrderUpdate, OrderError>
apply_toggle_order(const ShipToggleOrder& order, Ship& ship) {
  switch (order.kind) {
    case ShipToggleOrderKind::Defense:
      return order_defense(order.enabled, ship);
    case ShipToggleOrderKind::Jump:
      return order_jump(order.enabled, ship);
    case ShipToggleOrderKind::Evade:
      return order_evade(order.enabled, ship);
    case ShipToggleOrderKind::Bombard:
      return order_bombard(order.enabled, ship);
    case ShipToggleOrderKind::Retaliate:
      return order_retaliate(order.enabled, ship);
    case ShipToggleOrderKind::Focus:
      return order_focus(order.enabled, ship);
  }
  std::unreachable();
}

}  // namespace

std::expected<OrderUpdate, OrderError>
give_orders(EntityManager& em, const ScopeContext& scope_ctx,
            const ShipOrder& order, Ship& ship) {
  if (auto err = check_ship_orderable(ship)) {
    return std::unexpected(std::move(*err));
  }

  std::expected<OrderUpdate, OrderError> result = std::visit(
      [&](const auto& req) -> std::expected<OrderUpdate, OrderError> {
        using T = std::decay_t<decltype(req)>;
        if constexpr (std::same_as<T, SimpleShipOrder>) {
          return apply_simple_order(em, scope_ctx.player, req, ship);
        } else if constexpr (std::same_as<T, ShipToggleOrder>) {
          return apply_toggle_order(req, ship);
        } else if constexpr (std::same_as<T, SpeedOrder>) {
          return order_speed(req, ship);
        } else if constexpr (std::same_as<T, SalvoOrder>) {
          return order_salvo(req, ship);
        } else if constexpr (std::same_as<T, BatteryOrder>) {
          return order_battery(req, ship);
        } else if constexpr (std::same_as<T, IntensityOrder>) {
          return order_intensity(req, ship);
        } else if constexpr (std::same_as<T, LaserOrder>) {
          return order_laser(req, ship);
        } else if constexpr (std::same_as<T, TriggerOrder>) {
          return order_trigger(req, ship);
        } else if constexpr (std::same_as<T, ImpactOrder>) {
          return order_impact(req, ship);
        } else if constexpr (std::same_as<T, ProtectOrder>) {
          return order_protect(em, req, ship);
        } else if constexpr (std::same_as<T, NavigateOrder>) {
          return order_navigate(req, ship);
        } else if constexpr (std::same_as<T, DestinationOrder>) {
          return order_destination(em, scope_ctx, req, ship);
        } else if constexpr (std::same_as<T, MerchantOrder>) {
          return order_merchant(req, ship);
        } else if constexpr (std::same_as<T, MoveOrder>) {
          return order_move(req, ship);
        } else if constexpr (std::same_as<T, TransportOrder>) {
          return order_transport(em, req, ship);
        } else if constexpr (std::same_as<T, AimOrder>) {
          return order_aim(em, scope_ctx, req, ship);
        } else {
          static_assert(false, "Unhandled ShipOrder variant");
        }
      },
      order);
  if (result) {
    ship.set_notified(false);
  }
  return result;
}

ShipOrderStatus query_ship_order(EntityManager& em, const Ship& ship) {
  const char hyper_indicator =
      ship.hyper_drive().has ? (ship.mounted() ? '+' : '*') : ' ';
  const auto jump_info = compute_hyperdrive_jump_info(em, ship);

  return ShipOrderStatus{
      .ship_number = ship.number(),
      .type_letter = ship.type_letter(),
      .name = std::string(ship.name()),
      .hyper_indicator = hyper_indicator,
      .speed = ship.speed(),
      .orbits_display = dispshiploc_brief(em, ship),
      .destination_display = format_ship_destination(em, ship),
      .combat_options = format_combat_options(ship),
      .navigation_options = format_navigation_and_switch_options(ship),
      .specialty_options = format_specialty_options(em, ship),
      .has_hyperdrive_jump = jump_info.active,
      .jump_distance = jump_info.distance,
      .jump_fuel_cost = jump_info.fuel_cost,
      .insufficient_fuel_capacity = jump_info.insufficient_capacity,
  };
}
