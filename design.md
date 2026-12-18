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
priority. I'll use std::variant and perhaps reconsider union for efficiency later on.
Since the variant is tied to the message type, we don't need a separate msg_type field
in Event. Instead, a constexpr in the extended message info and std::visit are used to
check the message type. This is slower than a direct single character check, so I may
return to undo it later.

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

### mutex_queue.hpp

**Monotonic indices**

A very short amount of research revealed monotonic indices to be the most straightforward
and efficient way to handle a circular buffer. It provides clear invariants, strict rules
for implementing each method, and removes any need for an extra unused space, extra count
field, etc.

### spsc_ring_buffer.hpp

**Cache line alignment**

The indices are separated by cache lines by default in this implementation. I also intend
to add cached indices so each thread can avoid loading the index the other thread writes
as much as possible, but I will return to it later to see how much it practically improves
performance.