// Drive the production HTTP download loop with deterministic local responses.
// The test fixture deliberately reports a wrong stat size. No network or SDK.
#include <orbis/Http.h>
#include <orbis/libkernel.h>
#include "http_client.hpp"
#include "package_verify.hpp"
#include "sha256.hpp"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <unistd.h>
#include <cstdio>
#include <atomic>
#include <algorithm>
#include <iterator>

static thread_local int status=206;
static std::atomic<int> requests(0),active(0),peak(0),faults(0);
static thread_local std::string range,body,headers;
static thread_local size_t cursor=0;
static std::string blob,mode;
static std::atomic<bool> paused(false);
static std::atomic<uint64_t> first(0);
static uint64_t reported=0;
static void capture(uint64_t n,uint64_t total,void*){
    assert(total==blob.size()&&n<=total&&n>=reported);
    reported=n;
    if(mode=="pause"&&n>=4*1024*1024)paused=true;
}
static bool stop(void*){return paused.load();}
int32_t sceKernelFstat(int fd,OrbisKernelStat* info){
    int rc=fstat(fd,info);
    if(!rc)info->st_size=108352;
    return rc;
}
int sceHttpGetStatusCode(int,int32_t* value){*value=status;return 0;}
int sceHttpGetAllResponseHeaders(int,char** data,size_t* n){
    *data=&headers[0];*n=headers.size();return 0;
}
int sceHttpReadData(int,void* data,uint32_t cap){
    if(!mode.empty()){
        const size_t amount=std::min<size_t>(cap,body.size()-cursor);
        if(amount)std::memcpy(data,body.data()+cursor,amount);
        cursor+=amount;return int(amount);
    }
    const size_t n=body.size();
    assert(n<=cap);
    std::memcpy(data,body.data(),n);
    body.clear();return int(n);
}
int sceHttpSendRequest(...){
    int i=++requests;
    if(mode.empty())return 0;
    cursor=0;headers.clear();
    if(mode=="ignore"){
        status=200;
        body=blob;
        return 0;
    }
    assert(range.find("bytes=")==0);
    auto dash=range.find('-');
    uint64_t start=std::stoull(range.substr(6,dash-6)),end=std::stoull(range.substr(dash+1));
    if(i==1)first=start;
    assert(end>=start&&end<blob.size());
    status=206;
    auto wrong=mode=="bad-range"?1:0;
    headers="Content-Range: bytes "+std::to_string(start+wrong)+"-"+std::to_string(end)+"/"+std::to_string(blob.size())+"\r\n";
    int count=++active;
    int seen=peak.load();while(seen<count&&!peak.compare_exchange_weak(seen,count)){}
    if(start==2*1024*1024)usleep(35000);
    else usleep(3000);
    body=blob.substr(start,end-start+1);
    if(mode=="short"||(mode=="retry"&&faults.fetch_add(1)==0))body.resize(1024);
    if(mode=="extra")body+="!";
    --active;
    return 0;
}
int sceHttpGetResponseContentLength(...){return -1;}
extern "C" int32_t sceHttpAddRequestHeader(int32_t,const char* name,const char* value,uint32_t){
    if(std::string(name)=="Range")range=value;
    return 0;
}
extern "C" int32_t sceHttpSetResponseHeaderMaxSize(int32_t,size_t){return 0;}
extern "C" int32_t sceHttpSetAutoRedirect(int32_t,int32_t){return 0;}
extern "C" int32_t sceHttpSetRecvTimeOut(int32_t,uint32_t){return 0;}
extern "C" int32_t sceSslTerm(int32_t){return 0;}
int sceHttpCreateConnectionWithURL(...){return 0;}
int sceHttpCreateRequestWithURL(...){range.clear();return 0;}
int sceHttpCreateTemplate(...){return 0;}
int sceHttpDeleteConnection(...){return 0;}
int sceHttpDeleteRequest(...){return 0;}
int sceHttpDeleteTemplate(...){return 0;}
int sceHttpInit(...){return 0;}
int sceHttpSetConnectTimeOut(...){return 0;}
int sceHttpSetResolveTimeOut(...){return 0;}
int sceHttpSetSendTimeOut(...){return 0;}
int sceHttpTerm(...){return 0;}
int sceHttpsLoadCert(...){return 0;}
int sceNetInit(...){return 0;}
int sceNetPoolCreate(...){return 0;}
int sceNetPoolDestroy(...){return 0;}
int sceSslInit(...){return 0;}
#include <orbis/Sysmodule.h>
int sceSysmoduleLoadModuleInternal(...){return 0;}
uint32_t sceSysmoduleLoadModuleInternal(OrbisSysModuleInternal){return 0;}

int main(){
    const char* path="build/download-test.part";
    const std::string url="https://example.test/test.pkg";
    std::string data(32,'z');data.replace(0,4,"\x7f\x43\x4e\x54");
    std::ofstream(path,std::ios::binary).write(data.data(),12);
    fpkgi::HttpClient http;uint64_t downloaded=0;std::string error;
    auto run=[&](){return http.download(url,path,32,nullptr,nullptr,downloaded,error);};
    headers="Content-Range: bytes 13-31/32\r\n";
    assert(!run()&&downloaded==12&&range=="bytes=12-");
    headers="Content-Range: bytes 12-31/32\r\n";
    body=data.substr(12);assert(run()&&downloaded==32&&range=="bytes=12-");
    fpkgi::PackageVerification result;
    assert(fpkgi::verify_package_file(path,32,fpkgi::sha256_bytes(data),result,error));
    assert(run()&&downloaded==32&&requests==2); // complete partial skips HTTP
    assert(truncate(path,12)==0);
    status=200;body=data;
    assert(run()&&downloaded==32&&requests==3); // no Range support
    assert(fpkgi::verify_package_file(path,32,fpkgi::sha256_bytes(data),result,error));
    assert(truncate(path,55443456)==0);
    assert(http.download(url,path,55443456,nullptr,nullptr,downloaded,error));
    assert(downloaded==55443456&&requests==3);
    assert(fpkgi::verify_package_file(path,55443456,"",result,error));
    assert(truncate(path,108352)==0);
    assert(!fpkgi::verify_package_file(path,55443456,"",result,error));
    std::remove(path);
    blob.resize(10*1024*1024+777);
    for(size_t i=0;i<blob.size();++i)blob[i]=char((i/65536+i*31)%251);
    blob.replace(0,4,"\x7f\x43\x4e\x54");
    auto exercise=[&](const std::string& kind){
        mode=kind;paused=false;reported=0;peak=0;requests=0;faults=0;first=0;
        return http.download(url,path,blob.size(),capture,nullptr,downloaded,error,stop);
    };
    auto disk=[&](){
        std::ifstream in(path,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
    };
    assert(exercise("parallel")&&disk()==blob&&peak>=2&&peak<=3&&requests==6);
    assert(reported==blob.size()&&downloaded==blob.size());
    std::remove(path);
    assert(!exercise("pause")&&paused&&downloaded==4*1024*1024);
    assert(disk()==blob.substr(0,downloaded));
    assert(exercise("resume")&&first==4*1024*1024&&requests==4&&disk()==blob);
    std::remove(path);
    assert(exercise("ignore")&&requests==2&&disk()==blob);
    std::remove(path);
    assert(!exercise("bad-range")&&requests==1&&disk().empty());
    assert(!exercise("extra")&&requests==1&&disk().empty());
    assert(!exercise("short")&&requests==3&&disk().empty());
    assert(exercise("retry")&&requests==7&&disk()==blob);
    std::remove(path);
    mode.clear();headers.clear();requests=0;
    int32_t code=0;
    status=200;body=R"({"ok":true})";
    assert(http.post_json(url,"{}",code,error)&&code==200);
    body=R"({"ok":false})";assert(!http.post_json(url,"{}",code,error));
    body="html";assert(!http.post_json(url,"{}",code,error));
    status=301;headers="Location: https://example.test/moved\r\n";
    assert(!http.post_json(url,"{}",code,error)&&code==301&&requests==4);
    std::cout<<"JSON acknowledgement and event redirect rejection passed\n";
    std::cout<<"TurboDL segmented bytes, out-of-order workers, pause/resume, HTTP 200, malformed ranges and retry passed\n";
    std::cout<<"Simulated stat error, partial reuse, HTTP 206/200 and digest checks passed\n";
}
