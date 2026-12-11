#pragma once

#include <cstddef>
#include <filesystem>
#include <span>

namespace markettick {

/// Read-only memory mapping of a whole file (POSIX mmap; works on Linux and macOS).
///
/// Full-day ITCH files are ~10 GB decompressed, so mapping avoids copying them. Call prefault()
/// on the range you will replay before the run: otherwise the first touch of each page is a page
/// fault (and possibly disk I/O) inside the measured path.
class MappedFile {
public:
    /// Throws std::system_error on failure.
    explicit MappedFile(const std::filesystem::path& path);
    ~MappedFile();

    MappedFile(MappedFile&& other) noexcept;
    MappedFile& operator=(MappedFile&& other) noexcept;
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept { return {data_, size_}; }

    /// Touches every page in [offset, offset + length) so it is resident before replay.
    /// Returns a checksum only so the compiler cannot drop the reads.
    std::size_t prefault(std::size_t offset, std::size_t length) const noexcept;

private:
    void reset() noexcept;

    const std::byte* data_ = nullptr;
    std::size_t size_ = 0;
};

}  // namespace markettick
