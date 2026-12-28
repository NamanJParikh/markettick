#include <gtest/gtest.h>

#include "markettick/latency_recorder.hpp"

namespace mt = markettick;

TEST(LatencyRecorder, StoresSamplesInOrder) {
    mt::LatencyRecorder r(4);
    EXPECT_TRUE(r.record(10));
    EXPECT_TRUE(r.record(20));
    ASSERT_EQ(r.size(), 2u);
    EXPECT_EQ(r.samples()[0], 10);
    EXPECT_EQ(r.samples()[1], 20);
    ASSERT_EQ(r.samples().size(), r.size());
}

TEST(LatencyRecorder, CountsDropsWhenFull) {
    mt::LatencyRecorder r(2);
    EXPECT_TRUE(r.record(1));
    EXPECT_TRUE(r.record(2));
    EXPECT_FALSE(r.record(3));
    EXPECT_EQ(r.size(), 2u);
    EXPECT_EQ(r.dropped(), 1u);
    ASSERT_EQ(r.samples().size(), r.size());
}
