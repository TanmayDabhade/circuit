# Tests of the built application, labelled by what they need:
#   graphics  a GPU, drawing off screen      window  a GPU and a desktop session
# On a machine without them: ctest -LE "graphics|window"
add_executable(circuit_render_tests test_rendering.cpp "${PROJECT_SOURCE_DIR}/game/airfield_scene.cpp"
    "${PROJECT_SOURCE_DIR}/game/effects_layer.cpp"
    "${PROJECT_SOURCE_DIR}/game/landscape.cpp" "${PROJECT_SOURCE_DIR}/game/hud_layer.cpp")
target_link_libraries(circuit_render_tests PRIVATE
    circuit_game_logic circuit_engine circuit_simulation circuit_aircraft circuit_world catch2)
target_compile_definitions(circuit_render_tests PRIVATE "CIRCUIT_RESOURCE_DIR=\"${CIRCUIT_RESOURCE_DIR}\"")
add_dependencies(circuit_render_tests circuit_resources)
catch_discover_tests(circuit_render_tests DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS graphics RESOURCE_LOCK gpu TIMEOUT 120)

add_executable(circuit_window_tests test_window.cpp)
target_link_libraries(circuit_window_tests PRIVATE circuit_engine catch2 SDL3::SDL3-static)
catch_discover_tests(circuit_window_tests DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS "window" RESOURCE_LOCK gpu TIMEOUT 120)

add_executable(circuit_controller_tests test_controllers.cpp)
target_link_libraries(circuit_controller_tests PRIVATE circuit_game_logic circuit_engine catch2 SDL3::SDL3-static)
catch_discover_tests(circuit_controller_tests DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 120)

add_executable(circuit_audio_tests test_audio_output.cpp)
target_link_libraries(circuit_audio_tests PRIVATE circuit_engine catch2 SDL3::SDL3-static)
catch_discover_tests(circuit_audio_tests DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 120)

add_test(NAME "Installed data files verify" COMMAND circuit --check-resources)
add_test(NAME "Unknown options are refused" COMMAND circuit --no-such-option)
set_tests_properties("Unknown options are refused" PROPERTIES WILL_FAIL ON)

foreach(damage missing corrupt)
    add_test(NAME "A ${damage} data file stops the start with an explanation"
        COMMAND "${CMAKE_COMMAND}" -DDAMAGE=${damage}
            "-DEXECUTABLE=$<TARGET_FILE:circuit>"
            "-DAPPLICATION=$<IF:$<PLATFORM_ID:Darwin>,$<TARGET_BUNDLE_DIR:circuit>,$<TARGET_FILE_DIR:circuit>>"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/damaged-${damage}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckDamagedInstall.cmake")
endforeach()

# Opens a real window for a moment, so it is left out where there is no desktop session.
add_test(NAME "The window opens, draws and closes"
    COMMAND circuit --frames 30 --size 640x400 --quality low)
set_tests_properties("The window opens, draws and closes" PROPERTIES
    LABELS "window" RESOURCE_LOCK gpu TIMEOUT 120)
