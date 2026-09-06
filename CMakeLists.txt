cmake_minimum_required(VERSION 3.15)
project(torrent-client)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(spdlog REQUIRED)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(Boost REQUIRED COMPONENTS system filesystem)

add_library(torrent_client_lib
  src/log/logger.cpp
  src/log/logger.hpp
  src/bencode/parser.cpp
  src/bencode/parser.hpp
  src/torrent/torrent_parser.cpp
  src/torrent/torrent_parser.hpp
  src/torrent/torrent_file.hpp
  src/torrent/torrent_file.cpp
  src/torrent/torrent_client.hpp
  src/torrent/torrent_client.cpp
  src/tracker/tracker_client.cpp
  src/tracker/tracker_client.hpp
  src/tracker/tracker_manager.cpp
  src/tracker/tracker_manager.hpp
  src/tracker/peer_utils.cpp
  src/tracker/peer_utils.hpp
  src/peer_connection/peer_connection.cpp
  src/peer_connection/peer_connection.hpp
  src/piece_manager/piece_manager.cpp
  src/piece_manager/piece_manager.hpp
  src/file_manager/file_manager.cpp
  src/file_manager/file_manager.hpp
)

target_include_directories(torrent_client_lib
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(torrent_client_lib
  PUBLIC
    spdlog::spdlog
    Threads::Threads
    OpenSSL::Crypto
    ${Boost_LIBRARIES}
)

target_compile_definitions(torrent_client_lib
  PUBLIC
    SPDLOG_COMPILED_LIB
)

target_compile_options(torrent_client_lib
  PRIVATE
    -Wall -Wextra -Wpedantic
)

add_executable(${PROJECT_NAME} src/main.cpp)

target_link_libraries(${PROJECT_NAME}
  PRIVATE
    torrent_client_lib
)

option(BUILD_TESTS "Build unit tests" ON)

if(BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
