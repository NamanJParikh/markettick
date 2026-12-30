// markettick: run the full pipeline (feed simulator -> parser -> queue -> monitor) on an ITCH
// file and report latency, throughput, and queue statistics.
//
//   markettick FILE [options]
//
//   --queue spsc|spsc-shared|mutex     queue implementation               (default spsc)
//   --capacity N                       queue capacity, power of two        (default 4096)
//   --speed X|max                      replay speed, or unpaced            (default 1)
//   --start T, --end T                 replay window, HH:MM[:SS[.frac]]    (default whole file)
//   --count N                          stop after N messages
//   --max-gap MS                       cap quiet periods at MS milliseconds
//   --on-full spin|drop                producer behaviour on a full queue  (default spin)
//   --producer-cpu N                   pin the producer thread (Linux)
//   --consumer-cpu N                   pin the consumer thread (Linux)
//   --consumer-work NS                 extra busy work per event on the consumer (default 0)
//   --label NAME                       name for this run in reports
//   --csv PATH                         append a summary row to PATH
//   --samples PATH                     write raw per-event latencies to PATH

#include <cstdlib>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

#include "markettick/cache_line.hpp"
#include "markettick/feed_simulator.hpp"
#include "markettick/itch_framing.hpp"
#include "markettick/itch_parser.hpp"
#include "markettick/latency_monitor.hpp"
#include "markettick/mapped_file.hpp"
#include "markettick/mutex_queue.hpp"
#include "markettick/pipeline.hpp"
#include "markettick/report.hpp"
#include "markettick/spsc_ring_buffer.hpp"

namespace mt = markettick;
namespace itch = markettick::itch;

namespace {

[[noreturn]] void usage(int code) {
    std::cerr
        << "usage: markettick FILE [--queue spsc|spsc-shared|mutex] [--capacity N] [--speed "
           "X|max]\n"
           "                       [--start T] [--end T] [--count N] [--max-gap MS]\n"
           "                       [--on-full spin|drop] [--producer-cpu N] [--consumer-cpu N]\n"
           "                       [--consumer-work NS]\n"
           "                       [--label NAME] [--csv PATH] [--samples PATH]\n";
    std::exit(code);
}

struct Options {
    std::string file;
    std::map<std::string, std::string> kv;

    [[nodiscard]] std::string get(const std::string& k, const std::string& def) const {
        auto it = kv.find(k);
        return it == kv.end() ? def : it->second;
    }
    [[nodiscard]] bool has(const std::string& k) const { return kv.contains(k); }
};

const std::set<std::string, std::less<>> kKnownOptions = {
    "queue",   "capacity",     "speed",        "start",         "end",   "count", "max-gap",
    "on-full", "producer-cpu", "consumer-cpu", "consumer-work", "label", "csv",   "samples",
};

Options parse_options(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string_view a = argv[i];
        if (a == "-h" || a == "--help") usage(0);
        if (a.starts_with("--")) {
            // A typo must not silently run (and record) a different configuration.
            if (!kKnownOptions.contains(a.substr(2))) {
                std::cerr << "markettick: unknown option " << a << "\n";
                usage(2);
            }
            if (i + 1 >= argc) usage(2);
            o.kv[std::string(a.substr(2))] = argv[++i];
        } else if (o.file.empty()) {
            o.file = a;
        } else {
            usage(2);
        }
    }
    if (o.file.empty()) usage(2);
    return o;
}

std::uint64_t parse_time(const Options& o, const std::string& key, std::uint64_t def) {
    if (!o.has(key)) return def;
    auto t = itch::parse_time_of_day(o.get(key, ""));
    if (!t) throw std::invalid_argument("bad time for --" + key);
    return *t;
}

/// Counts the messages the run will replay and the byte range they occupy, so the monitor can
/// preallocate exactly and the range can be prefaulted before timing starts.
struct ReplayExtent {
    std::uint64_t messages = 0;
    std::size_t begin = 0;
    std::size_t end = 0;
};

ReplayExtent measure_extent(std::span<const std::byte> data, const mt::FeedConfig& cfg) {
    mt::FeedConfig unpaced = cfg;
    unpaced.unpaced = true;
    mt::FeedSimulator scan(data, unpaced);
    ReplayExtent e;
    e.begin = scan.replay_begin_offset();
    e.end = e.begin;
    mt::RawMessage m;
    while (scan.next(m)) {
        ++e.messages;
        e.end = static_cast<std::size_t>(m.bytes.data() + m.bytes.size() - data.data());
    }
    return e;
}

template <typename Q>
mt::RunResult run(const Options& o, mt::MappedFile& file, const mt::FeedConfig& feed_cfg,
                  const ReplayExtent& extent, mt::RunInfo info) {
    // The producer writes feed and parser, the consumer writes monitor, and both use the queue, for
    // every event. Without isolation they can share cache lines, depending on the stack layout.
    mt::CacheIsolated<Q> queue_line{Q(info.capacity)};
    Q& queue = queue_line.value;
    if (queue.capacity() == 0) {
        throw std::runtime_error("the " + info.queue +
                                 " queue reports capacity 0: it is not implemented yet");
    }

    mt::CacheIsolated<mt::ItchParser> parser_line{};
    mt::CacheIsolated<mt::LatencyMonitor> monitor_line{mt::LatencyMonitor(extent.messages)};
    mt::CacheIsolated<mt::FeedSimulator> feed_line{mt::FeedSimulator(file.bytes(), feed_cfg)};
    mt::ItchParser& parser = parser_line.value;
    mt::LatencyMonitor& monitor = monitor_line.value;
    mt::FeedSimulator& feed = feed_line.value;

    mt::PipelineConfig pc;
    pc.full_policy = info.full_policy;
    pc.producer_cpu = info.producer_cpu;
    pc.consumer_cpu = info.consumer_cpu;
    pc.consumer_work_ns = info.consumer_work_ns;

    std::cerr << "running " << extent.messages << " messages...\n";
    mt::RunResult r;
    r.pipeline = mt::run_pipeline(feed, parser, queue, monitor, pc);
    r.feed = feed.stats();
    r.monitor = monitor.finish();
    r.info = std::move(info);

    if (o.has("samples")) {
        const mt::StageSamples stages[] = {
            {"parse", monitor.samples(mt::Stage::parse)},
            {"publish", monitor.samples(mt::Stage::publish)},
            {"queue", monitor.samples(mt::Stage::queue)},
            {"end_to_end", monitor.samples(mt::Stage::end_to_end)},
        };
        mt::write_samples_csv(o.get("samples", ""), r.info.label, stages);
    }
    return r;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Options o = parse_options(argc, argv);

        mt::FeedConfig feed_cfg;
        const std::string speed = o.get("speed", "1");
        if (speed == "max") {
            feed_cfg.unpaced = true;
        } else {
            feed_cfg.speed = std::stod(speed);
        }
        feed_cfg.start_ns = parse_time(o, "start", 0);
        feed_cfg.end_ns = parse_time(o, "end", feed_cfg.end_ns);
        if (o.has("count")) feed_cfg.max_messages = std::stoull(o.get("count", ""));
        if (o.has("max-gap")) {
            feed_cfg.max_gap_ns = static_cast<std::uint64_t>(std::stod(o.get("max-gap", "")) * 1e6);
        }

        mt::RunInfo info;
        info.input = o.file;
        info.label = o.get("label", "");
        info.queue = o.get("queue", "spsc");
        info.capacity = std::stoull(o.get("capacity", "4096"));
        info.speed = speed;
        const std::string on_full = o.get("on-full", "spin");
        if (on_full != "spin" && on_full != "drop") usage(2);
        info.full_policy = on_full == "spin" ? mt::FullPolicy::spin : mt::FullPolicy::drop;
        info.producer_cpu = std::stoi(o.get("producer-cpu", "-1"));
        info.consumer_cpu = std::stoi(o.get("consumer-cpu", "-1"));
        info.consumer_work_ns = std::stoll(o.get("consumer-work", "0"));
        if (info.consumer_work_ns < 0) {
            throw std::invalid_argument("--consumer-work must be >= 0");
        }

        mt::MappedFile file(o.file);
        std::cerr << "scanning replay window...\n";
        const ReplayExtent extent = measure_extent(file.bytes(), feed_cfg);
        std::cerr << "prefaulting " << static_cast<double>(extent.end - extent.begin) / 1e6
                  << " MB...\n";
        file.prefault(extent.begin, extent.end - extent.begin);

        mt::RunResult r;
        if (info.queue == "spsc") {
            r = run<mt::SpscRingBuffer<mt::Event>>(o, file, feed_cfg, extent, std::move(info));
        } else if (info.queue == "mutex") {
            r = run<mt::MutexQueue<mt::Event>>(o, file, feed_cfg, extent, std::move(info));
        } else if (info.queue == "spsc-shared") {
            r = run<mt::SpscRingBuffer<mt::Event, false>>(o, file, feed_cfg, extent,
                                                          std::move(info));
        } else {
            usage(2);
        }

        mt::print_report(std::cout, r);
        if (o.has("csv")) mt::append_summary_csv(o.get("csv", ""), r);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "markettick: " << e.what() << "\n";
        return 1;
    }
}
