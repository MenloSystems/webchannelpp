cmake_minimum_required(VERSION 3.14)

project(webchannelpp VERSION 1.0.0 LANGUAGES CXX)

if (CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(WEBCHANNELPP_TOP_LEVEL ON)
else()
    set(WEBCHANNELPP_TOP_LEVEL OFF)
endif()

option(WEBCHANNELPP_BUILD_TESTS "Build the tests of WebChannel++"
       ${WEBCHANNELPP_TOP_LEVEL})
option(WEBCHANNELPP_USE_SYSTEM_JSON
       "Use an installed nlohmann/json instead of the bundled copy" OFF)
option(WEBCHANNELPP_INSTALL "Install WebChannel++" ${WEBCHANNELPP_TOP_LEVEL})

include(GNUInstallDirs)

add_library(webchannelpp INTERFACE)
add_library(webchannelpp::webchannelpp ALIAS webchannelpp)

target_include_directories(webchannelpp INTERFACE
    "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
    )
target_compile_features(webchannelpp INTERFACE cxx_std_14)

if (WEBCHANNELPP_USE_SYSTEM_JSON)
    find_package(nlohmann_json 3.11 REQUIRED)
    target_link_libraries(webchannelpp INTERFACE nlohmann_json::nlohmann_json)
    target_compile_definitions(webchannelpp INTERFACE
        WEBCHANNELPP_USE_GLOBAL_JSON)
endif()

if (WEBCHANNELPP_INSTALL)
    include(CMakePackageConfigHelpers)

    install(DIRECTORY include/webchannelpp
            DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
    install(TARGETS webchannelpp EXPORT webchannelppTargets)
    install(EXPORT webchannelppTargets
            NAMESPACE webchannelpp::
            DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/webchannelpp")

    file(WRITE "${PROJECT_BINARY_DIR}/webchannelppConfig.cmake.in" [[
@PACKAGE_INIT@
include(CMakeFindDependencyMacro)
if (@WEBCHANNELPP_USE_SYSTEM_JSON@)
    find_dependency(nlohmann_json 3.11)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/webchannelppTargets.cmake")
]])
    configure_package_config_file(
        "${PROJECT_BINARY_DIR}/webchannelppConfig.cmake.in"
        "${PROJECT_BINARY_DIR}/webchannelppConfig.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/webchannelpp")
    write_basic_package_version_file(
        "${PROJECT_BINARY_DIR}/webchannelppConfigVersion.cmake"
        COMPATIBILITY SameMajorVersion
        ARCH_INDEPENDENT)
    install(FILES "${PROJECT_BINARY_DIR}/webchannelppConfig.cmake"
                  "${PROJECT_BINARY_DIR}/webchannelppConfigVersion.cmake"
            DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/webchannelpp")
endif()

if (WEBCHANNELPP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
