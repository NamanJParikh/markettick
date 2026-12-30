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

    # Newer Clang (Apple clang 21+) warns about char8_t -> char32_t inside GoogleTest's own
    # gtest-printers.h. It's third-party code and harmless, so silence it for GoogleTest only.
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag(-Wcharacter-conversion MARKETTICK_HAS_WCHARACTER_CONVERSION)
    if(MARKETTICK_HAS_WCHARACTER_CONVERSION)
        foreach(t gtest gtest_main gmock gmock_main)
            if(TARGET ${t})
                target_compile_options(${t} PRIVATE -Wno-character-conversion)
            endif()
        endforeach()
    endif()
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
markettick_add_test(test_latency_monitor markettick_monitor)
markettick_add_test(test_feed markettick_feed)
markettick_add_test(test_pipeline markettick_report)

# Real NASDAQ data checks: skipped unless MARKETTICK_ITCH_FILE is set (see scripts/check_real_data.sh).
# The real-data window here defaults to 09:30-09:31; the script passes its own window.
add_executable(test_real_data test_real_data.cpp)
target_link_libraries(test_real_data PRIVATE markettick_report GTest::gtest_main)
gtest_discover_tests(test_real_data DISCOVERY_TIMEOUT 30 PROPERTIES TIMEOUT 1800 LABELS real_data)

# The command line must reject options it doesn't know, or a typo would benchmark the wrong thing.
add_test(NAME Cli.RejectsUnknownOption COMMAND markettick no-such-file --producer_cpu 2)
set_tests_properties(Cli.RejectsUnknownOption PROPERTIES
    PASS_REGULAR_EXPRESSION "unknown option --producer_cpu")
