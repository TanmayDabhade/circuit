add_executable(circuit_tests test_core.cpp test_simulation.cpp test_aircraft_and_world.cpp test_game.cpp)
target_sources(circuit_tests PRIVATE test_simulation_configuration.cpp)
target_sources(circuit_tests PRIVATE test_simulation_scenarios.cpp)
target_sources(circuit_tests PRIVATE test_simulation_profiles.cpp)
target_sources(circuit_tests PRIVATE test_terrain_function.cpp test_airport_layout.cpp test_approach_guidance.cpp test_terrain_streamer.cpp test_terrain_surface.cpp test_terrain_tiles.cpp)
target_link_libraries(circuit_tests PRIVATE circuit_game_logic circuit_aircraft circuit_world catch2)
target_compile_definitions(circuit_tests PRIVATE CIRCUIT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_sources(circuit_tests PRIVATE test_flight_cameras.cpp)
target_sources(circuit_tests PRIVATE test_input_replay.cpp)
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
catch_discover_tests(circuit_tests)

add_test(NAME "Simulation includes only the standard library and glm"
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckSimulationIncludes.cmake")

if(CIRCUIT_BUILD_APP)
    include(ApplicationTests.cmake)
endif()
