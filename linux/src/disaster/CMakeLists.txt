find_package(Qt6 6.4 REQUIRED COMPONENTS Core Sql Test Network WebSockets)
find_package(ZLIB REQUIRED)

add_library(pixovue_disaster STATIC ledger.cpp ledger.h live_feed.cpp live_feed.h telegram.cpp telegram.h tsunami.cpp tsunami.h)
target_compile_features(pixovue_disaster PUBLIC cxx_std_20)
target_include_directories(pixovue_disaster PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pixovue_disaster PUBLIC Qt6::Core Qt6::Sql Qt6::Network Qt6::WebSockets PRIVATE ZLIB::ZLIB)

if(BUILD_TESTING)
  add_executable(pixovue-disaster-ledger-test ledger_test.cpp)
  target_compile_features(pixovue-disaster-ledger-test PRIVATE cxx_std_20)
  target_link_libraries(pixovue-disaster-ledger-test PRIVATE pixovue_disaster Qt6::Test)
  add_test(NAME pixovue-disaster-ledger-test COMMAND pixovue-disaster-ledger-test)

  add_executable(pixovue-disaster-live-test live_feed_test.cpp)
  target_link_libraries(pixovue-disaster-live-test PRIVATE pixovue_disaster Qt6::Test)
  add_test(NAME pixovue-disaster-live-test COMMAND pixovue-disaster-live-test -nocrashhandler)
  set_tests_properties(pixovue-disaster-live-test PROPERTIES TIMEOUT 30)
endif()
