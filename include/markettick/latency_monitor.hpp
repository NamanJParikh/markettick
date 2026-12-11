#pragma once

#include <cstddef>
#include <cstdint>

#include "markettick/clock.hpp"
#include "markettick/event.hpp"
#include "markettick/latency_stats.hpp"

namespace markettick {

/// Everything the monitor reports at the end of a run (plan.md sections 5.1-5.3).
/// Reporting (console table, CSV) is built on top of this struct.
struct MonitorReport {
    LatencySummary parse;       ///< T2 - T1
    LatencySummary publish;     ///< T3 - T2
    LatencySummary queue;       ///< T4 - T3
    LatencySummary end_to_end;  ///< T4 - T0

    std::uint64_t events_processed = 0;
    std::uint64_t events_missing = 0;   ///< Gaps detected in Event::seq.
    std::uint64_t samples_dropped = 0;  ///< Recorder full.

    double avg_queue_occupancy = 0.0;
    std::size_t max_queue_occupancy = 0;
};

/// Consumer-side component: called once per event popped from the queue (plan.md section 3.3).
///
/// TODO(naman): implement. Holds one LatencyRecorder per interval, checks seq for gaps, and
/// tracks queue occupancy. Throughput and queue-full counts come from the producer side and are
/// combined by the runner.
class LatencyMonitor {
public:
    /// `expected_events` sizes the preallocated sample storage.
    explicit LatencyMonitor(std::size_t expected_events);

    /// Hot path. `t4` is taken immediately after try_pop succeeds; `queue_size` is
    /// queue.size_approx() sampled at the same moment.
    void on_event(const Event& event, Nanos t4, std::size_t queue_size) noexcept;

    /// Off the hot path: compute statistics once the run is over.
    MonitorReport finish();
};

}  // namespace markettick
