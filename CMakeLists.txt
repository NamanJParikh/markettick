cmake_minimum_required(VERSION 3.24)
project(markettick VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(MARKETTICK_BUILD_TESTS "Build unit tests" ON)
option(MARKETTICK_WERROR "Treat warnings as errors" OFF)
option(MARKETTICK_NATIVE "Optimize for the build machine's CPU (-march=native)" OFF)
set(MARKETTICK_SANITIZE "" CACHE STRING "Sanitizers to enable: '', 'address,undefined', or 'thread'")

# ---------------------------------------------------------------------------
# Common compile options, applied to every markettick target via this interface target.
add_library(markettick_options INTERFACE)
target_compile_options(markettick_options INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Wold-style-cast)
if(MARKETTICK_WERROR)
    target_compile_options(markettick_options INTERFACE -Werror)
endif()
if(MARKETTICK_NATIVE)
    target_compile_options(markettick_options INTERFACE -march=native)
endif()
if(MARKETTICK_SANITIZE)
    target_compile_options(markettick_options INTERFACE
        -fsanitize=${MARKETTICK_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=all)
    target_link_options(markettick_options INTERFACE -fsanitize=${MARKETTICK_SANITIZE})
endif()

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Libraries. Core components (hand-implemented) live in src/{parser,monitor,stats}; the queues are
# header-only templates in include/markettick/ (spsc_ring_buffer.hpp, mutex_queue.hpp).

# Shared types: Event, RawMessage, clock helpers.
add_library(markettick_types INTERFACE)
target_include_directories(markettick_types INTERFACE ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(markettick_types INTERFACE markettick_options)

# Queues are templates, so this is header-only.
add_library(markettick_queue INTERFACE)
target_link_libraries(markettick_queue INTERFACE markettick_types Threads::Threads)

add_library(markettick_parser src/parser/itch_parser.cpp)
target_link_libraries(markettick_parser PUBLIC markettick_types)

add_library(markettick_stats src/stats/latency_stats.cpp)
target_link_libraries(markettick_stats PUBLIC markettick_types)

add_library(markettick_monitor
    src/monitor/latency_recorder.cpp
    src/monitor/latency_monitor.cpp)
target_link_libraries(markettick_monitor PUBLIC markettick_types markettick_stats)

# Feed simulator, ITCH framing, and file tools (infrastructure, not a core component).
add_library(markettick_feed
    src/feed/itch_framing.cpp
    src/feed/itch_file_tools.cpp
    src/feed/mapped_file.cpp
    src/feed/feed_simulator.cpp)
target_link_libraries(markettick_feed PUBLIC markettick_types)

add_library(markettick_platform src/platform/platform.cpp)
target_link_libraries(markettick_platform PUBLIC markettick_types Threads::Threads)

# Pipeline (header-only template) plus console/CSV reporting.
add_library(markettick_report src/report/report.cpp)
target_link_libraries(markettick_report PUBLIC
    markettick_feed markettick_parser markettick_monitor markettick_queue markettick_platform)

# ---------------------------------------------------------------------------
# Executables
add_executable(itch-tool apps/itch_tool.cpp)
target_link_libraries(itch-tool PRIVATE markettick_feed)

add_executable(markettick apps/markettick.cpp)
target_link_libraries(markettick PRIVATE markettick_report)

# ---------------------------------------------------------------------------
if(MARKETTICK_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
