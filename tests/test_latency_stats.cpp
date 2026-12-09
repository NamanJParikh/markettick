// Starter tests for summarize(). They assume the nearest-rank percentile definition:
//   pN = the ceil(N/100 * count)-th smallest sample (1-based).
// If you choose another definition, update the expectations and document why.

#include <gtest/gtest.h>

#include <numeric>
#include <vector>

#include "markettick/latency_stats.hpp"

namespace mt = markettick;

TEST(LatencyStats, DISABLED_UniformOneToHundred) {
    std::vector<mt::Nanos> samples(100);
    std::iota(samples.begin(), samples.end(), 1);  // 1..100

    const mt::LatencySummary s = mt::summarize(samples);
    EXPECT_EQ(s.count, 100u);
    EXPECT_EQ(s.min, 1);
    EXPECT_EQ(s.max, 100);
    EXPECT_DOUBLE_EQ(s.mean, 50.5);
    EXPECT_EQ(s.p50, 50);
    EXPECT_EQ(s.p90, 90);
    EXPECT_EQ(s.p99, 99);
    EXPECT_NEAR(s.stddev, 28.866, 0.001);  // population standard deviation
}

TEST(LatencyStats, DISABLED_OrderOfInputDoesNotMatter) {
    std::vector<mt::Nanos> samples = {500, 1, 300, 2, 400, 3, 200, 4, 100, 5};
    const mt::LatencySummary s = mt::summarize(samples);
    EXPECT_EQ(s.min, 1);
    EXPECT_EQ(s.max, 500);
    EXPECT_EQ(s.p50, 5);
}

TEST(LatencyStats, DISABLED_EmptyInputGivesZeroCount) {
    std::vector<mt::Nanos> samples;
    EXPECT_EQ(mt::summarize(samples).count, 0u);
}
