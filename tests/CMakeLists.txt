# GoogleTest is downloaded and built with the same flags (including sanitizers) as our code.
# Set MARKETTICK_USE_SYSTEM_GTEST=ON to use an installed copy instead (e.g. for offline builds).
option(MARKETTICK_USE_SYSTEM_GTEST "Use an installed GoogleTest instead of downloading it" OFF)
if(MARKETTICK_USE_SYSTEM_GTEST)
    find_package(GTest 1.14 CONFIG REQUIRED)
else()
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

include(GoogleTest)

# One executable per component keeps failures easy to locate and lets you run one suite at a time.
function(markettick_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE ${ARGN} GTest::gtest_main)
    gtest_discover_tests(${name} DISCOVERY_TIMEOUT 30 PROPERTIES TIMEOUT 120)
endfunction()

markettick_add_test(test_contracts markettick_queue markettick_parser markettick_monitor)
markettick_add_test(test_queues markettick_queue)
markettick_add_test(test_itch_parser markettick_parser)
markettick_add_test(test_latency_stats markettick_stats)
markettick_add_test(test_latency_recorder markettick_monitor)
markettick_add_test(test_feed markettick_feed)
markettick_add_test(test_pipeline markettick_report)

# Real NASDAQ data checks: skipped unless MARKETTICK_ITCH_FILE is set (see scripts/check_real_data.sh).
add_executable(test_real_data test_real_data.cpp)
target_link_libraries(test_real_data PRIVATE markettick_feed GTest::gtest_main)
gtest_discover_tests(test_real_data DISCOVERY_TIMEOUT 30 PROPERTIES TIMEOUT 1800 LABELS real_data)
