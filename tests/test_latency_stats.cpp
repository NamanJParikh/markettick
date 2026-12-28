// Starter tests for summarize(). They assume the nearest-rank percentile definition:
//   pN = the ceil(N/100 * count)-th smallest sample (1-based).
// If you choose another definition, update the expectations and document why.

#include <gtest/gtest.h>

#include <numeric>
#include <vector>

#include "markettick/latency_stats.hpp"

namespace mt = markettick;

TEST(LatencyStats, UniformOneToHundred) {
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

TEST(LatencyStats, OrderOfInputDoesNotMatter) {
    std::vector<mt::Nanos> samples = {500, 1, 300, 2, 400, 3, 200, 4, 100, 5};
    const mt::LatencySummary s = mt::summarize(samples);
    EXPECT_EQ(s.min, 1);
    EXPECT_EQ(s.max, 500);
    EXPECT_EQ(s.p50, 5);
}

TEST(LatencyStats, EmptyInputGivesZeroCount) {
    std::vector<mt::Nanos> samples;
    EXPECT_EQ(mt::summarize(samples).count, 0u);
}

TEST(LatencyStats, LargeSumDoesNotOverflow) {
    // The total (6e9 ns) does not fit in a 32-bit int.
    std::vector<mt::Nanos> samples(3, 2'000'000'000);
    const mt::LatencySummary s = mt::summarize(samples);
    EXPECT_DOUBLE_EQ(s.mean, 2e9);
    EXPECT_DOUBLE_EQ(s.stddev, 0.0);
}

TEST(LatencyStats, SingleSample) {
    std::vector<mt::Nanos> samples = {42};
    const mt::LatencySummary s = mt::summarize(samples);
    EXPECT_EQ(s.count, 1u);
    EXPECT_EQ(s.min, 42);
    EXPECT_EQ(s.p50, 42);
    EXPECT_EQ(s.p90, 42);
    EXPECT_EQ(s.p99, 42);
    EXPECT_EQ(s.p999, 42);
    EXPECT_EQ(s.p9999, 42);
    EXPECT_EQ(s.max, 42);
    EXPECT_DOUBLE_EQ(s.mean, 42.0);
    EXPECT_DOUBLE_EQ(s.stddev, 0.0);  // NaN if dividing by count - 1
}

TEST(LatencyStats, TailPercentiles) {
    std::vector<mt::Nanos> samples(10'000);
    std::iota(samples.begin(), samples.end(), 1);  // 1..10000
    const mt::LatencySummary s = mt::summarize(samples);
    EXPECT_EQ(s.p99, 9'900);
    EXPECT_EQ(s.p999, 9'990);
    EXPECT_EQ(s.p9999, 9'999);
    EXPECT_EQ(s.max, 10'000);
}