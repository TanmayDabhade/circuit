# Options for Circuit's own targets. Third-party code never links this.
add_library(circuit_options INTERFACE)
target_include_directories(circuit_options INTERFACE "${PROJECT_SOURCE_DIR}")

if(MSVC)
    target_compile_options(circuit_options INTERFACE /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor /EHsc)
    target_compile_definitions(circuit_options INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(CIRCUIT_WARNINGS_AS_ERRORS)
        target_compile_options(circuit_options INTERFACE /WX)
    endif()
else()
    # -ffp-contract=off: fused multiply-add differs between arm64 and x86-64, and simulation results should not.
    target_compile_options(circuit_options INTERFACE
        -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wnon-virtual-dtor -Wold-style-cast -ffp-contract=off)
    if(CIRCUIT_WARNINGS_AS_ERRORS)
        target_compile_options(circuit_options INTERFACE -Werror)
    endif()
endif()

if(CIRCUIT_SANITIZE)
    if(MSVC)
        target_compile_options(circuit_options INTERFACE /fsanitize=address)
    else()
        target_compile_options(circuit_options INTERFACE
            -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
        target_link_options(circuit_options INTERFACE -fsanitize=address,undefined)
    endif()
endif()
