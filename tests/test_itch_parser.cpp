// Starter tests for the ITCH parser. Messages are built by hand from the spec so each test
// documents the exact byte layout it expects. Remove DISABLED_ as you implement each type.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "markettick/itch_parser.hpp"

namespace mt = markettick;

namespace {

/// Little helper for writing big-endian ITCH fields.
class MessageBuilder {
public:
    MessageBuilder& u8(std::uint8_t v) {
        bytes_.push_back(static_cast<std::byte>(v));
        return *this;
    }
    MessageBuilder& ch(char c) { return u8(static_cast<std::uint8_t>(c)); }
    MessageBuilder& be(std::uint64_t v, int width) {
        for (int i = width - 1; i >= 0; --i) u8(static_cast<std::uint8_t>(v >> (8 * i)));
        return *this;
    }
    /// Common 11-byte header: type, stock locate, tracking number, 6-byte timestamp.
    MessageBuilder& header(char type, std::uint16_t locate, std::uint16_t tracking,
                           std::uint64_t ts_ns) {
        return ch(type).be(locate, 2).be(tracking, 2).be(ts_ns, 6);
    }
    [[nodiscard]] mt::RawMessage raw() const { return {bytes_, 0, 0}; }

private:
    std::vector<std::byte> bytes_;
};

constexpr std::uint64_t kTs = 34'200'000'000'123ULL;  // 09:30:00.000000123

}  // namespace

TEST(ItchParser, ParsesSystemEventHeader) {
    MessageBuilder b;
    b.header('S', 0, 7, kTs).ch('Q');  // 'Q' = start of market hours. Total length 12.

    mt::ItchParser parser;
    mt::Event ev;
    ASSERT_EQ(parser.parse(b.raw(), ev), mt::ParseResult::ok);
    EXPECT_EQ(mt::itch_type(ev), 'S');
    EXPECT_EQ(ev.tracking_number, 7);
    EXPECT_EQ(ev.exchange_ts_ns, kTs);
}

TEST(ItchParser, ParsesAddOrderHeader) {
    MessageBuilder b;
    b.header('A', 13, 0, kTs)
        .be(123456789, 8)                                 // order reference number
        .ch('B')                                          // buy/sell indicator
        .be(100, 4);                                      // shares
    for (char c : std::string_view("AAPL    ")) b.ch(c);  // stock, 8 bytes space-padded
    b.be(1'234'500, 4);                                   // price 123.4500 (4 implied decimals)
    // Total length 36.

    mt::ItchParser parser;
    mt::Event ev;
    ASSERT_EQ(parser.parse(b.raw(), ev), mt::ParseResult::ok);
    EXPECT_EQ(mt::itch_type(ev), 'A');
    EXPECT_EQ(ev.stock_locate, 13);
    EXPECT_EQ(ev.exchange_ts_ns, kTs);

    const auto* add = std::get_if<mt::AddOrder>(&ev.msg_info);
    ASSERT_NE(add, nullptr);
    EXPECT_EQ(add->order_ref_number, 123456789u);
    EXPECT_EQ(add->buy_sell, 'B');
    EXPECT_EQ(add->shares, 100u);
    EXPECT_EQ(std::string_view(add->stock.data(), add->stock.size()), "AAPL    ");
    EXPECT_EQ(static_cast<std::uint32_t>(add->price), 1'234'500u);
}

TEST(ItchParser, RejectsTruncatedMessage) {
    MessageBuilder b;
    b.header('A', 13, 0, kTs).be(123456789, 8);  // Add Order cut short

    mt::ItchParser parser;
    mt::Event ev;
    EXPECT_EQ(parser.parse(b.raw(), ev), mt::ParseResult::malformed);
    EXPECT_EQ(parser.counters().malformed, 1u);
}

TEST(ItchParser, SkipsUnsupportedType) {
    MessageBuilder b;
    b.header('Y', 13, 0, kTs);  // Reg SHO restriction: valid, but not in our subset
    for (char c : std::string_view("AAPL    ")) b.ch(c);
    b.ch('0');  // Total length 20.

    mt::ItchParser parser;
    mt::Event ev;
    EXPECT_EQ(parser.parse(b.raw(), ev), mt::ParseResult::unsupported);
}
