// Port of TurboDL src/dl.c, Copyright (c) 2026 regalstreak. MIT, LICENSES/TurboDL-MIT.txt.
// Keep only a bounded window in flight. Unlike sparse pwrite + .dlstate, a
// .part file is always the contiguous prefix understood by older PSXPloits.
#include "turbodl_download.hpp"
#include "file_length.hpp"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#ifdef ORBIS
#include <orbis/libkernel.h>
#endif

namespace fpkgi { namespace turbodl {
namespace {
const uint64_t CHUNK_SIZE=2ULL*1024*1024;
const unsigned MAX_CONNS=3;
enum { C_TODO=0,C_BUSY=1,C_DONE=2 };

struct dlctx_t {
    const std::string& url;
    uint64_t size,base,chunk;
    uint64_t& done;
    uint32_t nchunks=0,pick=0,commit=0;
    std::vector<uint8_t> cmap;
    int fd=-1,context=-1;
    Read read_range;
    ProgressCallback progress;
    CancelCallback cancel;
    void* user;
    pthread_mutex_t lock;
    pthread_cond_t cv;
    std::atomic<bool> stop{false};
    Result result=Complete;
    std::string message;
    dlctx_t(const std::string& u,uint64_t s,uint64_t& pos)
        :url(u),size(s),base(pos),chunk(CHUNK_SIZE),done(pos) {}
};

static uint64_t chunk_len(dlctx_t *d,uint32_t c) {
    uint64_t s=d->base+(uint64_t)c*d->chunk, e=s+d->chunk;
    if(e>d->size)e=d->size;
    return e-s;
}

static int next_chunk(dlctx_t *d) {
    int r=-1;
    pthread_mutex_lock(&d->lock);
    if(!d->stop.load()&&d->pick<d->nchunks){
        const auto i=d->pick++;
        if(d->cmap[i]==C_TODO){d->cmap[i]=C_BUSY;r=(int)i;}
    }
    pthread_mutex_unlock(&d->lock);
    return r;
}

static bool stopped(void* opaque){
    auto d=static_cast<dlctx_t*>(opaque);
    return d->stop.load()||(d->cancel&&d->cancel(d->user));
}
static void set_fatal(dlctx_t *d,Result result,const char* msg){
    pthread_mutex_lock(&d->lock);
    if(!d->stop.exchange(true)){
        d->result=result;
        try{d->message=msg;}catch(...){}
    }
    pthread_cond_broadcast(&d->cv);
    pthread_mutex_unlock(&d->lock);
}

// One worker owns a chunk until it has been completely received and
// appended in order. Other workers can fetch while the writer is busy.
static bool fetch_chunk(dlctx_t* d,uint32_t c,std::vector<unsigned char>& buf){
    const uint64_t start=d->base+(uint64_t)c*d->chunk;
    const uint64_t len=chunk_len(d,c),end=start+len-1;
    std::string error;
    Result result=Retry;
    for(int attempt=0;attempt<3&&result==Retry&&!stopped(d);++attempt){
        error.clear();
        result=d->read_range(d->context,d->url,start,end,d->size,buf.data(),stopped,d,error);
    }
    if(stopped(d)){set_fatal(d,Failed,"download interrupted");return false;}
    if(result!=Complete){
        set_fatal(d,result==SingleStream?SingleStream:Failed,error.empty()?"range transfer failed":error.c_str());
        return false;
    }
    pthread_mutex_lock(&d->lock);
    while(!d->stop.load()&&c!=d->commit)pthread_cond_wait(&d->cv,&d->lock);
    pthread_mutex_unlock(&d->lock);
    if(stopped(d)){set_fatal(d,Failed,"download interrupted");return false;}
    size_t off=0;
    while(off<len){
        if(stopped(d)){set_fatal(d,Failed,"download interrupted");return false;}
        const ssize_t n=write(d->fd,buf.data()+off,size_t(len)-off);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){set_fatal(d,Failed,"disk write failed");return false;}
        off+=size_t(n);
        d->done+=uint64_t(n);
    }
    if(d->progress)d->progress(d->done,d->size,d->user);
    pthread_mutex_lock(&d->lock);
    d->cmap[c]=C_DONE;
    ++d->commit;
    pthread_cond_broadcast(&d->cv);
    pthread_mutex_unlock(&d->lock);
    return true;
}

static void* worker(void* arg){
    auto d=static_cast<dlctx_t*>(arg);
    try{
        std::vector<unsigned char> buf(size_t(d->chunk));
        for(;;){
            const int c=next_chunk(d);
            if(c<0||!fetch_chunk(d,uint32_t(c),buf))break;
        }
    }catch(...){set_fatal(d,Failed,"TurboDL worker allocation or transfer error");}
    return nullptr;
}

static void run_workers(dlctx_t& d){
    // Probe support with the first useful chunk, not a second HEAD or
    // redundant byte. Servers returning 200 are handled by single_stream.
    {
        std::vector<unsigned char> buf(size_t(d.chunk));
        if(!fetch_chunk(&d,uint32_t(next_chunk(&d)),buf))return;
    }
    if(d.commit==d.nchunks)return;
    const unsigned n=std::min<unsigned>(MAX_CONNS,d.nchunks-1);
    pthread_t th[MAX_CONNS-1];
    unsigned started=0;
    pthread_attr_t attr;
    if(pthread_attr_init(&attr)==0){
        if(pthread_attr_setstacksize(&attr,1024*1024)==0){
            for(unsigned i=1;i<n;++i)
                if(!pthread_create(&th[started],&attr,worker,&d))++started;
        }
        pthread_attr_destroy(&attr);
    }
    worker(&d);
    for(unsigned i=0;i<started;++i)pthread_join(th[i],nullptr);
}
}

Result run_download(int context,const std::string& url,const char* path,uint64_t expected,
                    uint64_t& done,ProgressCallback progress,CancelCallback cancel,
                    void* user,Read read_range,std::string& error){
    if(done>expected||!read_range){error="invalid TurboDL transfer";return Failed;}
    if(done==expected)return Complete;
    const auto count=(expected-done-1)/CHUNK_SIZE+1;
    if(count<2||count>1048576)return SingleStream;
    dlctx_t d(url,expected,done);
    d.user=user;d.read_range=read_range;d.context=context;d.progress=progress;d.cancel=cancel;
    d.nchunks=uint32_t(count);
    d.cmap.assign(d.nchunks,C_TODO);
    if(pthread_mutex_init(&d.lock,nullptr))return SingleStream;
    if(pthread_cond_init(&d.cv,nullptr)){pthread_mutex_destroy(&d.lock);return SingleStream;}
    d.fd=open(path,O_WRONLY|O_APPEND|O_NOFOLLOW|(done?0:O_CREAT),0600);
    uint64_t on_disk=0;
#ifdef ORBIS
    OrbisKernelStat st={};
    const bool regular=d.fd>=0&&sceKernelFstat(d.fd,&st)==0&&S_ISREG(st.st_mode);
#else
    struct stat st={};
    const bool regular=d.fd>=0&&fstat(d.fd,&st)==0&&S_ISREG(st.st_mode);
#endif
    if(!regular||!file_length(d.fd,on_disk)||on_disk!=done)set_fatal(&d,Failed,"partial changed before resume");
    else {
        try{run_workers(d);}catch(...){set_fatal(&d,Failed,"TurboDL preparation error");}
    }
    bool io_ok=true;
    if(d.fd>=0){
        io_ok=fsync(d.fd)==0;
        if(close(d.fd)!=0)io_ok=false;
    }
    pthread_cond_destroy(&d.cv);
    pthread_mutex_destroy(&d.lock);
    if(!io_ok){error="failed to save partial";return Failed;}
    if(d.result==Complete&&(d.commit!=d.nchunks||done!=expected)){
        error="incomplete TurboDL transfer";return Failed;
    }
    error=d.message;
    return d.result;
}
}}
