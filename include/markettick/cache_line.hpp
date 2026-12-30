#pragma once

#include <cstddef>

namespace markettick {

/// Spacing that keeps state written by one thread off cache lines used by the other. 128 rather
/// than 64 for Apple M-series cache lines and x86 adjacent-line prefetch, as in SpscRingBuffer.
inline constexpr std::size_t kThreadAlign = 128;

/// Gives `value` cache lines of its own. Unlike `alignas` on a variable, this also pads the end
/// (sizeof is a multiple of the alignment), so nothing else can be placed on the last line.
template <typename T>
struct alignas(kThreadAlign) CacheIsolated {
    T value;
};

}  // namespace markettick
