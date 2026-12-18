#pragma once

#include <bit>
#include <cstddef>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace markettick {

/// Baseline for experiment 1: a bounded queue protected by a std::mutex, with the same interface
/// as SpscRingBuffer. Keep it straightforward; it exists to be compared against.
template <typename T>
class MutexQueue {
public:
    explicit MutexQueue(std::size_t capacity)
        : capacity_(checked_capacity(capacity)),
          mask_(capacity_ - 1),
          buf_(std::make_unique<T[]>(capacity_)) {}

    MutexQueue(const MutexQueue&) = delete;
    MutexQueue& operator=(const MutexQueue&) = delete;

    bool try_push(const T& value) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (head_ - tail_ == capacity_) {
            return false;
        }
        buf_[head_ & mask_] = value;
        ++head_;
        return true;
    }
    bool try_pop(T& out) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (head_ == tail_) {
            return false;
        }
        out = std::move(buf_[tail_ & mask_]);
        ++tail_;
        return true;
    }

    [[nodiscard]] std::size_t size_approx() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return head_ - tail_;
    }
    [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }

private:
    const std::size_t capacity_;
    const std::size_t mask_;  ///< & mask_ works the same as % capacity_
    std::unique_ptr<T[]> buf_;
    /// Using monotonic indices, always uphold invariants:
    /// head_ >= tail_, head_ - tail_ <= capacity_
    std::size_t head_ = 0, tail_ = 0;
    mutable std::mutex mtx_;

    static std::size_t checked_capacity(std::size_t capacity) {
        if (!std::has_single_bit(capacity)) {
            throw std::invalid_argument("MutexQueue capacity must be a power of two");
        }
        return capacity;
    }
};

}  // namespace markettick
