add_executable(circuit_tests test_core.cpp test_simulation.cpp test_aircraft_and_world.cpp test_game.cpp)
target_sources(circuit_tests PRIVATE test_simulation_configuration.cpp)
target_sources(circuit_tests PRIVATE test_simulation_scenarios.cpp)
target_sources(circuit_tests PRIVATE test_simulation_circuit.cpp)
target_sources(circuit_tests PRIVATE test_simulation_profiles.cpp)
target_sources(circuit_tests PRIVATE test_hud.cpp test_moving_frame.cpp test_terrain_function.cpp test_airport_layout.cpp test_airport_buildings.cpp test_menu.cpp test_detail_level.cpp test_airport_lights.cpp test_airport_signs.cpp test_approach_guidance.cpp test_terrain_streamer.cpp test_terrain_surface.cpp test_terrain_tiles.cpp
    test_scenery.cpp
    test_carrier.cpp)
target_link_libraries(circuit_tests PRIVATE circuit_game_logic circuit_aircraft circuit_world catch2)
target_compile_definitions(circuit_tests PRIVATE CIRCUIT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_sources(circuit_tests PRIVATE test_flight_cameras.cpp)
target_sources(circuit_tests PRIVATE test_flight_rules.cpp test_flight_sound.cpp test_callouts.cpp test_guidance.cpp test_tower.cpp)
target_sources(circuit_tests PRIVATE test_flight_start.cpp)
target_sources(circuit_tests PRIVATE test_input_replay.cpp)
target_sources(circuit_tests PRIVATE report_assertions.cpp)
target_sources(circuit_tests PRIVATE test_clouds.cpp test_sky.cpp)
target_sources(circuit_tests PRIVATE test_simulation_atmosphere.cpp)
target_sources(circuit_tests PRIVATE test_simulation_aero.cpp)
target_sources(circuit_tests PRIVATE test_simulation_propulsion.cpp)
target_sources(circuit_tests PRIVATE test_simulation_rotation.cpp)
target_sources(circuit_tests PRIVATE test_simulation_contact.cpp)
target_sources(circuit_tests PRIVATE test_simulation_suspension.cpp)
target_sources(circuit_tests PRIVATE test_simulation_tires.cpp)
target_sources(circuit_tests PRIVATE test_simulation_ground_reaction.cpp)

# Each Catch2 test case becomes a CTest test, found by asking the built binary.
include(Catch)
# The slowest takes about a minute with the sanitizers. Without a limit, one that hangs blocks a build server for hours.
catch_discover_tests(circuit_tests PROPERTIES TIMEOUT 600)

add_test(NAME "Simulation includes only the standard library and glm"
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckSimulationIncludes.cmake")

if(CIRCUIT_BUILD_APP)
    include(ApplicationTests.cmake)
endif()
target_sources(circuit_tests PRIVATE test_cockpit.cpp)
target_sources(circuit_tests PRIVATE test_stores.cpp)
target_sources(circuit_tests PRIVATE test_air_combat.cpp)
target_sources(circuit_tests PRIVATE test_fleet.cpp)
target_sources(circuit_tests PRIVATE test_map.cpp)
target_sources(circuit_tests PRIVATE test_head_tracking.cpp test_launch_screen.cpp test_logbook.cpp test_visor.cpp)
target_sources(circuit_tests PRIVATE test_speed_brake_and_hook.cpp)
