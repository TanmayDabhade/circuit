# Copies the application, damages one data file in the copy and checks that it refuses to start and says why.
file(REMOVE_RECURSE "${WORK_DIR}")
file(COPY "${APPLICATION}" DESTINATION "${WORK_DIR}")
cmake_path(GET APPLICATION PARENT_PATH parent)
cmake_path(RELATIVE_PATH EXECUTABLE BASE_DIRECTORY "${parent}" OUTPUT_VARIABLE executable)
file(GLOB_RECURSE victim "${WORK_DIR}/*/f16c_lod0.glb")
if(NOT victim)
    message(FATAL_ERROR "The copy has no aircraft model to damage")
endif()

if(DAMAGE STREQUAL "missing")
    file(REMOVE "${victim}")
else()
    # The same size with different content, as a bad download or disk would leave it.
    file(SIZE "${victim}" size)
    string(REPEAT "x" ${size} content)
    file(WRITE "${victim}" "${content}")
endif()

execute_process(COMMAND "${WORK_DIR}/${executable}" --check-resources
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE output)
file(REMOVE_RECURSE "${WORK_DIR}")
if(status EQUAL 0 OR NOT output MATCHES "f16c_lod0.glb")
    message(FATAL_ERROR "Expected a failure naming the file; got status ${status}:\n${output}")
endif()
