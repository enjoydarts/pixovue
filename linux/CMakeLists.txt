cmake_minimum_required(VERSION 3.22)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" pixovue_version)
if(NOT pixovue_version MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
    message(FATAL_ERROR "linux/VERSION must contain a single stable SemVer")
endif()
project(PixovueLinux VERSION "${pixovue_version}" LANGUAGES CXX)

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
target_link_libraries(pixovue_core PRIVATE pixovue_disaster)
find_package(Qt6 6.4 REQUIRED COMPONENTS Network)
add_library(pixovue_scene_feed STATIC src/scenes/SceneFeed.cpp)
target_link_libraries(pixovue_scene_feed PUBLIC pixovue_scenes Qt6::Network PRIVATE pixovue_core)
target_link_libraries(pixovue-core PRIVATE pixovue_scene_feed)
target_compile_definitions(pixovue-core PRIVATE PIXOVUE_HAS_SCENE_FEED=1)
add_subdirectory(src/ui)

install(TARGETS pixovue-core pixovue-ui pixovue-alert pixovuectl
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES VERSION CHANGELOG.md "${PIXOVUE_REPOSITORY_ROOT}/LICENSE"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/pixovue-linux")
install(FILES assets/fonts/manrope/OFL.txt
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/pixovue-linux" RENAME Manrope-OFL.txt)
install(DIRECTORY "${PIXOVUE_REPOSITORY_ROOT}/shared/contracts/"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/pixovue/contracts")

if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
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
