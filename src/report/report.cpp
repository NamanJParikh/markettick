#include "markettick/report.hpp"

#include <array>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <ostream>
#include <stdexcept>

namespace markettick {

const char* to_string(FullPolicy p) noexcept { return p == FullPolicy::spin ? "spin" : "drop"; }

double RunResult::duration_s() const noexcept {
    if (pipeline.consumer.last_t4 <= feed.first_release_ns) return 0.0;
    return static_cast<double>(pipeline.consumer.last_t4 - feed.first_release_ns) / 1e9;
}

double RunResult::events_per_s() const noexcept {
    const double d = duration_s();
    return d > 0 ? static_cast<double>(pipeline.consumer.consumed) / d : 0.0;
}

double RunResult::megabytes_per_s() const noexcept {
    const double d = duration_s();
    return d > 0 ? static_cast<double>(feed.bytes_released) / 1e6 / d : 0.0;
}

namespace {

struct NamedSummary {
    const char* name;
    const LatencySummary* s;
};

std::array<NamedSummary, 4> stages(const MonitorReport& m) {
    return {{{"parse", &m.parse},
             {"publish", &m.publish},
             {"queue", &m.queue},
             {"end_to_end", &m.end_to_end}}};
}

void print_row(std::ostream& out, const char* name, const LatencySummary& s) {
    out << "  " << std::left << std::setw(12) << name << std::right << std::setw(10) << s.count;
    for (Nanos v : {s.min, s.p50, s.p90, s.p99, s.p999, s.p9999, s.max}) {
        out << std::setw(10) << v;
    }
    out << std::setw(10) << std::fixed << std::setprecision(1) << s.mean << std::setw(10)
        << s.stddev << "\n";
}

std::string iso_now() {
    const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

}  // namespace

void print_report(std::ostream& out, const RunResult& r) {
    const auto& i = r.info;
    const auto& p = r.pipeline.producer;
    const auto& c = r.pipeline.consumer;
    const auto& m = r.monitor;
    const auto& f = r.feed;
    const auto flags = out.flags();

    out << "\n=== markettick run: " << (i.label.empty() ? "(unlabelled)" : i.label) << " ===\n"
        << "input " << i.input << " | queue " << i.queue << " cap " << i.capacity << " | speed "
        << i.speed << " | on full: " << to_string(i.full_policy) << " | cpus " << i.producer_cpu
        << "/" << i.consumer_cpu << " | consumer work " << i.consumer_work_ns << " ns\n";
    if (i.producer_cpu >= 0 && !p.pinned) {
        out << "WARNING: producer not pinned to CPU " << i.producer_cpu << "\n";
    }
    if (i.consumer_cpu >= 0 && !c.pinned) {
        out << "WARNING: consumer not pinned to CPU " << i.consumer_cpu << "\n";
    }
    out << "\n";

    out << "Latency (ns)\n"
        << "  " << std::left << std::setw(12) << "stage" << std::right << std::setw(10) << "count";
    for (const char* h : {"min", "p50", "p90", "p99", "p99.9", "p99.99", "max", "mean", "stddev"}) {
        out << std::setw(10) << h;
    }
    out << "\n";
    for (const auto& [name, s] : stages(m)) print_row(out, name, *s);
    if (m.end_to_end.count < 10'000) out << "  (p99.99 needs >= 10,000 samples)\n";

    out << std::defaultfloat << std::setprecision(4) << "\nThroughput\n"
        << "  events consumed   " << c.consumed << "\n"
        << "  duration          " << r.duration_s() << " s\n"
        << "  events/s          " << r.events_per_s() << "\n"
        << "  MB/s (ITCH)       " << r.megabytes_per_s() << "\n";

    out << "\nQueue\n"
        << "  avg occupancy     " << m.avg_queue_occupancy << "\n"
        << "  max occupancy     " << m.max_queue_occupancy << " / " << i.capacity << "\n"
        << "  found full        " << p.queue_full << "\n"
        << "  dropped           " << p.dropped << "\n"
        << "  missing (seq gap) " << m.events_missing << "\n";

    out << "\nFeed and parser\n"
        << "  messages released " << f.messages_released << "\n"
        << "  published         " << p.published << "\n"
        << "  unsupported       " << p.unsupported << "\n"
        << "  malformed         " << p.malformed << "\n"
        << "  framing errors    " << f.framing_errors << "\n";
    if (i.speed != "max") {
        out << "  pacing lag        mean " << f.lag_mean_ns << " ns, max " << f.lag_max_ns
            << " ns, >10us " << f.lag_over_10us << "\n";
    }
    if (m.samples_dropped > 0) {
        out << "  WARNING: " << m.samples_dropped << " latency samples dropped (recorder full)\n";
    }
    out.flags(flags);
}

void append_summary_csv(const std::filesystem::path& path, const RunResult& r) {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    const bool need_header =
        !std::filesystem::exists(path) || std::filesystem::file_size(path) == 0;

    std::ofstream out(path, std::ios::app);
    if (!out) throw std::runtime_error("cannot open " + path.string());

    if (need_header) {
        out << "timestamp,label,input,queue,capacity,speed,full_policy,producer_cpu,consumer_cpu,"
               "producer_pinned,consumer_pinned,consumer_work_ns,"
               "events,duration_s,events_per_s,mb_per_s,queue_found_full,dropped,missing,"
               "avg_occupancy,max_occupancy,unsupported,malformed,lag_mean_ns,lag_max_ns";
        for (const auto& [name, s] : stages(r.monitor)) {
            for (const char* col :
                 {"count", "min", "mean", "p50", "p90", "p99", "p999", "p9999", "max", "stddev"}) {
                out << ',' << name << '_' << col;
            }
        }
        out << '\n';
    }

    const auto& i = r.info;
    const auto& p = r.pipeline.producer;
    const auto& m = r.monitor;
    out << iso_now() << ',' << i.label << ',' << i.input << ',' << i.queue << ',' << i.capacity
        << ',' << i.speed << ',' << to_string(i.full_policy) << ',' << i.producer_cpu << ','
        << i.consumer_cpu << ',' << p.pinned << ',' << r.pipeline.consumer.pinned << ','
        << i.consumer_work_ns << ',' << r.pipeline.consumer.consumed << ',' << r.duration_s() << ','
        << r.events_per_s() << ',' << r.megabytes_per_s() << ',' << p.queue_full << ',' << p.dropped
        << ',' << m.events_missing << ',' << m.avg_queue_occupancy << ',' << m.max_queue_occupancy
        << ',' << p.unsupported << ',' << p.malformed << ',' << r.feed.lag_mean_ns << ','
        << r.feed.lag_max_ns;
    for (const auto& [name, s] : stages(m)) {
        out << ',' << s->count << ',' << s->min << ',' << s->mean << ',' << s->p50 << ',' << s->p90
            << ',' << s->p99 << ',' << s->p999 << ',' << s->p9999 << ',' << s->max << ','
            << s->stddev;
    }
    out << '\n';
}

void write_samples_csv(const std::filesystem::path& path, const std::string& label,
                       std::span<const StageSamples> stages_to_write) {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path);
    if (!out) throw std::runtime_error("cannot open " + path.string());
    out << "label,stage,latency_ns\n";
    for (const auto& st : stages_to_write) {
        for (Nanos v : st.samples) out << label << ',' << st.name << ',' << v << '\n';
    }
}

}  // namespace markettick
