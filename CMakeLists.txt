cmake_minimum_required(VERSION 3.25)

# Static CRT on Windows: players need no Visual C++ redistributable. Must precede project().
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "Oldest supported macOS")

set(CIRCUIT_VERSION "0.0.1" CACHE STRING "Version of the packages; the release workflow sets it")

project(Circuit VERSION "${CIRCUIT_VERSION}" DESCRIPTION "Native desktop flight simulator" LANGUAGES C CXX)

option(CIRCUIT_BUILD_APP "Build the graphical application (needs SDL3 and Filament)" ON)
option(CIRCUIT_BUILD_TESTS "Build the test suite" ON)
option(CIRCUIT_WARNINGS_AS_ERRORS "Fail the build on warnings in Circuit code" OFF)
option(CIRCUIT_SANITIZE "Enable AddressSanitizer, plus UBSan where the compiler has it" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(CompilerOptions)
include(Dependencies)

add_subdirectory(engine)
add_subdirectory(simulation)
add_subdirectory(aircraft)
add_subdirectory(world)
add_subdirectory(game)
if(CIRCUIT_BUILD_APP)
    include(Packaging)
endif()
if(CIRCUIT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
