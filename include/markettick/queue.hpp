#pragma once

#include <concepts>
#include <cstddef>

namespace markettick {

/// What the pipeline needs from a queue. Both SpscRingBuffer and MutexQueue must satisfy this, so
/// the pipeline can be templated on the queue type and experiments can swap them freely.
///
///   try_push: returns false (and leaves the queue unchanged) when the queue is full.
///   try_pop:  returns false when the queue is empty; otherwise moves the front element into out.
///   size_approx: occupancy for statistics; may be stale under concurrency.
template <typename Q, typename T>
concept EventQueue = requires(Q q, const Q cq, const T& in, T& out) {
    { q.try_push(in) } -> std::same_as<bool>;
    { q.try_pop(out) } -> std::same_as<bool>;
    { cq.size_approx() } -> std::convertible_to<std::size_t>;
    { cq.capacity() } -> std::convertible_to<std::size_t>;
};

}  // namespace markettick
