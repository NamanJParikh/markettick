#include "markettick/itch_parser.hpp"

#include <bit>
#include <cstring>

namespace markettick {

/****************** Byte to Data Helpers *******************/

template <class Alpha>
[[nodiscard]] static Alpha read_alpha(const std::span<const std::byte, sizeof(Alpha)> b) noexcept {
    Alpha a;
    std::memcpy(&a, b.data(), sizeof(a));
    return a;
}

template <std::unsigned_integral Int>
[[nodiscard]] static Int read_int(const std::span<const std::byte, sizeof(Int)> b) noexcept {
    Int raw;
    std::memcpy(&raw, b.data(), sizeof(raw));
    // ITCH integers are big endian, so swap if machine is little endian
    if constexpr (std::endian::native == std::endian::little) {
        if constexpr (sizeof(Int) == 2) {
            return __builtin_bswap16(raw);
        } else if constexpr (sizeof(Int) == 4) {
            return __builtin_bswap32(raw);
        } else if constexpr (sizeof(Int) == 8) {
            return __builtin_bswap64(raw);
        }
    }
    return raw;
}

[[nodiscard]] static Price4 read_price4(const std::span<const std::byte, 4> p) noexcept {
    return Price4{read_int<std::uint32_t>(p)};
}

/****************** Message Parsing Handlers *******************/

static void parse_header(const RawMessage& msg, Event& e) noexcept {
    e.stock_locate = read_int<decltype(e.stock_locate)>(msg.bytes.subspan<1, 2>());
    e.tracking_number = read_int<decltype(e.tracking_number)>(msg.bytes.subspan<3, 2>());
    e.exchange_ts_ns = (std::uint64_t{read_int<std::uint16_t>(msg.bytes.subspan<5, 2>())} << 32) |
                       read_int<std::uint32_t>(msg.bytes.subspan<7, 4>());
}

static void parse_extended(const RawMessage& msg, SystemEvent& s) noexcept {
    s.event_code = read_alpha<decltype(s.event_code)>(msg.bytes.subspan<11, 1>());
}

static void parse_extended(const RawMessage& msg, AddOrder& a) noexcept {
    a.order_ref_number = read_int<decltype(a.order_ref_number)>(msg.bytes.subspan<11, 8>());
    a.buy_sell = read_alpha<decltype(a.buy_sell)>(msg.bytes.subspan<19, 1>());
    a.shares = read_int<decltype(a.shares)>(msg.bytes.subspan<20, 4>());
    a.stock = read_alpha<decltype(a.stock)>(msg.bytes.subspan<24, 8>());
    a.price = read_price4(msg.bytes.subspan<32, 4>());
}

static void parse_extended(const RawMessage& msg, OrderExecuted& e) noexcept {
    e.order_ref_number = read_int<decltype(e.order_ref_number)>(msg.bytes.subspan<11, 8>());
    e.executed_shares = read_int<decltype(e.executed_shares)>(msg.bytes.subspan<19, 4>());
    e.match_number = read_int<decltype(e.match_number)>(msg.bytes.subspan<23, 8>());
}

static void parse_extended(const RawMessage& msg, OrderCancel& x) noexcept {
    x.order_ref_number = read_int<decltype(x.order_ref_number)>(msg.bytes.subspan<11, 8>());
    x.cancelled_shares = read_int<decltype(x.cancelled_shares)>(msg.bytes.subspan<19, 4>());
}

static void parse_extended(const RawMessage& msg, OrderDelete& d) noexcept {
    d.order_ref_number = read_int<decltype(d.order_ref_number)>(msg.bytes.subspan<11, 8>());
}

template <class T>
[[nodiscard]] static ParseResult parse_template(const RawMessage& msg, Event& out,
                                                ParserCounters& c) noexcept {
    if (msg.bytes.size() != T::length) [[unlikely]] {
        ++c.malformed;
        return ParseResult::malformed;
    }
    parse_header(msg, out);
    parse_extended(msg, out.msg_info.emplace<T>());
    ++c.ok;
    return ParseResult::ok;
}

// Reference: NQTVITCHspecification.pdf. All integer fields are big-endian.
// Every message starts with: type (1) | stock locate (2) | tracking number (2) | timestamp (6).
ParseResult ItchParser::parse(const RawMessage& msg, Event& out) noexcept {
    if (msg.bytes.empty()) [[unlikely]] {
        ++counters_.malformed;
        return ParseResult::malformed;
    }
    const char msg_type = read_alpha<char>(msg.bytes.subspan<0, 1>());

    switch (msg_type) {
        case SystemEvent::itch_type_id:
            return parse_template<SystemEvent>(msg, out, counters_);
        case AddOrder::itch_type_id:
            return parse_template<AddOrder>(msg, out, counters_);
        case OrderExecuted::itch_type_id:
            return parse_template<OrderExecuted>(msg, out, counters_);
        case OrderCancel::itch_type_id:
            return parse_template<OrderCancel>(msg, out, counters_);
        case OrderDelete::itch_type_id:
            return parse_template<OrderDelete>(msg, out, counters_);
        default:
            ++counters_.unsupported;
            return ParseResult::unsupported;
    }
}

}  // namespace markettick
