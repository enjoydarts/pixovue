find_package(Qt6 6.4 REQUIRED COMPONENTS Core Sql Test)

add_library(pixovue_disaster STATIC ledger.cpp ledger.h)
target_compile_features(pixovue_disaster PUBLIC cxx_std_20)
target_include_directories(pixovue_disaster PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pixovue_disaster PUBLIC Qt6::Core Qt6::Sql)

if(BUILD_TESTING)
  add_executable(pixovue-disaster-ledger-test ledger_test.cpp)
  target_compile_features(pixovue-disaster-ledger-test PRIVATE cxx_std_20)
  target_link_libraries(pixovue-disaster-ledger-test PRIVATE pixovue_disaster Qt6::Test)
  add_test(NAME pixovue-disaster-ledger-test COMMAND pixovue-disaster-ledger-test)
endif()
