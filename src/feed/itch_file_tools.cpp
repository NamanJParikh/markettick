#include "markettick/itch_file_tools.hpp"

#include <ostream>

namespace markettick::itch {

FileSummary summarize(std::span<const std::byte> data) noexcept {
    FileSummary s;
    std::size_t offset = 0;
    Frame f;
    while (true) {
        s.final_offset = offset;
        s.final_status = read_frame(data, offset, f);
        if (s.final_status != FrameStatus::ok) break;
        if (s.messages == 0) {
            s.first_ts_ns = f.timestamp_ns;
        } else if (f.timestamp_ns < s.last_ts_ns) {
            ++s.out_of_order;
        }
        s.last_ts_ns = f.timestamp_ns;
        ++s.messages;
        s.bytes += f.body.size();
        ++s.count_by_type[std::to_integer<std::uint8_t>(f.body[0])];
    }
    return s;
}

SliceResult slice(std::span<const std::byte> data, const SliceOptions& options, std::ostream& out) {
    SliceResult r;
    std::uint64_t in_window = 0;
    std::size_t offset = 0;
    Frame f;
    while (read_frame(data, offset, f) == FrameStatus::ok) {
        if (f.timestamp_ns > options.end_ns) break;

        bool write = false;
        if (f.timestamp_ns >= options.start_ns) {
            if (in_window >= options.max_messages) break;
            ++in_window;
            write = true;
        } else if (options.keep_types_before.find(static_cast<char>(f.body[0])) !=
                   std::string::npos) {
            ++r.kept_before;
            write = true;
        }

        if (write) {
            const std::size_t framed = kLengthPrefixSize + f.body.size();
            out.write(reinterpret_cast<const char*>(data.data() + f.offset),
                      static_cast<std::streamsize>(framed));
            ++r.messages_written;
            r.bytes_written += framed;
        }
    }
    return r;
}

}  // namespace markettick::itch
