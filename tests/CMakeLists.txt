find_package(Boost REQUIRED COMPONENTS unit_test_framework)

add_executable(run_tests
  boost_main.cpp
  unit/bencode.cpp
  unit/torrent.cpp
  unit/piece_manager.cpp
  unit/file_manager.cpp
  unit/tracker.cpp
  unit/logger.cpp
)

target_link_libraries(run_tests
  PRIVATE
    torrent_client_lib
    ${Boost_LIBRARIES}
)

target_include_directories(run_tests
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
)

target_compile_options(run_tests PRIVATE -Wall -Wextra -Wpedantic)

add_custom_command(TARGET run_tests POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${CMAKE_CURRENT_SOURCE_DIR}/fixtures
    ${CMAKE_CURRENT_BINARY_DIR}/fixtures
  COMMENT "Copying test fixtures to build directory"
)

add_test(NAME BoostTests COMMAND run_tests)
