# SPDX-License-Identifier: Apache-2.0

# Treat warnings as errors for all targets in gb/ directory
add_compile_options(-Werror)

# Configuration variable for PKGDATADIR
# In Debug mode, use source directories for development
# In Release mode, use install directories for production
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    # Development mode: use source data directory
    set(PKGDATADIR "${CMAKE_SOURCE_DIR}/data/")
    message(STATUS "Debug build: Using source data directory: ${PKGDATADIR}")
else()
    # Production mode: use install directory  
    set(PKGDATADIR "${CMAKE_INSTALL_FULL_DATADIR}/${CMAKE_PROJECT_NAME}/")
    message(STATUS "Release build: Using install data directory: ${PKGDATADIR}")
endif()

# Set PKGSTATEDIR for local state files
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    # Development mode: use build directory for database and state files
    set(PKGSTATEDIR "${CMAKE_BINARY_DIR}/gamedata/")
    # Create the development state directory and subdirectories
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/gamedata")
    message(STATUS "Debug build: Using build state directory: ${PKGSTATEDIR}")
    set(STATE_INSTALL_DESTINATION "${CMAKE_INSTALL_LOCALSTATEDIR}/lib/${CMAKE_PROJECT_NAME}")
else()
    # Production mode: use /var/lib/galactic-bloodshed/
    set(PKGSTATEDIR "/var/lib/${CMAKE_PROJECT_NAME}/")
    message(STATUS "Release build: Using install state directory: ${PKGSTATEDIR}")
    set(STATE_INSTALL_DESTINATION "/var/lib/${CMAKE_PROJECT_NAME}")
endif()
install(DIRECTORY DESTINATION "${STATE_INSTALL_DESTINATION}")

# Set HELPDIR
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    # Development mode: use source help directory
    set(HELPDIR "${CMAKE_SOURCE_DIR}/help/")
    message(STATUS "Debug build: Using source help directory: ${HELPDIR}")
else()
    # Production mode: use /usr/share/galactic-bloodshed/help/
    set(HELPDIR "${CMAKE_INSTALL_FULL_DATADIR}/${CMAKE_PROJECT_NAME}/help/")
    message(STATUS "Release build: Using install help directory: ${HELPDIR}")
endif()

configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/entities/build_config.cppm.in"
  "${CMAKE_CURRENT_BINARY_DIR}/entities/build_config.cppm"
  @ONLY
)

# Make Doxygen optional - gracefully skip documentation if not found
find_package(Doxygen QUIET OPTIONAL_COMPONENTS dot)
if(NOT DOXYGEN_FOUND)
  message(STATUS "Doxygen not found - documentation generation will be skipped")
endif()

# Include directories
include_directories(..)

# Attempt to find SQLite3 on the system
find_package(SQLite3 REQUIRED)
find_library(SQLITE3_STATIC_LIB NAMES libsqlite3.a)
if(SQLITE3_STATIC_LIB)
  set_target_properties(SQLite::SQLite3 PROPERTIES
    IMPORTED_LOCATION "${SQLITE3_STATIC_LIB}"
  )
endif()

# Create types module as a standalone foundational library
# This contains basic type definitions used across all layers
add_library(types_module)
target_sources(
  types_module
  PUBLIC FILE_SET CXX_MODULES FILES entities/types.cppm)
target_link_libraries(types_module PUBLIC strong_id_module)

# Standalone Tier-1 Structured Logger Module (Zero External Dependencies)
add_library(gb_log)
target_sources(
  gb_log
  PUBLIC FILE_SET CXX_MODULES FILES log/log.cppm)

# Create dallib as a separate library for Data Access Layer
add_library(dallib)
target_sources(
  dallib
  PUBLIC FILE_SET CXX_MODULES FILES dal/dallib.cppm
  PRIVATE FILE_SET internal_modules TYPE CXX_MODULES FILES dal/database_impl.cppm
  PRIVATE dal/database.cc dal/json_store.cc dal/schema.cc)
target_link_libraries(dallib PUBLIC types_module gb_log PRIVATE SQLite::SQLite3)

# Standalone Tier-1 Domain Entities Library (Zero DB, Glaze, or Service Dependencies)
add_library(gb_entities)
target_sources(
  gb_entities
  PUBLIC FILE_SET
         CXX_MODULES
         BASE_DIRS
          "${CMAKE_CURRENT_SOURCE_DIR}"
          "${CMAKE_CURRENT_BINARY_DIR}"
         FILES
          "${CMAKE_CURRENT_BINARY_DIR}/entities/build_config.cppm"
          entities/entities.cppm
          entities/commod.cppm
          entities/domain_types.cppm
          entities/planet.cppm
          entities/race.cppm
          entities/rand.cppm
          entities/sector.cppm
          entities/ship/ship.cppm
          entities/ship/ship_base.cppm
          entities/ship/ship_subclasses.cppm
          entities/ship/ship_templates.cppm
          entities/ship/ship_types.cppm
          entities/shipfilter.cppm
          entities/star.cppm
          entities/tweakables.cppm
          entities/universe.cppm
  PRIVATE entities/planet.cc
          entities/race.cc
          entities/rand.cc
          entities/sector.cc
          entities/sectormap.cc
          entities/ship/ship_base.cc
          entities/ship/ship_subclasses.cc
          entities/ship/ship_templates.cc
          entities/star.cc)
target_link_libraries(gb_entities PUBLIC gb_log strong_id_module types_module)

# Standalone Tier-1b Glaze Serialization Traits Library (Zero DB or Repository Dependencies)
add_library(gb_glaze)
target_sources(
  gb_glaze
  PUBLIC FILE_SET CXX_MODULES FILES repositories/glaze_schemas.cppm)
target_link_libraries(
  gb_glaze
  PUBLIC gb_entities strong_id_module glaze::glaze glaze_json_module)

# Standalone Tier-2 Data Repositories Library (gb.repositories has zero Glaze imports)
add_library(gb_repositories)
target_sources(
  gb_repositories
  PUBLIC FILE_SET CXX_MODULES FILES repositories/repositories.cppm
  PRIVATE repositories/misc_repositories.cc
          repositories/planet_repository.cc
          repositories/race_repository.cc
          repositories/sector_repository.cc
          repositories/ship_repository.cc
          repositories/star_repository.cc)
target_link_libraries(
  gb_repositories
  PUBLIC gb_entities dallib strong_id_module
  PRIVATE gb_glaze)

# Standalone Tier-3 Service Layer Library (EntityManager, GameObj, Place, EntityLists, Notification, Telegrams)
add_library(gb_services)
target_sources(
  gb_services
  PUBLIC FILE_SET
         CXX_MODULES
         FILES
          services/services.cppm
          services/session_registry.cppm
          services/entity_manager.cppm
          services/gameobj.cppm
          services/entitylists.cppm
          services/tele.cppm
          services/place.cppm
          services/notification.cppm
  PRIVATE services/entity_manager.cc
          services/entitylists.cc
          services/gameobj.cc
          services/tele.cc
          services/notification.cc)
target_link_libraries(
  gb_services
  PUBLIC gb_entities dallib
  PRIVATE gb_repositories)

# Standalone Tier-4 Multi-Entity Game Mechanics Library (Navigation, Combat, Construction, Visibility, Planetary)
add_library(gb_mechanics)
target_sources(
  gb_mechanics
  PUBLIC FILE_SET
         CXX_MODULES
         FILES
          mechanics/mechanics.cppm
          mechanics/navigation.cppm
          mechanics/combat.cppm
          mechanics/construction.cppm
          mechanics/visibility.cppm
          mechanics/victory.cppm
  PRIVATE mechanics/navigation.cc
          mechanics/fuel.cc
          mechanics/order.cc
          mechanics/fire.cc
          mechanics/boarding.cc
          mechanics/shootblast.cc
          mechanics/ground_combat.cc
          mechanics/construction.cc
          mechanics/visibility.cc
          mechanics/victory.cc)
target_link_libraries(
  gb_mechanics
  PUBLIC gb_entities gb_services)

# Internal Glaze JSON Envelope Helper (keeps Glaze out of gb.presentation's public interface)
add_library(gb_presentation_json)
target_sources(
  gb_presentation_json
  PUBLIC FILE_SET CXX_MODULES FILES presentation/json_envelope.cppm)
target_link_libraries(
  gb_presentation_json
  PUBLIC gb_glaze glaze::glaze glaze_json_module)

# Standalone Tier-4b Presentation & Protocol Rendering Library (ASCII & Glaze JSON)
add_library(gb_presentation)
target_sources(
  gb_presentation
  PUBLIC FILE_SET
         CXX_MODULES
         FILES
          presentation/core.cppm
          presentation/session.cppm
          presentation/planet_views.cppm
          presentation/empire_views.cppm
          presentation/navigation.cppm
          presentation/construction.cppm
          presentation/ship_ops.cppm
          presentation/combat.cppm
          presentation/presentation.cppm
  PRIVATE presentation/core.cc
          presentation/session.cc
          presentation/planet_views.cc
          presentation/empire_views.cc
          presentation/navigation.cc
          presentation/construction.cc
          presentation/ship_ops.cc
          presentation/combat.cc)
target_link_libraries(
  gb_presentation
  PUBLIC gb_entities gb_services gb_mechanics strong_id_module
  PRIVATE gb_presentation_json tabulate_module)

# Standalone Tier-5 Turn & Segment Simulation Engine Library
add_library(gb_turn)
target_sources(
  gb_turn
  PUBLIC FILE_SET
         CXX_MODULES
         FILES
          turn/turn.cppm
          turn/turnstats.cppm
          turn/bombard.cppm
          turn/doplanet.cppm
          turn/dosector.cppm
          turn/doship.cppm
          turn/vn.cppm
          turn/doturncmd.cppm
  PRIVATE turn/bombard.cc
          turn/doplanet.cc
          turn/dosector.cc
          turn/doship.cc
          turn/doturncmd.cc
          turn/vn.cc)
target_link_libraries(
  gb_turn
  PUBLIC gb_entities gb_services gb_mechanics gb_presentation strong_id_module types_module)

add_library(gb_creator)
target_sources(
  gb_creator
  PUBLIC FILE_SET CXX_MODULES FILES creator/creator.cppm
  PRIVATE creator/enrollment_service.cc creator/archetypes.cc
          creator/universe_generator.cc creator/database_files.cc
          creator/makeplanet.cc
          creator/racegen_engine.cc creator/racegen_session.cc)
target_link_libraries(
  gb_creator
  PUBLIC gb_entities gb_services dallib
  PRIVATE gb_glaze glaze_json_module tabulate_module)

# Create session library (Server Layer)
add_library(session)
target_sources(
  session
  PUBLIC FILE_SET CXX_MODULES FILES server/session.cppm
  PRIVATE server/session.cc)
target_link_libraries(session PUBLIC gb_entities gb_services gb_presentation asio_module)

# Create notification compatibility library (re-exports gb.services)
add_library(notification)
target_sources(
  notification
  PUBLIC FILE_SET CXX_MODULES FILES server/notification.cppm)
target_link_libraries(notification PUBLIC gb_services)

# Create server_config library (Server Layer)
add_library(server_config)
target_sources(
  server_config
  PUBLIC FILE_SET CXX_MODULES FILES server/server_config.cppm
  PRIVATE server/server_config.cc)
target_link_libraries(server_config PUBLIC gb_entities gb_services)

# Create auth library (Server Layer)
add_library(auth)
target_sources(
  auth
  PUBLIC FILE_SET CXX_MODULES FILES server/auth.cppm
  PRIVATE server/auth.cc)
target_link_libraries(auth PUBLIC gb_turn gb_entities gb_services gb_presentation session commands)

# Create server library (Server Layer)
add_library(server)
target_sources(
  server
  PUBLIC FILE_SET CXX_MODULES FILES server/server.cppm
  PRIVATE server/server.cc)
target_link_libraries(server PUBLIC gb_turn gb_entities gb_services gb_presentation asio_module session auth notification commands)

add_library(gb_server)
target_sources(
  gb_server
  PUBLIC FILE_SET CXX_MODULES FILES server/server_module.cppm)
target_link_libraries(gb_server PUBLIC auth notification server server_config session)

add_library(commands)
target_sources(
  commands
  PUBLIC FILE_SET CXX_MODULES FILES commands/arg_parser.cppm
                                    commands/commands.cppm
                                    commands/command_spec.cppm
  PRIVATE commands/allocate.cc
          commands/analysis.cc
          commands/announce.cc
          commands/appoint.cc
          commands/arm.cc
          commands/assault.cc
          commands/autoreport.cc
          commands/bid.cc
          commands/bless.cc
          commands/block.cc
          commands/bombard.cc
          commands/build.cc
          commands/capital.cc
          commands/capture.cc
          commands/center.cc
          commands/cew.cc
          commands/colonies.cc
          commands/cs.cc
          commands/declare.cc
          commands/defend.cc
          commands/deploy.cc
          commands/detonate.cc
          commands/disarm.cc
          commands/dismount.cc
          commands/dispatch.cc
          commands/dissolve.cc
          commands/distance.cc
          commands/dock.cc
          commands/dump.cc
          commands/emulate.cc
          commands/enslave.cc
          commands/examine.cc
          commands/explore.cc
          commands/fire.cc
          commands/fix.cc
          commands/give.cc
          commands/governors.cc
          commands/grant.cc
          commands/help.cc
          commands/highlight.cc
          commands/insurgency.cc
          commands/invite.cc
          commands/jettison.cc
          commands/land.cc
          commands/launch.cc
          commands/load.cc
          commands/log.cc
          commands/make.cc
          commands/map.cc
          commands/mobilize.cc
          commands/modify.cc
          commands/motto.cc
          commands/mount.cc
          commands/move_popn.cc
          commands/name.cc
          commands/next.cc
          commands/orbit.cc
          commands/order.cc
          commands/page.cc
          commands/pay.cc
          commands/personal.cc
          commands/pledge.cc
          commands/post.cc
          commands/power.cc
          commands/production.cc
          commands/profile.cc
          commands/proj_fuel.cc
          commands/purge.cc
          commands/quit.cc
          commands/read_messages.cc
          commands/registry.cc
          commands/relation.cc
          commands/repair.cc
          commands/revoke.cc
          commands/route.cc
          commands/rst.cc
          commands/segment.cc
          commands/tactical.cc
          commands/scrap.cc
          commands/sell.cc
          commands/send_message.cc
          commands/shutdown.cc
          commands/star_locations.cc
          commands/survey.cc
          commands/tax.cc
          commands/technology.cc
          commands/tech_status.cc
          commands/time.cc
          commands/toggle.cc
          commands/toxicity.cc
          commands/transfer.cc
          commands/treasury.cc
          commands/uninvite.cc
          commands/unload.cc
          commands/unpledge.cc
          commands/update.cc
          commands/upgrade.cc
          commands/victory.cc
          commands/vote.cc
          commands/walk.cc
          commands/who.cc
          commands/whois.cc
          commands/zoom.cc)
target_link_libraries(commands PRIVATE gb_presentation gb_turn gb_mechanics gb_entities gb_services
                                       scnlib_module)

# Create test utilities module
add_library(test_module)
target_sources(
  test_module
  PUBLIC FILE_SET CXX_MODULES FILES testing/test.cppm
  PRIVATE testing/recording_session_registry.cc
          testing/universe_invariants.cc
          testing/test_context.cc
          testing/test_matrix.cc
          testing/test_builders.cc)
target_link_libraries(test_module
  PUBLIC gb_entities gb_services gb_mechanics gb_turn gb_presentation gb_server gb_creator dallib session commands
  PRIVATE gb_repositories glaze_json_module)

# Executable targets
add_executable(makeuniv creator/makeuniv.cc)
target_link_libraries(makeuniv PRIVATE gb_entities gb_services gb_creator dallib glaze::glaze)

add_executable(enrol creator/enrol.cc)
target_link_libraries(enrol PRIVATE gb_entities gb_services gb_creator dallib glaze::glaze scnlib_module)

add_executable(racegen creator/racegen.cc)
target_link_libraries(racegen PRIVATE gb_entities gb_services gb_creator dallib glaze::glaze)

add_executable(GB server/GB_server.cc)
target_link_libraries(GB PRIVATE gb_presentation gb_turn gb_mechanics gb_entities gb_services gb_server commands asio_module dallib glaze::glaze)
install(TARGETS GB makeuniv enrol racegen)

# Test helper function
function(gb_add_test name)
  cmake_parse_arguments(ARG "" "" "SOURCES;EXTRA_LIBS" ${ARGN})
  if(NOT ARG_SOURCES)
    set(ARG_SOURCES ${name}.cc)
  endif()
  add_executable(${name} ${ARG_SOURCES})
  target_link_libraries(${name} PRIVATE
    test_module gb_entities gb_services gb_mechanics gb_turn gb_presentation gb_server commands glaze::glaze ${ARG_EXTRA_LIBS}
  )
  add_test(NAME GB_${name} COMMAND ${name})
  set_tests_properties(GB_${name} PROPERTIES ENVIRONMENT
    "GB_HELPDIR=${CMAKE_SOURCE_DIR}/help;GB_DATADIR=${CMAKE_SOURCE_DIR}/data;GB_STATEDIR=${CMAKE_BINARY_DIR}/gamedata/${name};LLVM_PROFILE_FILE=${CMAKE_BINARY_DIR}/coverage-%p-%m.profraw"
  )
endfunction()

# Test targets
gb_add_test(asio_test SOURCES third_party/asio_test.cc EXTRA_LIBS asio_module)
gb_add_test(scnlib_test SOURCES third_party/scnlib_test.cc EXTRA_LIBS scnlib_module)

gb_add_test(allocate_test SOURCES commands/allocate_test.cc)
gb_add_test(analysis_test SOURCES commands/analysis_test.cc)
gb_add_test(announce_test SOURCES commands/announce_test.cc EXTRA_LIBS session notification)
gb_add_test(appoint_test SOURCES commands/appoint_test.cc)
gb_add_test(arg_parser_test SOURCES commands/arg_parser_test.cc)
gb_add_test(arm_test SOURCES commands/arm_test.cc)
gb_add_test(assault_test SOURCES commands/assault_test.cc)
gb_add_test(auth_test SOURCES server/auth_test.cc EXTRA_LIBS session auth)
gb_add_test(autoreport_test SOURCES commands/autoreport_test.cc)
gb_add_test(berserker_bombard_test SOURCES turn/berserker_bombard_test.cc)
gb_add_test(bid_test SOURCES commands/bid_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(bless_test SOURCES commands/bless_test.cc)
gb_add_test(block_json_test SOURCES repositories/block_json_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(block_test SOURCES commands/block_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(bombard_test SOURCES commands/bombard_test.cc)
gb_add_test(build_command_test SOURCES commands/build_test.cc)
gb_add_test(build_config_test SOURCES entities/build_config_test.cc)
gb_add_test(build_extended_test SOURCES commands/build_extended_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(build_table_test SOURCES commands/build_table_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(build_test SOURCES entities/build_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(capital_test SOURCES commands/capital_test.cc)
gb_add_test(capture_test SOURCES commands/capture_test.cc)
gb_add_test(center_test SOURCES commands/center_test.cc)
gb_add_test(cew_test SOURCES commands/cew_test.cc)
gb_add_test(colonies_test SOURCES commands/colonies_test.cc)
gb_add_test(command_registry_test SOURCES commands/command_registry_test.cc)
gb_add_test(commod_json_test SOURCES repositories/commod_json_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(coordinates_test SOURCES entities/coordinates_test.cc)
gb_add_test(cs_test SOURCES commands/cs_test.cc)
gb_add_test(database_test SOURCES dal/database_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(declare_test SOURCES commands/declare_test.cc)
gb_add_test(defend_test SOURCES commands/defend_test.cc)
gb_add_test(deploy_test SOURCES commands/deploy_test.cc)
gb_add_test(detonate_test SOURCES commands/detonate_test.cc)
gb_add_test(disarm_test SOURCES commands/disarm_test.cc)
gb_add_test(dismount_test SOURCES commands/dismount_test.cc)
gb_add_test(dispatch_pipeline_test SOURCES commands/dispatch_pipeline_test.cc)
gb_add_test(dispatch_property_test SOURCES commands/dispatch_property_test.cc)
gb_add_test(dissolve_test SOURCES commands/dissolve_test.cc)
gb_add_test(distance_test SOURCES commands/distance_test.cc)
gb_add_test(dock_test SOURCES commands/dock_test.cc)
gb_add_test(doplanet_test SOURCES turn/doplanet_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(dosector_simple_test SOURCES turn/dosector_simple_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(doship_repair_test SOURCES turn/doship_repair_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(doship_test SOURCES turn/doship_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(doturn_test SOURCES turn/doturn_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(dump_test SOURCES commands/dump_test.cc)
gb_add_test(emulate_test SOURCES commands/emulate_test.cc)
gb_add_test(enroll_test SOURCES creator/enroll_test.cc EXTRA_LIBS gb_creator gb_repositories)
gb_add_test(enrollment_test SOURCES creator/enrollment_test.cc EXTRA_LIBS gb_creator gb_repositories)
gb_add_test(enslave_test SOURCES commands/enslave_test.cc)
gb_add_test(entity_lists_test SOURCES entities/entity_lists_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(entity_manager_dock_test SOURCES services/entity_manager_dock_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(entity_manager_kill_ship_test SOURCES services/entity_manager_kill_ship_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(entity_manager_test SOURCES services/entity_manager_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(estimate_test SOURCES entities/estimate_test.cc)
gb_add_test(examine_test SOURCES commands/examine_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(explore_test SOURCES commands/explore_test.cc)
gb_add_test(fire_test SOURCES commands/fire_test.cc)
gb_add_test(fix_test SOURCES commands/fix_test.cc)
gb_add_test(freeid_test SOURCES dal/freeid_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(fuel_test SOURCES commands/fuel_test.cc)
gb_add_test(gameobj_ap_test SOURCES services/gameobj_ap_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(gblib_test SOURCES entities/gblib_test.cc)
gb_add_test(give_test SOURCES commands/give_test.cc)
gb_add_test(governors_test SOURCES commands/governors_test.cc)
gb_add_test(grant_test SOURCES commands/grant_test.cc)
gb_add_test(ground_attack_test SOURCES entities/ground_attack_test.cc)
gb_add_test(help_command_test SOURCES commands/help_test.cc)
gb_add_test(help_test SOURCES commands/help_files_test.cc)
gb_add_test(highlight_test SOURCES commands/highlight_test.cc)
gb_add_test(insurgency_test SOURCES commands/insurgency_test.cc)
gb_add_test(invariant_log_test SOURCES services/invariant_log_test.cc)
gb_add_test(invite_test SOURCES commands/invite_test.cc)
gb_add_test(jettison_test SOURCES commands/jettison_test.cc)
gb_add_test(json_store_test SOURCES dal/json_store_test.cc)
gb_add_test(land_test SOURCES commands/land_test.cc)
gb_add_test(launch_test SOURCES commands/launch_test.cc)
gb_add_test(load_test SOURCES commands/load_test.cc)
gb_add_test(log_test SOURCES log/log_test.cc)
gb_add_test(log_command_test SOURCES commands/log_test.cc)
gb_add_test(make_test SOURCES commands/make_test.cc)
gb_add_test(makeplanet_test SOURCES creator/makeplanet_test.cc EXTRA_LIBS gb_creator)
gb_add_test(makeuniv_test SOURCES creator/makeuniv_test.cc EXTRA_LIBS gb_creator gb_repositories)
gb_add_test(map_test SOURCES commands/map_test.cc)
gb_add_test(misc_repositories_test SOURCES repositories/misc_repositories_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(misc_test SOURCES entities/misc_test.cc)
gb_add_test(mobilize_test SOURCES commands/mobilize_test.cc)
gb_add_test(modify_test SOURCES commands/modify_test.cc)
gb_add_test(motto_test SOURCES commands/motto_test.cc)
gb_add_test(mount_test SOURCES commands/mount_test.cc)
gb_add_test(move_popn_test SOURCES commands/move_popn_test.cc)
gb_add_test(move_test SOURCES entities/move_test.cc)
gb_add_test(name_test SOURCES commands/name_test.cc)
gb_add_test(news_test SOURCES services/news_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(next_test SOURCES commands/next_test.cc)
gb_add_test(notification_test SOURCES server/notification_test.cc EXTRA_LIBS session notification gb_repositories)
gb_add_test(numships_test SOURCES entities/numships_test.cc)
gb_add_test(orbit_test SOURCES commands/orbit_test.cc)
gb_add_test(order_test SOURCES commands/order_test.cc)
gb_add_test(page_test SOURCES commands/page_test.cc EXTRA_LIBS session notification)
gb_add_test(pay_test SOURCES commands/pay_test.cc)
gb_add_test(personal_test SOURCES commands/personal_test.cc)
gb_add_test(planet_repository_test SOURCES repositories/planet_repository_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(planet_sqlite_test SOURCES repositories/planet_sqlite_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(planet_test SOURCES entities/planet_test.cc)
gb_add_test(pledge_test SOURCES commands/pledge_test.cc)
gb_add_test(post_test SOURCES commands/post_test.cc)
gb_add_test(power_command_test SOURCES commands/power_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(power_json_test SOURCES repositories/power_json_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(presentation_test SOURCES presentation/presentation_test.cc EXTRA_LIBS gb_presentation_json glaze_json_module)
gb_add_test(production_test SOURCES commands/production_test.cc)
gb_add_test(profile_test SOURCES commands/profile_test.cc)
gb_add_test(prompt_test SOURCES presentation/prompt_test.cc)
gb_add_test(purge_test SOURCES commands/purge_test.cc)
gb_add_test(quit_test SOURCES commands/quit_test.cc)
gb_add_test(race_repository_test SOURCES repositories/race_repository_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(race_test SOURCES entities/race_test.cc)
gb_add_test(racegen_test SOURCES creator/racegen_test.cc EXTRA_LIBS gb_creator)
gb_add_test(racegen_session_test SOURCES creator/racegen_session_test.cc EXTRA_LIBS gb_creator gb_repositories)
gb_add_test(rand_test SOURCES entities/rand_test.cc)
gb_add_test(read_messages_test SOURCES commands/read_messages_test.cc)
gb_add_test(relation_test SOURCES commands/relation_test.cc)
gb_add_test(repair_test SOURCES commands/repair_test.cc)
gb_add_test(revoke_test SOURCES commands/revoke_test.cc)
gb_add_test(route_test SOURCES commands/route_test.cc)
gb_add_test(rst_test SOURCES commands/rst_test.cc)
gb_add_test(schedule_test SOURCES commands/schedule_test.cc)
gb_add_test(scrap_test SOURCES commands/scrap_test.cc)
gb_add_test(sector_repository_test SOURCES repositories/sector_repository_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(sector_test SOURCES entities/sector_test.cc)
gb_add_test(sectormap_sqlite_test SOURCES repositories/sectormap_sqlite_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(segment_test SOURCES commands/segment_test.cc)
gb_add_test(sell_test SOURCES commands/sell_test.cc)
gb_add_test(send_message_test SOURCES commands/send_message_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(server_command_test SOURCES server/server_command_test.cc EXTRA_LIBS asio_module server session)
gb_add_test(server_config_test SOURCES server/server_config_test.cc EXTRA_LIBS server_config)
gb_add_test(server_test SOURCES server/server_test.cc EXTRA_LIBS asio_module session auth server notification)
gb_add_test(session_test SOURCES server/session_test.cc EXTRA_LIBS session)
gb_add_test(ship_domain_test SOURCES entities/ship_domain_test.cc)
gb_add_test(ship_repository_test SOURCES repositories/ship_repository_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(ship_spatial_parity_test SOURCES services/ship_spatial_parity_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(ship_template_test SOURCES entities/ship_template_test.cc)
gb_add_test(shipfilter_test SOURCES entities/shipfilter_test.cc)
gb_add_test(shiplist_test SOURCES entities/shiplist_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(shlmisc_test SOURCES services/shlmisc_test.cc)
gb_add_test(shootblast_test SOURCES entities/shootblast_test.cc)
gb_add_test(shutdown_test SOURCES commands/shutdown_test.cc)
gb_add_test(star_locations_test SOURCES commands/star_locations_test.cc)
gb_add_test(star_repository_test SOURCES repositories/star_repository_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(star_sqlite_test SOURCES repositories/star_sqlite_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(star_test SOURCES entities/star_test.cc)
gb_add_test(stardata_json_test SOURCES repositories/stardata_json_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(strong_id_json_test SOURCES entities/strong_id_json_test.cc EXTRA_LIBS glaze_json_module)
gb_add_test(strong_id_test SOURCES entities/strong_id_test.cc EXTRA_LIBS strong_id_module)
gb_add_test(survey_test SOURCES commands/survey_test.cc)
gb_add_test(tactical_test SOURCES commands/tactical_test.cc)
gb_add_test(tax_test SOURCES commands/tax_test.cc)
gb_add_test(tech_status_test SOURCES commands/tech_status_test.cc)
gb_add_test(technology_test SOURCES commands/technology_test.cc)
gb_add_test(telegram_test SOURCES services/telegram_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(test_context_test SOURCES testing/test_context_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(time_test SOURCES commands/time_test.cc)
gb_add_test(toggle_test SOURCES commands/toggle_test.cc)
gb_add_test(deferred_write_scope_test SOURCES services/deferred_write_scope_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(toxicity_test SOURCES commands/toxicity_test.cc)
gb_add_test(transaction_test SOURCES services/transaction_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(transfer_test SOURCES commands/transfer_test.cc)
gb_add_test(treasury_test SOURCES commands/treasury_test.cc)
gb_add_test(turnstats_test SOURCES turn/turnstats_test.cc)
gb_add_test(universe_test SOURCES entities/universe_test.cc)
gb_add_test(uninvite_test SOURCES commands/uninvite_test.cc)
gb_add_test(universe_invariants_test SOURCES testing/universe_invariants_test.cc)
gb_add_test(unload_test SOURCES commands/unload_test.cc)
gb_add_test(unpledge_test SOURCES commands/unpledge_test.cc)
gb_add_test(update_test SOURCES commands/update_test.cc)
gb_add_test(upgrade_test SOURCES commands/upgrade_test.cc)
gb_add_test(victory_test SOURCES commands/victory_test.cc)
gb_add_test(vn_test SOURCES turn/vn_test.cc EXTRA_LIBS gb_repositories)
gb_add_test(vote_test SOURCES commands/vote_test.cc EXTRA_LIBS session notification)
gb_add_test(walk_test SOURCES commands/walk_test.cc)
gb_add_test(who_test SOURCES commands/who_test.cc)
gb_add_test(whois_test SOURCES commands/whois_test.cc)
gb_add_test(zoom_test SOURCES commands/zoom_test.cc)

if(ENABLE_FUZZING)
  # Distro libclang_rt.fuzzer archives (e.g. Debian LLVM) are often built
  # against libstdc++ while GB links -stdlib=libc++ -nostdlib++. Link libstdc++
  # dynamically only for fuzz executables when the archive references __cxx11.
  set(_GB_FUZZER_EXTRA_LIBS "")
  execute_process(
    COMMAND "${CMAKE_CXX_COMPILER}" --print-file-name=libclang_rt.fuzzer.a
    OUTPUT_VARIABLE _GB_FUZZER_RT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
  )
  if(NOT EXISTS "${_GB_FUZZER_RT}")
    file(GLOB _GB_FUZZER_RT_CANDIDATES "${_LLVM_PREFIX}/lib/clang/*/lib/*linux*/libclang_rt.fuzzer-${CMAKE_SYSTEM_PROCESSOR}.a")
    if(_GB_FUZZER_RT_CANDIDATES)
      list(GET _GB_FUZZER_RT_CANDIDATES 0 _GB_FUZZER_RT)
    endif()
  endif()
  if(EXISTS "${_GB_FUZZER_RT}")
    execute_process(
      COMMAND nm -u "${_GB_FUZZER_RT}"
      OUTPUT_VARIABLE _GB_FUZZER_RT_SYMS
      ERROR_QUIET
    )
    if(_GB_FUZZER_RT_SYMS MATCHES "__cxx11")
      set(_GB_FUZZER_EXTRA_LIBS stdc++)
    endif()
  endif()

  function(gb_add_fuzzer name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE
      test_module gb_log gb_entities gb_services gb_mechanics gb_turn
      gb_presentation gb_server session commands dallib glaze::glaze asio_module
      ${_GB_FUZZER_EXTRA_LIBS}
    )
    target_compile_options(${name} PRIVATE
      -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined
    )
    target_link_options(${name} PRIVATE
      -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined
    )
  endfunction()

  gb_add_fuzzer(dispatch_fuzz fuzz/dispatch_fuzz.cc)
  gb_add_fuzzer(session_stream_fuzz fuzz/session_stream_fuzz.cc)
  gb_add_fuzzer(parsers_fuzz fuzz/parsers_fuzz.cc)
endif()

# Custom target to run GB with AddressSanitizer options for detailed leak detection
add_custom_target(run-gb-debug
    COMMAND ${CMAKE_COMMAND} -E env 
        "ASAN_OPTIONS=symbolize=1:detect_leaks=1:verbosity=1:log_to_syslog=0"
        $<TARGET_FILE:GB>
    DEPENDS GB
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/gb
    COMMENT "Running GB with AddressSanitizer options for detailed leak detection"
    USES_TERMINAL
)

# Only add docs if Doxygen is found
if(DOXYGEN_FOUND)
  doxygen_add_docs(gb-docs)
endif()
