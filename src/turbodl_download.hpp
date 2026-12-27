#pragma once
#include "http_client.hpp"

namespace fpkgi { namespace turbodl {
enum Result { Complete, SingleStream, Retry, Failed };
// A successful read must return exactly the requested inclusive interval.
typedef Result (*Read)(int,const std::string&,uint64_t,uint64_t,uint64_t,
                       unsigned char*,CancelCallback,void*,std::string&);
Result run_download(int context,const std::string& url,const char* path,uint64_t expected,
                    uint64_t& done,ProgressCallback progress,CancelCallback cancel,
                    void* user,Read read_range,std::string& error);
}}
