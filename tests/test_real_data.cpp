// Checks the feed simulator and file tools against a real NASDAQ ITCH 5.0 file.
//
// Skipped unless MARKETTICK_ITCH_FILE points at a decompressed ITCH file, so CI (which has no
// data) skips it. Run it with scripts/check_real_data.sh, or directly:
//
//   MARKETTICK_ITCH_FILE=data/07302019.NASDAQ_ITCH50 ./build/asan/tests/test_real_data
//
// The DISABLED_ tests at the bottom exercise the hand-implemented components on real data; enable
// them as the parser, queues and monitor are implemented.
//
// Optional: MARKETTICK_ITCH_START / MARKETTICK_ITCH_END (HH:MM[:SS]) choose the replay window used
// by the slice and replay checks; default 09:30 to 09:31.

#include <gtest/gtest.h>

#include <cstdlib>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "markettick/feed_simulator.hpp"
#include "markettick/itch_file_tools.hpp"
#include "markettick/itch_framing.hpp"
#include "markettick/itch_parser.hpp"
#include "markettick/latency_monitor.hpp"
#include "markettick/mapped_file.hpp"
#include "markettick/mutex_queue.hpp"
#include "markettick/pipeline.hpp"
#include "markettick/spsc_ring_buffer.hpp"

namespace mt = markettick;
namespace itch = markettick::itch;

namespace {

// Every message type defined by Nasdaq TotalView-ITCH 5.0.
constexpr std::string_view kItch50Types = "SRHYLVWKJhAFECXDUPQBINO";

std::optional<mt::MappedFile> g_file;
std::uint64_t g_start = 0;
std::uint64_t g_end = 0;

std::uint64_t env_time(const char* name, const char* fallback) {
    const char* v = std::getenv(name);
    auto t = itch::parse_time_of_day(v != nullptr ? v : fallback);
    if (!t) throw std::invalid_argument(std::string("bad time in ") + name);
    return *t;
}

/// FNV-1a over every released message body, to compare two replays byte for byte.
struct Digest {
    std::uint64_t h = 1469598103934665603ULL;
    std::uint64_t messages = 0;
    void add(std::span<const std::byte> b) {
        for (std::byte x : b) {
            h ^= std::to_integer<std::uint64_t>(x);
            h *= 1099511628211ULL;
        }
        ++messages;
    }
};

Digest replay_digest(std::span<const std::byte> data, std::uint64_t start, std::uint64_t end) {
    mt::FeedConfig cfg;
    cfg.unpaced = true;
    cfg.start_ns = start;
    cfg.end_ns = end;
    mt::FeedSimulator feed(data, cfg);
    Digest d;
    mt::RawMessage m;
    while (feed.next(m)) d.add(m.bytes);
    EXPECT_EQ(feed.stats().framing_errors, 0u);
    return d;
}

class RealData : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        const char* path = std::getenv("MARKETTICK_ITCH_FILE");
        if (path == nullptr || *path == '\0') return;
        g_file.emplace(path);
        g_start = env_time("MARKETTICK_ITCH_START", "09:30");
        g_end = env_time("MARKETTICK_ITCH_END", "09:31");
        std::cerr << "[ real data ] " << path << " (" << g_file->bytes().size() / 1'000'000
                  << " MB), window " << itch::format_time_of_day(g_start) << " - "
                  << itch::format_time_of_day(g_end) << "\n";
    }
    static void TearDownTestSuite() { g_file.reset(); }

    void SetUp() override {
        if (!g_file) GTEST_SKIP() << "set MARKETTICK_ITCH_FILE to run real-data checks";
    }
};

}  // namespace

TEST_F(RealData, WholeFileFramesCleanlyWithKnownTypesInTimeOrder) {
    const auto s = itch::summarize(g_file->bytes());

    EXPECT_EQ(s.final_status, itch::FrameStatus::end)
        << "bad frame at offset " << s.final_offset << ": is the file fully decompressed?";
    EXPECT_EQ(s.final_offset, g_file->bytes().size());
    EXPECT_GT(s.messages, 0u);
    EXPECT_EQ(s.out_of_order, 0u) << "timestamps should never go backwards";

    std::uint64_t unknown = 0;
    for (int t = 0; t < 256; ++t) {
        if (s.count_by_type[static_cast<std::size_t>(t)] != 0 &&
            kItch50Types.find(static_cast<char>(t)) == std::string_view::npos) {
            unknown += s.count_by_type[static_cast<std::size_t>(t)];
            ADD_FAILURE() << "unknown message type 0x" << std::hex << t;
        }
    }
    EXPECT_EQ(unknown, 0u);
    // A full trading day has system events, a stock directory, and order flow.
    EXPECT_GT(s.count_by_type['S'], 0u);
    EXPECT_GT(s.count_by_type['R'], 0u);
    EXPECT_GT(s.count_by_type['A'], 0u);

    std::cerr << "[ real data ] " << s.messages << " messages, "
              << itch::format_time_of_day(s.first_ts_ns) << " to "
              << itch::format_time_of_day(s.last_ts_ns) << "\n";
}

TEST_F(RealData, SimulatorReleasesExactlyTheWindowInOrder) {
    mt::FeedConfig cfg;
    cfg.unpaced = true;
    cfg.start_ns = g_start;
    cfg.end_ns = g_end;
    mt::FeedSimulator feed(g_file->bytes(), cfg);

    std::uint64_t prev_ts = 0;
    std::uint64_t n = 0;
    mt::RawMessage m;
    while (feed.next(m)) {
        ASSERT_GE(m.exchange_ts_ns, g_start);
        ASSERT_LE(m.exchange_ts_ns, g_end);
        ASSERT_GE(m.exchange_ts_ns, prev_ts);
        ASSERT_NE(kItch50Types.find(static_cast<char>(m.bytes[0])), std::string_view::npos);
        prev_ts = m.exchange_ts_ns;
        ++n;
    }
    EXPECT_GT(n, 0u) << "no messages in the window";
    EXPECT_EQ(feed.stats().framing_errors, 0u);
    EXPECT_EQ(feed.stats().messages_released, n);
    std::cerr << "[ real data ] window holds " << n << " messages ("
              << feed.stats().messages_skipped << " before it)\n";
}

TEST_F(RealData, SliceIsValidAndReplaysIdentically) {
    itch::SliceOptions opt;
    opt.start_ns = g_start;
    opt.end_ns = g_end;
    std::ostringstream out;
    const auto r = itch::slice(g_file->bytes(), opt, out);

    const std::string sliced = out.str();
    const std::span<const std::byte> bytes(reinterpret_cast<const std::byte*>(sliced.data()),
                                           sliced.size());
    const auto s = itch::summarize(bytes);
    EXPECT_EQ(s.final_status, itch::FrameStatus::end);
    EXPECT_EQ(s.messages, r.messages_written);
    EXPECT_EQ(s.out_of_order, 0u);
    EXPECT_GT(r.kept_before, 0u) << "slice should keep S/R messages from before the window";

    // Replaying the window from the slice gives the same bytes as from the original file.
    const Digest original = replay_digest(g_file->bytes(), g_start, g_end);
    const Digest from_slice = replay_digest(bytes, g_start, g_end);
    EXPECT_EQ(from_slice.messages, original.messages);
    EXPECT_EQ(from_slice.h, original.h);
}

TEST_F(RealData, PacedReplayRunsAndReportsLag) {
    mt::FeedConfig cfg;
    cfg.start_ns = g_start;
    cfg.end_ns = g_end;
    cfg.max_messages = 200'000;  // keeps the test short; lag numbers are informational
    cfg.max_gap_ns = 1'000'000;
    mt::FeedSimulator feed(g_file->bytes(), cfg);
    g_file->prefault(feed.replay_begin_offset(),
                     g_file->bytes().size() - feed.replay_begin_offset());

    mt::RawMessage m;
    std::uint64_t n = 0;
    while (feed.next(m)) ++n;

    const auto s = feed.stats();
    EXPECT_EQ(s.framing_errors, 0u);
    EXPECT_EQ(s.messages_released, n);
    EXPECT_GE(s.lag_max_ns, 0);
    std::cerr << "[ real data ] paced 1x: " << n << " messages in "
              << static_cast<double>(s.last_release_ns - s.first_release_ns) / 1e9
              << " s, pacing lag mean " << s.lag_mean_ns << " ns, max " << s.lag_max_ns
              << " ns, >10us " << s.lag_over_10us << "\n";
}

// ----------------------------------------------------------------- core components on real data

TEST_F(RealData, DISABLED_ParserHandlesEveryMessageInTheWindow) {
    mt::FeedConfig cfg;
    cfg.unpaced = true;
    cfg.start_ns = g_start;
    cfg.end_ns = g_end;
    mt::FeedSimulator feed(g_file->bytes(), cfg);

    mt::ItchParser parser;
    mt::RawMessage m;
    std::uint64_t n = 0;
    while (feed.next(m)) {
        mt::Event ev;
        const auto r = parser.parse(m, ev);
        ASSERT_NE(r, mt::ParseResult::malformed)
            << "message " << n << " type '" << static_cast<char>(m.bytes[0]) << "' length "
            << m.bytes.size() << " at " << itch::format_time_of_day(m.exchange_ts_ns);
        if (r == mt::ParseResult::ok) {
            ASSERT_EQ(mt::itch_type(ev), static_cast<char>(m.bytes[0]));
            ASSERT_EQ(ev.exchange_ts_ns, m.exchange_ts_ns);
        }
        ++n;
    }
    const auto& c = parser.counters();
    EXPECT_EQ(c.ok + c.unsupported, n);
    EXPECT_GT(c.ok, 0u) << "no supported messages parsed";
    std::cerr << "[ real data ] parser: " << c.ok << " ok, " << c.unsupported << " unsupported\n";
}

template <typename Q>
void run_real_pipeline() {
    mt::FeedConfig cfg;
    cfg.unpaced = true;
    cfg.start_ns = g_start;
    cfg.end_ns = g_end;
    mt::FeedSimulator feed(g_file->bytes(), cfg);

    mt::ItchParser parser;
    Q queue(4096);
    mt::LatencyMonitor monitor(1'000'000);  // samples beyond this are counted as dropped
    const auto r = mt::run_pipeline(feed, parser, queue, monitor);
    const auto report = monitor.finish();

    EXPECT_GT(r.producer.published, 0u);
    EXPECT_EQ(r.producer.malformed, 0u);
    EXPECT_EQ(r.consumer.consumed, r.producer.published);
    EXPECT_EQ(report.events_processed, r.consumer.consumed);
    EXPECT_EQ(report.events_missing, 0u);
    EXPECT_GT(report.end_to_end.count, 0u);
    EXPECT_LE(report.end_to_end.min, report.end_to_end.p50);
    EXPECT_LE(report.end_to_end.p50, report.end_to_end.p99);
    EXPECT_LE(report.end_to_end.p99, report.end_to_end.max);
    std::cerr << "[ real data ] pipeline: " << r.consumer.consumed << " events, e2e p50 "
              << report.end_to_end.p50 << " ns, p99 " << report.end_to_end.p99 << " ns\n";
}

TEST_F(RealData, DISABLED_FullPipelineWithSpscRingBuffer) {
    run_real_pipeline<mt::SpscRingBuffer<mt::Event>>();
}

TEST_F(RealData, DISABLED_FullPipelineWithMutexQueue) {
    run_real_pipeline<mt::MutexQueue<mt::Event>>();
}
