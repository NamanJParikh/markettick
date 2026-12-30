# Design Decisions

## ITCH Parser

### event.hpp

**Price(4) representation**

I'm likely not implementing the "V" message type, which uses Price(8) instead of Price(4),
but there should be the ability to easily extend. That said, since the precision of 4 decimal
places in Price(4) is justified by the legal stock price step limit of 4 decimal places for
stocks under a value of $1, I think it is justified to give Price(4) it's own type. For
extension, Price(8) could be given it's own type. If further precision beyond 8 is expected /
added, the Price(8) type can then become a general Price(p) type with an extra field to
indicate the value of p. Since these would be for purposes other than representing a specific
stock price, it makes sense to keep Price(4) unique.

**Message type-specific union vs. std::variant**

Based on my research, while a union is marginally more efficent (in both time and space)
than std::variant, std::variant is significantly easier to work with and more type safe.
The efficiency gains seem to be very slight, and maintaining correctness is the first
priority, so I'll use std::variant. 

Since the variant is tied to the message type, we don't need a separate `msg_type` field 
in `Event`. Instead, a `constexpr` in the extended message info and std::visit can be used 
to check the message type. This is slower than a direct single character check, but for 
the purposes of this project, nothing is being done with the `Event`s, so that doesn't matter.
It may make sense in a proper deployment to keep the message type despite redundancy for
better performance when using the parsed data.

**Cache line effects**

I need to do more research into this and plan to return later. Currently, the Event struct
is 96 bytes, which doesn't fall neatly along cache lines. Compressing it to 64 bytes or
padding to 128 bytes are ideas I plan to test later as well.

### itch_parser.cpp

**Code factoring**

Templates are used to make extending the parser later easier. They are set up so that
the parse_* helpers can fill in all of the data using only information from the ITCH 
specifications. Those are the type (integer, alpha, or Price(4)), offset, and length. 
Everything else is handled by the read_* helpers. 

The parse_template style is used so that the total length check, which is the only check
to determine if a message is malformed is executed before any parsing is done. This filters
out all malformed messages as quickly as possible.

**memcpy**

`std::memcpy` is used liberally and combined with byteswaps for integers if the native 
architecture is little-endian rather than big-endian like ITCH. The traditional method
of shifting each byte and combining with OR compiles to multiple loads and ORs. Using
`std::memcpy` compiles to a single load, and both x86 and ARM can handle the byteswaps
in a single CPU cycle using bswap and rev respectively. 

I'm using C++20, so `std::byteswap` isn't available, hence the usage of builtin byteswaps.

## Queue

### Shared by both queues

**Runtime capacity**

The capacity is a constructor argument rather than a template parameter, so `--capacity` can
change it without recompiling. The storage is a single heap allocation made at construction.
Capacity must be a power of two (checked in the constructor), which lets `index & mask` replace
a modulo.

**Monotonic indices**

A very short amount of research revealed monotonic indices to be the most straightforward
and efficient way to handle a circular buffer. It provides clear invariants, strict rules
for implementing each method, and removes any need for an extra unused space, extra count
field, etc.

### mutex_queue.hpp

This is the baseline for the SPSC comparison, so I made it very simple. It's still a
ring, but with one `std::mutex` locked for every operation, including for getting the 
current number of `Events` in the queue.

### spsc_ring_buffer.hpp

**Memory ordering**

Only the producer writes `head_` and only the consumer writes `tail_`, so each thread reads its
own index with relaxed ordering. It reads the other thread's index with acquire and then publishes
its own with release. This guarantees the consumer sees a fully written element before
it sees the new `head_`, and the producer only reuses a slot after the consumer is done with it.

`size_approx()` only needs an estimate for statistics, so it uses relaxed loads
for performance. This does run the risk of `tail_` advancing past `head_` between
the reads and giving a negative size, so it returns 0 if that happens.

**Cache line alignment**

The indices are separated by cache lines by default. The exact alignment I used
is 128 bytes because Apple M-series (which I am developing on) cache lines are 128 bytes.
It should be noted that I'm benchmarking on an AMD Ryzen 7 7800X3D, which does use 64 bytes
cache lines. For the sake of simplicity, I am keeping the 128 byte alignment for benchmarking
at the expense of a slight increase in memory usage.

For the false sharing experiment, `head_` is always aligned and `tail_` is aligned iff
`PadIndices` is true to ensure false sharing occurs when false.

I also intend to add cached indices so each thread can avoid loading the index the 
other thread writes as much as possible, but I will return to it later to see how 
much it practically improves performance.

## Latency Monitoring

### latency_recorder.hpp

**Preallocated samples**

At the cost of 8 bytes per sample, every sample is stored instead of using a histogram
so we get exact percentiles. The buffer for the samples is allocated at construction, 
so `record()` does no memory allocation. Additionally, the buffer is initialized with
zeros at construction, so all the memory is already touched before the run starts.
When the buffer is full, samples are dropped and counted rather than growing the buffer mid-run.

`record()` is defined in the header so it can be inlined into the monitor.

### latency_monitor.cpp

**Keeping the hot path small**

`on_event()` runs between pops, so any time it takes delays the next pop and shows up as queue
latency. For performance, it does no allocation and no floating-point math, only integer operations. 
In line with this, average occupancy is added up as an integer sum and then divided once in 
`finish()`.

**Counting dropped events**

All four recorders have the same capacity and fill up together, so `samples_dropped` counts
events rather than individual samples.

### latency_stats.cpp

**Percentile definition**

Percentiles use nearest-rank: pN is the ceil(N/100 * count)-th smallest sample. Every reported
percentile is therefore a latency that really occurred, with no interpolation between samples.

**Sorting a copy**

`summarize()` takes a read-only span and sorts its own copy. Sorting in place would save memory,
but it would reorder the caller's data and force the recorder to have both a const and a
non-const `samples()`. With a copy, one const `samples()` is enough and the samples stay in
arrival order. The cost is one temporary copy per stage. Since this is all done after the run is
over, it has no impact on the pipeline's performance that we care about.

**Mean and standard deviation**

To avoid extra floating point imprecision, the samples are summed up rather than using
a more memory-efficient online algorithm. The sum is an `int64_t`, which holds about 
292 years of total latency in nanoseconds, so overflow isn't practical. The standard deviation 
is the population version (divide by `count`), which is also well defined for a single sample.
