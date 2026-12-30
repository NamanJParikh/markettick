#pragma once

#include <atomic>
#include <concepts>
#include <cstdint>
#include <thread>

#include "markettick/cache_line.hpp"
#include "markettick/clock.hpp"
#include "markettick/event.hpp"
#include "markettick/feed_simulator.hpp"
#include "markettick/itch_parser.hpp"
#include "markettick/platform.hpp"
#include "markettick/queue.hpp"
#include "markettick/raw_message.hpp"

namespace markettick {

/// What the producer does when the queue is full (experiment 4).
enum class FullPolicy : std::uint8_t {
    spin,  ///< Retry until there is space: no loss, but backpressure delays the feed.
    drop,  ///< Discard the event: the feed never waits, the monitor sees a seq gap.
};

struct PipelineConfig {
    FullPolicy full_policy = FullPolicy::spin;
    int producer_cpu = -1;  ///< -1 = don't pin.
    int consumer_cpu = -1;

    /// Extra busy work per event on the consumer, in ns, on top of the monitor. Makes the consumer
    /// slower than the producer so the queue really fills (experiment 4). 0 = none.
    Nanos consumer_work_ns = 0;
};

/// Updated by the producer for every event, so it must not share a cache line with ConsumerStats.
struct alignas(kThreadAlign) ProducerStats {
    std::uint64_t published = 0;
    std::uint64_t queue_full = 0;  ///< Events that found the queue full on their first try_push.
    std::uint64_t dropped = 0;     ///< Events discarded under FullPolicy::drop.
    std::uint64_t unsupported = 0;
    std::uint64_t malformed = 0;
    bool pinned = false;
};

/// Updated by the consumer for every event. See ProducerStats.
struct alignas(kThreadAlign) ConsumerStats {
    std::uint64_t consumed = 0;
    Nanos last_t4 = 0;
    bool pinned = false;
};

struct PipelineResult {
    ProducerStats producer;
    ConsumerStats consumer;
    Nanos start_ns = 0;  ///< Just before the producer starts.
    Nanos end_ns = 0;    ///< After both threads have joined.
};

/// Anything with ItchParser's parse() signature; lets tests substitute a fake parser.
template <typename P>
concept MessageParser = requires(P p, const RawMessage& m, Event& e) {
    { p.parse(m, e) } -> std::same_as<ParseResult>;
};

/// Anything with LatencyMonitor's on_event() signature; lets tests substitute a fake monitor.
template <typename M>
concept EventSink = requires(M m, const Event& e, Nanos t, std::size_t n) {
    { m.on_event(e, t, n) };
};

/// Runs the two-thread pipeline (plan.md section 4) to completion:
///
///   producer thread: feed.next() -> T1 -> parse -> T2 -> seq -> T3 -> try_push
///   consumer thread: try_pop -> T4 -> monitor.on_event() -> optional extra work
///
/// T3 is taken immediately before the successful try_push, so time spent spinning on a full queue
/// counts as publish latency and the queue stage measures only time spent inside the queue.
/// Returns once every published event has been consumed.
///
/// `feed` and `parser` are written by the producer and `monitor` by the consumer, for every event.
/// For meaningful latency numbers the caller must keep them, and `queue`, on separate cache lines
/// (see CacheIsolated).
template <typename Q, MessageParser P, EventSink M>
    requires EventQueue<Q, Event>
PipelineResult run_pipeline(FeedSimulator& feed, P& parser, Q& queue, M& monitor,
                            const PipelineConfig& config = {}) {
    PipelineResult result;
    // An idle consumer polls producer_done, so keep it away from the producer's locals below.
    CacheIsolated<std::atomic<bool>> producer_done_line{false};
    std::atomic<bool>& producer_done = producer_done_line.value;
    std::atomic<bool> consumer_ready{false};

    std::thread consumer([&] {
        ConsumerStats& stats = result.consumer;
        if (config.consumer_cpu >= 0) stats.pinned = pin_current_thread(config.consumer_cpu);
        consumer_ready.store(true, std::memory_order_release);

        const Nanos work_ns = config.consumer_work_ns;
        Event ev;
        const auto handle_event = [&] {
            const Nanos t4 = now_ns();
            monitor.on_event(ev, t4, queue.size_approx());
            ++stats.consumed;
            stats.last_t4 = t4;
            if (work_ns > 0) {
                const Nanos until = now_ns() + work_ns;
                while (now_ns() < until) {
                }
            }
        };
        while (true) {
            if (queue.try_pop(ev)) {
                handle_event();
            } else if (producer_done.load(std::memory_order_acquire)) {
                // The producer finished before this failed pop began, so if the queue is still
                // empty now, nothing more will arrive.
                if (!queue.try_pop(ev)) break;
                handle_event();
            }
        }
    });

    // Don't start the feed until the consumer is running, so thread start-up time doesn't show
    // up as queue latency (or, under FullPolicy::drop, as a burst of drops).
    while (!consumer_ready.load(std::memory_order_acquire)) {
    }

    result.start_ns = now_ns();
    {
        ProducerStats& stats = result.producer;
        if (config.producer_cpu >= 0) stats.pinned = pin_current_thread(config.producer_cpu);

        RawMessage raw;
        Event ev;
        std::uint64_t seq = 0;
        while (feed.next(raw)) {
            ev = Event{};
            ev.t0 = raw.t0;
            ev.t1 = now_ns();
            const ParseResult r = parser.parse(raw, ev);
            ev.t2 = now_ns();

            if (r == ParseResult::unsupported) {
                ++stats.unsupported;
                continue;
            }
            if (r == ParseResult::malformed) {
                ++stats.malformed;
                continue;
            }

            ev.seq = seq++;
            ev.t3 = now_ns();
            if (!queue.try_push(ev)) {
                ++stats.queue_full;
                if (config.full_policy == FullPolicy::drop) {
                    ++stats.dropped;
                    continue;
                }
                do {
                    ev.t3 = now_ns();
                } while (!queue.try_push(ev));
            }
            ++stats.published;
        }
        producer_done.store(true, std::memory_order_release);
    }

    consumer.join();
    result.end_ns = now_ns();
    return result;
}

}  // namespace markettick
