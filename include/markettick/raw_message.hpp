#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "markettick/clock.hpp"

namespace markettick {

/// One undecoded ITCH message as handed from the feed simulator to the parser.
///
/// `bytes` is a non-owning view into the simulator's in-memory copy of the data file. It starts
/// at the message type byte (the 2-byte length prefix is already stripped) and stays valid for the
/// whole run, but the parser must copy anything it needs into the Event: nothing downstream of
/// the parser may hold a pointer into this buffer.
struct RawMessage {
    std::span<const std::byte> bytes;
    std::uint64_t exchange_ts_ns = 0;  ///< ITCH timestamp: nanoseconds since midnight.
    Nanos t0 = 0;                      ///< When the simulator released this message.
};

}  // namespace markettick
