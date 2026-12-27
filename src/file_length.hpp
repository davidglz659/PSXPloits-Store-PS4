#pragma once
#include <cstdint>
#include <unistd.h>

namespace fpkgi {
// Measure the already-open regular file in bytes, independent of stat layout.
// Restore the cursor for the PKG header read. Resume writers use O_APPEND.
inline bool file_length(int fd, uint64_t& bytes) {
    const off_t end = lseek(fd, 0, SEEK_END);
    if (end < 0 || lseek(fd, 0, SEEK_SET) != 0) return false;
    bytes = static_cast<uint64_t>(end);
    return true;
}
}
