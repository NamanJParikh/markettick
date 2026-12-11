// Compile-time and smoke checks on the interfaces between components. These pass against the
// stubs and should keep passing as the real implementations land.

#include <gtest/gtest.h>

#include <type_traits>

#include "markettick/clock.hpp"
#include "markettick/event.hpp"
#include "markettick/itch_parser.hpp"
#include "markettick/latency_monitor.hpp"
#include "markettick/mutex_queue.hpp"
#include "markettick/queue.hpp"
#include "markettick/spsc_ring_buffer.hpp"

namespace mt = markettick;

static_assert(std::is_trivially_copyable_v<mt::Event>);
static_assert(mt::EventQueue<mt::SpscRingBuffer<mt::Event>, mt::Event>);
static_assert(mt::EventQueue<mt::MutexQueue<mt::Event>, mt::Event>);

TEST(Clock, IsMonotonic) {
    const mt::Nanos a = mt::now_ns();
    const mt::Nanos b = mt::now_ns();
    EXPECT_LE(a, b);
}

TEST(Contracts, ComponentsConstruct) {
    mt::SpscRingBuffer<mt::Event> ring(1024);
    mt::MutexQueue<mt::Event> mutex_queue(1024);
    mt::ItchParser parser;
    mt::LatencyMonitor monitor(1000);
    EXPECT_EQ(parser.counters().ok, 0u);
    EXPECT_GE(ring.capacity(), 0u);
    EXPECT_GE(mutex_queue.capacity(), 0u);
    (void)monitor;
}
