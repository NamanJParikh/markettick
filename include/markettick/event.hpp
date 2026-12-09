#pragma once

#include <cstdint>
#include <type_traits>

#include "markettick/clock.hpp"

namespace markettick {

/// A decoded market data event: what the parser produces and what travels through the queue.
///
/// Contract (plan.md section 3.4):
///   - fixed size and trivially copyable, so the queue can copy it with no allocation;
///   - no pointers into the input buffer and no heap-owning members.
struct Event {
    // --- Pipeline metadata ----------------------------------------------------------------
    std::uint64_t seq =
        0;  ///< Assigned by the producer, strictly increasing; used to detect drops.

    // --- Common ITCH header fields ------------------------------------------------------------
    char msg_type = 0;  ///< ITCH message type, e.g. 'A', 'D', 'E', 'X', 'S'.
    std::uint16_t stock_locate = 0;
    std::uint16_t tracking_number = 0;
    std::uint64_t exchange_ts_ns = 0;  ///< Nanoseconds since midnight (6-byte field in ITCH).

    // --- Decoded payload ----------------------------------------------------------------------
    // TODO(naman): add the decoded fields for the supported message types (plan.md section 3.1).
    // Things to decide: one flat struct vs a union of per-type structs vs std::variant, how to
    // represent prices (ITCH Price(4) is a fixed-point integer with 4 implied decimals), and how
    // the Event's size and alignment affect queue throughput (one cache line? two?).

    // --- Latency instrumentation (plan.md section 4) ------------------------------------------
    Nanos t0 = 0;  ///< Simulator released the raw message.
    Nanos t1 = 0;  ///< Parsing began.
    Nanos t2 = 0;  ///< Parsing finished.
    Nanos t3 = 0;  ///< Published to the queue.
    // T4 is taken by the consumer when it pops the event, so it is not stored here.
};

static_assert(std::is_trivially_copyable_v<Event>, "Event must be trivially copyable");

}  // namespace markettick
