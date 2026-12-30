// Tests for the pipeline wiring and reporting. They use a test-only queue, parser and monitor so
// they don't depend on the hand-implemented components.

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include "itch_stream_builder.hpp"
#include "markettick/feed_simulator.hpp"
#include "markettick/pipeline.hpp"
#include "markettick/report.hpp"

namespace mt = markettick;
using mt::test::ItchStreamBuilder;

namespace {

/// Simple bounded locked queue, independent of MutexQueue.
template <typename T>
class TestQueue {
public:
    explicit TestQueue(std::size_t cap) : cap_(cap) {}
    bool try_push(const T& v) {
        std::lock_guard lock(m_);
        if (q_.size() >= cap_) return false;
        q_.push_back(v);
        return true;
    }
    bool try_pop(T& out) {
        std::lock_guard lock(m_);
        if (q_.empty()) return false;
        out = q_.front();
        q_.pop_front();
        return true;
    }
    std::size_t size_approx() const {
        std::lock_guard lock(m_);
        return q_.size();
    }
    std::size_t capacity() const { return cap_; }

private:
    mutable std::mutex m_;
    std::deque<T> q_;
    std::size_t cap_;
};

/// 'A' parses, 'M' is malformed, everything else is unsupported.
struct FakeParser {
    mt::ParseResult parse(const mt::RawMessage& m, mt::Event& e) {
        const char type = static_cast<char>(m.bytes[0]);
        if (type == 'M') return mt::ParseResult::malformed;
        if (type != 'A') return mt::ParseResult::unsupported;
        e.msg_info = mt::AddOrder{};  /// fake parser only parses 'A'
        e.exchange_ts_ns = m.exchange_ts_ns;
        return mt::ParseResult::ok;
    }
};

struct RecordingMonitor {
    struct Seen {
        mt::Event ev;
        mt::Nanos t4;
    };
    std::vector<Seen> seen;
    mt::Nanos busy_ns = 0;  ///< Simulated per-event work, to make the consumer slow.

    void on_event(const mt::Event& e, mt::Nanos t4, std::size_t) {
        seen.push_back({e, t4});
        const mt::Nanos until = mt::now_ns() + busy_ns;
        while (mt::now_ns() < until) {
        }
    }
};

std::vector<std::byte> stream(int n_add, int n_other, int n_bad) {
    ItchStreamBuilder b;
    std::uint64_t ts = 1;
    for (int i = 0; i < n_other; ++i) b.message('S', ts++);
    for (int i = 0; i < n_bad; ++i) b.message('M', ts++);
    for (int i = 0; i < n_add; ++i) b.message('A', ts++);
    return b.bytes();
}

mt::FeedConfig unpaced() {
    mt::FeedConfig c;
    c.unpaced = true;
    return c;
}

}  // namespace

static_assert(mt::EventQueue<TestQueue<mt::Event>, mt::Event>);
static_assert(mt::MessageParser<FakeParser>);
static_assert(mt::EventSink<RecordingMonitor>);

// Each thread's counters own whole cache lines, so the threads don't slow each other down.
static_assert(sizeof(mt::ProducerStats) % mt::kThreadAlign == 0);
static_assert(sizeof(mt::ConsumerStats) % mt::kThreadAlign == 0);
static_assert(offsetof(mt::PipelineResult, consumer) % mt::kThreadAlign == 0);
static_assert(sizeof(mt::CacheIsolated<char>) == mt::kThreadAlign);

TEST(Pipeline, DeliversEverySupportedEventInOrderWithOrderedTimestamps) {
    const auto data = stream(5000, 7, 3);
    mt::FeedSimulator feed(data, unpaced());
    FakeParser parser;
    TestQueue<mt::Event> queue(64);
    RecordingMonitor monitor;

    const auto r = mt::run_pipeline(feed, parser, queue, monitor);

    EXPECT_EQ(r.producer.published, 5000u);
    EXPECT_EQ(r.producer.unsupported, 7u);
    EXPECT_EQ(r.producer.malformed, 3u);
    EXPECT_EQ(r.producer.dropped, 0u);
    EXPECT_EQ(r.consumer.consumed, 5000u);
    ASSERT_EQ(monitor.seen.size(), 5000u);
    for (std::size_t i = 0; i < monitor.seen.size(); ++i) {
        const auto& [e, t4] = monitor.seen[i];
        ASSERT_EQ(e.seq, i);
        ASSERT_LE(e.t0, e.t1);
        ASSERT_LE(e.t1, e.t2);
        ASSERT_LE(e.t2, e.t3);
        ASSERT_LE(e.t3, t4);
    }
}

TEST(Pipeline, SpinPolicyLosesNothingWithATinyQueueAndSlowConsumer) {
    const auto data = stream(500, 0, 0);
    mt::FeedSimulator feed(data, unpaced());
    FakeParser parser;
    TestQueue<mt::Event> queue(2);
    RecordingMonitor monitor;
    monitor.busy_ns = 2'000;

    const auto r = mt::run_pipeline(feed, parser, queue, monitor);
    EXPECT_EQ(r.consumer.consumed, 500u);
    EXPECT_EQ(r.producer.dropped, 0u);
    EXPECT_GT(r.producer.queue_full, 0u);
}

TEST(Pipeline, DropPolicyDropsWhenFullAndAccountsForEveryEvent) {
    const auto data = stream(2000, 0, 0);
    mt::FeedSimulator feed(data, unpaced());
    FakeParser parser;
    TestQueue<mt::Event> queue(2);
    RecordingMonitor monitor;
    monitor.busy_ns = 5'000;

    mt::PipelineConfig cfg;
    cfg.full_policy = mt::FullPolicy::drop;
    const auto r = mt::run_pipeline(feed, parser, queue, monitor, cfg);

    EXPECT_GT(r.producer.dropped, 0u);
    EXPECT_EQ(r.producer.published + r.producer.dropped, 2000u);
    EXPECT_EQ(r.consumer.consumed, r.producer.published);

    // Every event gets a seq, dropped or not, so drops show up as gaps between consumed events.
    // Drops after the last consumed event leave no gap; that is why the producer counts drops too.
    ASSERT_FALSE(monitor.seen.empty());
    for (std::size_t i = 1; i < monitor.seen.size(); ++i) {
        ASSERT_LT(monitor.seen[i - 1].ev.seq, monitor.seen[i].ev.seq);
    }
    const std::uint64_t gaps = monitor.seen.back().ev.seq + 1 - monitor.seen.size();
    EXPECT_LE(gaps, r.producer.dropped);
}

TEST(Pipeline, ConsumerWorkSlowsTheConsumerAndFillsTheQueue) {
    const auto data = stream(500, 0, 0);
    mt::FeedSimulator feed(data, unpaced());
    FakeParser parser;
    TestQueue<mt::Event> queue(4);
    RecordingMonitor monitor;

    mt::PipelineConfig cfg;
    cfg.consumer_work_ns = 5'000;
    const auto r = mt::run_pipeline(feed, parser, queue, monitor, cfg);

    EXPECT_EQ(r.consumer.consumed, 500u);
    EXPECT_GT(r.producer.queue_full, 0u);
    // Work happens after each event's T4, so 499 gaps lie between the first and last T4.
    EXPECT_GE(monitor.seen.back().t4 - monitor.seen.front().t4, 499 * cfg.consumer_work_ns);
}

TEST(Pipeline, EmptyFeedTerminates) {
    std::vector<std::byte> empty;
    mt::FeedSimulator feed(empty, unpaced());
    FakeParser parser;
    TestQueue<mt::Event> queue(8);
    RecordingMonitor monitor;
    const auto r = mt::run_pipeline(feed, parser, queue, monitor);
    EXPECT_EQ(r.consumer.consumed, 0u);
}

TEST(Report, PrintsAllStagesAndWritesCsvHeaderOnce) {
    mt::RunResult r;
    r.info.label = "unit";
    r.info.queue = "spsc";
    r.info.capacity = 8;
    r.info.speed = "max";
    r.monitor.end_to_end.count = 3;
    r.monitor.end_to_end.p99 = 1234;
    r.pipeline.consumer.consumed = 3;
    r.feed.first_release_ns = 1'000;
    r.pipeline.consumer.last_t4 = 1'000'001'000;  // 1 s later

    std::ostringstream text;
    mt::print_report(text, r);
    for (const char* s : {"parse", "publish", "queue", "end_to_end", "1234", "unit"}) {
        EXPECT_NE(text.str().find(s), std::string::npos) << s;
    }
    EXPECT_DOUBLE_EQ(r.duration_s(), 1.0);
    EXPECT_DOUBLE_EQ(r.events_per_s(), 3.0);

    const auto path = std::filesystem::temp_directory_path() / "markettick_report_test.csv";
    std::filesystem::remove(path);
    mt::append_summary_csv(path, r);
    mt::append_summary_csv(path, r);
    std::ifstream in(path);
    std::string line;
    std::vector<std::string> lines;
    while (std::getline(in, line)) lines.push_back(line);
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_TRUE(lines[0].starts_with("timestamp,label"));
    // Every row has as many columns as the header.
    const auto commas = [](const std::string& s) { return std::count(s.begin(), s.end(), ','); };
    EXPECT_EQ(commas(lines[1]), commas(lines[0]));
    std::filesystem::remove(path);
}

TEST(Report, WarnsForEachThreadThatWasNotPinned) {
    mt::RunResult r;
    r.info.producer_cpu = 2;
    r.info.consumer_cpu = 3;
    r.pipeline.producer.pinned = true;  // only the consumer failed

    std::ostringstream text;
    mt::print_report(text, r);
    EXPECT_EQ(text.str().find("producer not pinned"), std::string::npos);
    EXPECT_NE(text.str().find("consumer not pinned to CPU 3"), std::string::npos);
}

TEST(Report, WritesSamplesInLongFormat) {
    const std::vector<mt::Nanos> e2e = {10, 20, 30};
    const mt::StageSamples stages[] = {{"end_to_end", e2e}};
    const auto path = std::filesystem::temp_directory_path() / "markettick_samples_test.csv";
    mt::write_samples_csv(path, "unit", stages);
    std::ifstream in(path);
    std::stringstream ss;
    ss << in.rdbuf();
    EXPECT_EQ(
        ss.str(),
        "label,stage,latency_ns\nunit,end_to_end,10\nunit,end_to_end,20\nunit,end_to_end,30\n");
    std::filesystem::remove(path);
}
