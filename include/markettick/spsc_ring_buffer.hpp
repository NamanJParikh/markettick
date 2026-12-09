#pragma once

#include <cstddef>

namespace markettick {

/// Bounded, preallocated single-producer / single-consumer ring buffer.
///
/// Requirements (plan.md section 3.2):
///   - capacity fixed at construction (power of two), storage allocated once;
///   - exactly one thread calls try_push and exactly one other thread calls try_pop;
///   - atomic head/tail indices with acquire/release ordering;
///   - producer and consumer indices on separate cache lines (and a way to turn that off for
///     the false-sharing experiment);
///   - no allocation in try_push / try_pop;
///   - correct construction and destruction of T, including elements left in the queue.
///
/// TODO(naman): implement. The stubs below compile and satisfy EventQueue but do nothing.
template <typename T>
class SpscRingBuffer {
public:
    explicit SpscRingBuffer([[maybe_unused]] std::size_t capacity) {}

    SpscRingBuffer(const SpscRingBuffer&) = delete;
    SpscRingBuffer& operator=(const SpscRingBuffer&) = delete;

    /// Producer thread only.
    bool try_push([[maybe_unused]] const T& value) { return false; }

    /// Consumer thread only.
    bool try_pop([[maybe_unused]] T& out) { return false; }

    [[nodiscard]] std::size_t size_approx() const { return 0; }
    [[nodiscard]] std::size_t capacity() const { return 0; }
};

}  // namespace markettick
