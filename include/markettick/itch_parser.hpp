#pragma once

#include <cstdint>

#include "markettick/event.hpp"
#include "markettick/raw_message.hpp"

namespace markettick {

enum class ParseResult : std::uint8_t {
    ok,           ///< Event filled in.
    unsupported,  ///< Valid message of a type we do not decode; skip it.
    malformed,    ///< Length or field validation failed.
};

struct ParserCounters {
    std::uint64_t ok = 0;
    std::uint64_t unsupported = 0;
    std::uint64_t malformed = 0;
};

/// Decodes one ITCH 5.0 message into an Event (plan.md section 3.1).
///
/// The parser fills the ITCH fields and payload. It does not set seq or the T0-T3 timestamps;
/// the producer loop owns those so that T1/T2 bracket exactly the parse call.
class ItchParser {
public:
    ParseResult parse(const RawMessage& msg, Event& out) noexcept;

    [[nodiscard]] const ParserCounters& counters() const noexcept { return counters_; }

private:
    ParserCounters counters_;
};

}  // namespace markettick
