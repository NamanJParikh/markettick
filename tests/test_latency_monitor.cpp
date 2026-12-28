#include <gtest/gtest.h>

#include "markettick/latency_monitor.hpp"

namespace mt = markettick;

namespace {

/// T0..T3 give parse = 40 and publish = 10; with t4 = 400, queue = 240 and end_to_end = 300.
mt::Event make_event(std::uint64_t seq) {
    mt::Event e;
    e.seq = seq;
    e.t0 = 100;
    e.t1 = 110;
    e.t2 = 150;
    e.t3 = 160;
    return e;
}

}  // namespace

TEST(LatencyMonitor, RecordsEachStage) {
    mt::LatencyMonitor m(4);
    m.on_event(make_event(0), 400, 0);
    const mt::MonitorReport r = m.finish();
    EXPECT_EQ(r.events_processed, 1u);
    EXPECT_EQ(r.parse.p50, 40);
    EXPECT_EQ(r.publish.p50, 10);
    EXPECT_EQ(r.queue.p50, 240);
    EXPECT_EQ(r.end_to_end.p50, 300);
    EXPECT_EQ(m.samples(mt::Stage::parse)[0], 40);
    EXPECT_EQ(m.samples(mt::Stage::publish)[0], 10);
    EXPECT_EQ(m.samples(mt::Stage::queue)[0], 240);
    EXPECT_EQ(m.samples(mt::Stage::end_to_end)[0], 300);
}

TEST(LatencyMonitor, CountsSequenceGaps) {
    mt::LatencyMonitor m(8);
    for (std::uint64_t seq : {1, 2, 5, 6}) m.on_event(make_event(seq), 400, 0);
    EXPECT_EQ(m.finish().events_missing, 3u);  // 0, 3 and 4
}

TEST(LatencyMonitor, CountsEachDroppedEventOnce) {
    mt::LatencyMonitor m(2);
    for (std::uint64_t seq = 0; seq < 5; ++seq) m.on_event(make_event(seq), 400, 0);
    const mt::MonitorReport r = m.finish();
    EXPECT_EQ(r.events_processed, 5u);
    EXPECT_EQ(r.samples_dropped, 3u);
    EXPECT_EQ(r.end_to_end.count, 2u);
}

TEST(LatencyMonitor, TracksQueueOccupancy) {
    mt::LatencyMonitor m(4);
    std::uint64_t seq = 0;
    for (std::size_t size : {2, 9, 1, 4}) m.on_event(make_event(seq++), 400, size);
    const mt::MonitorReport r = m.finish();
    EXPECT_DOUBLE_EQ(r.avg_queue_occupancy, 4.0);
    EXPECT_EQ(r.max_queue_occupancy, 9u);
}

TEST(LatencyMonitor, NoEventsGivesEmptyReport) {
    mt::LatencyMonitor m(4);
    const mt::MonitorReport r = m.finish();
    EXPECT_EQ(r.events_processed, 0u);
    EXPECT_EQ(r.end_to_end.count, 0u);
    EXPECT_DOUBLE_EQ(r.avg_queue_occupancy, 0.0);
}
