# Fails if simulation/ includes anything but itself, glm and the standard library. The compiler cannot catch this
# because every module shares one include root.
file(GLOB_RECURSE sources "${SOURCE_DIR}/simulation/*.h" "${SOURCE_DIR}/simulation/*.cpp")
if(NOT sources)
    message(FATAL_ERROR "No simulation sources found under ${SOURCE_DIR}")
endif()
foreach(source IN LISTS sources)
    file(STRINGS "${source}" includes REGEX "^[ \t]*#[ \t]*include")
    foreach(line IN LISTS includes)
        if(NOT line MATCHES "\"simulation/|<glm/|<[a-z_]+>")
            message(SEND_ERROR "${source}: forbidden dependency: ${line}")
        endif()
    endforeach()
endforeach()
