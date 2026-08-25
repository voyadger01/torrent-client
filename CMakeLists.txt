cmake_minimum_required(VERSION 3.10)

project(st-project)

find_package(spdlog REQUIRED)
find_package(Threads REQUIRED)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SOURCES
  src/main.cpp
  src/log/logger.cpp
  src/log/parser.cpp
)

add_executable(${PROJECT_NAME} ${SOURCES})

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
