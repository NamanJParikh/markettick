#include "markettick/platform.hpp"

#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif

namespace markettick {

bool pin_current_thread([[maybe_unused]] int cpu) noexcept {
#if defined(__linux__)
    if (cpu < 0 || cpu >= CPU_SETSIZE) return false;
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    return pthread_setaffinity_np(pthread_self(), sizeof(set), &set) == 0;
#else
    return false;
#endif
}

const char* platform_name() noexcept {
#if defined(__linux__)
    return "linux";
#elif defined(__APPLE__)
    return "macos";
#else
    return "unknown";
#endif
}

}  // namespace markettick
