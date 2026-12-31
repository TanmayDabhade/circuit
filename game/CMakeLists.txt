# The parts of the game that need neither a window nor a GPU, so tests can use them.
add_library(circuit_game_logic STATIC
    circuit_guide.cpp
    cockpit_displays.cpp
    cockpit_layout.cpp
    cockpit_panels.cpp
    cockpit_parts.cpp
    cockpit_readings.cpp
    cockpit_structure.cpp
    command_line.cpp
    control_recording.cpp
    control_source.cpp
    flight.cpp
    flight_cameras.cpp
    flight_controls.cpp
    flight_plan.cpp
    flight_rules.cpp
    flight_sound.cpp
    flight_start.cpp
    flight_step.cpp
    hud.cpp
    detail_level.cpp
    menu.cpp
    orbit_camera.cpp
    panel.cpp
    head_tracking.cpp
    pilot_head.cpp
    render_anchor.cpp
    settings.cpp
    chart.cpp
    airfield_photo.cpp
    key_list.cpp
    launch_screen.cpp
    logbook.cpp
    ui_panel.cpp
    map_tablet.cpp
    solid_builder.cpp
    store_meshes.cpp
    step_input.cpp
    text_canvas.cpp
    tower.cpp
    visor.cpp
    warnings.cpp)
target_link_libraries(circuit_game_logic PUBLIC circuit_aircraft circuit_core circuit_simulation circuit_world)

if(CIRCUIT_BUILD_APP)
    include(Application.cmake)
endif()
