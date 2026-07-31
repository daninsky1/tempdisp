cmake_minimum_required(VERSION 3.20)

project(aqua-driver VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CTest)
include(CMakePackageConfigHelpers)

find_package(PkgConfig REQUIRED)
pkg_check_modules(HIDAPI REQUIRED IMPORTED_TARGET hidapi-hidraw)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4>=4.22)

add_library(aqua
    src/diagnostics.cpp
    src/device.cpp
    src/hwmon.cpp
    src/protocol.cpp
    src/sensors.cpp
    src/serial.cpp
    src/settings.cpp
)
add_library(Aqua::aqua ALIAS aqua)

target_compile_features(aqua PUBLIC cxx_std_20)
target_include_directories(aqua
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(aqua PRIVATE PkgConfig::HIDAPI)

function(aqua_enable_warnings target)
    target_compile_options(${target} PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall;-Wextra;-Wpedantic;-Wconversion>
    )
endfunction()
aqua_enable_warnings(aqua)

add_executable(aqua-info src/aqua-info.cpp)
target_compile_features(aqua-info PRIVATE cxx_std_20)
target_link_libraries(aqua-info PRIVATE Aqua::aqua)
aqua_enable_warnings(aqua-info)

add_executable(aqua-monitor src/aqua-monitor.cpp)
target_compile_features(aqua-monitor PRIVATE cxx_std_20)
target_link_libraries(aqua-monitor PRIVATE Aqua::aqua)
aqua_enable_warnings(aqua-monitor)

add_executable(aqua-serial-monitor src/aqua-serial-monitor.cpp)
target_compile_features(aqua-serial-monitor PRIVATE cxx_std_20)
target_link_libraries(aqua-serial-monitor PRIVATE Aqua::aqua)
aqua_enable_warnings(aqua-serial-monitor)

add_executable(aquactl src/aquactl.cpp)
target_compile_features(aquactl PRIVATE cxx_std_20)
target_link_libraries(aquactl PRIVATE Aqua::aqua)
aqua_enable_warnings(aquactl)

add_executable(aqua-daemon src/aqua-daemon.cpp)
target_compile_features(aqua-daemon PRIVATE cxx_std_20)
target_link_libraries(aqua-daemon PRIVATE Aqua::aqua)
aqua_enable_warnings(aqua-daemon)

add_executable(tempdisp src/tempdisp.cpp)
target_compile_features(tempdisp PRIVATE cxx_std_20)
target_link_libraries(tempdisp PRIVATE Aqua::aqua PkgConfig::GTK4)
aqua_enable_warnings(tempdisp)

if(BUILD_TESTING)
    find_package(Catch2 3 REQUIRED)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)

    add_executable(aqua-tests
        tests/diagnostics_tests.cpp
        tests/hwmon_tests.cpp
        tests/protocol_tests.cpp
        tests/sensors_tests.cpp
        tests/serial_tests.cpp
        tests/settings_tests.cpp
    )
    target_compile_features(aqua-tests PRIVATE cxx_std_20)
    target_link_libraries(aqua-tests PRIVATE Aqua::aqua Catch2::Catch2WithMain)
    aqua_enable_warnings(aqua-tests)

    include(Catch)
    catch_discover_tests(aqua-tests)

    add_test(
        NAME protocol-python-oracle
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare_protocol_oracle.py
            $<TARGET_FILE:aquactl>
    )

    add_test(NAME aqua-daemon-help COMMAND $<TARGET_FILE:aqua-daemon> --help)
    add_test(NAME tempdisp-help COMMAND $<TARGET_FILE:tempdisp> --help)
    add_test(NAME tempdisp-version COMMAND $<TARGET_FILE:tempdisp> --version)

    add_test(
        NAME wine-isolation-discovers-only-the-aqua-interface
        COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/wine/tests/test-isolation-discovery.sh
    )
endif()

install(TARGETS aqua aqua-info aqua-monitor aqua-serial-monitor aquactl aqua-daemon tempdisp
    EXPORT AquaTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
configure_package_config_file(
    cmake/AquaConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/AquaConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Aqua
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/AquaConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(EXPORT AquaTargets
    FILE AquaTargets.cmake
    NAMESPACE Aqua::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Aqua
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/AquaConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/AquaConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Aqua
)
install(FILES systemd/tempdisp.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/aqua-driver/systemd/user
)
install(FILES data/io.github.daninsky1.tempdisp.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
