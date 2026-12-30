add_library(circuit_world STATIC airfield.cpp)
target_link_libraries(circuit_world PUBLIC circuit_core circuit_simulation)

# Generated terrain.
target_sources(circuit_world PRIVATE terrain_function.cpp terrain_surface.cpp terrain_tiles.cpp)
