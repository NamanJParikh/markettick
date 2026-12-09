#include "markettick/itch_parser.hpp"

namespace markettick {

// TODO(naman): implement ITCH 5.0 decoding for the supported message types.
// Reference: NQTVITCHspecification.pdf. All integer fields are big-endian.
// Every message starts with: type (1) | stock locate (2) | tracking number (2) | timestamp (6).
ParseResult ItchParser::parse([[maybe_unused]] const RawMessage& msg,
                              [[maybe_unused]] Event& out) noexcept {
    ++counters_.unsupported;
    return ParseResult::unsupported;
}

}  // namespace markettick
