#include <gtest/gtest.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "itch_stream_builder.hpp"
#include "markettick/feed_simulator.hpp"
#include "markettick/itch_file_tools.hpp"
#include "markettick/itch_framing.hpp"
#include "markettick/mapped_file.hpp"

namespace mt = markettick;
namespace itch = markettick::itch;
using mt::test::ItchStreamBuilder;

namespace {

constexpr std::uint64_t kMs = 1'000'000;
constexpr std::uint64_t k0930 = 34'200ULL * 1'000'000'000ULL;

std::vector<mt::RawMessage> drain(mt::FeedSimulator& feed) {
    std::vector<mt::RawMessage> out;
    mt::RawMessage m;
    while (feed.next(m)) out.push_back(m);
    return out;
}

}  // namespace

// ---------------------------------------------------------------------------- framing

TEST(ItchFraming, ReadsConsecutiveFrames) {
    ItchStreamBuilder b;
    b.message('S', 100, 1).message('A', 200, 25);

    std::size_t offset = 0;
    itch::Frame f;
    ASSERT_EQ(itch::read_frame(b.bytes(), offset, f), itch::FrameStatus::ok);
    EXPECT_EQ(f.body.size(), 12u);
    EXPECT_EQ(static_cast<char>(f.body[0]), 'S');
    EXPECT_EQ(f.timestamp_ns, 100u);
    EXPECT_EQ(f.offset, 0u);

    ASSERT_EQ(itch::read_frame(b.bytes(), offset, f), itch::FrameStatus::ok);
    EXPECT_EQ(f.body.size(), 36u);
    EXPECT_EQ(f.timestamp_ns, 200u);
    EXPECT_EQ(f.offset, 14u);

    EXPECT_EQ(itch::read_frame(b.bytes(), offset, f), itch::FrameStatus::end);
}

TEST(ItchFraming, DetectsTruncatedAndShortFrames) {
    ItchStreamBuilder truncated;
    truncated.message('S', 1).raw({0x00, 0x0c, 'S', 0x00});
    std::size_t offset = 0;
    itch::Frame f;
    ASSERT_EQ(itch::read_frame(truncated.bytes(), offset, f), itch::FrameStatus::ok);
    EXPECT_EQ(itch::read_frame(truncated.bytes(), offset, f), itch::FrameStatus::truncated);

    ItchStreamBuilder short_len;
    short_len.raw({0x00, 0x03, 'S', 0x00, 0x00});
    offset = 0;
    EXPECT_EQ(itch::read_frame(short_len.bytes(), offset, f), itch::FrameStatus::too_short);
}

TEST(ItchFraming, ReadsSixByteTimestamp) {
    const std::uint64_t ts = 0xABCDEF012345ULL;  // uses all 48 bits
    ItchStreamBuilder b;
    b.message('A', ts);
    std::size_t offset = 0;
    itch::Frame f;
    ASSERT_EQ(itch::read_frame(b.bytes(), offset, f), itch::FrameStatus::ok);
    EXPECT_EQ(f.timestamp_ns, ts);
}

TEST(ItchFraming, ParsesAndFormatsTimeOfDay) {
    EXPECT_EQ(itch::parse_time_of_day("09:30"), k0930);
    EXPECT_EQ(itch::parse_time_of_day("09:30:00"), k0930);
    EXPECT_EQ(itch::parse_time_of_day("09:30:00.5"), k0930 + 500 * kMs);
    EXPECT_EQ(itch::parse_time_of_day("09:30:00.000000001"), k0930 + 1);
    EXPECT_FALSE(itch::parse_time_of_day("9"));
    EXPECT_FALSE(itch::parse_time_of_day("25:00"));
    EXPECT_FALSE(itch::parse_time_of_day("09:30:00.1234567890"));
    EXPECT_FALSE(itch::parse_time_of_day("09:3x"));
    EXPECT_EQ(itch::format_time_of_day(k0930 + 1), "09:30:00.000000001");
}

// ---------------------------------------------------------------------------- simulator

TEST(FeedSimulator, ReleasesEveryMessageWithBodyAndTimestamp) {
    ItchStreamBuilder b;
    b.message('S', 10).message('A', 20, 25).message('D', 30, 8);

    mt::FeedConfig cfg;
    cfg.unpaced = true;
    mt::FeedSimulator feed(b.bytes(), cfg);
    const auto msgs = drain(feed);

    ASSERT_EQ(msgs.size(), 3u);
    EXPECT_EQ(static_cast<char>(msgs[1].bytes[0]), 'A');
    EXPECT_EQ(msgs[1].bytes.size(), 36u);
    EXPECT_EQ(msgs[2].exchange_ts_ns, 30u);
    for (std::size_t i = 1; i < msgs.size(); ++i) EXPECT_LE(msgs[i - 1].t0, msgs[i].t0);

    const auto s = feed.stats();
    EXPECT_EQ(s.messages_released, 3u);
    EXPECT_EQ(s.bytes_released, 12u + 36u + 19u);
    EXPECT_EQ(s.framing_errors, 0u);
}

TEST(FeedSimulator, PacesByTimestampsAtRealTime) {
    ItchStreamBuilder b;
    b.message('A', k0930).message('A', k0930 + 2 * kMs).message('A', k0930 + 5 * kMs);

    mt::FeedSimulator feed(b.bytes(), mt::FeedConfig{});
    const auto msgs = drain(feed);
    ASSERT_EQ(msgs.size(), 3u);
    // Lower bounds only: a slow or loaded machine can be late, never early.
    EXPECT_GE(msgs[1].t0 - msgs[0].t0, static_cast<mt::Nanos>(2 * kMs));
    EXPECT_GE(msgs[2].t0 - msgs[0].t0, static_cast<mt::Nanos>(5 * kMs));
    EXPECT_GE(feed.stats().lag_max_ns, 0);
}

TEST(FeedSimulator, SpeedMultiplierCompressesTime) {
    ItchStreamBuilder b;
    b.message('A', k0930).message('A', k0930 + 50 * kMs);

    mt::FeedConfig cfg;
    cfg.speed = 10.0;
    mt::FeedSimulator feed(b.bytes(), cfg);
    const auto msgs = drain(feed);
    ASSERT_EQ(msgs.size(), 2u);
    EXPECT_GE(msgs[1].t0 - msgs[0].t0, static_cast<mt::Nanos>(5 * kMs));
}

TEST(FeedSimulator, MaxGapSkipsLongSilences) {
    ItchStreamBuilder b;
    b.message('A', k0930).message('A', k0930 + 3'600'000 * kMs);  // one hour later

    mt::FeedConfig cfg;
    cfg.max_gap_ns = 1 * kMs;
    mt::FeedSimulator feed(b.bytes(), cfg);
    const auto start = mt::now_ns();
    EXPECT_EQ(drain(feed).size(), 2u);
    EXPECT_LT(mt::now_ns() - start, static_cast<mt::Nanos>(10'000 * kMs));  // far less than 1 h
}

TEST(FeedSimulator, HonoursTimeWindowAndMessageLimit) {
    ItchStreamBuilder b;
    for (std::uint64_t i = 0; i < 10; ++i) b.message('A', 100 * i);  // ts 0, 100, ..., 900

    mt::FeedConfig cfg;
    cfg.unpaced = true;
    cfg.start_ns = 250;
    cfg.end_ns = 700;
    mt::FeedSimulator windowed(b.bytes(), cfg);
    const auto msgs = drain(windowed);
    ASSERT_EQ(msgs.size(), 5u);  // 300..700
    EXPECT_EQ(msgs.front().exchange_ts_ns, 300u);
    EXPECT_EQ(msgs.back().exchange_ts_ns, 700u);
    EXPECT_EQ(windowed.stats().messages_skipped, 3u);
    EXPECT_EQ(windowed.replay_begin_offset(), 3u * 14u);

    cfg.max_messages = 2;
    mt::FeedSimulator limited(b.bytes(), cfg);
    EXPECT_EQ(drain(limited).size(), 2u);
}

TEST(FeedSimulator, StopsAtTruncatedTail) {
    ItchStreamBuilder b;
    b.message('A', 1).message('A', 2).raw({0x00, 0x20, 'A'});

    mt::FeedConfig cfg;
    cfg.unpaced = true;
    mt::FeedSimulator feed(b.bytes(), cfg);
    EXPECT_EQ(drain(feed).size(), 2u);
    EXPECT_EQ(feed.stats().framing_errors, 1u);
}

TEST(FeedSimulator, EmptyInputReleasesNothing) {
    std::vector<std::byte> empty;
    mt::FeedSimulator feed(empty, mt::FeedConfig{});
    mt::RawMessage m;
    EXPECT_FALSE(feed.next(m));
    EXPECT_EQ(feed.stats().framing_errors, 0u);
}

// ---------------------------------------------------------------------------- file tools

TEST(ItchFileTools, SummarizesCountsAndTimeRange) {
    ItchStreamBuilder b;
    b.message('S', 5).message('A', 10).message('A', 20).message('D', 30);
    const auto s = itch::summarize(b.bytes());
    EXPECT_EQ(s.messages, 4u);
    EXPECT_EQ(s.count_by_type['A'], 2u);
    EXPECT_EQ(s.first_ts_ns, 5u);
    EXPECT_EQ(s.last_ts_ns, 30u);
    EXPECT_EQ(s.final_status, itch::FrameStatus::end);
}

TEST(ItchFileTools, SliceKeepsWindowPlusPreambleAndIsValidItch) {
    ItchStreamBuilder b;
    b.message('S', 1).message('R', 2).message('A', 3).message('A', 10).message('D', 11).message('A',
                                                                                                20);

    itch::SliceOptions opt;
    opt.start_ns = 10;
    opt.end_ns = 15;
    std::ostringstream out;
    const auto r = itch::slice(b.bytes(), opt, out);
    EXPECT_EQ(r.kept_before, 2u);  // S and R, not the early A
    EXPECT_EQ(r.messages_written, 4u);

    const std::string sliced = out.str();
    std::vector<std::byte> bytes(sliced.size());
    std::memcpy(bytes.data(), sliced.data(), sliced.size());
    const auto s = itch::summarize(bytes);
    EXPECT_EQ(s.final_status, itch::FrameStatus::end);
    EXPECT_EQ(s.messages, 4u);
    EXPECT_EQ(s.count_by_type['A'], 1u);
    EXPECT_EQ(s.last_ts_ns, 11u);
}

TEST(MappedFile, MapsFileContents) {
    ItchStreamBuilder b;
    b.message('S', 1).message('A', 2);
    const auto path = std::filesystem::temp_directory_path() / "markettick_mapped_file_test.itch";
    {
        std::ofstream f(path, std::ios::binary);
        f.write(reinterpret_cast<const char*>(b.bytes().data()),
                static_cast<std::streamsize>(b.bytes().size()));
    }
    {
        mt::MappedFile file(path);
        ASSERT_EQ(file.bytes().size(), b.bytes().size());
        EXPECT_TRUE(std::equal(file.bytes().begin(), file.bytes().end(), b.bytes().begin()));
        file.prefault(0, file.bytes().size());
        mt::MappedFile moved(std::move(file));
        EXPECT_EQ(moved.bytes().size(), b.bytes().size());
    }
    std::filesystem::remove(path);
}

TEST(MappedFile, ThrowsOnMissingFile) {
    EXPECT_THROW(mt::MappedFile("/nonexistent/markettick.itch"), std::system_error);
}
