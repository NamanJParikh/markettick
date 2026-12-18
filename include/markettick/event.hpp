#pragma once

#include <array>
#include <cstdint>
#include <type_traits>
#include <variant>

#include "markettick/clock.hpp"

namespace markettick {

// ITCH Price(4) type indicates a price with 4 implied decimal places.
// e.g. Price4{123456} == $12.3456
enum class Price4 : std::uint32_t {};

struct NoMessage {
    static constexpr char itch_type_id = '\0';
};

struct SystemEvent {
    static constexpr char itch_type_id = 'S';
    char event_code = 0;  ///< 'O', 'S', 'Q', 'M', 'E', or 'C'
};

struct AddOrder {
    static constexpr char itch_type_id = 'A';
    std::uint64_t order_ref_number = 0;
    char buy_sell = 0;  ///< 'B' for buy, 'S' for sell
    std::uint32_t shares = 0;
    std::array<char, 8> stock{};  ///< Stock symbol is raw ASCII and not null-terminated
    Price4 price{};
};

struct OrderExecuted {
    static constexpr char itch_type_id = 'E';
    std::uint64_t order_ref_number = 0;
    std::uint32_t executed_shares = 0;
    std::uint64_t match_number = 0;
};

struct OrderCancel {
    static constexpr char itch_type_id = 'X';
    std::uint64_t order_ref_number = 0;
    std::uint32_t cancelled_shares = 0;
};

struct OrderDelete {
    static constexpr char itch_type_id = 'D';
    std::uint64_t order_ref_number = 0;
};

/// A decoded market data event: what the parser produces and what travels through the queue.
///
/// Contract (plan.md section 3.4):
///   - fixed size and trivially copyable, so the queue can copy it with no allocation;
///   - no pointers into the input buffer and no heap-owning members.
struct Event {
    // --- Pipeline metadata ----------------------------------------------------------------
    // Assigned by the producer, strictly increasing; used to detect drops.
    std::uint64_t seq = 0;

    // --- Common ITCH header fields ------------------------------------------------------------
    std::uint16_t stock_locate = 0;
    std::uint16_t tracking_number = 0;
    std::uint64_t exchange_ts_ns = 0;  ///< Nanoseconds since midnight (6-byte field in ITCH).

    // --- Decoded payload ----------------------------------------------------------------------
    std::variant<NoMessage, SystemEvent, AddOrder, OrderExecuted, OrderCancel, OrderDelete>
        msg_info{};

    // --- Latency instrumentation (plan.md section 4) ------------------------------------------
    Nanos t0 = 0;  ///< Simulator released the raw message.
    Nanos t1 = 0;  ///< Parsing began.
    Nanos t2 = 0;  ///< Parsing finished.
    Nanos t3 = 0;  ///< Published to the queue.
    // T4 is taken by the consumer when it pops the event, so it is not stored here.
};

static_assert(std::is_trivially_copyable_v<Event>, "Event must be trivially copyable");
static_assert(sizeof(Event) == 96, "Event size changed, re-check cache line alignment");

[[nodiscard]] constexpr char itch_type(const Event& e) noexcept {
    return std::visit([](const auto& m) { return std::decay_t<decltype(m)>::itch_type_id; },
                      e.msg_info);
}

}  // namespace markettick
