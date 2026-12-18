// Behaviour every EventQueue must have. Each test runs against both SpscRingBuffer and MutexQueue.
//
// Tests prefixed DISABLED_ are starter tests for code that is still a stub. Remove the prefix as
// you implement each piece (run with --gtest_also_run_disabled_tests to try them early), and add
// your own: wraparound at index overflow, non-trivial T lifetimes, capacity edge cases, ...

#include <gtest/gtest.h>

#include <cstdint>
#include <thread>

#include "markettick/mutex_queue.hpp"
#include "markettick/spsc_ring_buffer.hpp"

namespace mt = markettick;

template <typename Q>
class QueueTest : public ::testing::Test {};

using QueueTypes =
    ::testing::Types<mt::SpscRingBuffer<std::uint64_t>, mt::SpscRingBuffer<std::uint64_t, false>,
                     mt::MutexQueue<std::uint64_t>>;
TYPED_TEST_SUITE(QueueTest, QueueTypes);

TYPED_TEST(QueueTest, PushThenPopReturnsSameValue) {
    TypeParam q(8);
    EXPECT_TRUE(q.try_push(42));
    std::uint64_t out = 0;
    EXPECT_TRUE(q.try_pop(out));
    EXPECT_EQ(out, 42u);
}

TYPED_TEST(QueueTest, PopFromEmptyFails) {
    TypeParam q(8);
    std::uint64_t out = 0;
    EXPECT_FALSE(q.try_pop(out));
}

TYPED_TEST(QueueTest, PushToFullFails) {
    TypeParam q(8);
    for (std::uint64_t i = 0; i < q.capacity(); ++i) {
        ASSERT_TRUE(q.try_push(i)) << "push " << i;
    }
    EXPECT_FALSE(q.try_push(999));
    EXPECT_EQ(q.size_approx(), q.capacity());
}

TYPED_TEST(QueueTest, PreservesFifoOrderAcrossWraparound) {
    TypeParam q(8);
    std::uint64_t next_in = 0;
    std::uint64_t next_out = 0;
    for (int round = 0; round < 100; ++round) {
        for (int i = 0; i < 5; ++i) ASSERT_TRUE(q.try_push(next_in++));
        for (int i = 0; i < 5; ++i) {
            std::uint64_t out = 0;
            ASSERT_TRUE(q.try_pop(out));
            ASSERT_EQ(out, next_out++);
        }
    }
}

// Run this under the tsan preset: it is the main check on your memory ordering.
TYPED_TEST(QueueTest, TwoThreadsTransferEveryValueInOrder) {
    constexpr std::uint64_t kCount = 1'000'000;
    TypeParam q(1024);

    std::thread producer([&] {
        for (std::uint64_t i = 0; i < kCount; ++i) {
            while (!q.try_push(i)) {
            }
        }
    });

    std::uint64_t expected = 0;
    while (expected < kCount) {
        std::uint64_t out = 0;
        if (q.try_pop(out)) {
            ASSERT_EQ(out, expected);
            ++expected;
        }
    }
    producer.join();
}
