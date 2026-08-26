find_package(Boost CONFIG REQUIRED COMPONENTS unit_test_framework) 
add_executable(run_tests
  boost_main.cpp
  unit/bencode.cpp
  ${PROJECT_SOURCES}
  ${PROJECT_HEADERS}
)

target_include_directories(run_tests
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../src
)

target_link_libraries(run_tests
  PRIVATE
    spdlog::spdlog
    Threads::Threads
    ${Boost_LIBRARIES}
)

target_compile_definitions(run_tests PRIVATE SPDLOG_COMPILED_LIB)
target_compile_options(run_tests PRIVATE -Wall -Wextra -Wpedantic)

add_test(NAME BoostTests COMMAND run_tests)
