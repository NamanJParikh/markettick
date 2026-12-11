#include "markettick/feed_simulator.hpp"

#include <algorithm>

#if defined(__x86_64__) || defined(__i386__)
#include <immintrin.h>
#endif

namespace markettick {

namespace {

/// Hint to the CPU that we are spinning, which saves power and frees resources for a sibling
/// hyperthread without giving up the core the way a sleep would.
inline void cpu_relax() noexcept {
#if defined(__x86_64__) || defined(__i386__)
    _mm_pause();
#elif defined(__aarch64__)
    asm volatile("yield" ::: "memory");
#endif
}

}  // namespace

FeedSimulator::FeedSimulator(std::span<const std::byte> data, const FeedConfig& config)
    : data_(data), config_(config) {
    if (config_.speed <= 0.0) config_.unpaced = true;

    // Skip quickly (no pacing) to the first message inside the time window.
    std::size_t offset = 0;
    itch::Frame frame;
    while (true) {
        const std::size_t before = offset;
        const auto status = itch::read_frame(data_, offset, frame);
        if (status != itch::FrameStatus::ok) {
            if (status != itch::FrameStatus::end) ++stats_.framing_errors;
            begin_offset_ = before;
            done_ = true;
            break;
        }
        if (frame.timestamp_ns >= config_.start_ns) {
            begin_offset_ = before;
            break;
        }
        ++stats_.messages_skipped;
    }
    offset_ = begin_offset_;
}

bool FeedSimulator::next(RawMessage& out) noexcept {
    if (done_ || stats_.messages_released >= config_.max_messages) return false;

    itch::Frame frame;
    const auto status = itch::read_frame(data_, offset_, frame);
    if (status != itch::FrameStatus::ok) {
        if (status != itch::FrameStatus::end) ++stats_.framing_errors;
        done_ = true;
        return false;
    }
    if (frame.timestamp_ns > config_.end_ns) {
        done_ = true;
        return false;
    }

    Nanos t0 = 0;
    if (!started_) {
        // The first message defines time zero of the replay and is released immediately.
        started_ = true;
        prev_ts_ns_ = frame.timestamp_ns;
        t0 = now_ns();
        replay_start_ns_ = t0;
        stats_.first_release_ns = t0;
    } else if (config_.unpaced) {
        t0 = now_ns();
    } else {
        // Advance virtual time by the gap to this message (capped), then wait until it is due.
        // Timestamps should be non-decreasing; if one goes backwards, release it immediately.
        std::uint64_t gap = frame.timestamp_ns > prev_ts_ns_ ? frame.timestamp_ns - prev_ts_ns_ : 0;
        if (config_.max_gap_ns != 0) gap = std::min(gap, config_.max_gap_ns);
        virtual_ns_ += gap;
        prev_ts_ns_ = std::max(prev_ts_ns_, frame.timestamp_ns);

        const auto offset_ns = static_cast<Nanos>(static_cast<double>(virtual_ns_) / config_.speed);
        const Nanos scheduled = replay_start_ns_ + offset_ns;

        t0 = now_ns();
        while (t0 < scheduled) {
            cpu_relax();
            t0 = now_ns();
        }

        const Nanos lag = t0 - scheduled;
        lag_sum_ns_ += static_cast<double>(lag);
        stats_.lag_max_ns = std::max(stats_.lag_max_ns, lag);
        if (lag > 1'000) ++stats_.lag_over_1us;
        if (lag > 10'000) ++stats_.lag_over_10us;
    }

    out.bytes = frame.body;
    out.exchange_ts_ns = frame.timestamp_ns;
    out.t0 = t0;

    ++stats_.messages_released;
    stats_.bytes_released += frame.body.size();
    stats_.last_release_ns = t0;
    return true;
}

FeedStats FeedSimulator::stats() const noexcept {
    FeedStats s = stats_;
    // The first message is never late, so it is excluded from the mean.
    if (!config_.unpaced && s.messages_released > 1) {
        s.lag_mean_ns = lag_sum_ns_ / static_cast<double>(s.messages_released - 1);
    }
    return s;
}

}  // namespace markettick
