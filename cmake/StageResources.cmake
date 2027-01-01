# Script mode. Brings DESTINATION/{assets,shaders,licenses} up to date and writes DESTINATION/manifest.txt.
# Files no longer in the source are removed, but only inside those three folders.
foreach(folder assets shaders licenses)
    file(REMOVE_RECURSE "${DESTINATION}/${folder}")
endforeach()

file(GLOB_RECURSE assets RELATIVE "${SOURCE_DIR}"
    "${SOURCE_DIR}/assets/*.cfg" "${SOURCE_DIR}/assets/*.glb" "${SOURCE_DIR}/assets/*.jpg"
    "${SOURCE_DIR}/assets/*.pcm" "${SOURCE_DIR}/assets/*.md" "${SOURCE_DIR}/assets/*.txt")
foreach(asset IN LISTS assets)
    cmake_path(GET asset PARENT_PATH folder)
    file(COPY "${SOURCE_DIR}/${asset}" DESTINATION "${DESTINATION}/${folder}")
endforeach()

file(GLOB shaders "${SHADER_DIR}/*.filamat")
file(COPY ${shaders} DESTINATION "${DESTINATION}/shaders")

string(REPLACE "," ";" licenses "${LICENSES}")
foreach(entry IN LISTS licenses)
    string(REPLACE "=" ";" parts "${entry}")
    list(GET parts 0 name)
    list(GET parts 1 path)
    configure_file("${path}" "${DESTINATION}/licenses/${name}.txt" COPYONLY)
endforeach()

file(GLOB_RECURSE staged RELATIVE "${DESTINATION}"
    "${DESTINATION}/assets/*" "${DESTINATION}/shaders/*" "${DESTINATION}/licenses/*")
list(SORT staged)
set(manifest "")
foreach(file IN LISTS staged)
    file(SHA256 "${DESTINATION}/${file}" hash)
    file(SIZE "${DESTINATION}/${file}" size)
    string(APPEND manifest "${hash} ${size} ${file}\n")
endforeach()
# file(WRITE) would use CRLF on Windows; the manifest is the same on every platform.
file(CONFIGURE OUTPUT "${DESTINATION}/manifest.txt" CONTENT "${manifest}" @ONLY NEWLINE_STYLE LF)

# An ad-hoc signature covers the resources too. Distribution needs a Developer ID signature and notarization.
if(BUNDLE)
    execute_process(COMMAND codesign --force --sign - "${BUNDLE}" RESULT_VARIABLE status ERROR_VARIABLE message)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "codesign failed: ${message}")
    endif()
endif()
