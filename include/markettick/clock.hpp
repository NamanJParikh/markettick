#pragma once

#include <chrono>
#include <cstdint>

namespace markettick {

/// All pipeline timestamps (T0..T4) are nanoseconds on this monotonic clock, stored as int64.
/// Plain integers keep Event trivially copyable and make interval math cheap.
using Clock = std::chrono::steady_clock;
using Nanos = std::int64_t;

[[nodiscard]] inline Nanos now_ns() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch())
        .count();
}

}  // namespace markettick
