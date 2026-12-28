#include "markettick/latency_stats.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <span>

namespace markettick {

static inline std::size_t p_index(std::size_t count, double p) {
    return static_cast<std::size_t>(std::ceil(count * p)) - 1;
}

LatencySummary summarize(std::span<Nanos> samples) {
    LatencySummary s{};
    std::ranges::sort(samples);
    std::size_t count = samples.size();

    if (count != 0) {
        s.count = samples.size();
        s.min = samples.front();
        s.max = samples.back();

        s.p50 = samples[p_index(count, 0.5)];
        s.p90 = samples[p_index(count, 0.9)];
        s.p99 = samples[p_index(count, 0.99)];
        s.p999 = samples[p_index(count, 0.999)];
        s.p9999 = samples[p_index(count, 0.9999)];

        Nanos sum = std::accumulate(samples.begin(), samples.end(), Nanos{0});
        double mean = static_cast<double>(sum) / count;
        double sq_diff = std::accumulate(
            samples.begin(), samples.end(), 0.0,
            [mean](double acc, double val) { return acc + (val - mean) * (val - mean); });
        double stddev = std::sqrt(sq_diff / count);
        s.mean = mean;
        s.stddev = stddev;
    }

    return s;
}

}  // namespace markettick
