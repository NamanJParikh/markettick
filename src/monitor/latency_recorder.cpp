#include "markettick/latency_recorder.hpp"

namespace markettick {

LatencyRecorder::LatencyRecorder(std::size_t capacity)
    : cap_(capacity), dropped_(0), size_(0), buf_(cap_) {}

std::span<Nanos> LatencyRecorder::samples() noexcept { return std::span(buf_).subspan(0, size_); }

std::size_t LatencyRecorder::size() const noexcept { return size_; }

std::size_t LatencyRecorder::capacity() const noexcept { return cap_; }

std::uint64_t LatencyRecorder::dropped() const noexcept { return dropped_; }

}  // namespace markettick
