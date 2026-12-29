# Every dependency is an upstream release pinned by SHA-256 (docs/decisions/0002-dependencies.md).
set(CIRCUIT_DEPS_DIR "${PROJECT_SOURCE_DIR}/.deps" CACHE PATH "Project-local dependency cache")

# circuit_fetch(<out-dir> <name> <url> <sha256>): downloads, verifies and unpacks an archive once, and returns its
# folder. All presets share the result. FetchContent is not used because it unpacks again for every preset, which
# breaks presets configured at the same time and makes the others rebuild.
function(circuit_fetch out name url sha256)
    set(folder "${CIRCUIT_DEPS_DIR}/src/${name}-${sha256}")
    file(LOCK "${CIRCUIT_DEPS_DIR}/fetch.lock" GUARD FUNCTION TIMEOUT 3600)
    if(NOT EXISTS "${folder}/.complete")
        cmake_path(GET url FILENAME file_name)
        set(archive "${CIRCUIT_DEPS_DIR}/downloads/${file_name}")
        message(STATUS "Fetching ${name}")
        file(DOWNLOAD "${url}" "${archive}" EXPECTED_HASH "SHA256=${sha256}")
        set(unpacked "${CIRCUIT_DEPS_DIR}/src/${name}-unpacking")
        file(REMOVE_RECURSE "${unpacked}" "${folder}")
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${unpacked}")
        file(GLOB content "${unpacked}/*")
        list(LENGTH content count)
        if(count EQUAL 1 AND IS_DIRECTORY "${content}")
            file(RENAME "${content}" "${folder}")
            file(REMOVE_RECURSE "${unpacked}")
        else()
            file(RENAME "${unpacked}" "${folder}")
        endif()
        file(TOUCH "${folder}/.complete")
    endif()
    set(${out} "${folder}" PARENT_SCOPE)
endfunction()

circuit_fetch(glm_SOURCE_DIR glm
    https://github.com/g-truc/glm/releases/download/1.0.3/glm-1.0.3.zip
    1c0a0fced9b0d87c7b7bc94e40be490cff6d4c83c25db8488d8f33754e7fdeb2)
add_subdirectory("${glm_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_deps/glm" EXCLUDE_FROM_ALL SYSTEM)

if(CIRCUIT_BUILD_TESTS)
    # The amalgamated release is two files, plus upstream's scripts that register each test case with CTest.
    set(catch_dir "${CIRCUIT_DEPS_DIR}/catch2-3.16.1")
    set(catch_release https://github.com/catchorg/Catch2/releases/download/v3.16.1)
    set(catch_extras https://raw.githubusercontent.com/catchorg/Catch2/v3.16.1/extras)
    file(LOCK "${CIRCUIT_DEPS_DIR}/fetch.lock" TIMEOUT 3600)
    foreach(file_and_hash
            ${catch_release}/catch_amalgamated.hpp=f354576b9fe94f110dc4cc2210e6288c8d4915132f9ff97a57e61798eb9ad541
            ${catch_release}/catch_amalgamated.cpp=51cbc6feeb16cdc8f37d757161526983409b4a82f96463f886e65528a2eff39b
            ${catch_extras}/Catch.cmake=9d0f43ad8acc4bc5324ed8b9b86b6f227533f7298de1622b13bc0b1d31bdf890
            ${catch_extras}/CatchAddTests.cmake=982c6bcde4a41729f8aebc1f92eedb3713730ef8a883c88016cd6361c1323599)
        string(REPLACE "=" ";" parts "${file_and_hash}")
        list(GET parts 0 url)
        list(GET parts 1 hash)
        cmake_path(GET url FILENAME file_name)
        # Checks a file that is already there, and downloads only if its hash differs.
        file(DOWNLOAD "${url}" "${catch_dir}/${file_name}" EXPECTED_HASH SHA256=${hash})
    endforeach()
    file(LOCK "${CIRCUIT_DEPS_DIR}/fetch.lock" RELEASE)
    list(APPEND CMAKE_MODULE_PATH "${catch_dir}")
    add_library(catch2 STATIC "${catch_dir}/catch_amalgamated.cpp")
    target_include_directories(catch2 SYSTEM PUBLIC "${catch_dir}")
    target_compile_features(catch2 PUBLIC cxx_std_20)
endif()

if(CIRCUIT_BUILD_APP)
    # Static SDL keeps the distributed package to one executable plus data.
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    # Filament does the drawing, so SDL's own renderers and cameras would only add build time.
    foreach(subsystem GPU RENDER CAMERA)
        set(SDL_${subsystem} OFF CACHE BOOL "" FORCE)
    endforeach()
    circuit_fetch(SDL3_SOURCE_DIR sdl3
        https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
        60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427)
    add_subdirectory("${SDL3_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/_deps/sdl3" EXCLUDE_FROM_ALL SYSTEM)
    include(Filament)
endif()
