#pragma once

#include <cstddef>

namespace markettick {

/// Baseline for experiment 1: a bounded queue protected by a std::mutex, with the same interface
/// as SpscRingBuffer. Keep it straightforward; it exists to be compared against.
///
/// TODO(naman): implement (for example, a preallocated circular array plus one mutex).
template <typename T>
class MutexQueue {
public:
    explicit MutexQueue([[maybe_unused]] std::size_t capacity) {}

    MutexQueue(const MutexQueue&) = delete;
    MutexQueue& operator=(const MutexQueue&) = delete;

    bool try_push([[maybe_unused]] const T& value) { return false; }
    bool try_pop([[maybe_unused]] T& out) { return false; }

    [[nodiscard]] std::size_t size_approx() const { return 0; }
    [[nodiscard]] std::size_t capacity() const { return 0; }
};

}  // namespace markettick
