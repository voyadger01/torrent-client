cmake_minimum_required(VERSION 3.15)
project(torrent-client)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(spdlog REQUIRED)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(torrent_client_lib
  src/log/logger.cpp
  src/log/logger.hpp
  src/bencode/parser.cpp
  src/bencode/parser.hpp
  src/torrent/torrent_parser.cpp
  src/torrent/torrent_parser.hpp
  src/torrent/torrent_file.hpp
  src/torrent/torrent_file.cpp
  src/cli/engine.cpp
  src/cli/engine.hpp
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
