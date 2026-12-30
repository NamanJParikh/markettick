#pragma once

#include <cstddef>
#include <filesystem>
#include <iosfwd>
#include <span>
#include <string>

#include "markettick/clock.hpp"
#include "markettick/feed_simulator.hpp"
#include "markettick/latency_monitor.hpp"
#include "markettick/pipeline.hpp"

namespace markettick {

/// Run configuration, echoed into reports so every CSV row is self-describing.
struct RunInfo {
    std::string label;  ///< Free text naming the experiment variant, e.g. "spsc-cap1024".
    std::string input;
    std::string queue;  ///< "spsc", "spsc-shared" or "mutex".
    std::size_t capacity = 0;
    std::string speed;  ///< "1", "10", "max", ...
    FullPolicy full_policy = FullPolicy::spin;
    int producer_cpu = -1;
    int consumer_cpu = -1;
    Nanos consumer_work_ns = 0;  ///< Extra consumer work per event (--consumer-work).
};

/// Everything a report needs from one run.
struct RunResult {
    RunInfo info;
    FeedStats feed;
    PipelineResult pipeline;
    MonitorReport monitor;

    /// First release (T0) to last consumption (T4).
    [[nodiscard]] double duration_s() const noexcept;
    [[nodiscard]] double events_per_s() const noexcept;
    [[nodiscard]] double megabytes_per_s() const noexcept;
};

/// Human-readable summary table for the terminal.
void print_report(std::ostream& out, const RunResult& r);

/// Appends one row per run to a CSV (writing the header first if the file is new or empty).
/// One file collects every variant of an experiment for scripts/plot_latency.py.
void append_summary_csv(const std::filesystem::path& path, const RunResult& r);

struct StageSamples {
    const char* name;
    std::span<const Nanos> samples;
};

/// Writes raw samples in long format (label,stage,latency_ns), for histograms and CDFs.
void write_samples_csv(const std::filesystem::path& path, const std::string& label,
                       std::span<const StageSamples> stages);

[[nodiscard]] const char* to_string(FullPolicy p) noexcept;

}  // namespace markettick
