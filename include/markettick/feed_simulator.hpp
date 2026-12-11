#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

#include "markettick/clock.hpp"
#include "markettick/itch_framing.hpp"
#include "markettick/raw_message.hpp"

namespace markettick {

/// How the feed simulator replays a file (plan.md section 3.0).
struct FeedConfig {
    /// Replay speed relative to the original timestamps: 1.0 = real time, 10.0 = ten times faster.
    double speed = 1.0;

    /// Ignore timestamps and release messages as fast as next() is called (`--speed max`).
    bool unpaced = false;

    /// Only replay messages with exchange timestamps in [start_ns, end_ns] (ns since midnight).
    std::uint64_t start_ns = 0;
    std::uint64_t end_ns = std::numeric_limits<std::uint64_t>::max();

    /// Stop after this many released messages.
    std::uint64_t max_messages = std::numeric_limits<std::uint64_t>::max();

    /// Cap on the (unscaled) gap between consecutive messages; longer quiet periods are
    /// shortened to this. 0 = no cap. Useful for skipping pre-market silence at speed 1.
    std::uint64_t max_gap_ns = 0;
};

/// Counters reported at the end of a run.
struct FeedStats {
    std::uint64_t messages_released = 0;
    std::uint64_t bytes_released = 0;    ///< Message bodies, excluding length prefixes.
    std::uint64_t messages_skipped = 0;  ///< Before the time window.
    std::uint64_t framing_errors = 0;    ///< Truncated or invalid frame; replay stops there.

    // Pacing lag = actual release time (T0) - scheduled release time. Paced mode only.
    // High lag means the consumer of next() (the producer thread) can't keep up with the feed.
    Nanos lag_max_ns = 0;
    double lag_mean_ns = 0.0;
    std::uint64_t lag_over_1us = 0;
    std::uint64_t lag_over_10us = 0;

    Nanos first_release_ns = 0;
    Nanos last_release_ns = 0;
};

/// Replays an in-memory ITCH file as if it were a live feed.
///
/// Usage, on the producer thread:
///
///     FeedSimulator feed(file.bytes(), config);
///     RawMessage msg;
///     while (feed.next(msg)) { ... parse msg ... }
///
/// next() busy-waits until the message is due, stamps T0 and returns it. The data must outlive
/// the simulator; RawMessage::bytes points into it.
class FeedSimulator {
public:
    FeedSimulator(std::span<const std::byte> data, const FeedConfig& config);

    /// Byte range that replay will read, for MappedFile::prefault(). Computed at construction.
    [[nodiscard]] std::size_t replay_begin_offset() const noexcept { return begin_offset_; }

    /// Returns false when the replay is over (end of data, end of window, or message limit).
    bool next(RawMessage& out) noexcept;

    [[nodiscard]] FeedStats stats() const noexcept;

private:
    std::span<const std::byte> data_;
    FeedConfig config_;
    std::size_t begin_offset_ = 0;
    std::size_t offset_ = 0;

    bool started_ = false;
    bool done_ = false;
    Nanos replay_start_ns_ = 0;     ///< Wall-clock time the first message was released.
    std::uint64_t prev_ts_ns_ = 0;  ///< Exchange timestamp of the previous message.
    std::uint64_t virtual_ns_ = 0;  ///< Unscaled replay time since the first message (gaps capped).

    FeedStats stats_;
    double lag_sum_ns_ = 0.0;
};

}  // namespace markettick
