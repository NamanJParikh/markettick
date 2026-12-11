#include "markettick/latency_monitor.hpp"

namespace markettick {

// TODO(naman): implement. Add the data members you need to the header.

LatencyMonitor::LatencyMonitor([[maybe_unused]] std::size_t expected_events) {}

void LatencyMonitor::on_event([[maybe_unused]] const Event& event, [[maybe_unused]] Nanos t4,
                              [[maybe_unused]] std::size_t queue_size) noexcept {}

MonitorReport LatencyMonitor::finish() { return {}; }

std::span<const Nanos> LatencyMonitor::samples([[maybe_unused]] Stage stage) const noexcept {
    return {};
}

}  // namespace markettick
