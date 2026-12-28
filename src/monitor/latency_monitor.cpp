#include "markettick/latency_monitor.hpp"

#include <span>

namespace markettick {

LatencyMonitor::LatencyMonitor(std::size_t expected_events)
    : parse_lr_(expected_events),
      publish_lr_(expected_events),
      queue_lr_(expected_events),
      e2e_lr_(expected_events) {}

void LatencyMonitor::on_event(const Event& event, Nanos t4, std::size_t queue_size) noexcept {
    events_processed_++;
    if (event.seq != expected_seq_) {
        events_missing_ = events_missing_ + (event.seq - expected_seq_);
    }
    expected_seq_ = event.seq + 1;

    bool parse_recorded = parse_lr_.record(event.t2 - event.t1);
    bool publish_recorded = publish_lr_.record(event.t3 - event.t2);
    bool queue_recorded = queue_lr_.record(t4 - event.t3);
    bool e2e_recorded = e2e_lr_.record(t4 - event.t0);
    if (!(parse_recorded && publish_recorded && queue_recorded && e2e_recorded)) {
        samples_dropped_++;
    }

    total_queue_occupancy_ = total_queue_occupancy_ + queue_size;
    max_queue_occupancy_ = (queue_size > max_queue_occupancy_) ? queue_size : max_queue_occupancy_;
}

MonitorReport LatencyMonitor::finish() {
    MonitorReport ret;
    ret.parse = summarize(parse_lr_.samples());
    ret.publish = summarize(publish_lr_.samples());
    ret.queue = summarize(queue_lr_.samples());
    ret.end_to_end = summarize(e2e_lr_.samples());
    ret.events_processed = events_processed_;
    ret.events_missing = events_missing_;
    ret.samples_dropped = samples_dropped_;
    ret.avg_queue_occupancy = (events_processed_ == 0)
                                  ? 0
                                  : static_cast<double>(total_queue_occupancy_) / events_processed_;
    ret.max_queue_occupancy = max_queue_occupancy_;
    return ret;
}

std::span<const Nanos> LatencyMonitor::samples(Stage stage) const noexcept {
    switch (stage) {
        case Stage::parse:
            return parse_lr_.samples();
        case Stage::publish:
            return publish_lr_.samples();
        case Stage::queue:
            return queue_lr_.samples();
        case Stage::end_to_end:
            return e2e_lr_.samples();
    }
    return {};
}

}  // namespace markettick
