add_library(circuit_world STATIC airfield.cpp airbase_details.cpp moon_position.cpp sun_position.cpp)
target_link_libraries(circuit_world PUBLIC circuit_core circuit_simulation)

# Generated terrain.
target_sources(circuit_world PRIVATE airport_buildings.cpp airport_layout.cpp airport_lights.cpp airport_signs.cpp approach_guidance.cpp carrier.cpp carrier_mesh.cpp carrier_surface.cpp escorts.cpp field_frame.cpp paint_mesh.cpp plan_mesh.cpp scenery.cpp ship_parts.cpp taxi_route.cpp terrain_function.cpp terrain_streamer.cpp terrain_surface.cpp terrain_tiles.cpp)
# The workers of terrain_streamer.cpp.
find_package(Threads REQUIRED)
target_link_libraries(circuit_world PUBLIC Threads::Threads)
