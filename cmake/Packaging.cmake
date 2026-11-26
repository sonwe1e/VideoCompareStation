include_guard(GLOBAL)

set(CPACK_PACKAGE_NAME "CompareStation")
set(CPACK_PACKAGE_VENDOR "CompareStation Contributors")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "CompareStation for frame-exact multi-video review")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "CompareStation-${PROJECT_VERSION}-windows-x64")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "CompareStation")
set(CPACK_MONOLITHIC_INSTALL ON)
set(CPACK_PRE_BUILD_SCRIPTS "${PROJECT_SOURCE_DIR}/cmake/VerifyPackageStage.cmake")
# The ZIP is the only published package (docs/building.md). Without this default the CPackConfig
# asks for NSIS and the `package` build target dies on a machine that has no makensis, which reads
# like "packaging is broken" when only the generator was missing. cpack --preset release-zip still
# passes its own generator explicitly, so the preset path is unaffected.
set(CPACK_GENERATOR "ZIP" CACHE STRING "CPack generator; the published artifact is a ZIP")

include(CPack)
