#pragma once
#include "store_runtime.hpp"
#include <set>
#include <vector>
namespace store {
struct QueueEntry { fpkgi::CatalogItem item; bool paused=false,failed=false; };
struct HistoryEntry { std::string name,version,result,when; };
using Counts=std::map<std::string,uint64_t>;
struct Activity {
    std::vector<QueueEntry> queue;
    std::vector<HistoryEntry> history;
    std::vector<std::string> events;
    std::set<std::string> seen,news;
    bool baseline=false,unread=false;
};
const size_t kActivityLimit=1024*1024;
std::string json_string(const std::string&);
std::string completed_record(const fpkgi::CatalogItem&);
std::string serialize_activity(const Activity&);
bool parse_activity(const std::string&,Activity&);
void observe_catalog(Activity&,const std::vector<fpkgi::CatalogItem>&);
void add_history(Activity&,const fpkgi::CatalogItem&,const std::string& result,const std::string& when);
std::string event_json(const fpkgi::CatalogItem&,const std::string& id,const std::string& type);
bool valid_event(const std::string&);
bool parse_counts(const std::string&,Counts&);
std::vector<fpkgi::CatalogItem> popular_apps(const std::vector<fpkgi::CatalogItem>&,const Counts&);
std::vector<fpkgi::CatalogItem> news_apps(const std::vector<fpkgi::CatalogItem>&,const std::set<std::string>&);
bool valid_content_range(const std::string&,uint64_t offset,uint64_t expected);
}
