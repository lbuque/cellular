cmake_minimum_required(VERSION 3.21)

include(cmake/LpmMetadata.cmake)
project(${LILYGO_UI_CMAKE_PROJECT_NAME} LANGUAGES C CXX)

include(GNUInstallDirs)
include(CTest)
# Match the 50 Hz panel in LVGL, the statically linked SDK, and this application.
if(NOT LILYGO_UI_PLATFORM STREQUAL "k230")
    add_compile_definitions(LV_DEF_REFR_PERIOD=20)
endif()
find_package(LilyGoUI CONFIG REQUIRED)
find_package(Threads REQUIRED)

configure_file(
    cmake/app_identity.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/app_identity.h
    @ONLY)

add_library(lilygo_ui_cellular_core STATIC
    src/pages/at_log/at_log_model.cpp
    src/pages/cellular/cellular_model.cpp
    src/services/cellular_protocol.cpp
    src/services/serial_transport.cpp)
target_include_directories(lilygo_ui_cellular_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_compile_options(lilygo_ui_cellular_core PRIVATE
    -Wall -Wextra -Wpedantic)
target_compile_features(lilygo_ui_cellular_core PUBLIC cxx_std_17)
target_compile_definitions(lilygo_ui_cellular_core PRIVATE
    LILYGO_CELLULAR_SIMULATOR=$<BOOL:${CM0_SIMULATOR}>)
target_link_libraries(lilygo_ui_cellular_core PUBLIC Threads::Threads)
if(TARGET LilyGoUI::Hardware)
    target_link_libraries(lilygo_ui_cellular_core PUBLIC LilyGoUI::Hardware)
endif()

add_library(lilygo_ui_cellular_ui STATIC
    src/app.cpp
    src/components/components.cpp
    src/pages/at_log/at_log_view.cpp
    src/pages/at_log/at_log_view_model.cpp
    src/pages/cellular/cellular_view.cpp
    src/pages/cellular/cellular_view_model.cpp)
target_include_directories(lilygo_ui_cellular_ui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_compile_options(lilygo_ui_cellular_ui PRIVATE
    -Wall -Wextra -Wpedantic)
target_link_libraries(lilygo_ui_cellular_ui PUBLIC
    lilygo_ui_cellular_core
    LilyGoUI::Runtime)

add_executable(lilygo_ui_cellular src/main.cpp)
target_compile_options(lilygo_ui_cellular PRIVATE
    -Wall -Wextra -Wpedantic)
target_link_libraries(lilygo_ui_cellular PRIVATE lilygo_ui_cellular_ui)
set_target_properties(lilygo_ui_cellular PROPERTIES
    OUTPUT_NAME "${LILYGO_UI_EXECUTABLE_NAME}")

configure_file(data/launcher.json.in
    ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.json @ONLY)
configure_file(data/application.desktop.in
    ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.desktop @ONLY)
configure_file(data/application.metainfo.xml.in
    ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.metainfo.xml @ONLY)

install(TARGETS lilygo_ui_cellular
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    COMPONENT app)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.json
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/launcher/apps
    COMPONENT app)
lilygo_ui_install_launcher_icon(
    "${LILYGO_UI_APP_ID}"
    "${CMAKE_CURRENT_SOURCE_DIR}/${LILYGO_UI_APP_ICON}")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.desktop
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
    COMPONENT app)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${LILYGO_UI_APP_ID}.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/metainfo
    COMPONENT app)
lilygo_ui_install_font_licenses(
    "${CMAKE_INSTALL_DATAROOTDIR}/doc/${LILYGO_UI_PACKAGE_NAME}"
    app)

if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_executable(cellular-core-tests tests/test_core.cpp)
    target_compile_options(cellular-core-tests PRIVATE
        -Wall -Wextra -Wpedantic -UNDEBUG)
    target_compile_definitions(cellular-core-tests PRIVATE
        LILYGO_CELLULAR_TEST_SIMULATOR=$<BOOL:${CM0_SIMULATOR}>)
    target_link_libraries(cellular-core-tests PRIVATE
        lilygo_ui_cellular_core)
    add_test(NAME cellular-core COMMAND cellular-core-tests)

    add_executable(cellular-view-model-tests tests/test_view_model.cpp)
    target_compile_options(cellular-view-model-tests PRIVATE
        -Wall -Wextra -Wpedantic -UNDEBUG)
    target_link_libraries(cellular-view-model-tests PRIVATE
        lilygo_ui_cellular_ui)
    add_test(NAME cellular-view-model COMMAND cellular-view-model-tests)

    add_executable(cellular-at-log-tests tests/test_at_log.cpp)
    target_compile_options(cellular-at-log-tests PRIVATE
        -Wall -Wextra -Wpedantic -UNDEBUG)
    target_link_libraries(cellular-at-log-tests PRIVATE lilygo_ui_cellular_ui)
    add_test(NAME cellular-at-log COMMAND cellular-at-log-tests)

    add_executable(cellular-render-ui tests/render_ui.cpp)
    target_compile_options(cellular-render-ui PRIVATE
        -Wall -Wextra -Wpedantic -UNDEBUG)
    target_link_libraries(cellular-render-ui PRIVATE
        lilygo_ui_cellular_ui)
    foreach(viewport IN ITEMS portrait landscape compact)
        if(viewport STREQUAL "portrait")
            set(_width 568)
            set(_height 1232)
        elseif(viewport STREQUAL "landscape")
            set(_width 1232)
            set(_height 568)
        else()
            set(_width 320)
            set(_height 568)
        endif()
        add_test(NAME cellular-render-${viewport} COMMAND cellular-render-ui
            ${_width} ${_height}
            ${CMAKE_CURRENT_BINARY_DIR}/cellular-${viewport}.ppm)
    endforeach()
endif()

# New applications have no legacy CM0 package to replace. Add Debian migration
# fields only when this project supersedes an actually published package.
set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME "${LILYGO_UI_PACKAGE_NAME}")
set(CPACK_PACKAGE_VERSION "${LILYGO_UI_VERSION}")
if(LILYGO_UI_VERSION MATCHES
   "^([0-9]+:)?([0-9]+)\\.([0-9]+)\\.([0-9]+)")
    set(CPACK_PACKAGE_VERSION_MAJOR "${CMAKE_MATCH_2}")
    set(CPACK_PACKAGE_VERSION_MINOR "${CMAKE_MATCH_3}")
    set(CPACK_PACKAGE_VERSION_PATCH "${CMAKE_MATCH_4}")
else()
    set(CPACK_PACKAGE_VERSION_MAJOR 0)
    set(CPACK_PACKAGE_VERSION_MINOR 0)
    set(CPACK_PACKAGE_VERSION_PATCH 0)
endif()
set(CPACK_PACKAGE_CONTACT "${LILYGO_UI_PACKAGE_CONTACT}")
set(CPACK_PACKAGE_VENDOR "${LILYGO_UI_PACKAGE_CONTACT}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${LILYGO_UI_APP_SUMMARY}")
set(CPACK_PACKAGE_HOMEPAGE_URL "${LILYGO_UI_APP_HOMEPAGE}")
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_SET_DESTDIR ON)
set(CPACK_COMPONENTS_ALL app)
set(CPACK_DEBIAN_APP_PACKAGE_NAME "${LILYGO_UI_PACKAGE_NAME}")
set(CPACK_DEBIAN_APP_FILE_NAME DEB-DEFAULT)
set(_lilygo_ui_hardware_runtime_depends "")
if(LILYGO_UI_HARDWARE_RUNTIME_DEBIAN_DEPENDS)
    set(_lilygo_ui_hardware_runtime_depends
        ", ${LILYGO_UI_HARDWARE_RUNTIME_DEBIAN_DEPENDS}")
endif()
set(CPACK_DEBIAN_APP_PACKAGE_DEPENDS
    "libc6, libstdc++6, libdrm2, libfreetype6, lilygo-ui-appkit-dev (>= ${LILYGO_UI_MIN_APPKIT_VERSION})${_lilygo_ui_hardware_runtime_depends}")
set(CPACK_DEBIAN_APP_PACKAGE_SECTION "utils")
if(LILYGO_UI_DEBIAN_ARCHITECTURE)
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${LILYGO_UI_DEBIAN_ARCHITECTURE}")
elseif(CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE arm64)
endif()
if("DEB" IN_LIST CPACK_GENERATOR AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if(NOT COMMAND lilygo_ui_enable_debian_dependencies)
        message(FATAL_ERROR
            "Debian packaging requires an AppKit SDK with automatic runtime dependency analysis. "
            "Update the pinned AppKit or select a compatible SDK with "
            "-DLilyGoUI_DIR=/path/to/cm0-appkit.")
    endif()
    lilygo_ui_enable_debian_dependencies()
endif()
include(CPack)
