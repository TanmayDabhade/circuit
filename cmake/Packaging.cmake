# `cpack` / the package presets produce dist/Circuit-<version>-<platform>.zip:
#   macOS    Circuit.app
#   Windows  Circuit/Circuit.exe with assets, shaders, licenses and manifest.txt beside it
if(APPLE)
    # The bundle in the build tree is complete and sealed; copy it as it is.
    install(DIRECTORY "$<TARGET_BUNDLE_DIR:circuit>" DESTINATION . USE_SOURCE_PERMISSIONS)
    set(platform "macos-${filament_arch}")
elseif(WIN32)
    install(TARGETS circuit RUNTIME DESTINATION Circuit)
    install(DIRECTORY "$<TARGET_FILE_DIR:circuit>/assets" "$<TARGET_FILE_DIR:circuit>/shaders"
        "$<TARGET_FILE_DIR:circuit>/licenses" DESTINATION Circuit)
    install(FILES "$<TARGET_FILE_DIR:circuit>/manifest.txt" DESTINATION Circuit)
    set(platform "windows-x64")
endif()

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME Circuit)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "Circuit-${PROJECT_VERSION}-${platform}")
set(CPACK_PACKAGE_CHECKSUM SHA256)
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
include(CPack)
