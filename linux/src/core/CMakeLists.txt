find_package(Qt6 6.4 REQUIRED COMPONENTS Core Network Sql)

add_library(pixovue_ipc STATIC
    ../ipc/protocol.cpp
    ../ipc/protocol.h
)
target_compile_features(pixovue_ipc PUBLIC cxx_std_20)
target_include_directories(pixovue_ipc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(pixovue_ipc PUBLIC Qt6::Core)

add_library(pixovue_core STATIC
    settings.cpp settings.h
    service.cpp
    service.h
)
set_target_properties(pixovue_core PROPERTIES AUTOMOC ON)
target_compile_features(pixovue_core PUBLIC cxx_std_20)
target_include_directories(pixovue_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(pixovue_core PUBLIC pixovue_ipc Qt6::Core Qt6::Network Qt6::Sql PRIVATE pixovue_runtime)
target_compile_definitions(pixovue_core PRIVATE PIXOVUE_HAS_RUNTIME_WATCHDOG=1)

add_executable(pixovue-core main.cpp)
target_compile_features(pixovue-core PRIVATE cxx_std_20)
target_link_libraries(pixovue-core PRIVATE pixovue_core)

add_executable(pixovue-alert ../alert/main.cpp)
set_target_properties(pixovue-alert PROPERTIES AUTOMOC ON)
target_compile_features(pixovue-alert PRIVATE cxx_std_20)
find_package(Qt6 6.4 REQUIRED COMPONENTS Multimedia)
target_compile_definitions(pixovue-alert PRIVATE PIXOVUE_ALERT_AUDIO=1)
target_link_libraries(pixovue-alert PRIVATE Qt6::Multimedia pixovue_ipc Qt6::Core Qt6::Network pixovue_runtime)

add_executable(pixovuectl ../cli/main.cpp)
target_compile_features(pixovuectl PRIVATE cxx_std_20)
target_link_libraries(pixovuectl PRIVATE pixovue_ipc Qt6::Core Qt6::Network)

if(BUILD_TESTING)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
    add_executable(pixovue-ipc-test ../../tests/core/ipc/protocol_test.cpp)
    target_compile_features(pixovue-ipc-test PRIVATE cxx_std_20)
    target_link_libraries(pixovue-ipc-test PRIVATE pixovue_ipc Qt6::Test)
    if(DEFINED PIXOVUE_REPOSITORY_ROOT)
        set(_pixovue_fixture_dir "${PIXOVUE_REPOSITORY_ROOT}/tests/fixtures/home-contract")
    else()
        set(_pixovue_fixture_dir "${PROJECT_SOURCE_DIR}/tests/fixtures/home-contract")
    endif()
    target_compile_definitions(pixovue-ipc-test PRIVATE
        PIXOVUE_HOME_FIXTURE_DIR="${_pixovue_fixture_dir}")
    add_test(NAME pixovue-ipc-test COMMAND pixovue-ipc-test)
    add_executable(pixovue-core-weather-test ../../tests/core/ipc/weather_fixture_test.cpp)
    target_compile_features(pixovue-core-weather-test PRIVATE cxx_std_20)
    target_link_libraries(pixovue-core-weather-test PRIVATE pixovue_core Qt6::Test)
    target_compile_definitions(pixovue-core-weather-test PRIVATE
        PIXOVUE_HOME_FIXTURE_DIR="${_pixovue_fixture_dir}")
    add_test(NAME pixovue-core-weather-test COMMAND pixovue-core-weather-test)
endif()
