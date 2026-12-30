# The parts of the game that need neither a window nor a GPU, so tests can use them.
add_library(circuit_game_logic STATIC
    command_line.cpp
    control_recording.cpp
    control_source.cpp
    flight.cpp
    flight_cameras.cpp
    flight_controls.cpp
    flight_rules.cpp
    flight_start.cpp
    flight_step.cpp
    orbit_camera.cpp
    panel.cpp
    settings.cpp
    step_input.cpp)
target_link_libraries(circuit_game_logic PUBLIC circuit_core circuit_simulation)

if(CIRCUIT_BUILD_APP)
    include(Application.cmake)
endif()
