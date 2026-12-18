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

SystemEvent parse_system_event(const RawMessage& msg) noexcept {
    SystemEvent msg_info = SystemEvent{};
    msg_info.event_code = static_cast<char>(std::to_integer<unsigned char>(msg.bytes[11]));

    return msg_info;
}

AddOrder parse_add_order(const RawMessage& msg) noexcept {
    AddOrder msg_info = AddOrder{};
    msg_info.order_ref_number = 0;
    for (std::size_t i = 11; i < 19; ++i) {
        msg_info.order_ref_number =
            (msg_info.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    msg_info.buy_sell = static_cast<char>(std::to_integer<unsigned char>(msg.bytes[19]));

    msg_info.shares = 0;
    for (std::size_t i = 20; i < 24; ++i) {
        msg_info.shares = (msg_info.shares << 8) | std::to_integer<uint32_t>(msg.bytes[i]);
    }

    std::memcpy(msg_info.stock.data(), msg.bytes.subspan<24, 8>().data(), 8);

    msg_info.price = read_price4(msg.bytes.subspan<32, 4>());

    return msg_info;
}

OrderExecuted parse_order_executed(const RawMessage& msg) noexcept {
    OrderExecuted msg_info = OrderExecuted{};
    msg_info.order_ref_number = 0;
    for (std::size_t i = 11; i < 19; ++i) {
        msg_info.order_ref_number =
            (msg_info.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    msg_info.executed_shares = 0;
    for (std::size_t i = 19; i < 23; ++i) {
        msg_info.executed_shares =
            (msg_info.executed_shares << 8) | std::to_integer<uint32_t>(msg.bytes[i]);
    }

    msg_info.match_number = 0;
    for (std::size_t i = 23; i < 31; ++i) {
        msg_info.match_number =
            (msg_info.match_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    return msg_info;
}

OrderCancel parse_order_cancel(const RawMessage& msg) noexcept {
    OrderCancel msg_info = OrderCancel{};
    msg_info.order_ref_number = 0;
    for (std::size_t i = 11; i < 19; ++i) {
        msg_info.order_ref_number =
            (msg_info.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    msg_info.cancelled_shares = 0;
    for (std::size_t i = 19; i < 23; ++i) {
        msg_info.cancelled_shares =
            (msg_info.cancelled_shares << 8) | std::to_integer<uint32_t>(msg.bytes[i]);
    }

    return msg_info;
}

OrderDelete parse_order_delete(const RawMessage& msg) noexcept {
    OrderDelete msg_info = OrderDelete{};
    msg_info.order_ref_number = 0;
    for (std::size_t i = 11; i < 19; ++i) {
        msg_info.order_ref_number =
            (msg_info.order_ref_number << 8) | std::to_integer<uint64_t>(msg.bytes[i]);
    }

    return msg_info;
}

// TODO(naman): implement ITCH 5.0 decoding for the supported message types.
// Reference: NQTVITCHspecification.pdf. All integer fields are big-endian.
// Every message starts with: type (1) | stock locate (2) | tracking number (2) | timestamp (6).
ParseResult ItchParser::parse([[maybe_unused]] const RawMessage& msg,
                              [[maybe_unused]] Event& out) noexcept {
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
        case 'S':
            if (msg.bytes.size() != 12) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            out.msg_info = parse_system_event(msg);
            break;
        case 'A':
            if (msg.bytes.size() != 36) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            out.msg_info = parse_add_order(msg);
            break;
        case 'E':
            if (msg.bytes.size() != 31) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            out.msg_info = parse_order_executed(msg);
            break;
        case 'X':
            if (msg.bytes.size() != 23) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            out.msg_info = parse_order_cancel(msg);
            break;
        case 'D':
            if (msg.bytes.size() != 19) {
                ++counters_.malformed;
                return ParseResult::malformed;
            }
            out.msg_info = parse_order_delete(msg);
            break;
        default:
            ++counters_.unsupported;
            return ParseResult::unsupported;
            break;
    }

    // Persist time data
    out.t0 = msg.t0;

    ++counters_.ok;
    return ParseResult::ok;
}

}  // namespace markettick
