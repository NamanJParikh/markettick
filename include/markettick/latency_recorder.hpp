#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "markettick/clock.hpp"

namespace markettick {

/// Stores latency samples for one measured interval in storage preallocated up front.
/// record() must never allocate; once full, further samples are counted as dropped.
class LatencyRecorder {
private:
    std::size_t cap_;
    std::uint64_t dropped_;
    std::size_t size_;
    std::vector<Nanos> buf_;

public:
    explicit LatencyRecorder(std::size_t capacity);

    /// Hot path. Returns false if the sample was dropped because the recorder is full.
    bool record(Nanos sample) noexcept {
        if (size_ == cap_) {
            dropped_++;
            return false;
        }
        buf_[size_] = sample;
        size_++;
        return true;
    }

    [[nodiscard]] std::span<Nanos> samples() noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] std::size_t capacity() const noexcept;
    [[nodiscard]] std::uint64_t dropped() const noexcept;
};

}  // namespace markettick
