#include "markettick/itch_framing.hpp"

#include <charconv>
#include <cstdio>

namespace markettick::itch {

std::uint64_t read_be(const std::byte* p, std::size_t width) noexcept {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < width; ++i) {
        v = (v << 8) | std::to_integer<std::uint64_t>(p[i]);
    }
    return v;
}

FrameStatus read_frame(std::span<const std::byte> data, std::size_t& offset, Frame& out) noexcept {
    const std::size_t remaining = data.size() - offset;
    if (remaining == 0) return FrameStatus::end;
    if (remaining < kLengthPrefixSize) return FrameStatus::truncated;

    const auto len = static_cast<std::size_t>(read_be(data.data() + offset, kLengthPrefixSize));
    if (len < kHeaderSize) return FrameStatus::too_short;
    if (remaining - kLengthPrefixSize < len) return FrameStatus::truncated;

    const std::byte* body = data.data() + offset + kLengthPrefixSize;
    out.body = std::span<const std::byte>(body, len);
    out.timestamp_ns = read_be(body + kTimestampOffset, 6);
    out.offset = offset;
    offset += kLengthPrefixSize + len;
    return FrameStatus::ok;
}

namespace {

bool parse_uint(std::string_view s, std::uint64_t& out) {
    if (s.empty()) return false;
    const auto* end = s.data() + s.size();
    auto [ptr, ec] = std::from_chars(s.data(), end, out);
    return ec == std::errc{} && ptr == end;
}

}  // namespace

std::optional<std::uint64_t> parse_time_of_day(std::string_view text) noexcept {
    constexpr std::uint64_t kSec = 1'000'000'000ULL;
    std::uint64_t fields[3] = {0, 0, 0};
    std::uint64_t frac_ns = 0;

    std::string_view rest = text;
    if (const auto dot = rest.find('.'); dot != std::string_view::npos) {
        std::string_view frac = rest.substr(dot + 1);
        rest = rest.substr(0, dot);
        if (frac.empty() || frac.size() > 9) return std::nullopt;
        std::uint64_t f = 0;
        if (!parse_uint(frac, f)) return std::nullopt;
        for (std::size_t i = frac.size(); i < 9; ++i) f *= 10;
        frac_ns = f;
    }

    int n = 0;
    while (true) {
        const auto colon = rest.find(':');
        if (n == 3) return std::nullopt;
        if (!parse_uint(rest.substr(0, colon), fields[n])) return std::nullopt;
        ++n;
        if (colon == std::string_view::npos) break;
        rest = rest.substr(colon + 1);
    }
    if (n < 2) return std::nullopt;  // require at least HH:MM
    if (frac_ns != 0 && n < 3) return std::nullopt;
    if (fields[0] > 23 || fields[1] > 59 || fields[2] > 59) return std::nullopt;

    return ((fields[0] * 60 + fields[1]) * 60 + fields[2]) * kSec + frac_ns;
}

std::string format_time_of_day(std::uint64_t ns) {
    constexpr std::uint64_t kSec = 1'000'000'000ULL;
    const std::uint64_t secs = ns / kSec;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02llu:%02llu:%02llu.%09llu",
                  static_cast<unsigned long long>(secs / 3600),
                  static_cast<unsigned long long>((secs / 60) % 60),
                  static_cast<unsigned long long>(secs % 60),
                  static_cast<unsigned long long>(ns % kSec));
    return buf;
}

}  // namespace markettick::itch
