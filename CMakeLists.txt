cmake_minimum_required(VERSION 3.30)
project(torrent-client)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(spdlog REQUIRED)
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(Boost REQUIRED COMPONENTS filesystem)

find_path(HTTPLIB_INCLUDE_DIR httplib.h REQUIRED)
find_library(HTTPLIB_LIBRARY NAMES cpp-httplib REQUIRED)

file(GLOB_RECURSE TORRENT_SOURCES CONFIGURE_DEPENDS
  src/*.cpp
)

include(FetchContent)

FetchContent_Declare(
  httplib
  GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
  GIT_TAG v0.26.0
)

FetchContent_MakeAvailable(httplib)

list(REMOVE_ITEM TORRENT_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/cli/engine.cpp
)

add_library(torrent_client_lib ${TORRENT_SOURCES})

target_include_directories(torrent_client_lib
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${HTTPLIB_INCLUDE_DIR}
)

target_link_libraries(torrent_client_lib
  PUBLIC
    spdlog::spdlog
    Threads::Threads
    OpenSSL::Crypto
    httplib::httplib
    ${Boost_LIBRARIES}
    ${HTTPLIB_LIBRARY}
)

target_compile_options(torrent_client_lib
  PRIVATE
    -Wall -Wextra -Wpedantic
)

add_executable(${PROJECT_NAME}
  src/main.cpp
  src/cli/engine.cpp
)

target_link_libraries(${PROJECT_NAME}
  PRIVATE
    torrent_client_lib
)

option(BUILD_TESTS "Build unit tests" ON)

if(BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
