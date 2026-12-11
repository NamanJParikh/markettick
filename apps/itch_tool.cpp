// itch-tool: inspect, slice, and test-replay NASDAQ ITCH 5.0 files.
//
//   itch-tool info   FILE
//   itch-tool slice  IN OUT [--start T] [--end T] [--count N] [--keep-types SR]
//   itch-tool replay FILE   [--speed X|max] [--start T] [--end T] [--count N] [--max-gap MS]
//
// Times are HH:MM[:SS[.fraction]] (exchange time of day). `replay` runs only the feed simulator,
// with no parser, to check pacing accuracy on this machine.

#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "markettick/feed_simulator.hpp"
#include "markettick/itch_file_tools.hpp"
#include "markettick/itch_framing.hpp"
#include "markettick/mapped_file.hpp"

namespace mt = markettick;
namespace itch = markettick::itch;

namespace {

[[noreturn]] void usage(int code) {
    std::cerr << "usage:\n"
                 "  itch-tool info   FILE\n"
                 "  itch-tool slice  IN OUT [--start T] [--end T] [--count N] [--keep-types SR]\n"
                 "  itch-tool replay FILE [--speed X|max] [--start T] [--end T] [--count N]"
                 " [--max-gap MS]\n"
                 "\nT is a time of day: HH:MM[:SS[.fraction]]\n";
    std::exit(code);
}

struct Args {
    std::vector<std::string> positional;
    std::map<std::string, std::string> options;
};

Args parse_args(int argc, char** argv, int first) {
    Args a;
    for (int i = first; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "-h" || arg == "--help") usage(0);
        if (arg.starts_with("--")) {
            if (i + 1 >= argc) usage(2);
            a.options[std::string(arg.substr(2))] = argv[++i];
        } else {
            a.positional.emplace_back(arg);
        }
    }
    return a;
}

std::uint64_t time_option(const Args& a, const std::string& key, std::uint64_t fallback) {
    auto it = a.options.find(key);
    if (it == a.options.end()) return fallback;
    auto t = itch::parse_time_of_day(it->second);
    if (!t) throw std::invalid_argument("bad time for --" + key + ": " + it->second);
    return *t;
}

std::uint64_t count_option(const Args& a, std::uint64_t fallback) {
    auto it = a.options.find("count");
    return it == a.options.end() ? fallback : std::stoull(it->second);
}

const char* status_name(itch::FrameStatus s) {
    switch (s) {
        case itch::FrameStatus::ok:
            return "ok";
        case itch::FrameStatus::end:
            return "end of file";
        case itch::FrameStatus::truncated:
            return "truncated frame";
        case itch::FrameStatus::too_short:
            return "length prefix shorter than header";
    }
    return "?";
}

int cmd_info(const Args& a) {
    if (a.positional.size() != 1) usage(2);
    mt::MappedFile file(a.positional[0]);
    const auto s = itch::summarize(file.bytes());

    std::cout << "messages:   " << s.messages << "\n"
              << "bytes:      " << file.bytes().size() << "\n"
              << "first ts:   " << itch::format_time_of_day(s.first_ts_ns) << "\n"
              << "last ts:    " << itch::format_time_of_day(s.last_ts_ns) << "\n"
              << "out of order: " << s.out_of_order << "\n"
              << "ended with: " << status_name(s.final_status) << " at offset " << s.final_offset
              << "\n\ncount by type:\n";
    for (int t = 0; t < 256; ++t) {
        if (s.count_by_type[static_cast<std::size_t>(t)] == 0) continue;
        std::cout << "  " << static_cast<char>(t) << "  " << std::setw(12)
                  << s.count_by_type[static_cast<std::size_t>(t)] << "\n";
    }
    return s.final_status == itch::FrameStatus::end ? 0 : 1;
}

int cmd_slice(const Args& a) {
    if (a.positional.size() != 2) usage(2);
    mt::MappedFile file(a.positional[0]);

    itch::SliceOptions opt;
    opt.start_ns = time_option(a, "start", 0);
    opt.end_ns = time_option(a, "end", opt.end_ns);
    opt.max_messages = count_option(a, opt.max_messages);
    if (auto it = a.options.find("keep-types"); it != a.options.end()) {
        opt.keep_types_before = it->second == "none" ? "" : it->second;
    }

    std::ofstream out(a.positional[1], std::ios::binary);
    if (!out) throw std::runtime_error("cannot open " + a.positional[1]);
    const auto r = itch::slice(file.bytes(), opt, out);
    out.close();
    if (!out) throw std::runtime_error("write failed: " + a.positional[1]);

    std::cout << "wrote " << r.messages_written << " messages (" << r.kept_before
              << " kept from before the window), " << r.bytes_written << " bytes\n";
    return 0;
}

int cmd_replay(const Args& a) {
    if (a.positional.size() != 1) usage(2);
    mt::MappedFile file(a.positional[0]);

    mt::FeedConfig cfg;
    if (auto it = a.options.find("speed"); it != a.options.end()) {
        if (it->second == "max") {
            cfg.unpaced = true;
        } else {
            cfg.speed = std::stod(it->second);
        }
    }
    cfg.start_ns = time_option(a, "start", 0);
    cfg.end_ns = time_option(a, "end", cfg.end_ns);
    cfg.max_messages = count_option(a, cfg.max_messages);
    if (auto it = a.options.find("max-gap"); it != a.options.end()) {
        cfg.max_gap_ns = static_cast<std::uint64_t>(std::stod(it->second) * 1e6);
    }

    mt::FeedSimulator feed(file.bytes(), cfg);
    std::cerr << "prefaulting...\n";
    file.prefault(feed.replay_begin_offset(), file.bytes().size() - feed.replay_begin_offset());
    std::cerr << "replaying...\n";

    mt::RawMessage msg;
    while (feed.next(msg)) {
    }

    const auto s = feed.stats();
    const double secs = static_cast<double>(s.last_release_ns - s.first_release_ns) / 1e9;
    std::cout << "released:       " << s.messages_released << " messages, " << s.bytes_released
              << " bytes\n"
              << "skipped:        " << s.messages_skipped << " (before window)\n"
              << "framing errors: " << s.framing_errors << "\n"
              << "duration:       " << secs << " s\n";
    if (secs > 0) {
        std::cout << "rate:           " << static_cast<double>(s.messages_released) / secs
                  << " msg/s\n";
    }
    if (!cfg.unpaced) {
        std::cout << "pacing lag:     mean " << s.lag_mean_ns << " ns, max " << s.lag_max_ns
                  << " ns, >1us " << s.lag_over_1us << ", >10us " << s.lag_over_10us << "\n";
    }
    return s.framing_errors == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) usage(2);
    const std::string_view cmd = argv[1];
    try {
        const Args args = parse_args(argc, argv, 2);
        if (cmd == "info") return cmd_info(args);
        if (cmd == "slice") return cmd_slice(args);
        if (cmd == "replay") return cmd_replay(args);
        if (cmd == "-h" || cmd == "--help") usage(0);
    } catch (const std::exception& e) {
        std::cerr << "itch-tool: " << e.what() << "\n";
        return 1;
    }
    usage(2);
}
