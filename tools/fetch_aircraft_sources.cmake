# Downloads the original F-16C files that are not in this repository and checks them by SHA-256.
#
#   cmake -P tools/fetch_aircraft_sources.cmake          into .deps/aircraft-sources
#
# Nothing needs them to build, run or test Circuit. They are for work on the model: LOD1, LOD2, the collision boxes and
# the editable Blender file.
cmake_minimum_required(VERSION 3.25)
set(base "https://raw.githubusercontent.com/TanmayDabhade/flightsim/42b3ad228dd80cccdd7b221553d5266519fce96e/F16C")
set(folder "${CMAKE_CURRENT_LIST_DIR}/../.deps/aircraft-sources")
cmake_path(NORMAL_PATH folder)
foreach(file_and_hash
        F16C_Refined_LOD0.glb=7504b333216ae6b6db922ad2718a97842cfd46b8c1e4c419a5d251515f931c69
        F16C_Refined_LOD1.glb=504d238266fc3a70b17b6d70580abac9ea0637b86a59c195b0b91b95e89390bd
        F16C_Refined_LOD2.glb=a54fa2c43bdaca964adcf68f1e97ed38ac8e57368c8e1295285b930d1faefc52
        F16C_Refined_Collision.glb=911e3f7dd0805f8c6a13adb0559bffe2703c9f118209d796d5200c5a69895571
        F16C_Refined.blend=da39c681df56da0ead468a7d7d5eb6f539e4656f591ace370b33433ff1d311a3)
    string(REPLACE "=" ";" parts "${file_and_hash}")
    list(GET parts 0 name)
    list(GET parts 1 hash)
    file(DOWNLOAD "${base}/${name}" "${folder}/${name}" EXPECTED_HASH SHA256=${hash})
    message(STATUS "${folder}/${name}")
endforeach()
