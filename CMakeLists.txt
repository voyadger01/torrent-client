cmake_minimum_required(VERSION 3.15)

project(st-project)

find_package(spdlog REQUIRED)
find_package(Threads REQUIRED)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SOURCES
  src/log/logger.cpp
  src/bencode/parser.cpp
)

set(HEADERS
  src/log/logger.hpp
  src/bencode/parser.hpp
)

add_executable(${PROJECT_NAME} 
  src/main.cpp
  ${SOURCES}
  ${HEADERS}
)
target_compile_options(${PROJECT_NAME} PRIVATE
  -Wall -Wextra -Wpedantic
)

target_include_directories(${PROJECT_NAME} PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(${PROJECT_NAME} PRIVATE
  spdlog::spdlog
  Threads::Threads
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
  SPDLOG_COMPILED_LIB
)

option(BUILD_TESTS "Build unit tests" ON)

if(BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
