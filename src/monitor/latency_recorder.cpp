#include "markettick/latency_recorder.hpp"

namespace markettick {

// TODO(naman): implement. Add the data members you need to the header.

LatencyRecorder::LatencyRecorder([[maybe_unused]] std::size_t capacity) {}

bool LatencyRecorder::record([[maybe_unused]] Nanos sample) noexcept { return false; }

std::span<Nanos> LatencyRecorder::samples() noexcept { return {}; }

std::size_t LatencyRecorder::size() const noexcept { return 0; }

std::size_t LatencyRecorder::capacity() const noexcept { return 0; }

std::uint64_t LatencyRecorder::dropped() const noexcept { return 0; }

}  // namespace markettick
