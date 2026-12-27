#pragma once
#include "catalog.hpp"
#include <map>
#include <vector>
#include <string>
namespace store {
const char kStoreTitleId[] = "PSXP00001";
#ifndef PSXP_VERSION
#define PSXP_VERSION "01.28"
#endif
const char kStoreVersion[] = PSXP_VERSION;
struct Installed {
    bool known=false, exists=false, updating=false;
    std::string version;
};
using InstalledMap = std::map<std::string,Installed>;
enum ItemStatus {Unknown, Available, InstalledApp, UpdateAvailable, Updating};
int compare_versions(const std::string&,const std::string&); // -2: incomparable
bool parse_sfo_version(const std::string&,const std::string& title_id,std::string& version);
ItemStatus item_status(const fpkgi::CatalogItem&,const InstalledMap&);
fpkgi::CatalogItem latest_store_update(const std::vector<fpkgi::CatalogItem>&);
bool contains_title(const std::vector<fpkgi::CatalogItem>&,const std::string&);
bool append_queue(std::vector<fpkgi::CatalogItem>&,const fpkgi::CatalogItem&,const std::string& active_title);
// PNG/JPEG originals from WordPress may exceed the old 512 KiB limit.
const size_t kCoverSlots=128, kCoverMax=4*1024*1024;
const size_t kCoverMemorySlots=16;
bool valid_cover(const std::string&);
std::string cover_record(const std::string& url,const std::string& data);
bool decode_cover_record(const std::string&,const std::string& url,std::string& data);
struct TransferRate {
    uint32_t tick=0;
    uint64_t previous=0;
    double rate=0;
    void reset(uint32_t now);
    void sample(uint32_t now,uint64_t current);
    uint64_t remaining(uint64_t current,uint64_t total) const;
};
}
