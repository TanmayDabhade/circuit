# Depends on the standard library and glm only. tests/ enforces the include rule.
add_library(circuit_simulation STATIC
    aircraft_simulation.cpp
    catapult.cpp
    aerodynamics.cpp
    geodesy.cpp
    ground_reaction.cpp
    propulsion.cpp
    rotation.cpp
    standard_atmosphere.cpp
    surface_sweep.cpp
    suspension.cpp
    tire_forces.cpp
    simulation_snapshot.cpp)
target_link_libraries(circuit_simulation PUBLIC circuit_options glm::glm)
