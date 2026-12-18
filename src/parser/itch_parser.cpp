#include "markettick/itch_parser.hpp"

#include <cstring>

namespace markettick {

/****************** Byte to Data Helpers *******************/

[[nodiscard]] static Price4 read_price4(const std::span<const std::byte, 4> p) noexcept {
    uint32_t raw = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        raw = (raw << 8) | std::to_integer<uint32_t>(p[i]);
    }
    return Price4{raw};
}

/****************** Message Parsing Handlers *******************/

static void parse_header(const RawMessage& msg, Event& e) noexcept {
    e.stock_locate =
        (std::to_integer<uint16_t>(msg.bytes[1]) << 8) | std::to_integer<uint16_t>(msg.bytes[2]);

    e.tracking_number =
        (std::to_integer<uint16_t>(msg.bytes[3]) << 8) | std::to_integer<uint16_t>(msg.bytes[4]);

    e.exchange_ts_ns = 0;
    for (std::size_t i = 5; i < 11; ++i) {
        e.exchange_ts_ns = (e.exchange_ts_ns << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }
}

static void parse_extended(const RawMessage& msg, SystemEvent& s) noexcept {
    s.event_code = static_cast<char>(std::to_integer<unsigned char>(msg.bytes[11]));
}

static void parse_extended(const RawMessage& msg, AddOrder& a) noexcept {
    for (std::size_t i = 11; i < 19; ++i) {
        a.order_ref_number = (a.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    a.buy_sell = static_cast<char>(std::to_integer<unsigned char>(msg.bytes[19]));

    for (std::size_t i = 20; i < 24; ++i) {
        a.shares = (a.shares << 8) | std::to_integer<uint32_t>(msg.bytes[i]);
    }

    std::memcpy(a.stock.data(), msg.bytes.subspan<24, 8>().data(), 8);

    a.price = read_price4(msg.bytes.subspan<32, 4>());
}

static void parse_extended(const RawMessage& msg, OrderExecuted& e) noexcept {
    for (std::size_t i = 11; i < 19; ++i) {
        e.order_ref_number = (e.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    for (std::size_t i = 19; i < 23; ++i) {
        e.executed_shares = (e.executed_shares << 8) | std::to_integer<uint32_t>(msg.bytes[i]);
    }

    for (std::size_t i = 23; i < 31; ++i) {
        e.match_number = (e.match_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }
}

static void parse_extended(const RawMessage& msg, OrderCancel& x) noexcept {
    for (std::size_t i = 11; i < 19; ++i) {
        x.order_ref_number = (x.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    for (std::size_t i = 19; i < 23; ++i) {
        x.cancelled_shares = (x.cancelled_shares << 8) | std::to_integer<uint32_t>(msg.bytes[i]);
    }
}

static void parse_extended(const RawMessage& msg, OrderDelete& d) noexcept {
    for (std::size_t i = 11; i < 19; ++i) {
        d.order_ref_number = (d.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }
}

template <class T>
[[nodiscard]] ParseResult parse_template(const RawMessage& msg, Event& out,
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
    if (msg.bytes.empty()) {
        counters_.malformed++;
        return ParseResult::malformed;
    }
    const char msg_type = static_cast<char>(std::to_integer<unsigned char>(msg.bytes[0]));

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
