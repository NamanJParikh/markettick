#pragma once

#include <atomic>
#include <bit>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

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
template <typename T, bool PadIndices = true>
class SpscRingBuffer {
public:
    explicit SpscRingBuffer(std::size_t capacity)
        : capacity_(checked_capacity(capacity)),
          mask_(capacity_ - 1),
          buf_(std::make_unique<T[]>(capacity_)) {}

    SpscRingBuffer(const SpscRingBuffer&) = delete;
    SpscRingBuffer& operator=(const SpscRingBuffer&) = delete;

    /// Producer thread only.
    bool try_push(const T& value) {
        /// read after consumer thread writes it, so acquire
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        /// only written by this thread, so relaxed is fine
        const std::size_t head = head_.load(std::memory_order_relaxed);

        if (head - tail == capacity_) {
            return false;
        }

        /// protected by above acquire and below release
        buf_[head & mask_] = value;
        /// release to consumer
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    /// Consumer thread only.
    bool try_pop(T& out) {
        /// only written by this thread, so relaxed is fine
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        /// read after producer thread writes it, so acquire
        const std::size_t head = head_.load(std::memory_order_acquire);

        if (head == tail) {
            return false;
        }

        /// protected by above acquire and below release
        out = std::move(buf_[tail & mask_]);
        /// release to producer
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    [[nodiscard]] std::size_t size_approx() const {
        /// only need to read, use relaxed
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t head = head_.load(std::memory_order_relaxed);
        /// if tail gets moved past head in between the loads, just say 0
        return head >= tail ? head - tail : 0;
    }
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }

private:
    const std::size_t capacity_;
    const std::size_t mask_;  ///< & mask_ works the same as % capacity_
    std::unique_ptr<T[]> buf_;
    /// Using monotonic indices, always uphold invariants:
    /// head_ >= tail_, head_ - tail_ <= capacity_
    /// Thread safety: only producer writes head_, only consumer writes tail_
    /// Aligning to 128 instead of 64 for Apple M-series cache line and x86 adjacent-line prefetch
    static constexpr std::size_t index_pad = PadIndices ? 128 : alignof(std::atomic<std::size_t>);
    alignas(index_pad) std::atomic<std::size_t> head_ = 0;
    alignas(index_pad) std::atomic<std::size_t> tail_ = 0;

    static std::size_t checked_capacity(std::size_t capacity) {
        if (!std::has_single_bit(capacity)) {
            throw std::invalid_argument("SpscRingBuffer capacity must be a power of two");
        }
        return capacity;
    }
};

}  // namespace markettick
