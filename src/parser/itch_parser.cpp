#include "markettick/itch_parser.hpp"

#include <cstring>

namespace markettick {

[[nodiscard]] inline Price4 read_price4(const std::span<const std::byte> p) noexcept {
    uint32_t raw = 0;
    for (size_t i = 0; i < 4; ++i) {
        raw = (raw << 8) | std::to_integer<uint32_t>(p[i]);
    }
    return Price4{raw};
}

void parse_system_event(const RawMessage& msg, SystemEvent& s) noexcept {
    s.event_code = static_cast<char>(std::to_integer<unsigned char>(msg.bytes[11]));
}

void parse_add_order(const RawMessage& msg, AddOrder& a) noexcept {
    a.order_ref_number = 0;
    for (std::size_t i = 11; i < 19; ++i) {
        a.order_ref_number = (a.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    a.buy_sell = static_cast<char>(std::to_integer<unsigned char>(msg.bytes[19]));

    a.shares = 0;
    for (std::size_t i = 20; i < 24; ++i) {
        a.shares = (a.shares << 8) | std::to_integer<uint32_t>(msg.bytes[i]);
    }

    std::memcpy(a.stock.data(), msg.bytes.subspan<24, 8>().data(), 8);

    a.price = read_price4(msg.bytes.subspan<32, 4>());
}

void parse_order_executed(const RawMessage& msg, OrderExecuted& e) noexcept {
    e.order_ref_number = 0;
    for (std::size_t i = 11; i < 19; ++i) {
        e.order_ref_number = (e.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    e.executed_shares = 0;
    for (std::size_t i = 19; i < 23; ++i) {
        e.executed_shares = (e.executed_shares << 8) | std::to_integer<uint32_t>(msg.bytes[i]);
    }

    e.match_number = 0;
    for (std::size_t i = 23; i < 31; ++i) {
        e.match_number = (e.match_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }
}

void parse_order_cancel(const RawMessage& msg, OrderCancel& x) noexcept {
    x.order_ref_number = 0;
    for (std::size_t i = 11; i < 19; ++i) {
        x.order_ref_number = (x.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    x.cancelled_shares = 0;
    for (std::size_t i = 19; i < 23; ++i) {
        x.cancelled_shares = (x.cancelled_shares << 8) | std::to_integer<uint32_t>(msg.bytes[i]);
    }
}

void parse_order_delete(const RawMessage& msg, OrderDelete& d) noexcept {
    d.order_ref_number = 0;
    for (std::size_t i = 11; i < 19; ++i) {
        d.order_ref_number = (d.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }
}

// Reference: NQTVITCHspecification.pdf. All integer fields are big-endian.
// Every message starts with: type (1) | stock locate (2) | tracking number (2) | timestamp (6).
ParseResult ItchParser::parse(const RawMessage& msg, Event& out) noexcept {
    if (msg.bytes.size() < 11) {
        ++counters_.malformed;
        return ParseResult::malformed;
    }

    char msg_type = static_cast<char>(std::to_integer<unsigned char>(msg.bytes[0]));

    out.stock_locate = std::to_integer<uint16_t>(msg.bytes[1]);
    out.stock_locate = (out.stock_locate << 8) | std::to_integer<uint16_t>(msg.bytes[2]);

    out.tracking_number = std::to_integer<uint16_t>(msg.bytes[3]);
    out.tracking_number = (out.tracking_number << 8) | std::to_integer<uint16_t>(msg.bytes[4]);

    out.exchange_ts_ns = 0;
    for (std::size_t i = 5; i < 11; ++i) {
        out.exchange_ts_ns = (out.exchange_ts_ns << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    switch (msg_type) {
        case SystemEvent::itch_type_id:
            if (msg.bytes.size() != SystemEvent::length) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            parse_system_event(msg, out.msg_info.emplace<SystemEvent>());
            break;
        case AddOrder::itch_type_id:
            if (msg.bytes.size() != AddOrder::length) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            parse_add_order(msg, out.msg_info.emplace<AddOrder>());
            break;
        case OrderExecuted::itch_type_id:
            if (msg.bytes.size() != OrderExecuted::length) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            parse_order_executed(msg, out.msg_info.emplace<OrderExecuted>());
            break;
        case OrderCancel::itch_type_id:
            if (msg.bytes.size() != OrderCancel::length) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            parse_order_cancel(msg, out.msg_info.emplace<OrderCancel>());
            break;
        case OrderDelete::itch_type_id:
            if (msg.bytes.size() != OrderDelete::length) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            parse_order_delete(msg, out.msg_info.emplace<OrderDelete>());
            break;
        default:
            ++counters_.unsupported;
            return ParseResult::unsupported;
            break;
    }

    ++counters_.ok;
    return ParseResult::ok;
}

}  // namespace markettick
