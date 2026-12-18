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
    static constexpr std::size_t length = 0;
};

struct SystemEvent {
    static constexpr char itch_type_id = 'S';
    static constexpr std::size_t length = 12;
    char event_code = 0;  ///< 'O', 'S', 'Q', 'M', 'E', or 'C'
};
static_assert(SystemEvent::length == 11 + 1, "System Event Message length is inconsistent");

struct AddOrder {
    static constexpr char itch_type_id = 'A';
    static constexpr std::size_t length = 36;
    std::uint64_t order_ref_number = 0;
    char buy_sell = 0;  ///< 'B' for buy, 'S' for sell
    std::uint32_t shares = 0;
    std::array<char, 8> stock{};  ///< Stock symbol is raw ASCII and not null-terminated
    Price4 price{};
};
static_assert(AddOrder::length == 11 + 8 + 1 + 4 + 8 + 4,
              "Add Order Message length is inconsistent");

struct OrderExecuted {
    static constexpr char itch_type_id = 'E';
    static constexpr std::size_t length = 31;
    std::uint64_t order_ref_number = 0;
    std::uint32_t executed_shares = 0;
    std::uint64_t match_number = 0;
};
static_assert(OrderExecuted::length == 11 + 8 + 4 + 8,
              "Order Executed Message length is inconsistent");

struct OrderCancel {
    static constexpr char itch_type_id = 'X';
    static constexpr std::size_t length = 23;
    std::uint64_t order_ref_number = 0;
    std::uint32_t cancelled_shares = 0;
};
static_assert(OrderCancel::length == 11 + 8 + 4, "Order Cancel Message length is inconsistent");

struct OrderDelete {
    static constexpr char itch_type_id = 'D';
    static constexpr std::size_t length = 19;
    std::uint64_t order_ref_number = 0;
};
static_assert(OrderDelete::length == 11 + 8, "Order Delete Message length is inconsistent");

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
