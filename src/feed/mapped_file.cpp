#include "markettick/mapped_file.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <system_error>
#include <utility>

namespace markettick {

namespace {

[[noreturn]] void throw_errno(const std::string& what) {
    throw std::system_error(errno, std::generic_category(), what);
}

}  // namespace

MappedFile::MappedFile(const std::filesystem::path& path) {
    const int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) throw_errno("open " + path.string());

    struct stat st {};
    if (::fstat(fd, &st) != 0) {
        const int saved = errno;
        ::close(fd);
        errno = saved;
        throw_errno("fstat " + path.string());
    }
    size_ = static_cast<std::size_t>(st.st_size);

    if (size_ > 0) {
        void* p = ::mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd, 0);
        if (p == MAP_FAILED) {
            const int saved = errno;
            ::close(fd);
            errno = saved;
            throw_errno("mmap " + path.string());
        }
        ::madvise(p, size_, MADV_SEQUENTIAL);
        data_ = static_cast<const std::byte*>(p);
    }
    ::close(fd);  // the mapping stays valid after close
}

MappedFile::~MappedFile() { reset(); }

MappedFile::MappedFile(MappedFile&& other) noexcept
    : data_(std::exchange(other.data_, nullptr)), size_(std::exchange(other.size_, 0)) {}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        reset();
        data_ = std::exchange(other.data_, nullptr);
        size_ = std::exchange(other.size_, 0);
    }
    return *this;
}

void MappedFile::reset() noexcept {
    if (data_ != nullptr) {
        // munmap takes a non-const pointer; the mapping was created by us.
        ::munmap(const_cast<std::byte*>(data_), size_);
        data_ = nullptr;
        size_ = 0;
    }
}

std::size_t MappedFile::prefault(std::size_t offset, std::size_t length) const noexcept {
    if (offset >= size_) return 0;
    if (length > size_ - offset) length = size_ - offset;
    const auto page = static_cast<std::size_t>(::sysconf(_SC_PAGESIZE));
    std::size_t sum = 0;
    for (std::size_t i = offset; i < offset + length; i += page) {
        sum += std::to_integer<std::size_t>(data_[i]);
    }
    if (length > 0) sum += std::to_integer<std::size_t>(data_[offset + length - 1]);
    return sum;
}

}  // namespace markettick
