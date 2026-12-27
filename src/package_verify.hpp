#pragma once

#include <stdint.h>
#include <string>

namespace fpkgi {

struct PackageVerification {
    uint64_t actual_size;
    std::string actual_sha256;
    bool magic_valid;

    PackageVerification() : actual_size(0), magic_valid(false) {}
};

bool verify_package_file(const char* path, uint64_t expected_size, const std::string& expected_sha256,
                         PackageVerification& result, std::string& error);

// Read the actual PS4 CNT content ID to validate the downloaded file.
bool read_package_content_id(const char* path, const std::string& expected_title_id,
                             std::string& content_id, std::string& error, uint64_t base_size=0);

} // namespace fpkgi
