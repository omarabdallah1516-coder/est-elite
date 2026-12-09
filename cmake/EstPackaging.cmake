# Installation and packaging.
#
#   cmake --build <dir> --config Release
#   cmake --install <dir> --config Release --prefix <folder>   # a runnable folder
#   cpack --config <dir>/CPackConfig.cmake -C Release           # Windows: NSIS installer + ZIP
#
# On Windows the Qt runtime (DLLs, QML modules, plugins) is deployed with windeployqt via
# Qt's deployment script; other DLLs the programs load (SQLite from vcpkg) are found by
# CMake from the executables' imports; the MSVC runtime is installed app-local.

include(GNUInstallDirs)

set(EST_PROGRAMS est-desktop est-calibrate est-validate est-simulator)
if(WIN32)
    set(EST_DOC_DESTINATION doc)  # C:\Program Files\EST ELITE\doc
else()
    set(EST_DOC_DESTINATION ${CMAKE_INSTALL_DOCDIR})
endif()

if(WIN32)
    set(EST_RUNTIME_SEARCH_DIRS "")
    get_filename_component(_est_sqlite_root "${SQLite3_INCLUDE_DIRS}" DIRECTORY)
    list(APPEND EST_RUNTIME_SEARCH_DIRS "${_est_sqlite_root}/bin")
    if(DEFINED QT6_INSTALL_PREFIX)
        list(APPEND EST_RUNTIME_SEARCH_DIRS "${QT6_INSTALL_PREFIX}/bin")
    endif()
    # Dependencies are resolved from est-desktop only: vcpkg copies sqlite3.dll next to
    # every program in the build tree, and one set over all programs would see each copy
    # as a conflicting path. The other programs need a subset of the same DLLs, which
    # land in the same folder.
    list(REMOVE_ITEM EST_PROGRAMS est-desktop)
    install(TARGETS ${EST_PROGRAMS} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(TARGETS est-desktop
        RUNTIME_DEPENDENCIES
            PRE_EXCLUDE_REGEXES "^api-ms-" "^ext-ms-"
            POST_EXCLUDE_REGEXES ".*[Ss]ystem32/.*\\.dll$" ".*[Ww]indows/.*\\.dll$"
            DIRECTORIES ${EST_RUNTIME_SEARCH_DIRS}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    qt_generate_deploy_qml_app_script(
        TARGET est-desktop
        OUTPUT_SCRIPT EST_DEPLOY_SCRIPT
        NO_TRANSLATIONS
        NO_COMPILER_RUNTIME)
    install(SCRIPT ${EST_DEPLOY_SCRIPT})
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)
else()
    install(TARGETS ${EST_PROGRAMS} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

install(FILES
        ${PROJECT_SOURCE_DIR}/docs/USER_MANUAL.md
        ${PROJECT_SOURCE_DIR}/docs/INSTALL.md
        ${PROJECT_SOURCE_DIR}/docs/CALIBRATION_GUIDE.md
        ${PROJECT_SOURCE_DIR}/docs/VALIDATION.md
        ${PROJECT_SOURCE_DIR}/docs/KNOWN_LIMITATIONS.md
        ${PROJECT_SOURCE_DIR}/docs/RULES_TO_VERIFY.md
    DESTINATION ${EST_DOC_DESTINATION})

set(CPACK_PACKAGE_NAME "EST ELITE")
set(CPACK_PACKAGE_VENDOR "EST ELITE")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "EST ELITE")
set(CPACK_PACKAGE_FILE_NAME "EST-ELITE-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-x64")
set(CPACK_PACKAGE_EXECUTABLES "est-desktop" "EST ELITE")
set(CPACK_CREATE_DESKTOP_LINKS "est-desktop")
set(CPACK_STRIP_FILES ON)
if(WIN32)
    set(CPACK_GENERATOR "NSIS;ZIP")
    set(CPACK_NSIS_DISPLAY_NAME "EST ELITE ${PROJECT_VERSION}")
    set(CPACK_NSIS_PACKAGE_NAME "EST ELITE")
    set(CPACK_NSIS_INSTALLED_ICON_NAME "${CMAKE_INSTALL_BINDIR}\\\\est-desktop.exe")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_MANIFEST_DPI_AWARE ON)
    set(CPACK_NSIS_IGNORE_LICENSE_PAGE ON)
    set(CPACK_NSIS_MUI_FINISHPAGE_RUN "est-desktop.exe")
else()
    set(CPACK_GENERATOR "TGZ")
endif()
include(CPack)
