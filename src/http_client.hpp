#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string>

namespace fpkgi {

typedef bool (*CancelCallback)(void* user);
typedef void (*ProgressCallback)(uint64_t downloaded, uint64_t total, void* user);

class HttpClient {
public:
    HttpClient();
    ~HttpClient();

    bool initialize(std::string& error);
    void shutdown();
    bool get_text(const std::string& url, size_t max_bytes, std::string& output, std::string& error, bool image=false);
    bool get_image(const std::string& url,size_t max_bytes,std::string& output,std::string& error){return get_text(url,max_bytes,output,error,true);}
    bool post_json(const std::string& url,const std::string& body,int32_t& status,std::string& error);
    bool download(const std::string& url, const char* destination, uint64_t expected_size,
                  ProgressCallback callback, void* user, uint64_t& downloaded_bytes,
                  std::string& error, CancelCallback cancel = 0);

private:
    int net_pool_;
    int ssl_context_;
    int http_context_;
    void* trust_store_;
};

} // namespace fpkgi
