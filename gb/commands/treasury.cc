// SPDX-License-Identifier: Apache-2.0

/// \file treasury.cc
/// \brief Treasury command implementation.

module;

import gb.entities;
import gb.presentation;
import gb.services;
import std;

module commands;

namespace GB::commands {
bool treasury(const command_t&, GameObj& g) {
  const auto& gov = g.current_governor();
  g.present(GB::presentation::TreasuryViewModel{
      .total_income = gov.total_income(),
      .total_costs = gov.total_costs(),
      .profit_market = gov.profit_market(),
      .cost_market = gov.cost_market(),
      .income_taxes = gov.income(),
      .cost_tech = gov.cost_tech(),
      .maintain = gov.maintain(),
      .money = gov.money(),
      .race = GB::presentation::project_race_view(
          g.entity_manager, g.scope_context(), g.player()),
  });
  return true;
}

const CommandDescriptor treasury_cmd{
    .name = "treasury",
    .roles = {},
    .scopes = AllowedScopes::any(),
    .ap = APCost::free(),
    .min_args = 1,
    .max_args = 1,
    .syntax = "treasury",
    .description = "Display current governor treasury, income, and costs",
    .handler = &treasury,
};

}  // namespace GB::commands
