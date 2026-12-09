#pragma once

#include <cstddef>
#include <span>

#include "markettick/clock.hpp"

namespace markettick {

/// Summary of one latency distribution (plan.md section 5.1). All values in nanoseconds.
struct LatencySummary {
    std::size_t count = 0;
    Nanos min = 0;
    double mean = 0.0;
    Nanos p50 = 0;
    Nanos p90 = 0;
    Nanos p99 = 0;
    Nanos p999 = 0;
    Nanos p9999 = 0;  ///< Only meaningful with >= 10,000 samples.
    Nanos max = 0;
    double stddev = 0.0;
};

/// Computes exact empirical statistics over `samples`. Runs after the benchmark, off the hot path.
/// The span is mutable so the implementation may sort or partition it in place.
///
/// TODO(naman): implement. Pick and document a percentile definition (e.g. nearest-rank) and
/// make the tests in tests/test_latency_stats.cpp agree with it.
LatencySummary summarize(std::span<Nanos> samples);

}  // namespace markettick
