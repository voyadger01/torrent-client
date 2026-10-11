cmake_minimum_required(VERSION 3.30)
project(torrent-client)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(Boost REQUIRED COMPONENTS filesystem)

find_package(cpp-httplib CONFIG QUIET)

if(TARGET cpp-httplib::cpp-httplib)
  set(HTTPLIB_TARGET cpp-httplib::cpp-httplib)
elseif(TARGET httplib::httplib)
  set(HTTPLIB_TARGET httplib::httplib)
else()
  find_path(HTTPLIB_INCLUDE_DIR httplib.h REQUIRED)
  find_library(HTTPLIB_LIBRARY NAMES cpp-httplib httplib)
  if(HTTPLIB_LIBRARY)
    add_library(cpp_httplib_external UNKNOWN IMPORTED)
    set_target_properties(cpp_httplib_external PROPERTIES
      IMPORTED_LOCATION "${HTTPLIB_LIBRARY}"
      INTERFACE_INCLUDE_DIRECTORIES "${HTTPLIB_INCLUDE_DIR}"
    )
    set(HTTPLIB_TARGET cpp_httplib_external)
  else()
    set(HTTPLIB_TARGET "")
  endif()
endif()

file(GLOB_RECURSE TORRENT_SOURCES CONFIGURE_DEPENDS
  src/*.cpp
)

list(REMOVE_ITEM TORRENT_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/cli/engine.cpp
)

add_library(torrent_client_lib ${TORRENT_SOURCES})

target_include_directories(torrent_client_lib
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(HTTPLIB_INCLUDE_DIR)
  target_include_directories(torrent_client_lib PRIVATE ${HTTPLIB_INCLUDE_DIR})
endif()

target_link_libraries(torrent_client_lib
  PUBLIC
    Threads::Threads
    OpenSSL::Crypto
    ${Boost_LIBRARIES}
)

if(HTTPLIB_TARGET)
  target_link_libraries(torrent_client_lib PRIVATE ${HTTPLIB_TARGET})
endif()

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
