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