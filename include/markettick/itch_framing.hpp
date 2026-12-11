#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace markettick::itch {

// Minimal knowledge of the ITCH file format needed to frame and pace messages. Decoding message
// bodies is the parser's job; nothing here looks past the common header.
//
// File layout: [len:u16 BE][message: len bytes][len:u16 BE][message]...
// Message header: type (1) | stock locate (2) | tracking number (2) | timestamp (6, BE ns)

inline constexpr std::size_t kLengthPrefixSize = 2;
inline constexpr std::size_t kHeaderSize = 11;
inline constexpr std::size_t kTimestampOffset = 5;

/// One framed message: `body` starts at the type byte and excludes the length prefix.
struct Frame {
    std::span<const std::byte> body;
    std::uint64_t timestamp_ns = 0;
    std::size_t offset = 0;  ///< Offset of the length prefix within the input.
};

enum class FrameStatus : std::uint8_t { ok, end, truncated, too_short };

/// Reads the frame starting at `offset`. On ok, `out` is filled and `offset` advances past it.
/// `end` means offset == data.size(); `truncated` means the input ends mid-frame; `too_short`
/// means the length prefix is smaller than the common header.
FrameStatus read_frame(std::span<const std::byte> data, std::size_t& offset, Frame& out) noexcept;

/// Big-endian helpers.
[[nodiscard]] std::uint64_t read_be(const std::byte* p, std::size_t width) noexcept;

/// Parses "HH:MM[:SS[.fraction]]" into nanoseconds since midnight.
[[nodiscard]] std::optional<std::uint64_t> parse_time_of_day(std::string_view text) noexcept;

/// Formats nanoseconds since midnight as "HH:MM:SS.nnnnnnnnn".
[[nodiscard]] std::string format_time_of_day(std::uint64_t ns);

}  // namespace markettick::itch
