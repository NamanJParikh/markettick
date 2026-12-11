#pragma once

namespace markettick {

/// Pins the calling thread to one CPU core (experiment 6). Linux only: on macOS thread affinity
/// is at most a hint, so this does nothing and returns false. Returns true on success.
bool pin_current_thread(int cpu) noexcept;

/// Short human-readable description of the platform, for reports.
const char* platform_name() noexcept;

}  // namespace markettick
