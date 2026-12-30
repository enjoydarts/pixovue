find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2)

add_executable(pixovue-ui main.cpp ThemeController.cpp ThemeController.hpp SmartRotation.cpp SmartRotation.hpp
    Operations.cpp Operations.hpp)
set_target_properties(pixovue-ui PROPERTIES AUTOMOC ON)
target_compile_features(pixovue-ui PRIVATE cxx_std_20)
target_link_libraries(pixovue-ui PRIVATE Qt6::Core Qt6::Gui Qt6::Network
    Qt6::Qml Qt6::Quick Qt6::QuickControls2 pixovue_ipc pixovue_runtime)
qt_add_resources(pixovue-ui pixovue_ui
    PREFIX "/pixovue/ui"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/qml"
    FILES qml/Main.qml qml/ThemePanel.qml qml/WeatherIcon.qml qml/ForecastChart.qml
          qml/JourneyPane.qml qml/GalleryPane.qml qml/AppliancePane.qml
          qml/LandMap.qml qml/TimeSeries.qml qml/ScenePresentation.js qml/SettingsPane.qml qml/OperationPane.qml qml/AlertPane.qml qml/Japan.js)
qt_add_resources(pixovue-ui pixovue_ui_data
    PREFIX "/pixovue/data"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/../../assets"
    FILES ../../assets/screen-routes.json ../../assets/natural-earth-land.geojson)
qt_add_resources(pixovue-ui pixovue_ui_fonts
    PREFIX "/pixovue/fonts"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/fonts/manrope"
    FILES ../../assets/fonts/manrope/Manrope_400Regular.ttf
          ../../assets/fonts/manrope/Manrope_700Bold.ttf)

if(BUILD_TESTING)
    add_executable(pixovue-theme-test ../../tests/visual/theme_controller_test.cpp
        ThemeController.cpp ThemeController.hpp)
    set_target_properties(pixovue-theme-test PROPERTIES AUTOMOC ON)
    target_include_directories(pixovue-theme-test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(pixovue-theme-test PRIVATE Qt6::Core Qt6::Gui)
    add_test(NAME linux-theme COMMAND pixovue-theme-test)
endif()
