#include "file_length.hpp"
#include "network_module.hpp"
#include "http_client.hpp"
#include "turbodl_download.hpp"
#include <algorithm>
#include "catalog.hpp"
#include "pem_bundle.hpp"
#include "embedded_ca_bundle.hpp"
#include "store_activity.hpp"
#include "mini_json.hpp"
#include <orbis/libkernel.h>
#include <sys/stat.h>

#include <orbis/Http.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Sysmodule.h>

#include <cstdio>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sstream>
#include <new>

#include <vector>
#include <unistd.h>
extern "C" {
// OpenOrbis v0.5.4 exports these symbols but its public headers omit their parameters.
int32_t psxpHttpSetResponseHeaderMaxSize(int32_t id, size_t bytes)
    __asm__("sceHttpSetResponseHeaderMaxSize");
int32_t fpkgiHttpSetAutoRedirect(int32_t id, int32_t enabled)
    __asm__("sceHttpSetAutoRedirect");
int32_t fpkgiHttpSetRecvTimeOut(int32_t id, uint32_t microseconds)
    __asm__("sceHttpSetRecvTimeOut");
int32_t psxpHttpAddHeader(int32_t request,const char* name,const char* value,uint32_t mode)
    __asm__("sceHttpAddRequestHeader");
int32_t fpkgiSslTerm(int32_t ssl_context) __asm__("sceSslTerm");
}

namespace fpkgi {
namespace {

const char* kUserAgent = "FPKGi-Native/1.03 (OpenOrbis PS4 Homebrew)";
const char* kHbStoreUserAgent =
    "StoreHAX/GL-0x14000000 FPKGi-Native/1.03 (OpenOrbis PS4 Homebrew)";
const char kHbStorePrefix[] = "https://api.pkg-zone.com/";
const size_t kNetPoolSize = 64 * 1024;
const size_t kSslPoolSize = 1024 * 1024;
const size_t kHttpPoolSize = 3 * 1024 * 1024;
// GitHub/CDN redirects may exceed the native default header budget.
const size_t kResponseHeaderLimit = 64 * 1024;
const size_t kResponseHeaderRetryLimit = 128 * 1024;
const uint32_t kHeaderTooLarge = 0x80431073U;
const int kMaxRedirects = 6;
const uint32_t kConnectTimeoutUs = 10 * 1000 * 1000;
const uint32_t kIoTimeoutUs = 30 * 1000 * 1000;

struct RequestHandles {
    int tmpl;
    int conn;
    int req;
    RequestHandles() : tmpl(-1), conn(-1), req(-1) {}
};

struct TrustStore {
    std::vector<std::string> certificates;
    std::vector<SslPem> pem;
    std::vector<SslPem*> roots;
};

void close_request(RequestHandles& handles) {
    if (handles.req >= 0) sceHttpDeleteRequest(handles.req);
    if (handles.conn >= 0) sceHttpDeleteConnection(handles.conn);
    if (handles.tmpl >= 0) sceHttpDeleteTemplate(handles.tmpl);
    handles.req = handles.conn = handles.tmpl = -1;
}

std::string native_error(const char* operation, int32_t code) {
    std::ostringstream out;
    out << operation << " failed (0x";
    out.setf(std::ios::hex, std::ios::basefield);
    out.width(8);
    out.fill('0');
    out << static_cast<uint32_t>(code) << ")";
    return out.str();
}

bool load_https_trust(int http_context, TrustStore*& trust, std::string& error) {
    // The pinned Mozilla CA set is part of the executable. Do not rely on
    // stdio or the /app0 mount to read it at startup; TLS verification stays on.
    const std::string bundle(kEmbeddedCaBundle, sizeof(kEmbeddedCaBundle) - 1);

    TrustStore* value = new (std::nothrow) TrustStore;
    if (!value) {
        error = "cannot allocate HTTPS trust store";
        return false;
    }
    if (!parse_pem_bundle(bundle, value->certificates, error)) {
        delete value;
        return false;
    }
    value->pem.reserve(value->certificates.size());
    value->roots.reserve(value->certificates.size());
    for (size_t i = 0; i < value->certificates.size(); ++i) {
        SslPem pem;
        pem.ptr = &value->certificates[i][0];
        pem.size = value->certificates[i].size();
        value->pem.push_back(pem);
    }
    for (size_t i = 0; i < value->pem.size(); ++i) value->roots.push_back(&value->pem[i]);

    const int result = sceHttpsLoadCert(http_context, static_cast<int32_t>(value->roots.size()),
                                        &value->roots[0], 0, 0);
    if (result < 0) {
        error = native_error("sceHttpsLoadCert", result);
        delete value;
        return false;
    }
    trust = value;
    return true;
}

std::string trim(const std::string& value) {
    size_t begin = 0;
    while (begin < value.size() && (value[begin] == ' ' || value[begin] == '\t')) ++begin;
    size_t end = value.size();
    while (end > begin && (value[end - 1] == ' ' || value[end - 1] == '\t' ||
                           value[end - 1] == '\r' || value[end - 1] == '\n')) --end;
    return value.substr(begin, end - begin);
}

std::string lower_ascii(std::string value) {
    for (size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];
        if (c >= 'A' && c <= 'Z') value[i] = static_cast<char>(c - 'A' + 'a');
    }
    return value;
}

bool header_value(const char* headers, size_t header_size, const char* name, std::string& value) {
    if (!headers || !header_size || header_size > kResponseHeaderRetryLimit) return false;
    const std::string block(headers, header_size);
    std::istringstream stream(block);
    std::string line;
    const std::string wanted = lower_ascii(name);
    while (std::getline(stream, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.resize(line.size() - 1);
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        if (lower_ascii(trim(line.substr(0, colon))) == wanted) {
            value = trim(line.substr(colon + 1));
            return true;
        }
    }
    return false;
}

bool is_hb_store_origin(const std::string& url) {
    return url.compare(0, sizeof(kHbStorePrefix) - 1, kHbStorePrefix) == 0;
}

const char* user_agent_for_url(const std::string& url) {
    return is_hb_store_origin(url) ? kHbStoreUserAgent : kUserAgent;
}

bool open_get(int http_context, const std::string& url, RequestHandles& handles,
              int32_t& status, std::string& redirect, std::string& error, uint64_t offset=0, const std::string* body=nullptr,bool image=false,size_t header_limit=kResponseHeaderLimit,int32_t* send_code=nullptr,uint64_t limit=0) {
    handles.tmpl = sceHttpCreateTemplate(http_context, user_agent_for_url(url),
                                         ORBIS_HTTP_VERSION_1_1, 1);
    if (handles.tmpl < 0) {
        error = native_error("sceHttpCreateTemplate", handles.tmpl);
        return false;
    }
    // Set on the template before creating its children; older SDK headers
    // declare this symbol without arguments, hence the ABI alias above.
    const int header_policy=psxpHttpSetResponseHeaderMaxSize(handles.tmpl,header_limit);
    handles.conn = sceHttpCreateConnectionWithURL(handles.tmpl, url.c_str(), true);
    if (handles.conn < 0) {
        error = native_error("sceHttpCreateConnectionWithURL", handles.conn);
        return false;
    }
    // libSceHttp method 1 is POST; decltype keeps compatibility with the SDK's enum.
    const auto method=body?static_cast<decltype(ORBIS_METHOD_GET)>(1):ORBIS_METHOD_GET;
    handles.req = sceHttpCreateRequestWithURL(handles.conn, method, url.c_str(), body?body->size():0);
    if (handles.req < 0) {
        error = native_error("sceHttpCreateRequestWithURL", handles.req);
        return false;
    }

    // Also apply on the individual request. This covers firmware where
    // options set on the template do not propagate to a request.
    const int request_policy=psxpHttpSetResponseHeaderMaxSize(handles.req,header_limit);
    if(header_policy<0&&request_policy<0){
        // Preserve compatibility with requests whose headers already fit.
        const auto warning=native_error("set response header size",request_policy);
        std::fprintf(stderr,"%s\n",warning.c_str());
    }
    int policy_result = fpkgiHttpSetAutoRedirect(handles.req, 0);
    if (policy_result < 0) {
        error = native_error("disable automatic redirects", policy_result);
        return false;
    }
    const bool quick=body||image||url.find("/wp-json/psxploits-store/v1/stats?")!=std::string::npos;
    policy_result = sceHttpSetResolveTimeOut(handles.req, quick?5000000:kConnectTimeoutUs);
    if (policy_result < 0) {
        error = native_error("set resolve timeout", policy_result);
        return false;
    }
    policy_result = sceHttpSetConnectTimeOut(handles.req, quick?5000000:kConnectTimeoutUs);
    if (policy_result < 0) {
        error = native_error("set connect timeout", policy_result);
        return false;
    }
    policy_result = sceHttpSetSendTimeOut(handles.req, quick?5000000:kIoTimeoutUs);
    if (policy_result < 0) {
        error = native_error("set send timeout", policy_result);
        return false;
    }
    policy_result = fpkgiHttpSetRecvTimeOut(handles.req, quick?5000000:kIoTimeoutUs);
    if (policy_result < 0) {
        error = native_error("set receive timeout", policy_result);
        return false;
    }

    if(image){
        if(psxpHttpAddHeader(handles.req,"Accept","image/png,image/jpeg;q=0.9,*/*;q=0.1",0)<0||
           psxpHttpAddHeader(handles.req,"Accept-Encoding","identity",0)<0){error="cannot set image request headers";return false;}
    }
    if(offset||limit){
        const std::string range="bytes="+std::to_string(offset)+"-"+(limit?std::to_string(limit-1):"");
        if(limit&&psxpHttpAddHeader(handles.req,"Accept-Encoding","identity",0)<0){error="cannot request raw range";return false;}
        if(psxpHttpAddHeader(handles.req,"Range",range.c_str(),0)<0){error="cannot set Range header";return false;}
    }
    if(body&&psxpHttpAddHeader(handles.req,"Content-Type","application/json",0)<0){error="cannot set JSON header";return false;}
    const int send_result = sceHttpSendRequest(handles.req, body?const_cast<char*>(body->data()):nullptr, body?body->size():0);
    if (send_code)*send_code=send_result;
    if (send_result < 0) {
        error = native_error("sceHttpSendRequest", send_result);
        if(static_cast<uint32_t>(send_result)==kHeaderTooLarge)error+=" - response header too large";
        return false;
    }
    const int status_result = sceHttpGetStatusCode(handles.req, &status);
    if (status_result < 0) {
        error = native_error("sceHttpGetStatusCode", status_result);
        return false;
    }

    if (status >= 300 && status < 400) {
        char* headers = 0;
        size_t header_size = 0;
        const int header_result = sceHttpGetAllResponseHeaders(handles.req, &headers, &header_size);
        if (header_result < 0) {
            error = native_error("sceHttpGetAllResponseHeaders", header_result);
            return false;
        }
        if (!header_value(headers, header_size, "location", redirect)) {
            error = "redirect response did not contain Location";
            return false;
        }
    }
    return true;
}

bool open_final_get(int http_context, const std::string& initial_url, RequestHandles& handles,
                    int32_t& status, std::string& final_url, std::string& error,uint64_t offset=0,bool image=false,uint64_t limit=0) {
    if (!validate_http_url(initial_url, error)) return false;
    const bool pin_hb_store_origin = is_hb_store_origin(initial_url);
    std::string url = initial_url;
    for (int redirects = 0; redirects <= kMaxRedirects; ++redirects) {
        std::string location;
        int32_t send_code=0;
        if (!open_get(http_context,url,handles,status,location,error,offset,nullptr,image,kResponseHeaderLimit,&send_code,limit)) {
            close_request(handles);
            // Retry an idempotent GET once with a fresh request and more header space.
            // No package bytes have been written yet; the Range offset is unchanged.
            if(static_cast<uint32_t>(send_code)!=kHeaderTooLarge||
               !open_get(http_context,url,handles,status,location,error,offset,nullptr,image,kResponseHeaderRetryLimit,nullptr,limit)){
                close_request(handles);return false;
            }
        }
        if (status < 300 || status >= 400) {
            error.clear();final_url = url;
            return true;
        }
        close_request(handles);
        if (redirects == kMaxRedirects) {
            error = "too many HTTP redirects";
            return false;
        }
        std::string next;
        if (!resolve_redirect_url(url, location, next, error)) return false;
        if (pin_hb_store_origin && !is_hb_store_origin(next)) {
            error = "HB-Store redirect left the authorized origin";
            return false;
        }
        url.swap(next);
    }
    error = "too many HTTP redirects";
    return false;
}

std::string status_error(int32_t status) {
    std::ostringstream out;
    out << "HTTP request failed with status " << status;
    return out.str();
}

// TurboDL worker transport. Use an independent template/request for every
// bounded range, retaining the store's trust store, origin and redirect policy.
turbodl::Result read_chunk(int context,const std::string& url,uint64_t start,uint64_t end,
                            uint64_t expected,unsigned char* output,CancelCallback cancel,
                            void* user,std::string& error){
    struct Scope {
        RequestHandles handles;
        ~Scope(){close_request(handles);}
    } scope;
    auto& h=scope.handles;
    int32_t status=0;
    std::string target;
    if(!open_final_get(context,url,h,status,target,error,start,false,end+1))return turbodl::Retry;
    if(cancel&&cancel(user)){error="download interrupted";return turbodl::Failed;}
    if(status==200||status==416||status==405)return turbodl::SingleStream;
    if(status!=206){
        error=status_error(status);
        return (status==408||status>=500)?turbodl::Retry:turbodl::Failed;
    }
    char* headers=nullptr;size_t length=0;
    std::string range,encoding;
    const auto exact="bytes "+std::to_string(start)+"-"+std::to_string(end)+"/"+std::to_string(expected);
    if(sceHttpGetAllResponseHeaders(h.req,&headers,&length)<0||
       !header_value(headers,length,"content-range",range)||lower_ascii(range)!=exact||
       (header_value(headers,length,"content-encoding",encoding)&&lower_ascii(encoding)!="identity")){
        error="invalid TurboDL range";return turbodl::Failed;
    }
    const size_t wanted=size_t(end-start+1);
    size_t off=0;
    while(off<wanted){
        if(cancel&&cancel(user)){error="download interrupted";return turbodl::Failed;}
        const auto cap=static_cast<uint32_t>(std::min<size_t>(256*1024,wanted-off));
        int n=sceHttpReadData(h.req,output+off,cap);
        if(n<=0){error=n<0?native_error("sceHttpReadData",n):"short TurboDL range";return turbodl::Retry;}
        if(unsigned(n)>cap){error="response too long";return turbodl::Failed;}
        off+=size_t(n);
    }
    unsigned char extra=0;
    const int more=sceHttpReadData(h.req,&extra,1);
    if(more!=0){error="invalid TurboDL response length";return more<0?turbodl::Retry:turbodl::Failed;}
    return turbodl::Complete;
}

} // namespace

HttpClient::HttpClient()
    : net_pool_(-1), ssl_context_(-1), http_context_(-1), trust_store_(0) {}
HttpClient::~HttpClient() { shutdown(); }

bool HttpClient::initialize(std::string& error) {
    if (http_context_ >= 0) return true;
    int result = load_network_module();
    if (result < 0) {
        error = native_error("load NET module", result);
        return false;
    }
    result = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
    if (result < 0) {
        error = native_error("load HTTP module", result);
        return false;
    }
    result = sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
    if (result < 0) {
        error = native_error("load SSL module", result);
        return false;
    }
    result = sceNetInit();
    if (result < 0) {
        error = native_error("sceNetInit", result);
        return false;
    }
    net_pool_ = sceNetPoolCreate("FPKGiNativeNet", kNetPoolSize, 0);
    if (net_pool_ < 0) {
        error = native_error("sceNetPoolCreate", net_pool_);
        shutdown();
        return false;
    }
    ssl_context_ = sceSslInit(kSslPoolSize);
    if (ssl_context_ < 0) {
        error = native_error("sceSslInit", ssl_context_);
        shutdown();
        return false;
    }
    http_context_ = sceHttpInit(net_pool_, ssl_context_, kHttpPoolSize);
    if (http_context_ < 0) {
        error = native_error("sceHttpInit", http_context_);
        shutdown();
        return false;
    }
    TrustStore* trust = 0;
    if (!load_https_trust(http_context_, trust, error)) {
        shutdown();
        return false;
    }
    trust_store_ = trust;
    return true;
}

void HttpClient::shutdown() {
    if (http_context_ >= 0) sceHttpTerm(http_context_);
    if (trust_store_) delete static_cast<TrustStore*>(trust_store_);
    if (ssl_context_ >= 0) fpkgiSslTerm(ssl_context_);
    if (net_pool_ >= 0) sceNetPoolDestroy(net_pool_);
    trust_store_ = 0;
    http_context_ = ssl_context_ = net_pool_ = -1;
}

bool HttpClient::get_text(const std::string& url, size_t max_bytes, std::string& output,
                          std::string& error,bool image) {
    RequestHandles handles;
    int32_t status = 0;
    std::string final_url;
    if (!open_final_get(http_context_, url, handles, status, final_url, error,0,image)) return false;
    if (status != 200) {
        error = status_error(status);
        close_request(handles);
        return false;
    }

    output.clear();
    std::vector<char> buffer(32 * 1024);
    for (;;) {
        const int count = sceHttpReadData(handles.req, &buffer[0], static_cast<uint32_t>(buffer.size()));
        if (count < 0) {
            error = native_error("sceHttpReadData", count);
            close_request(handles);
            return false;
        }
        if (count == 0) break;
        if (static_cast<size_t>(count) > max_bytes - output.size()) {
            error = "HTTP response exceeded size limit";
            close_request(handles);
            return false;
        }
        output.append(&buffer[0], static_cast<size_t>(count));
    }
    close_request(handles);
    return true;
}

bool HttpClient::post_json(const std::string& url,const std::string& body,int32_t& status,std::string& error){
    status=0;
    if(url.compare(0,8,"https://")!=0||!validate_http_url(url,error)||body.size()>512)return false;
    RequestHandles handles;std::string redirect;
    // Do not redirect event POSTs, especially to another origin.
    bool ok=open_get(http_context_,url,handles,status,redirect,error,0,&body);
    if(ok&&status>=200&&status<300){
        std::string response;char chunk[1024];
        for(;;){
            const int n=sceHttpReadData(handles.req,chunk,sizeof(chunk));
            if(n<0||static_cast<size_t>(n)>4096-response.size()){ok=false;break;}
            if(n==0)break;
            response.append(chunk,static_cast<size_t>(n));
        }
        if(ok)try{auto j=parse_json(response);auto ack=j.get("ok");ok=ack&&ack->is_bool()&&ack->as_bool();}catch(...){ok=false;}
    }else ok=false;
    close_request(handles);
    return ok;
}

bool HttpClient::download(const std::string& url, const char* destination, uint64_t expected_size,
                          ProgressCallback callback, void* user, uint64_t& downloaded_bytes,
                          std::string& error, CancelCallback cancel) {
    RequestHandles handles;int32_t status=0;std::string final_url;
    downloaded_bytes=0;
    if(cancel&&cancel(user)){error="download interrupted";return false;}
    // Open the existing partial without following a symlink.
    int existing=open(destination,O_RDONLY|O_NOFOLLOW);
    if(existing>=0){
        OrbisKernelStat info={};
        const bool ok=sceKernelFstat(existing,&info)==0&&S_ISREG(info.st_mode)&&fpkgi::file_length(existing,downloaded_bytes);
        close(existing);
        if(!ok||downloaded_bytes>expected_size){error="invalid partial file size";return false;}
    }else if(errno!=ENOENT){error="cannot securely inspect partial file";return false;}
    if(callback)callback(downloaded_bytes,expected_size,user);
    if(downloaded_bytes==expected_size)return true; // Caller still verifies complete SHA-256.
    auto result=turbodl::run_download(http_context_,url,destination,expected_size,downloaded_bytes,
                                       callback,cancel,user,read_chunk,error);
    if(result!=turbodl::SingleStream)return result==turbodl::Complete;
    if(cancel&&cancel(user)){error="download interrupted";return false;}
    const uint64_t requested=downloaded_bytes;
    if(!open_final_get(http_context_,url,handles,status,final_url,error,requested))return false;
    if(cancel&&cancel(user)){close_request(handles);error="download interrupted";return false;}
    if(requested&&status==206){
        char* headers=nullptr;size_t length=0;std::string range;
        if(sceHttpGetAllResponseHeaders(handles.req,&headers,&length)<0||
            !header_value(headers,length,"content-range",range)||!store::valid_content_range(range,requested,expected_size)){
            error="server returned invalid Content-Range; partial kept";close_request(handles);return false;
        }
    }else if(status==200){
        // A server without Range support can send the complete object. Restart
        // safely; do not append it to the old bytes.
        downloaded_bytes=0;
    }else{error=status_error(status);close_request(handles);return false;}
    int content_length_type=0;size_t content_length=0;
    if(sceHttpGetResponseContentLength(handles.req,&content_length_type,&content_length)>=0&&
        static_cast<uint64_t>(content_length)>expected_size-downloaded_bytes){
        error="HTTP response Content-Length exceeded remaining package size";close_request(handles);return false;
    }
    if(cancel&&cancel(user)){close_request(handles);error="download interrupted";return false;}
    const int flags=downloaded_bytes?O_WRONLY|O_APPEND|O_NOFOLLOW:O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW;
    const int fd=open(destination,flags,0600);
    if(fd<0){error="cannot securely open partial package";close_request(handles);return false;}
    OrbisKernelStat info={};
    uint64_t length_on_disk=0;
    if(sceKernelFstat(fd,&info)!=0||!S_ISREG(info.st_mode)||!fpkgi::file_length(fd,length_on_disk)||length_on_disk!=downloaded_bytes){
        error="partial changed before resume";close(fd);close_request(handles);return false;
    }
    if(callback)callback(downloaded_bytes,expected_size,user);
    std::vector<unsigned char> buffer(256*1024);bool ok=true;
    for(;;){
        if(cancel&&cancel(user)){error="download interrupted";ok=false;break;}
        const int count=sceHttpReadData(handles.req,&buffer[0],static_cast<uint32_t>(buffer.size()));
        if(cancel&&cancel(user)){error="download interrupted";ok=false;break;}
        if(count<0){error=native_error("sceHttpReadData",count);ok=false;break;}
        if(count==0)break;
        const uint64_t amount=static_cast<uint64_t>(count);
        if(amount>expected_size-downloaded_bytes){error="HTTP body exceeded remaining size";ok=false;break;}
        size_t offset=0;
        while(offset<static_cast<size_t>(count)){
            ssize_t n=write(fd,&buffer[offset],static_cast<size_t>(count)-offset);
            if(n<0&&errno==EINTR)continue;
            if(n<=0){error="failed to write partial package";ok=false;break;}
            offset+=static_cast<size_t>(n);
        }
        downloaded_bytes+=offset;
        if(!ok)break;
        if(callback)callback(downloaded_bytes,expected_size,user);
    }
    if(ok&&downloaded_bytes!=expected_size){error="incomplete package download";ok=false;}
    // Flush even on pause or network failure, so the file is resumable.
    if(fsync(fd)!=0){error="failed to sync partial package";ok=false;}
    if(close(fd)!=0){error="failed to close partial package";ok=false;}
    close_request(handles);return ok;
}
} // namespace fpkgi
