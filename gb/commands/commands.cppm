// SPDX-License-Identifier: Apache-2.0

export module commands;

export import :arg_parser;
export import :spec;

import gb.entities;
import gb.services;
import gb.mechanics;
import std;
namespace GB::commands {

// God commands
export bool dispatch_help(std::string_view, GameObj&,
                          std::string_view help_dir_override);
export extern const CommandDescriptor help_cmd;
export extern const CommandDescriptor log_cmd;
export extern const CommandDescriptor next_cmd;
export extern const CommandDescriptor quit_cmd;
export extern const CommandDescriptor purge_cmd;
export extern const CommandDescriptor segment_cmd;
export extern const CommandDescriptor shutdown_cmd;
export extern const CommandDescriptor update_cmd;

// Command descriptors (handlers are sealed behind dispatch_command())
export extern const CommandDescriptor allocate_cmd;
export extern const CommandDescriptor analysis_cmd;
export extern const CommandDescriptor announce_cmd;
export extern const CommandDescriptor broadcast_cmd;
export extern const CommandDescriptor shout_cmd;
export extern const CommandDescriptor think_cmd;
export extern const CommandDescriptor appoint_cmd;
export extern const CommandDescriptor arm_cmd;
export extern const CommandDescriptor disarm_cmd;
export extern const CommandDescriptor autoreport_cmd;
export extern const CommandDescriptor bid_cmd;
export extern const CommandDescriptor bless_cmd;
export extern const CommandDescriptor block_cmd;
export extern const CommandDescriptor bombard_cmd;
export extern const CommandDescriptor build_cmd;
export extern const CommandDescriptor capture_cmd;
export extern const CommandDescriptor capital_cmd;
export extern const CommandDescriptor center_cmd;
export extern const CommandDescriptor colonies_cmd;
export extern const CommandDescriptor cs_cmd;
export extern const CommandDescriptor declare_cmd;
export extern const CommandDescriptor defend_cmd;
export extern const CommandDescriptor detonate_cmd;
export bool dispatch_dissolve(std::string_view, GameObj&,
                              bool dissolve_enabled);
export extern const CommandDescriptor dissolve_cmd;
export extern const CommandDescriptor distance_cmd;
export extern const CommandDescriptor dock_cmd;
export extern const CommandDescriptor assault_cmd;
export extern const CommandDescriptor dump_cmd;
export extern const CommandDescriptor emulate_cmd;
export extern const CommandDescriptor enslave_cmd;
export extern const CommandDescriptor examine_cmd;
export extern const CommandDescriptor explore_cmd;
export extern const CommandDescriptor fire_cmd;
export extern const CommandDescriptor cew_cmd;
export extern const CommandDescriptor fix_cmd;
export extern const CommandDescriptor give_cmd;
export extern const CommandDescriptor governors_cmd;
export extern const CommandDescriptor grant_cmd;
export extern const CommandDescriptor highlight_cmd;
export extern const CommandDescriptor insurgency_cmd;
export extern const CommandDescriptor invite_cmd;
export extern const CommandDescriptor uninvite_cmd;
export extern const CommandDescriptor jettison_cmd;
export extern const CommandDescriptor land_cmd;
export extern const CommandDescriptor launch_cmd;
export extern const CommandDescriptor load_cmd;
export extern const CommandDescriptor unload_cmd;
export extern const CommandDescriptor make_cmd;
export extern const CommandDescriptor modify_cmd;
export extern const CommandDescriptor map_cmd;
export extern const CommandDescriptor mobilize_cmd;
export extern const CommandDescriptor motto_cmd;
export extern const CommandDescriptor move_cmd;
export extern const CommandDescriptor deploy_cmd;
export extern const CommandDescriptor mount_cmd;
export extern const CommandDescriptor dismount_cmd;
export extern const CommandDescriptor name_cmd;
export extern const CommandDescriptor order_cmd;
export extern const CommandDescriptor orbit_cmd;
export extern const CommandDescriptor page_cmd;
export extern const CommandDescriptor pay_cmd;
export extern const CommandDescriptor personal_cmd;
export extern const CommandDescriptor pledge_cmd;
export extern const CommandDescriptor power_cmd;
export extern const CommandDescriptor production_cmd;
export extern const CommandDescriptor fuel_cmd;
export extern const CommandDescriptor profile_cmd;
export extern const CommandDescriptor read_cmd;
export extern const CommandDescriptor relation_cmd;
export extern const CommandDescriptor repair_cmd;
export extern const CommandDescriptor revoke_cmd;
export extern const CommandDescriptor route_cmd;
export extern const CommandDescriptor report_cmd;
export extern const CommandDescriptor ship_cmd;
export extern const CommandDescriptor stats_cmd;
export extern const CommandDescriptor stock_cmd;
export extern const CommandDescriptor weapons_cmd;
export extern const CommandDescriptor factories_cmd;
export extern const CommandDescriptor tactical_cmd;
export extern const CommandDescriptor schedule_cmd;
export extern const CommandDescriptor scrap_cmd;
export extern const CommandDescriptor send_cmd;
export extern const CommandDescriptor post_cmd;
export extern const CommandDescriptor sell_cmd;
export extern const CommandDescriptor stars_cmd;
export extern const CommandDescriptor survey_cmd;
export extern const CommandDescriptor tax_cmd;
export extern const CommandDescriptor technology_cmd;
export extern const CommandDescriptor status_cmd;
export extern const CommandDescriptor time_cmd;
export extern const CommandDescriptor toggle_cmd;
export extern const CommandDescriptor toxicity_cmd;
export extern const CommandDescriptor transfer_cmd;
export extern const CommandDescriptor treasury_cmd;
export extern const CommandDescriptor unpledge_cmd;
export extern const CommandDescriptor upgrade_cmd;
export extern const CommandDescriptor victory_cmd;
export extern const CommandDescriptor vote_cmd;
export extern const CommandDescriptor walk_cmd;
export bool dispatch_who(std::string_view, GameObj&, bool show_cowards);
export extern const CommandDescriptor who_cmd;
export extern const CommandDescriptor whois_cmd;
export extern const CommandDescriptor zoom_cmd;

[[nodiscard]] ShipSpecChange parse_ship_spec_change(CommandArgs& args);
bool present_orbit_map(CommandArgs args, GameObj& g);
void notify_reactor_overload(EntityManager& em,
                             const ReactorOverloadEvent& event);
void notify_ship_combat_exchange(GameObj& g, const ShipCombatExchange& exchange,
                                 player_t other_owner,
                                 governor_t other_governor);
bool dispatch_cargo_transfer(Ship& s, char commod, std::int64_t amt,
                             bool default_to_lower_limit, GameObj& g,
                             bool& should_return_early);
bool dispatch_planet_sector_movement(CommandArgs args, GameObj& g,
                                     PopulationType what);
}  // namespace GB::commands
