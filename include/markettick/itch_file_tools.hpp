#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <limits>
#include <span>
#include <string>

#include "markettick/itch_framing.hpp"

namespace markettick::itch {

/// Overview of an ITCH file: message counts by type and time range.
struct FileSummary {
    std::uint64_t messages = 0;
    std::uint64_t bytes = 0;
    std::array<std::uint64_t, 256> count_by_type{};
    std::uint64_t first_ts_ns = 0;
    std::uint64_t last_ts_ns = 0;
    std::uint64_t out_of_order = 0;  ///< Messages whose timestamp is earlier than the previous one.
    FrameStatus final_status = FrameStatus::end;  ///< Anything but `end` means a bad tail.
    std::size_t final_offset = 0;
};

FileSummary summarize(std::span<const std::byte> data) noexcept;

struct SliceOptions {
    std::uint64_t start_ns = 0;
    std::uint64_t end_ns = std::numeric_limits<std::uint64_t>::max();
    std::uint64_t max_messages = std::numeric_limits<std::uint64_t>::max();
    /// Message types to keep from *before* the window as well, e.g. "SR" keeps every System
    /// Event and Stock Directory message so a mid-day slice still knows its symbols.
    std::string keep_types_before = "SR";
};

struct SliceResult {
    std::uint64_t messages_written = 0;  ///< Including the kept-before messages.
    std::uint64_t kept_before = 0;
    std::uint64_t bytes_written = 0;
};

/// Copies whole framed messages (length prefixes included) from `data` to `out`, so the result
/// is itself a valid ITCH file. Stops at the end of the window, the message limit, or a bad frame.
SliceResult slice(std::span<const std::byte> data, const SliceOptions& options, std::ostream& out);

}  // namespace markettick::itch
