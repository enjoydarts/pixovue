cmake_minimum_required(VERSION 3.22)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" pixovue_version)
if(NOT pixovue_version MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
    message(FATAL_ERROR "linux/VERSION must contain a single stable SemVer")
endif()
project(PixovueLinux VERSION "${pixovue_version}" LANGUAGES CXX)

set(PIXOVUE_LINUX_COMMIT "$ENV{GITHUB_SHA}" CACHE STRING "Source commit")
if(NOT PIXOVUE_LINUX_COMMIT)
    execute_process(COMMAND git rev-parse HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE PIXOVUE_LINUX_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT PIXOVUE_LINUX_COMMIT MATCHES "^[a-f0-9]+$")
    set(PIXOVUE_LINUX_COMMIT "unknown")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
include(CTest)
include(GNUInstallDirs)

add_compile_definitions(PIXOVUE_LINUX_VERSION="${PROJECT_VERSION}")
set(PIXOVUE_REPOSITORY_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
add_subdirectory(src/runtime)
add_subdirectory(src/scenes)
add_subdirectory(src/disaster)
add_subdirectory(src/core)
target_include_directories(pixovue_core PRIVATE "${PIXOVUE_REPOSITORY_ROOT}/shared/domain")
target_compile_definitions(pixovue_core PRIVATE PIXOVUE_LINUX_COMMIT="${PIXOVUE_LINUX_COMMIT}")
target_link_libraries(pixovue_core PRIVATE pixovue_disaster)
find_package(Qt6 6.4 REQUIRED COMPONENTS Network)
add_library(pixovue_scene_feed STATIC src/scenes/SceneFeed.cpp)
target_link_libraries(pixovue_scene_feed PUBLIC pixovue_scenes Qt6::Network PRIVATE pixovue_core)
target_link_libraries(pixovue-core PRIVATE pixovue_scene_feed pixovue_disaster)
target_compile_definitions(pixovue-core PRIVATE PIXOVUE_HAS_SCENE_FEED=1)
add_subdirectory(src/ui)

install(TARGETS pixovue-core pixovue-ui pixovue-alert pixovuectl
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES VERSION CHANGELOG.md assets/SOURCES.md "${PIXOVUE_REPOSITORY_ROOT}/LICENSE"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/pixovue-linux")
install(FILES assets/fonts/manrope/OFL.txt
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/pixovue-linux" RENAME Manrope-OFL.txt)
install(DIRECTORY "${PIXOVUE_REPOSITORY_ROOT}/shared/contracts/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/pixovue/contracts")

if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME linux.seat-autostart COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/seat_autostart_test.py")
    add_test(NAME linux.management
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/management.py"
            $<TARGET_FILE:pixovue-core> $<TARGET_FILE:pixovuectl>)
    set_tests_properties(linux.management PROPERTIES TIMEOUT 45)
    add_test(NAME linux.runtime
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/runtime_smoke.py"
            $<TARGET_FILE:pixovue-core> $<TARGET_FILE:pixovue-ui>
            $<TARGET_FILE:pixovue-alert> $<TARGET_FILE:pixovuectl>
            "${PIXOVUE_REPOSITORY_ROOT}/tests/fixtures/home-contract/weather-v2.json")
    set_tests_properties(linux.runtime PROPERTIES TIMEOUT 40)
endif()

if(BUILD_TESTING)
    add_test(NAME linux.release-policy COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/release_policy.py")
    add_test(NAME linux.worker-mock
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/worker_mock.py"
            $<TARGET_FILE:pixovue-core> $<TARGET_FILE:pixovuectl> "${PIXOVUE_REPOSITORY_ROOT}")
    set_tests_properties(linux.worker-mock PROPERTIES TIMEOUT 55)
endif()

if(BUILD_TESTING)
    add_test(NAME linux.update-policy COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/update_policy.py")
    add_executable(pixovue-smart-test tests/core/smart_test.cpp src/ui/SmartRotation.cpp src/ui/SmartRotation.hpp)
    target_link_libraries(pixovue-smart-test PRIVATE Qt6::Core)
    target_compile_options(pixovue-smart-test PRIVATE -UNDEBUG)
    add_test(NAME linux.smart-rotation COMMAND pixovue-smart-test)

    # Keep the portable algorithm identical while the device toolchain still
    # resolves it in its original location. Only the tests use device headers.
    set(device_headers "${PIXOVUE_REPOSITORY_ROOT}/firmware/pixovue")
    set(shared_headers "${PIXOVUE_REPOSITORY_ROOT}/shared/domain")
    add_test(NAME linux.weather-source-parity COMMAND "${CMAKE_COMMAND}" -E compare_files
        "${shared_headers}/WeatherVisual.hpp" "${device_headers}/WeatherVisual.hpp")
    add_test(NAME linux.eew-source-parity COMMAND "${CMAKE_COMMAND}" -E compare_files
        "${shared_headers}/EewState.hpp" "${device_headers}/EewState.hpp")
    foreach(header IN ITEMS EewNotification.hpp EewLedger.hpp)
        configure_file("${device_headers}/${header}" "parity/${header}" COPYONLY)
    endforeach()
    add_executable(pixovue-eew-parity "${PIXOVUE_REPOSITORY_ROOT}/tests/eew_state_test.cpp")
    set_target_properties(pixovue-eew-parity PROPERTIES CXX_STANDARD 17 AUTOMOC OFF)
    target_compile_options(pixovue-eew-parity PRIVATE -UNDEBUG)
    target_include_directories(pixovue-eew-parity PRIVATE "${shared_headers}" "${CMAKE_CURRENT_BINARY_DIR}/parity")
    add_test(NAME linux.eew-domain COMMAND pixovue-eew-parity)
endif()
