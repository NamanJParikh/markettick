#include "markettick/latency_monitor.hpp"

#include <span>

namespace markettick {

// TODO(naman): implement. Add the data members you need to the header.

LatencyMonitor::LatencyMonitor(std::size_t expected_events)
    : parse_lr(expected_events),
      publish_lr(expected_events),
      queue_lr(expected_events),
      e2e_lr(expected_events) {}

void LatencyMonitor::on_event(const Event& event, Nanos t4, std::size_t queue_size) noexcept {
    events_processed++;
    if (event.seq != expected_seq) {
        events_missing = events_missing + (event.seq - expected_seq);
    }
    expected_seq = event.seq + 1;

    std::vector<bool> recorded(4);
    recorded[0] = parse_lr.record(event.t2 - event.t1);
    recorded[1] = publish_lr.record(event.t3 - event.t2);
    recorded[2] = queue_lr.record(t4 - event.t3);
    recorded[3] = e2e_lr.record(t4 - event.t0);
    if (!std::all_of(recorded.begin(), recorded.end(), [](bool b) { return b; })) {
        samples_dropped++;
    }

    avg_queue_occupancy =
        avg_queue_occupancy + ((queue_size - avg_queue_occupancy) / events_processed);
    max_queue_occupancy = (queue_size > max_queue_occupancy) ? queue_size : max_queue_occupancy;
}

MonitorReport LatencyMonitor::finish() {
    MonitorReport ret;
    ret.parse = summarize(parse_lr.samples());
    ret.publish = summarize(publish_lr.samples());
    ret.queue = summarize(queue_lr.samples());
    ret.end_to_end = summarize(e2e_lr.samples());
    ret.events_processed = events_processed;
    ret.events_missing = events_missing;
    ret.samples_dropped = samples_dropped;
    ret.avg_queue_occupancy = avg_queue_occupancy;
    ret.max_queue_occupancy = max_queue_occupancy;
    return ret;
}

std::span<const Nanos> LatencyMonitor::samples(Stage stage) const noexcept {
    switch (stage) {
        case Stage::parse:
            return parse_lr.samples();
        case Stage::publish:
            return publish_lr.samples();
        case Stage::queue:
            return queue_lr.samples();
        case Stage::end_to_end:
            return e2e_lr.samples();
        /// unreachable
        default:
            return parse_lr.samples();
    }
}

}  // namespace markettick
