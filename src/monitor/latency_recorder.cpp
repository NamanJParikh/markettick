#include "markettick/latency_recorder.hpp"

namespace markettick {

LatencyRecorder::LatencyRecorder(std::size_t capacity) : dropped_(0), size_(0), buf_(capacity) {}

std::span<const Nanos> LatencyRecorder::samples() const noexcept {
    return std::span(buf_).subspan(0, size_);
}

std::size_t LatencyRecorder::size() const noexcept { return size_; }

std::size_t LatencyRecorder::capacity() const noexcept { return buf_.size(); }

std::uint64_t LatencyRecorder::dropped() const noexcept { return dropped_; }

}  // namespace markettick
