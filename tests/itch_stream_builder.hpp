#pragma once

// Builds framed ITCH byte streams (length-prefixed messages) for tests.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace markettick::test {

class ItchStreamBuilder {
public:
    /// Appends a framed message: common header plus `extra` filler bytes of body.
    ItchStreamBuilder& message(char type, std::uint64_t ts_ns, std::size_t extra = 1) {
        const std::size_t len = 11 + extra;
        be(len, 2);
        bytes_.push_back(static_cast<std::byte>(type));
        be(0, 2);  // stock locate
        be(0, 2);  // tracking number
        be(ts_ns, 6);
        for (std::size_t i = 0; i < extra; ++i) bytes_.push_back(std::byte{0x20});
        return *this;
    }

    /// Appends raw bytes (for building malformed streams).
    ItchStreamBuilder& raw(std::initializer_list<std::uint8_t> b) {
        for (auto v : b) bytes_.push_back(static_cast<std::byte>(v));
        return *this;
    }

    [[nodiscard]] const std::vector<std::byte>& bytes() const { return bytes_; }

private:
    void be(std::uint64_t v, int width) {
        for (int i = width - 1; i >= 0; --i) {
            bytes_.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xff));
        }
    }

    std::vector<std::byte> bytes_;
};

}  // namespace markettick::test
