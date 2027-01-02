# circuit_core: no window, no GPU. Sky and clouds are arithmetic only, so they are here too. Usable from tests, servers and tools.
add_library(circuit_core STATIC
    core/file.cpp
    core/fixed_step_scheduler.cpp
    core/key_value_file.cpp
    core/log.cpp
    core/resource_store.cpp
    core/sha256.cpp
    core/stroke_font.cpp
    input/button.cpp
    input/input_state.cpp
    rendering/clouds.cpp
    rendering/sky.cpp)
target_link_libraries(circuit_core PUBLIC circuit_options glm::glm)

# circuit_net: what games say to each other. It neither draws nor knows what an aircraft is.
add_library(circuit_net STATIC
    net/address.cpp
    net/client.cpp
    net/http.cpp
    net/invitation.cpp
    net/nearby_games.cpp
    net/port_mapping.cpp
    net/protocol.cpp
    net/relay.cpp
    net/relay_host.cpp
    net/track.cpp
    net/udp_socket.cpp)
find_package(Threads REQUIRED)
target_link_libraries(circuit_net PUBLIC circuit_core PRIVATE Threads::Threads $<$<PLATFORM_ID:Windows>:ws2_32>)

if(CIRCUIT_BUILD_APP)
    # SDL and Filament stay private: headers under engine/ do not expose them.
    add_library(circuit_engine STATIC
        platform/audio_output.cpp
        platform/voice_audio.cpp
        platform/controllers.cpp
        platform/platform.cpp
        platform/window.cpp
        rendering/renderer.cpp)
    if(APPLE)
        target_sources(circuit_engine PRIVATE platform/head_tracker_macos.mm)
        set_source_files_properties(platform/head_tracker_macos.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
        target_link_libraries(circuit_engine PRIVATE "-framework CoreMotion" "-framework Foundation")
    else()
        target_sources(circuit_engine PRIVATE platform/head_tracker_none.cpp)
    endif()
    target_link_libraries(circuit_engine PUBLIC circuit_core PRIVATE SDL3::SDL3-static Filament::gltfio)
endif()
