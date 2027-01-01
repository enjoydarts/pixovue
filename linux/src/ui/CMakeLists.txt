find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2)

add_executable(pixovue-ui main.cpp ThemeController.cpp ThemeController.hpp SmartRotation.cpp SmartRotation.hpp
    Operations.cpp Operations.hpp)
set_target_properties(pixovue-ui PROPERTIES AUTOMOC ON)
target_compile_features(pixovue-ui PRIVATE cxx_std_20)
target_link_libraries(pixovue-ui PRIVATE Qt6::Core Qt6::Gui Qt6::Network
    Qt6::Qml Qt6::Quick Qt6::QuickControls2 pixovue_ipc pixovue_runtime)
function(pixovue_ui_resources target prefix)
    qt_add_resources(${target} ${prefix}
        PREFIX "/pixovue/ui"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/qml"
        FILES qml/Main.qml qml/DisplayTokens.qml qml/HeroReading.qml qml/ClockFace.qml qml/WeatherFace.qml
              qml/ObservatoryPane.qml qml/ObservatoryClock.qml qml/ObservatoryWeather.qml
              qml/ObservatoryText.qml qml/ObservatoryReading.qml qml/ObservatoryIcon.qml
              qml/ObservatoryForecast.qml qml/ObservatoryIndoor.qml qml/ObservatoryGauge.qml
              qml/ObservatoryHistory.qml qml/HumidityHistory.qml
              qml/ObservatoryAtlas.qml qml/ObservatoryDock.qml qml/ObservatoryMetric.qml
              qml/ObservatoryMetrics.qml qml/ObservatoryMonitor.qml qml/ObservatoryPlot.qml
              qml/ObservatoryRows.qml qml/ObservatoryWeek.qml
              qml/ThemePanel.qml qml/WeatherIcon.qml qml/ForecastChart.qml
              qml/JourneyPane.qml qml/GalleryPane.qml qml/AppliancePane.qml
              qml/LandMap.qml qml/TimeSeries.qml qml/ScenePresentation.js qml/SettingsPane.qml
              qml/SettingsConfirmation.qml qml/OperationPane.qml qml/AlertPane.qml qml/Japan.js)
    qt_add_resources(${target} ${prefix}_data
        PREFIX "/pixovue/data"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/../../assets"
        FILES ../../assets/screen-routes.json ../../assets/natural-earth-land.geojson)
    qt_add_resources(${target} ${prefix}_fonts
        PREFIX "/pixovue/fonts"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/fonts/manrope"
        FILES ../../assets/fonts/manrope/Manrope_400Regular.ttf
              ../../assets/fonts/manrope/Manrope_700Bold.ttf)
endfunction()

function(pixovue_lunar_resources target prefix)
    qt_add_resources(${target} ${prefix}
        PREFIX "/pixovue/data"
        BASE "${CMAKE_CURRENT_SOURCE_DIR}/../../assets"
        FILES ../../assets/lroc_color_2k.jpg ../../assets/ldem_3_8bit.jpg)
endfunction()
pixovue_ui_resources(pixovue-ui pixovue_ui)
pixovue_lunar_resources(pixovue-ui pixovue_ui_lunar)

if(BUILD_TESTING)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
    add_executable(pixovue-lunar-test ../../tests/visual/lunar_image_test.cpp)
    target_include_directories(pixovue-lunar-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(pixovue-lunar-test PRIVATE Qt6::Quick)
    pixovue_lunar_resources(pixovue-lunar-test pixovue_lunar_test)
    add_test(NAME linux-lunar-image COMMAND pixovue-lunar-test)

    add_executable(pixovue-presentation-test ../../tests/visual/scene_presentation_test.cpp)
    target_link_libraries(pixovue-presentation-test PRIVATE Qt6::Qml)
    qt_add_resources(pixovue-presentation-test presentation_script
        PREFIX "/pixovue/ui" BASE "${CMAKE_CURRENT_SOURCE_DIR}/qml" FILES qml/ScenePresentation.js)
    qt_add_resources(pixovue-presentation-test presentation_fixtures
        PREFIX "/pixovue/test" BASE "${CMAKE_CURRENT_SOURCE_DIR}/../../tests/visual"
        FILES ../../tests/visual/scene-fixtures.json)
    add_test(NAME linux-scene-presentation COMMAND pixovue-presentation-test)

    add_executable(pixovue-settings-key-test ../../tests/visual/SettingsKeyboardTest.cpp
        ThemeController.cpp ThemeController.hpp SmartRotation.cpp SmartRotation.hpp Operations.cpp Operations.hpp)
    target_include_directories(pixovue-settings-key-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(pixovue-settings-key-test PRIVATE Qt6::Test Qt6::Quick Qt6::QuickControls2)
    pixovue_ui_resources(pixovue-settings-key-test pixovue_key_test)
    add_test(NAME linux-settings-keyboard COMMAND pixovue-settings-key-test)
    set_tests_properties(linux-settings-keyboard PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;LANG=C.UTF-8")

    add_executable(pixovue-theme-test ../../tests/visual/theme_controller_test.cpp
        ThemeController.cpp ThemeController.hpp)
    set_target_properties(pixovue-theme-test PROPERTIES AUTOMOC ON)
    target_include_directories(pixovue-theme-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(pixovue-theme-test PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME linux-theme COMMAND pixovue-theme-test)
endif()
