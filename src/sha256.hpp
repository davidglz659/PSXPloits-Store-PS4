#pragma once

#include <stdio.h>
#include <stdint.h>
#include <string>

namespace fpkgi {
std::string sha256_bytes(const std::string& value);
bool sha256_fd(int fd, uint64_t expected_size, std::string& digest, std::string& error);
bool sha256_stream(FILE* file, std::string& digest, std::string& error);
}
