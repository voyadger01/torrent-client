cmake_minimum_required(VERSION 3.15)
project(st-project)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(spdlog REQUIRED)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(st_project_lib
  src/log/logger.cpp
  src/log/logger.hpp
  src/bencode/parser.cpp
  src/bencode/parser.hpp
  src/torrent/torrent_parser.cpp
  src/torrent/torrent_parser.hpp
  src/torrent/torrent_file.hpp
  src/torrent/torrent_file.cpp
)

target_include_directories(st_project_lib
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(st_project_lib
  PUBLIC
    spdlog::spdlog
    Threads::Threads
    OpenSSL::Crypto
)

target_compile_definitions(st_project_lib
  PUBLIC
    SPDLOG_COMPILED_LIB
)

target_compile_options(st_project_lib
  PRIVATE
    -Wall -Wextra -Wpedantic
)

add_executable(${PROJECT_NAME} src/main.cpp)

target_link_libraries(${PROJECT_NAME}
  PRIVATE
    st_project_lib
)

option(BUILD_TESTS "Build unit tests" ON)

if(BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
