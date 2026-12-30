# Imports Filament 1.82.0 as Filament::filament and Filament::gltfio, and defines circuit_add_material().
#
# Sources by platform:
#   macOS arm64    upstream prebuilt package
#   macOS x86_64   tools/bootstrap_filament_macos.sh; upstream's macOS package has no Intel libraries
#   Windows x64    upstream prebuilt package
# The compiled-material format is tied to the Filament version, so all platforms must use the same one.
set(CIRCUIT_FILAMENT_VERSION 1.82.0)
set(filament_url "https://github.com/google/filament/releases/download/v${CIRCUIT_FILAMENT_VERSION}")

if(APPLE)
    set(filament_arch "${CMAKE_OSX_ARCHITECTURES}")
    if(NOT filament_arch)
        set(filament_arch "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    if(filament_arch STREQUAL "arm64")
        circuit_fetch(filament_root filament "${filament_url}/filament-v${CIRCUIT_FILAMENT_VERSION}-mac.tgz"
            7e2b8e2994321b5d3b0bccdda72aec64851de95566cdb64409fc6288d79eaf61)
    elseif(filament_arch STREQUAL "x86_64")
        set(filament_root "${CIRCUIT_DEPS_DIR}/filament-${CIRCUIT_FILAMENT_VERSION}-macos-x86_64")
        if(NOT EXISTS "${filament_root}/.complete")
            message(FATAL_ERROR
                "Filament is not built for this Intel Mac yet. Run once (it resumes if interrupted):\n"
                "    tools/bootstrap_filament_macos.sh\n"
                "Tests that need no graphics work without it: cmake --preset headless-debug")
        endif()
    else()
        message(FATAL_ERROR "Circuit builds one macOS architecture at a time; got '${filament_arch}'")
    endif()
    set(filament_lib_dir "${filament_root}/lib/${filament_arch}")
    set(filament_material_api metal)
elseif(WIN32)
    circuit_fetch(filament_root filament "${filament_url}/filament-v${CIRCUIT_FILAMENT_VERSION}-windows.tgz"
        acf6c7fe79226235b82bdfdcd507bffb3c0ef1ee807426085b1e646c03f8a8b3)
    # mt/mtd match the static CRT selected in the root CMakeLists.txt.
    set(filament_lib_dir "${filament_root}/lib/x86_64/mt$<$<CONFIG:Debug>:d>")
    set(filament_material_api vulkan)
else()
    message(FATAL_ERROR "The graphical application supports macOS and Windows only")
endif()

find_program(CIRCUIT_MATC matc PATHS "${filament_root}/bin" NO_DEFAULT_PATH NO_CACHE REQUIRED)

# Order matters for single-pass linkers: users before their dependencies.
set(CIRCUIT_FILAMENT_LICENSE "${filament_root}/LICENSE" CACHE INTERNAL "")
set(filament_libraries filament backend)
# The upstream packages include the OpenGL and Vulkan backends, which need these two. Circuit's own Intel Mac build
# has Metal only.
if(WIN32 OR filament_arch STREQUAL "arm64")
    list(APPEND filament_libraries bluegl bluevk)
endif()
list(APPEND filament_libraries filabridge filaflat geometry ibl-lite smol-v abseil zstd utils)
set(gltfio_libraries filament-iblprefilter gltfio_core uberarchive uberzlib dracodec meshoptimizer stb)

function(circuit_filament_paths out)
    set(paths)
    foreach(library IN LISTS ARGN)
        list(APPEND paths "${filament_lib_dir}/${CMAKE_STATIC_LIBRARY_PREFIX}${library}${CMAKE_STATIC_LIBRARY_SUFFIX}")
    endforeach()
    set(${out} "${paths}" PARENT_SCOPE)
endfunction()

circuit_filament_paths(filament_paths ${filament_libraries})
circuit_filament_paths(gltfio_paths ${gltfio_libraries})

add_library(circuit_filament INTERFACE)
target_include_directories(circuit_filament SYSTEM INTERFACE "${filament_root}/include")
target_link_libraries(circuit_filament INTERFACE ${filament_paths})
if(APPLE)
    target_link_libraries(circuit_filament INTERFACE
        "-framework Cocoa" "-framework Metal" "-framework QuartzCore" "-framework CoreVideo")
elseif(WIN32)
    target_link_libraries(circuit_filament INTERFACE gdi32 user32 opengl32 shlwapi)
endif()
add_library(Filament::filament ALIAS circuit_filament)

add_library(circuit_gltfio INTERFACE)
target_link_libraries(circuit_gltfio INTERFACE ${gltfio_paths} Filament::filament)
add_library(Filament::gltfio ALIAS circuit_gltfio)

# circuit_add_material(<out-var> <source.mat> [included files...]): compiles a material and appends the result
# to <out-var>.
function(circuit_add_material out source)
    cmake_path(GET source STEM name)
    set(compiled "${CMAKE_BINARY_DIR}/shaders/${name}.filamat")
    add_custom_command(
        OUTPUT "${compiled}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/shaders"
        COMMAND "${CIRCUIT_MATC}" --platform desktop --api ${filament_material_api} -o "${compiled}" "${source}"
        DEPENDS "${source}" ${ARGN} "${CIRCUIT_MATC}"
        COMMENT "Compiling material ${name}"
        VERBATIM)
    set(${out} ${${out}} "${compiled}" PARENT_SCOPE)
endfunction()
