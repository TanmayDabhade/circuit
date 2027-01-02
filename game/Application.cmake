# The Circuit application and the data files staged beside it. A development build has the layout of an installed
# one, so resource lookup is the same code path in both.
add_executable(circuit main.cpp application.cpp airfield_scene.cpp landscape.cpp hud_layer.cpp
    map_layer.cpp
    other_aircraft.cpp
    panel_layer.cpp
    hangar_scene.cpp
    cockpit.cpp
    effects_layer.cpp
    voice_link.cpp)
set_target_properties(circuit PROPERTIES OUTPUT_NAME Circuit)
target_compile_definitions(circuit PRIVATE CIRCUIT_VERSION="${PROJECT_VERSION}")
target_link_libraries(circuit PRIVATE
    circuit_game_logic circuit_engine circuit_simulation circuit_aircraft circuit_world SDL3::SDL3-static)

if(APPLE)
    set_target_properties(circuit PROPERTIES
        MACOSX_BUNDLE ON
        MACOSX_BUNDLE_INFO_PLIST "${PROJECT_SOURCE_DIR}/cmake/Info.plist.in")
    set(CIRCUIT_RESOURCE_DIR "$<TARGET_BUNDLE_CONTENT_DIR:circuit>/Resources" CACHE INTERNAL "")
elseif(WIN32)
    set_target_properties(circuit PROPERTIES WIN32_EXECUTABLE ON)
    set(CIRCUIT_RESOURCE_DIR "$<TARGET_FILE_DIR:circuit>" CACHE INTERNAL "")
endif()

set(noise "${PROJECT_SOURCE_DIR}/shaders/noise.glsl")
set(cloud_shadow "${PROJECT_SOURCE_DIR}/shaders/cloud_shadow.glsl")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/terrain.mat" "${noise}" "${cloud_shadow}")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/mown_grass.mat" "${noise}" "${cloud_shadow}")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/pavement.mat" "${noise}" "${cloud_shadow}")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/paint.mat" "${noise}" "${cloud_shadow}")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/overlay.mat")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/light.mat")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/night_sky.mat" "${noise}")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/painted.mat" "${cloud_shadow}")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/scenery.mat" "${noise}" "${cloud_shadow}")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/foam.mat" "${noise}" "${cloud_shadow}")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/cockpit.mat")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/display.mat")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/clouds.mat")
circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/cloud_layer.mat")
set(mist "${PROJECT_SOURCE_DIR}/shaders/mist.glsl")
foreach(effect trail flame wing_mist shock_cone)
    circuit_add_material(material_files "${PROJECT_SOURCE_DIR}/shaders/${effect}.mat" "${mist}")
endforeach()

file(GLOB_RECURSE asset_files CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/assets/*.cfg" "${PROJECT_SOURCE_DIR}/assets/*.glb" "${PROJECT_SOURCE_DIR}/assets/*.jpg"
    "${PROJECT_SOURCE_DIR}/assets/*.pcm" "${PROJECT_SOURCE_DIR}/assets/*.md" "${PROJECT_SOURCE_DIR}/assets/*.txt")

# Copies the files, writes manifest.txt with their checksums and, on macOS, seals the bundle.
set(stage_stamp "${CMAKE_BINARY_DIR}/resources.stamp")
add_custom_command(
    OUTPUT "${stage_stamp}"
    COMMAND "${CMAKE_COMMAND}"
        "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}" "-DSHADER_DIR=${CMAKE_BINARY_DIR}/shaders"
        "-DDESTINATION=${CIRCUIT_RESOURCE_DIR}"
        "-DLICENSES=Circuit=${PROJECT_SOURCE_DIR}/LICENSE,SDL3=${SDL3_SOURCE_DIR}/LICENSE.txt,GLM=${glm_SOURCE_DIR}/copying.txt,Filament=${CIRCUIT_FILAMENT_LICENSE}"
        "-DBUNDLE=$<$<PLATFORM_ID:Darwin>:$<TARGET_BUNDLE_DIR:circuit>>"
        -P "${PROJECT_SOURCE_DIR}/cmake/StageResources.cmake"
    COMMAND "${CMAKE_COMMAND}" -E touch "${stage_stamp}"
    DEPENDS circuit "${PROJECT_SOURCE_DIR}/LICENSE" ${asset_files} ${material_files} "${PROJECT_SOURCE_DIR}/cmake/StageResources.cmake"
    COMMENT "Staging data files"
    VERBATIM)
add_custom_target(circuit_resources ALL DEPENDS "${stage_stamp}")
