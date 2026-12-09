#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "markettick/clock.hpp"

namespace markettick {

/// Stores latency samples for one measured interval in storage preallocated up front.
/// record() must never allocate; once full, further samples are counted as dropped.
///
/// TODO(naman): implement.
class LatencyRecorder {
public:
    explicit LatencyRecorder(std::size_t capacity);

    /// Hot path. Returns false if the sample was dropped because the recorder is full.
    bool record(Nanos sample) noexcept;

    [[nodiscard]] std::span<Nanos> samples() noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] std::size_t capacity() const noexcept;
    [[nodiscard]] std::uint64_t dropped() const noexcept;
};

}  // namespace markettick
