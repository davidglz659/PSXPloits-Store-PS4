#include "file_length.hpp"
#include "catalog.hpp"
#include "network_module.hpp"
#include "store_ui.hpp"
#include "store_video.hpp"
#include "navigation.hpp"
#include "store_catalog.hpp"
#include "store_runtime.hpp"
#include "store_activity.hpp"
#include "sha256.hpp"
#include <ctime>
#include <exception>
#include <map>
#include "http_client.hpp"
#include "package_verify.hpp"
#include "pixel_font.hpp"

#include <SDL2/SDL.h>
#include <orbis/libkernel.h>
#include <orbis/SystemService.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <limits>
#include <fcntl.h>
#include <pthread.h>
#include <sstream>
#include <set>
#include <string>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <vector>

namespace {

using fpkgi::CatalogItem;

const char* kCatalogUrlFile = "/app0/assets/store-url.txt";
const char* kLangFile = "/data/PSXPloitsStore/language";
// Production fallback, even if a mounted configuration file cannot be read.
const char* kDefaultCatalogUrl = "https://www.psxploits.com/wp-json/psxploits-store/v1/catalog";
const char* kLegacyCatalogUrl = "https://psxploits.com/wp-json/psxploits-store/v1/catalog";
std::string catalog_url = kDefaultCatalogUrl;
bool official_catalog(){return catalog_url==kDefaultCatalogUrl||catalog_url==kLegacyCatalogUrl;}
const char* kBundledCatalog = "/app0/catalog.json";
const char* kDataDirectory = "/data/PSXPloitsStore";
const char* kCachedCatalog = "/data/PSXPloitsStore/catalog.json";
const char* kDownloadDirectory = "/data/PSXPloitsStore/downloads";
const char* kReadyDirectory = "/data/pkg";
const char* kCoverDirectory = "/data/PSXPloitsStore/covers";
const char* kActivityFile = "/data/PSXPloitsStore/activity.dat";
const char* kAnalyticsFile = "/data/PSXPloitsStore/analytics";
const char* kStatsCache = "/data/PSXPloitsStore/stats.json";
// Never forward a POST across a redirect. The old bare domain redirects to www.
std::string api_url(const char* suffix){
    return official_catalog()?std::string("https://www.psxploits.com/wp-json/psxploits-store/v1/")+suffix:std::string();
}

const size_t kMaxCatalogBytes = 2 * 1024 * 1024;
const uint64_t kFreeSpaceReserve = 64ULL * 1024ULL * 1024ULL;

const char* kBootLogPaths[] = {
    "/mnt/usb0/PSXPloits-Store-boot.log",
    "/mnt/usb1/PSXPloits-Store-boot.log",
    "/data/PSXPloits-Store-boot.log",
};

void boot_trace(const char* stage, const char* detail = 0) {
    char line[768];
    const int length = std::snprintf(line, sizeof(line), "PSXPloits Store boot: %s%s%s\n",
                                     stage, detail ? " - " : "", detail ? detail : "");
    if (length <= 0) return;
    const size_t bytes = std::min(static_cast<size_t>(length), sizeof(line) - 1);
    std::fwrite(line, 1, bytes, stderr);
    const int write_mode = std::strcmp(stage, "ENTRY") == 0 ? O_TRUNC : O_APPEND;
    for (size_t i = 0; i < sizeof(kBootLogPaths) / sizeof(kBootLogPaths[0]); ++i) {
        if(write_mode==O_TRUNC){
            const std::string previous=std::string(kBootLogPaths[i])+".previous";
            rename(kBootLogPaths[i],previous.c_str());
        }
        const int fd = open(kBootLogPaths[i],
                            O_WRONLY | O_CREAT | write_mode | O_NOFOLLOW, 0644);
        if (fd < 0) continue;
        // Only this diagnostic file is readable via FTP; private caches remain 0600.
        sceKernelFchmod(fd, 0644);
        const ssize_t ignored = write(fd, line, bytes);
        (void)ignored;
        fsync(fd);
        close(fd);
    }
}

struct SharedState;
void flush_activity(SharedState& state);
struct SharedState {
    pthread_mutex_t mutex;
    bool mutex_ready;
    std::vector<CatalogItem> items;
    store::Socials socials;
    store::ImageMap images;
    std::vector<std::string> cover_lru;
    bool demo = true;
    store::InstalledMap installed;
    std::vector<CatalogItem> pending,completed,notices;
    CatalogItem requested_delete;
    bool deleting=false,completed_pending=false,checking_completed=false;
    std::set<std::string> paused,failed;
    bool saving=false,save_again=false;
    store::Activity activity;
    store::Counts counts;
    bool analytics=true, pause_requested=false, stats_available=false;
    bool stats_pending=false,checking_stats=false,stats_cached=true;
    uint32_t last_stats_sync=0;
    bool have_cached_catalog=false;
    CatalogItem active;
    std::string last_job_name,last_job_status;
    bool cancel_requested=false,cancelable=false;
    bool cache_ok=false, scan_pending=false, refresh_pending=false, manual_refresh_pending=false, background_cover=false;
    std::set<std::string> attempted_covers;
    std::set<std::string> force_covers;
    std::string cover_error;
    uint64_t image_revision=0;
    store::TransferRate speed;
    fpkgi::HttpClient http;
    bool job_running;
    std::string status;
    uint64_t current;
    uint64_t total;
    int32_t last_error_code;

    SharedState()
        : mutex_ready(false), job_running(false), status("STARTING"),
          current(0), total(0), last_error_code(0) {
        mutex_ready = pthread_mutex_init(&mutex, 0) == 0;
    }
    ~SharedState() {
        // A job can finish before the asynchronous activity writer. It holds
        // a pointer to this state and must release it before the mutex dies.
        if(mutex_ready)flush_activity(*this);
        http.shutdown();
        if (mutex_ready) pthread_mutex_destroy(&mutex);
    }
};

enum JobType {JobRefresh, JobDownload, JobCovers, JobScan, JobCompleted, JobDelete, JobStats};

struct JobArgs {
    SharedState* state;
    JobType type;
    CatalogItem item;
    bool force_covers=false;
};

bool ensure_private_directory(const char* path, std::string& error) {
    if (mkdir(path, 0700) != 0 && errno != EEXIST) {
        error = std::string("cannot create ") + path + ": " + std::strerror(errno);
        return false;
    }

    // OpenOrbis PS4 lstat delegates to fstatat, whose PS4 backend returns ENOSYS.
    // A no-follow directory descriptor preserves the same validation without that path.
    const int directory = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (directory < 0) {
        const int open_error = errno;
        error = std::string("cannot securely open ") + path + ": " + std::strerror(open_error);
        return false;
    }

    OrbisKernelStat info;
    std::memset(&info, 0, sizeof(info));
    const int32_t stat_result = sceKernelFstat(directory, &info);
    if (stat_result != 0) {
        char code[16];
        std::snprintf(code, sizeof(code), "0X%08X", static_cast<uint32_t>(stat_result));
        close(directory);
        error = std::string("cannot inspect directory ") + path + ": " + code;
        return false;
    }
    if (!S_ISDIR(info.st_mode)) {
        close(directory);
        error = std::string(path) + " is not a directory";
        return false;
    }
    const int32_t chmod_result = sceKernelFchmod(directory, 0700);
    if (chmod_result != 0) {
        char code[16];
        std::snprintf(code, sizeof(code), "0X%08X", static_cast<uint32_t>(chmod_result));
        close(directory);
        error = std::string("cannot secure ") + path + ": " + code;
        return false;
    }
    close(directory);
    return true;
}

bool ensure_directories(std::string& error) {
    return ensure_private_directory(kDataDirectory, error) &&
           ensure_private_directory(kDownloadDirectory, error);
}

void set_status(SharedState* state, const std::string& status, bool running, int32_t error_code = 0) {
    pthread_mutex_lock(&state->mutex);
    state->status = status;
    state->last_error_code = error_code;
    if (!running) {
        state->current = 0;
        state->total = 0;
    }
    pthread_mutex_unlock(&state->mutex);
}

void persist_locked(SharedState& state);
std::string history_time();
void finish_job(SharedState* state,bool release_worker=true) {
    pthread_mutex_lock(&state->mutex);
    std::string job_log;
    if(!state->active.pkg_url.empty()){
        state->last_job_name=state->active.name;state->last_job_status=state->status;
        if(state->last_error_code && state->status.find("0x")==std::string::npos){
            std::ostringstream code;code<<" [0x"<<std::hex<<static_cast<uint32_t>(state->last_error_code)<<"]";
            state->last_job_status+=code.str();
        }
        job_log=state->active.title_id+": "+state->last_job_status;
        const std::string result=state->status=="PKG READY"?"downloaded":state->status=="DOWNLOAD PAUSED"?"paused":
            state->status=="DOWNLOAD CANCELED"?"canceled":"failed";
        if(result=="downloaded")state->notices.push_back(state->active);
        else store::add_history(state->activity,state->active,result,history_time());
        if(result=="paused"||result=="failed"){
            if(!store::contains_title(state->pending,state->active.title_id))state->pending.insert(state->pending.begin(),state->active);
            state->paused.insert(state->active.title_id);
            if(result=="failed")state->failed.insert(state->active.title_id);
        }
    }
    state->cancelable=false;state->cancel_requested=false;state->pause_requested=false;state->active=CatalogItem();
    persist_locked(*state);
    state->speed.reset(SDL_GetTicks());
    state->current = 0;
    state->total = 0;
    if(release_worker){state->job_running=false;state->checking_completed=false;}
    state->background_cover=false;
    pthread_mutex_unlock(&state->mutex);
    if(!job_log.empty())boot_trace("DOWNLOAD_RESULT",job_log.c_str());
}

void progress_callback(uint64_t current, uint64_t total, void* user) {
    SharedState* state = static_cast<SharedState*>(user);
    pthread_mutex_lock(&state->mutex);
    if(state->cancelable){
        if(!state->total||current<state->current){state->speed.reset(SDL_GetTicks());state->speed.previous=current;}
        else state->speed.sample(SDL_GetTicks(),current);
    }
    state->current = current;state->total = total;
    pthread_mutex_unlock(&state->mutex);
}

bool atomic_save(const std::string& path,const std::string& value,std::string& error,bool durable=true) {
    const std::string temporary=path+".tmp";
    const int fd=open(temporary.c_str(),O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
    if(fd<0){error="cannot create temporary file";return false;}
    size_t off=0;bool ok=true;
    while(off<value.size()){
        ssize_t n=write(fd,value.data()+off,value.size()-off);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){ok=false;break;}off+=static_cast<size_t>(n);
    }
    if(ok&&durable&&fsync(fd)!=0)ok=false;
    if(close(fd)!=0)ok=false;
    if(!ok||rename(temporary.c_str(),path.c_str())!=0){remove(temporary.c_str());error="cannot save bounded cache";return false;}
    return true;
}
std::string history_time(){
    const time_t now=time(nullptr);
    std::tm* value=std::gmtime(&now);
    char text[32]={};if(value)std::strftime(text,sizeof(text),"%Y-%m-%d %H:%M UTC",value);
    return text;
}
std::string snapshot_locked(SharedState& state){
    // Called with the state mutex held, never while a transfer chunk is written.
    state.activity.queue.clear();
    if(!state.active.pkg_url.empty()&&!state.cancel_requested){
        store::QueueEntry q;q.item=state.active;q.paused=state.pause_requested;state.activity.queue.push_back(q);
    }
    for(const auto& item:state.pending){
        if(item.title_id==state.active.title_id)continue;
        store::QueueEntry q;q.item=item;q.paused=state.paused.count(item.title_id)!=0;q.failed=state.failed.count(item.title_id)!=0;state.activity.queue.push_back(q);
    }
    return store::serialize_activity(state.activity);
}
void save_snapshot(const std::string& serialized){
    std::string error;
    if(serialized.size()>store::kActivityLimit||!atomic_save(kActivityFile,serialized,error))
        boot_trace("ACTIVITY_SAVE_FAILED",error.c_str());
}
// Exactly one writer owns the temporary file. Coalesce pending snapshots;
// never hold the UI state lock across its disk writes or fsync.
void* save_activity(void* raw){
    SharedState& state=*static_cast<SharedState*>(raw);
    pthread_mutex_lock(&state.mutex);
    do {
        state.save_again=false;
        const auto snapshot=snapshot_locked(state);
        pthread_mutex_unlock(&state.mutex);
        save_snapshot(snapshot);
        pthread_mutex_lock(&state.mutex);
    }while(state.save_again);
    state.saving=false;
    pthread_mutex_unlock(&state.mutex);
    return nullptr;
}
void persist_locked(SharedState& state){
    if(state.saving){state.save_again=true;return;}
    state.saving=true;
    pthread_t thread;
    if(pthread_create(&thread,nullptr,save_activity,&state)==0)pthread_detach(thread);
    else {
        state.saving=false;
        save_snapshot(snapshot_locked(state)); // resource exhaustion fallback
    }
}
void flush_activity(SharedState& state){
    pthread_mutex_lock(&state.mutex);
    while(state.saving){
        pthread_mutex_unlock(&state.mutex);
        SDL_Delay(5);
        pthread_mutex_lock(&state.mutex);
    }
    pthread_mutex_unlock(&state.mutex);
}
std::string partial_file(const CatalogItem&);
uint64_t partial_size(const std::string&,uint64_t);
bool file_exists(const std::string&);
void restore_activity(SharedState& state){
    std::string text,error;
    if(fpkgi::load_text_file(kActivityFile,store::kActivityLimit,text,error)&&store::parse_activity(text,state.activity)){
        for(const auto& q:state.activity.queue){
            if(q.item.title_id==store::kStoreTitleId)continue; // self-update always requires fresh confirmation
            state.pending.push_back(q.item);
            if(q.paused)state.paused.insert(q.item.title_id);
            if(q.failed)state.failed.insert(q.item.title_id);
            // Old versions recorded interrupted installs as runnable downloads.
            // Never resubmit a complete artifact unattended after a restart.
            const auto final_path=std::string(kDownloadDirectory)+"/"+fpkgi::canonical_package_filename(q.item);
            if(!q.paused&&(file_exists(final_path)||(q.item.size_bytes&&
               partial_size(partial_file(q.item),q.item.size_bytes)==q.item.size_bytes))){
                state.paused.insert(q.item.title_id);
                boot_trace("RECOVERY_WAIT_FOR_X",q.item.title_id.c_str());
            }
        }
    }
    if(!state.activity.baseline&&state.have_cached_catalog)store::observe_catalog(state.activity,state.items);
    if(fpkgi::load_text_file(kAnalyticsFile,8,text,error)&&text=="0")state.analytics=false;
    if(!state.analytics||!official_catalog())state.activity.events.clear();
    if(official_catalog()&&fpkgi::load_text_file(kStatsCache,512*1024,text,error)&&store::parse_counts(text,state.counts))state.stats_available=true;
}
std::string event_id(){
    char bytes[16];size_t pos=0;int fd=open("/dev/urandom",O_RDONLY);
    if(fd>=0){while(pos<sizeof(bytes)){ssize_t n=read(fd,bytes+pos,sizeof(bytes)-pos);if(n<=0)break;pos+=static_cast<size_t>(n);}close(fd);}
    if(pos==sizeof(bytes)){
        static const char hex[]="0123456789abcdef";std::string id;
        for(unsigned char c:bytes){id+=hex[c>>4];id+=hex[c&15];}return id;
    }
    // A one-time nonce, not a persistent device identifier.
    static uint64_t counter=0;
    std::ostringstream seed;seed<<time(nullptr)<<":"<<SDL_GetTicks()<<":"<<++counter<<":"<<static_cast<const void*>(bytes);
    return fpkgi::sha256_bytes(seed.str()).substr(0,32);
}
void note_download(SharedState* state,const CatalogItem& item){
    pthread_mutex_lock(&state->mutex);
    store::add_history(state->activity,item,"downloaded",history_time());
    if(state->analytics&&official_catalog()){
        const std::string body=store::event_json(item,event_id(),"download");
        if(store::valid_event(body)){
            if(state->activity.events.size()>=128)state->activity.events.erase(state->activity.events.begin());
            state->activity.events.push_back(body);
        }
    }
    persist_locked(*state);pthread_mutex_unlock(&state->mutex);
}
// Caller holds the state lock. Pause statistics work while a transfer is ready.
bool has_queued_transfer(const SharedState& state){
    for(const auto& item:state.pending)if(!state.paused.count(item.title_id))return true;
    return false;
}
struct StatsGuard {
    pthread_mutex_t& mutex;
    explicit StatsGuard(SharedState& state):mutex(state.mutex){pthread_mutex_lock(&mutex);}
    ~StatsGuard(){pthread_mutex_unlock(&mutex);}
    StatsGuard(const StatsGuard&)=delete;
    StatsGuard& operator=(const StatsGuard&)=delete;
};
void sync_analytics(SharedState* state,bool refresh_counts){
    if(!official_catalog())return;
    pthread_mutex_lock(&state->mutex);
    const bool send_events=state->analytics&&!state->activity.events.empty();
    if(has_queued_transfer(*state)||(!refresh_counts&&!send_events)){
        if(refresh_counts)state->stats_pending=true;
        pthread_mutex_unlock(&state->mutex);
        return;
    }
    state->checking_stats=true;
    state->stats_pending=false;
    pthread_mutex_unlock(&state->mutex);
    bool fresh=false,more=false;
    try{
        std::string error;
        if(state->http.initialize(error)){
            // Keep the original event ID even if the acknowledgement is lost. WordPress
            // deduplicates by that ID. Do not retry permanent schema/version errors.
            for(int sent=0;sent<4;++sent){
                std::string body;
                {
                    StatsGuard guard(*state);
                    if(state->analytics&&!state->activity.events.empty()&&!has_queued_transfer(*state))
                        body=state->activity.events.front();
                }
                if(body.empty())break;
                int32_t status=0;
                const bool ok=state->http.post_json(api_url("events"),body,status,error);
                if(!ok)boot_trace("STATS_EVENT_HTTP",std::to_string(status).c_str());
                if(!ok&&status!=400&&status!=410)break;
                if(ok)boot_trace("STATS_EVENT_ACCEPTED");
                StatsGuard guard(*state);
                if(!state->activity.events.empty()&&state->activity.events.front()==body){
                    state->activity.events.erase(state->activity.events.begin());
                    persist_locked(*state);
                }
                more=sent==3&&state->analytics&&!state->activity.events.empty();
            }
            // The public endpoint may cache results for a minute. Read the actual server
            // totals after posting, never add client estimates to the downloaded snapshot.
            std::string json;store::Counts next;
            const auto stats_url=api_url("stats?ts=")+std::to_string(time(nullptr));
            if(state->http.get_text(stats_url,512*1024,json,error)&&store::parse_counts(json,next)){
                atomic_save(kStatsCache,json,error);
                pthread_mutex_lock(&state->mutex);
                state->counts.swap(next);state->stats_available=true;
                pthread_mutex_unlock(&state->mutex);
                fresh=true;
            }
        }
    }catch(...){boot_trace("STATS_ERROR");}
    if(!fresh)boot_trace("STATS_UNAVAILABLE");
    pthread_mutex_lock(&state->mutex);
    state->stats_cached=!fresh;
    state->last_stats_sync=SDL_GetTicks();
    state->checking_stats=false;
    if(more)state->stats_pending=true;
    pthread_mutex_unlock(&state->mutex);
}
std::string partial_file(const CatalogItem& item){
    // The full expected digest binds a partial to that exact catalog artifact.
    return std::string(kDownloadDirectory)+"/"+fpkgi::canonical_package_filename(item)+"."+item.sha256+".part";
}
uint64_t partial_size(const std::string& path,uint64_t limit){
    const int fd=open(path.c_str(),O_RDONLY|O_NOFOLLOW);
    if(fd<0)return 0;
    OrbisKernelStat info={};
    uint64_t bytes=0;
    bool ok=sceKernelFstat(fd,&info)==0&&S_ISREG(info.st_mode)&&fpkgi::file_length(fd,bytes);
    close(fd);return ok&&bytes<=limit?bytes:0;
}
bool file_exists(const std::string& path){
    const int fd=open(path.c_str(),O_RDONLY|O_NOFOLLOW);
    if(fd<0)return false;
    close(fd);return true;
}
// Read local metadata only. The store does not invoke installation services.
void scan_installed(SharedState* state,const std::vector<CatalogItem>& items){
    boot_trace("INSTALL_SCAN_BEGIN","local metadata");
    store::InstalledMap result;
    for(const auto& item:items){
        if(item.title_id.empty()||result.count(item.title_id))continue;
        store::Installed info;
        const std::string paths[]={"/user/appmeta/"+item.title_id+"/param.sfo","/user/app/"+item.title_id+"/sce_sys/param.sfo"};
        for(const auto& path:paths){
            std::string data,error;
            if(fpkgi::load_text_file(path.c_str(),65536,data,error)&&store::parse_sfo_version(data,item.title_id,info.version)){
                info.known=true;info.exists=true;break;
            }
        }
        result[item.title_id]=info;
    }
    auto& self=result[store::kStoreTitleId];self.known=true;self.exists=true;self.version=store::kStoreVersion;
    pthread_mutex_lock(&state->mutex);state->installed.swap(result);pthread_mutex_unlock(&state->mutex);
    boot_trace("INSTALL_SCAN_COMPLETE");
}
std::string cover_path(const std::string& url){
    // Fixed number of disk slots, validated against the URL inside each record.
    // Hash collisions replace one cache entry; no image can be assigned to the wrong app.
    uint32_t hash=2166136261U;
    for(unsigned char c:url){hash^=c;hash*=16777619U;}
    char num[24];std::snprintf(num,sizeof(num),"/v2-%03u.bin",unsigned(hash%store::kCoverSlots));
    return std::string(kCoverDirectory)+num;
}
// Called with the state mutex held. Retain the current and adjacent pages
// across navigation while keeping the same 16-image bounded RAM budget.
void touch_cover(SharedState& state,const std::string& url){
    auto& order=state.cover_lru;
    order.erase(std::remove(order.begin(),order.end(),url),order.end());
    order.push_back(url);
}
void remember_cover(SharedState& state,const std::string& url,const store::ImagePtr& image){
    if(!state.images.count(url)&&state.images.size()>=store::kCoverMemorySlots){
        const std::string victim=state.cover_lru.front();
        state.cover_lru.erase(state.cover_lru.begin());
        state.images.erase(victim);
        state.attempted_covers.erase(victim);
    }
    state.images[url]=image;touch_cover(state,url);++state.image_revision;
}
void load_cover(SharedState* state,const CatalogItem& item,bool force){
    if(item.cover_url.empty())return;

    const std::string path=cover_path(item.cover_url);
    std::string bytes,record,error,fresh_record;
    store::ImagePtr image;
    const bool cached=state->cache_ok&&fpkgi::load_text_file(path.c_str(),store::kCoverMax+2049,record,error)
        &&store::decode_cover_record(record,item.cover_url,bytes);
    if(cached&&!force)image=store::decode_image(bytes,error);
    if(!image){
        std::string fresh;
        if(!state->http.initialize(error)||!state->http.get_image(item.cover_url,store::kCoverMax,fresh,error)){
            boot_trace("COVER_FETCH_FAILED",(item.title_id+": "+error).c_str());
        }else{
            image=store::decode_image(fresh,error);
            if(!image)boot_trace("COVER_DECODE_FAILED",(item.title_id+": "+error).c_str());
            else if(state->cache_ok)fresh_record=store::cover_record(item.cover_url,fresh);
        }
        // A temporary network error need not hide a previously cached, valid image.
        if(!image&&cached)image=store::decode_image(bytes,error);
    }
    pthread_mutex_lock(&state->mutex);
    if(!image&&state->cover_error.empty())state->cover_error=item.title_id+": "+(error.empty()?"image unavailable":error);
    if(image){
        remember_cover(*state,item.cover_url,image);
    }
    pthread_mutex_unlock(&state->mutex);
    if(!fresh_record.empty()&&!atomic_save(path,fresh_record,error,false))
        boot_trace("COVER_CACHE_SAVE_FAILED",(item.title_id+": "+error).c_str());

}
bool cancel_download(void* user){
    SharedState* state=static_cast<SharedState*>(user);
    pthread_mutex_lock(&state->mutex);bool cancel=state->cancel_requested||state->pause_requested;pthread_mutex_unlock(&state->mutex);return cancel;
}
void download_phase(SharedState* state,bool active){
    pthread_mutex_lock(&state->mutex);
    state->cancelable=active;
    if(active)state->speed.reset(SDL_GetTicks());
    pthread_mutex_unlock(&state->mutex);
}

bool preflight_space(uint64_t expected_size, bool& known, uint64_t& available, std::string& error) {
    known = false;
    available = 0;
    struct statvfs info;
    std::memset(&info, 0, sizeof(info));
    if (statvfs(kDownloadDirectory, &info) != 0 || info.f_frsize == 0) return true;
    known = true;
    if (info.f_frsize != 0 && static_cast<uint64_t>(info.f_bavail) >
                                  std::numeric_limits<uint64_t>::max() / static_cast<uint64_t>(info.f_frsize)) {
        available = std::numeric_limits<uint64_t>::max();
    } else {
        available = static_cast<uint64_t>(info.f_bavail) * static_cast<uint64_t>(info.f_frsize);
    }
    if (expected_size > std::numeric_limits<uint64_t>::max() - kFreeSpaceReserve ||
        available < expected_size + kFreeSpaceReserve) {
        std::ostringstream out;
        out << "insufficient /data space: need package plus 67108864-byte reserve; available " << available;
        error = out.str();
        return false;
    }
    return true;
}

std::string human_bytes(uint64_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    std::ostringstream out;
    if (unit == 0) out << bytes;
    else {
        out.setf(std::ios::fixed);
        out.precision(1);
        out << value;
    }
    out << ' ' << units[unit];
    return out.str();
}

void refresh_catalog(SharedState* state,bool force_covers) {
    pthread_mutex_lock(&state->mutex);
    state->attempted_covers.clear();state->force_covers.clear();state->cover_error.clear();
    state->scan_pending=true;
    if(force_covers){
        // Keep old decoded covers visible until new versions arrive.
        for(const auto& item:state->items)state->force_covers.insert(item.cover_url);
    }
    pthread_mutex_unlock(&state->mutex);
    boot_trace("REFRESH_BEGIN");
    set_status(state, "REFRESHING CATALOG", true);
    std::string error;
    if (catalog_url.empty()) {set_status(state, "Configure assets/store-url.txt before building the PKG", false); return;}
    if (!state->http.initialize(error)) {
        boot_trace("HTTP_INIT_FAILED", error.c_str());
        set_status(state, "CATALOG REFRESH FAILED - CURRENT LIST KEPT: " + error, false);
        return;
    }
    boot_trace("HTTP_READY");
    std::string json;
    boot_trace("CATALOG_FETCH_BEGIN");
    if (!state->http.get_text(catalog_url, kMaxCatalogBytes, json, error)) {
        boot_trace("CATALOG_FETCH_FAILED", error.c_str());
        set_status(state, "CATALOG REFRESH FAILED - CURRENT LIST KEPT: " + error, false);
        return;
    }
    boot_trace("CATALOG_FETCH_COMPLETE");

    std::vector<CatalogItem> parsed;
    boot_trace("CATALOG_PARSE_BEGIN");
    store::Socials socials;
    if (!store::parse(json, parsed, socials, error)) {
        boot_trace("CATALOG_PARSE_FAILED", error.c_str());
        set_status(state, "CATALOG INVALID - CURRENT LIST KEPT: " + error, false);
        return;
    }
    boot_trace("CATALOG_PARSE_COMPLETE");

    boot_trace("CATALOG_SAVE_BEGIN");
    // A validated online catalog is useful even if the optional on-disk cache is unavailable.
    if (!atomic_save(kCachedCatalog,json,error)) {
        boot_trace("CATALOG_SAVE_FAILED", error.c_str());
    } else {
        boot_trace("CATALOG_SAVE_COMPLETE");
    }

    const size_t updated_count = parsed.size();
    std::ostringstream updated_status;
    updated_status << "REMOTE CATALOG VALIDATED: " << updated_count
                   << (updated_count == 1 ? " PACKAGE" : " PACKAGES");
    pthread_mutex_lock(&state->mutex);
    store::observe_catalog(state->activity,parsed);
    state->items=parsed;
    state->socials=socials;
    state->demo=false;
    state->completed_pending=true;
    state->status = updated_status.str();
    state->current = state->total = 0;
    state->last_error_code = 0;
    persist_locked(*state);
    pthread_mutex_unlock(&state->mutex);
    // The main loop prioritizes visible covers and downloads before the installed-app scan.
    if(force_covers){pthread_mutex_lock(&state->mutex);for(const auto& item:parsed)state->force_covers.insert(item.cover_url);pthread_mutex_unlock(&state->mutex);}
    boot_trace("REFRESH_COMPLETE");
}

// The GoldHEN directory is shared. Never chmod an existing directory or
// enumerate, change or remove files belonging to other applications.
bool ready_directory(std::string& error){
    const bool created=mkdir(kReadyDirectory,0755)==0;
    if(!created&&errno!=EEXIST){error="cannot create /data/pkg";return false;}
    const int fd=open(kReadyDirectory,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);
    if(fd<0){error="cannot open /data/pkg";return false;}
    OrbisKernelStat st={};
    const bool ok=sceKernelFstat(fd,&st)==0&&S_ISDIR(st.st_mode)&&
                  (!created||sceKernelFchmod(fd,0755)==0);
    close(fd);
    if(!ok)error="unsafe /data/pkg directory";
    return ok;
}
std::string ready_path(const CatalogItem& item){
    return std::string(kReadyDirectory)+"/"+store::ready_filename(item);
}
std::string legacy_path(const CatalogItem& item){
    return std::string(kDownloadDirectory)+"/"+fpkgi::canonical_package_filename(item);
}
bool valid_ready_source(const CatalogItem& a){
    return a.title_id!=store::kStoreTitleId && a.title_id.compare(0,4,"PXTS")!=0 &&
           a.title_id.size()==9 && a.title_id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")==4 &&
           a.title_id.find_first_not_of("0123456789",4)==std::string::npos && a.size_bytes>=100 && a.sha256.size()==64 &&
           a.sha256.find_first_not_of("0123456789abcdef")==std::string::npos;
}
bool verify_ready(const CatalogItem& item,const std::string& path,std::string& error){
    fpkgi::PackageVerification result;std::string id;
    return valid_ready_source(item)&&
           fpkgi::verify_package_file(path.c_str(),item.size_bytes,item.sha256,result,error)&&
           fpkgi::read_package_content_id(path.c_str(),item.title_id,id,error);
}
bool publish_verified(const CatalogItem& item,const std::string& source,std::string& error){
    if(!ready_directory(error))return false;
    const auto dest=ready_path(item);
    const int existing=open(dest.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(existing>=0){close(existing);error="name already in use";return false;}
    if(errno!=ENOENT){error="destination is not accessible";return false;}
    // Both directories are on /data. The only writer in the store is this
    // worker. A partial file never has a public name, even on a failed move.
    const int fd=open(source.c_str(),O_RDONLY|O_NOFOLLOW);
    if(fd<0){error="cannot reopen verified package";return false;}
    OrbisKernelStat info={};
    const bool ok=sceKernelFstat(fd,&info)==0&&S_ISREG(info.st_mode)&&sceKernelFchmod(fd,0644)==0;
    if(!ok||rename(source.c_str(),dest.c_str())!=0){
        if(ok)sceKernelFchmod(fd,info.st_mode&0777);
        close(fd);error="cannot publish verified file";return false;
    }
    close(fd);
    boot_trace("PKG_READY",dest.c_str());return true;
}
std::string ready_index(){return std::string(kDataDirectory)+"/completed-v1.txt";}
const size_t kCompletedLimit=8*1024*1024;
void write_completed(const std::vector<CatalogItem>& list){
    std::string index="PSXP-COMPLETED-1\n",error;
    for(const auto& item:list){
        const auto row=store::completed_record(item);
        if(index.size()+row.size()+1>kCompletedLimit){boot_trace("COMPLETED_INDEX_LIMIT");break;}
        index+=row+"\n";
    }
    if(!atomic_save(ready_index(),index,error))boot_trace("COMPLETED_INDEX_ERROR",error.c_str());
}
void remember_completed(SharedState& state,const CatalogItem& item){
    pthread_mutex_lock(&state.mutex);
    auto& list=state.completed;
    int pos=store::completed_index(item,list);
    if(pos<0)list.insert(list.begin(),item);
    const auto saved=list;
    pthread_mutex_unlock(&state.mutex);
    write_completed(saved);
}
// Called by the single worker. Restore retained packages even when no
// catalog is online, including different versions of the same application.
void scan_completed(SharedState* state){
    std::string raw,error;
    if(!ready_directory(error)){
        boot_trace("PKG_DIRECTORY_FAILED",error.c_str());
        set_status(state,"PKG EXPORT FAILED - /data/pkg",false);return;
    }
    std::vector<CatalogItem> candidates,ready;
    std::set<std::string> paths;
    if(fpkgi::load_text_file(ready_index().c_str(),kCompletedLimit,raw,error)){
        std::istringstream input(raw);std::string row;
        if(std::getline(input,row)&&row=="PSXP-COMPLETED-1"){
            while(std::getline(input,row)&&ready.size()<4096){
                std::vector<CatalogItem> items;store::Socials socials;
                if(!store::parse(row,items,socials,error)||items.size()!=1)continue;
                const auto& item=items[0];if(!valid_ready_source(item))continue;
                const auto path=ready_path(item);std::string id;
                // Fast index refresh. Deletion rechecks the full digest on the worker.
                if(partial_size(path,item.size_bytes)==item.size_bytes&&
                   fpkgi::read_package_content_id(path.c_str(),item.title_id,id,error)&&paths.insert(path).second)
                    ready.push_back(item);
            }
        }
    }
    pthread_mutex_lock(&state->mutex);
    candidates=state->pending;
    candidates.insert(candidates.end(),state->items.begin(),state->items.end());
    candidates.insert(candidates.end(),state->completed.begin(),state->completed.end());
    pthread_mutex_unlock(&state->mutex);
    bool failed=false;
    for(const auto& item:candidates){
        if(!valid_ready_source(item))continue;
        const auto dest=ready_path(item);
        if(paths.count(dest)||store::completed_index(item,ready)>=0)continue;
        const auto legacy=legacy_path(item);
        if(file_exists(dest)){
            if(!verify_ready(item,dest,error)){boot_trace("COMPLETED_CONFLICT",item.title_id.c_str());continue;}
        }else if(file_exists(legacy)){
            if(!verify_ready(item,legacy,error)){boot_trace("LEGACY_CHECK_FAILED",item.title_id.c_str());continue;}
            if(!publish_verified(item,legacy,error)){failed=true;boot_trace("PKG_EXPORT_FAILED",error.c_str());continue;}
            boot_trace("LEGACY_MOVED",item.title_id.c_str());
        }else continue;
        ready.push_back(item);paths.insert(dest);
    }
    pthread_mutex_lock(&state->mutex);
    state->completed=ready;
    bool changed=false;
    for(auto it=state->pending.begin();it!=state->pending.end();){
        if(store::completed_index(*it,ready)<0){++it;continue;}
        state->paused.erase(it->title_id);state->failed.erase(it->title_id);
        it=state->pending.erase(it);changed=true;
    }
    if(changed)persist_locked(*state);
    pthread_mutex_unlock(&state->mutex);
    write_completed(ready);
    if(failed)set_status(state,"PKG EXPORT FAILED - /data/pkg",false);
    boot_trace("COMPLETED_COUNT",std::to_string(ready.size()).c_str());
}

// Only work on the exact file selected from Completadas. Never enumerate
// /data/pkg or derive a deletion target from a catalogue URL or a row number.
enum EraseResult {Removed, Gone, Changed, CannotRemove};
EraseResult erase_selected(const CatalogItem& item){
    std::string error,digest;
    if(!valid_ready_source(item)||!ready_directory(error))return CannotRemove;
    const auto name=store::ready_filename(item);
    if(name.compare(0,5,"PSXP_")||name.size()>255||name.find_first_of("/\\")!=std::string::npos||
       name.find('\0')!=std::string::npos||name.substr(name.size()-4)!=".pkg")return CannotRemove;
    const std::string path=ready_path(item);
    const int flags=O_RDONLY|O_NONBLOCK|O_NOFOLLOW;
    const int fd=open(path.c_str(),flags);
    if(fd<0)return errno==ENOENT?Gone:CannotRemove;
    OrbisKernelStat before={},after={};
    uint64_t length=0;
    const bool match=sceKernelFstat(fd,&before)==0&&S_ISREG(before.st_mode)&&
        fpkgi::file_length(fd,length)&&length==item.size_bytes&&
        fpkgi::sha256_fd(fd,item.size_bytes,digest,error)&&digest==item.sha256;
    // Keep the original descriptor open while rechecking the directory entry.
    const int current=match?open(path.c_str(),flags):-1;
    const bool same=current>=0&&sceKernelFstat(current,&after)==0&&S_ISREG(after.st_mode)&&
        after.st_dev==before.st_dev&&after.st_ino==before.st_ino&&
        fpkgi::file_length(current,length)&&length==item.size_bytes;
    const auto result=!same?Changed:unlink(path.c_str())==0?Removed:CannotRemove;
    if(current>=0)close(current);
    close(fd);
    return result;
}
void delete_completed(SharedState& state,const CatalogItem& chosen){
    pthread_mutex_lock(&state.mutex);
    const int pos=store::completed_index(chosen,state.completed);
    const bool allowed=pos>=0&&state.active.title_id!=chosen.title_id&&
        !store::contains_title(state.pending,chosen.title_id)&&
        store::ready_filename(state.completed[pos])==store::ready_filename(chosen);
    pthread_mutex_unlock(&state.mutex);
    const auto result=allowed?erase_selected(chosen):CannotRemove;
    const char* status=result==Removed?"PKG DELETED":result==Gone?"PKG MISSING":
                       result==Changed?"PKG CHANGED":"PKG DELETE FAILED";
    const bool discard=result==Removed||result==Gone;
    std::vector<CatalogItem> saved;
    pthread_mutex_lock(&state.mutex);
    if(discard){
        // The worker serializes all modifications of the completed index.
        state.completed.erase(state.completed.begin()+pos);
        saved=state.completed;
        if(result==Removed){
            store::add_history(state.activity,chosen,"deleted",history_time());
            persist_locked(state);
        }
    }
    state.last_job_name=chosen.name;state.last_job_status=state.status=status;
    pthread_mutex_unlock(&state.mutex);
    if(discard)write_completed(saved);
    boot_trace(status,chosen.title_id.c_str());
}
// Called under the UI mutex after handling the current pad sample. A second
// completion must never overwrite the first dialog or a delete confirmation.
bool present_completion(SharedState& state,store::View& view){
    while(view.dialog==store::NoDialog&&!state.notices.empty()){
        const CatalogItem item=state.notices.front();
        state.notices.erase(state.notices.begin());
        const int index=store::completed_index(item,state.completed);
        if(index<0)continue;
        view.chosen_pkg=state.completed[index];view.dialog=store::DownloadGuide;
        return true;
    }
    return false;
}
void process_package(SharedState* state,const CatalogItem& item){
    std::string error;
    if(!valid_ready_source(item)){set_status(state,"PACKAGE VERIFY FAILED - METADATA",false);return;}
    if(!ready_directory(error)){
        boot_trace("PKG_DIRECTORY_FAILED",error.c_str());
        set_status(state,"PKG EXPORT FAILED - /data/pkg",false);return;
    }
    const std::string pkg_path=ready_path(item);
    const std::string partial_path=partial_file(item);
    const auto legacy=legacy_path(item);
    boot_trace("PACKAGE_BEGIN",item.title_id.c_str());
    const bool ready=file_exists(pkg_path);
    const bool old=!ready&&file_exists(legacy);
    const bool partial_complete=partial_size(partial_path,item.size_bytes)==item.size_bytes;
    const bool transfer=!ready&&!old&&!partial_complete;
    if(transfer){
        bool space_known = false;
        uint64_t available = 0;
        if (!preflight_space(item.size_bytes-partial_size(partial_path,item.size_bytes), space_known, available, error)) {
            set_status(state, "DOWNLOAD PREFLIGHT FAILED: " + error, false);
            return;
        }
        set_status(state, space_known ? "DOWNLOADING " + item.name
                                      : "FREE SPACE UNKNOWN; DOWNLOADING " + item.name,
                   true);
        if (!state->http.initialize(error)) {
            set_status(state, "NETWORK INIT FAILED: " + error, false);
            return;
        }
        uint64_t downloaded = 0;
        boot_trace("TRANSFER_BEGIN","TurboDL embedded / verified HTTPS");
        download_phase(state,true);
        const bool downloaded_ok=state->http.download(item.pkg_url, partial_path.c_str(), item.size_bytes,
                           progress_callback, state, downloaded, error,cancel_download);
        download_phase(state,false);
        boot_trace(downloaded_ok?"TRANSFER_OK":"TRANSFER_STOPPED",std::to_string(downloaded).c_str());
        pthread_mutex_lock(&state->mutex);
        const bool canceled=state->cancel_requested,paused=state->pause_requested;
        pthread_mutex_unlock(&state->mutex);
        if(canceled){
            remove(partial_path.c_str());
            set_status(state,"DOWNLOAD CANCELED",false);return;
        }
        if(paused){set_status(state,"DOWNLOAD PAUSED",false);return;}
        if(!downloaded_ok){
            set_status(state,"DOWNLOAD FAILED - PARTIAL KEPT: "+error,false);return;
        }

    }
    const std::string source=ready?pkg_path:old?legacy:partial_path;
    set_status(state,ready||old?"VERIFYING EXISTING PACKAGE":"VERIFYING PACKAGE",true);
    if(!verify_ready(item,source,error)){
        boot_trace("PKG_VERIFY_FAILED",error.c_str());
        if(!ready&&!old&&(error=="package SHA-256 mismatch"||error=="package magic mismatch (expected 7F 43 4E 54)"||
                         error=="PKG content ID does not match expected title ID")&&remove(source.c_str())==0){
            set_status(state,"PACKAGE VERIFY FAILED - INVALID PARTIAL REMOVED: "+error,false);return;
        }
        set_status(state,(ready||old?"EXISTING PACKAGE INVALID - FILE KEPT: ":"PACKAGE VERIFY FAILED - PARTIAL KEPT: ")+error,false);
        if(ready){
            pthread_mutex_lock(&state->mutex);
            int i=store::completed_index(item,state->completed);
            if(i>=0)state->completed.erase(state->completed.begin()+i);
            const auto saved=state->completed;
            pthread_mutex_unlock(&state->mutex);write_completed(saved);
        }
        return;
    }
    boot_trace("CONTENT_ID_OK",item.title_id.c_str());
    if(!ready&&!publish_verified(item,source,error)){
        boot_trace("PKG_EXPORT_FAILED",error.c_str());
        set_status(state,"PKG EXPORT FAILED - /data/pkg",false);return;
    }
    remember_completed(*state,item);
    if(!ready&&!old)note_download(state,item);
    set_status(state,"PKG READY",false);
}

void* job_main(void* raw) {
    JobArgs* args = static_cast<JobArgs*>(raw);
    SharedState* state = args->state;
    const JobType type = args->type;
    const CatalogItem item = args->item;
    const bool force_covers=args->force_covers;
    delete args;

    if(type!=JobCovers)
        boot_trace("WORKER_START",type==JobRefresh?"catalog":type==JobScan?"installed scan":
                   type==JobStats?"stats":type==JobCompleted?"completed scan":type==JobDelete?"delete download":"download");
    if(type==JobCompleted){
        try{scan_completed(state);}catch(...){set_status(state,"PKG INDEX FAILED",false);}
        pthread_mutex_lock(&state->mutex);state->checking_completed=false;pthread_mutex_unlock(&state->mutex);
    }
    else if (type == JobRefresh) refresh_catalog(state,force_covers);
    else if(type==JobCovers)load_cover(state,item,force_covers);
    else if(type==JobDelete){
        try{delete_completed(*state,item);}catch(...){set_status(state,"PKG DELETE FAILED",false);}
        pthread_mutex_lock(&state->mutex);state->deleting=false;pthread_mutex_unlock(&state->mutex);
    }else if(type==JobStats){
        sync_analytics(state,true);
    }else if(type==JobScan){
        std::vector<CatalogItem> items;
        pthread_mutex_lock(&state->mutex);items=state->items;pthread_mutex_unlock(&state->mutex);
        scan_installed(state,items);
        sync_analytics(state,true);
    }else {
        try{
            process_package(state,item);
        }catch(...){
            boot_trace("DOWNLOAD_EXCEPTION");
            set_status(state,"DOWNLOAD FAILED - EXCEPTION - FILE KEPT",false);
        }
        // Make pause/error/success visible before the optional statistics request.
        // The worker stays reserved until analytics has finished.
        finish_job(state,false);
        sync_analytics(state,false);
    }
    if(type==JobRefresh)finish_job(state);
    else {pthread_mutex_lock(&state->mutex);state->job_running=false;state->background_cover=false;pthread_mutex_unlock(&state->mutex);}
    return 0;
}

bool start_job(SharedState& state,JobType type,const CatalogItem* item,bool force_covers=false){
    pthread_mutex_lock(&state.mutex);
    if (state.job_running) {
        pthread_mutex_unlock(&state.mutex);
        return false;
    }
    // Move pending -> active atomically so a concurrent save cannot omit it.
    if(type==JobDownload&&item){
        for(auto it=state.pending.begin();it!=state.pending.end();++it){
            if(it->title_id==item->title_id){state.pending.erase(it);break;}
        }
    }
    state.job_running = true;state.background_cover=type==JobCovers;
    state.deleting=type==JobDelete;
    state.checking_completed=type==JobCompleted;
    state.active=type==JobDownload&&item?*item:CatalogItem();state.cancel_requested=false;state.pause_requested=false;state.cancelable=false;
    if(type==JobRefresh||type==JobDownload||type==JobDelete){state.speed.reset(SDL_GetTicks());state.current=state.total=0;state.last_error_code=0;}
    if(type==JobRefresh)state.status="STARTING CATALOG REFRESH";
    else if(type==JobDelete)state.status="PKG DELETING";
    else if(type==JobDownload){state.status="STARTING DOWNLOAD";persist_locked(state);}
    pthread_mutex_unlock(&state.mutex);


    JobArgs* args = new JobArgs;
    args->state = &state;
    args->type = type;args->force_covers=force_covers;
    if (item) args->item = *item;
    pthread_t thread;
    pthread_attr_t attr;
    int result=pthread_attr_init(&attr);
    if(result==0){
        result=pthread_attr_setstacksize(&attr,2*1024*1024);
        if(result==0)result=pthread_create(&thread,&attr,job_main,args);
        pthread_attr_destroy(&attr);
    }
    if (result != 0) {
        delete args;
        pthread_mutex_lock(&state.mutex);
        state.deleting=false;
        if(type==JobStats)state.stats_pending=false;
        pthread_mutex_unlock(&state.mutex);
        set_status(&state, "COULD NOT CREATE WORKER THREAD", false);
        finish_job(&state);
        return false;
    }
    pthread_detach(thread);
    return true;
}

void load_initial_catalog(SharedState& state) {
    std::string json,error;
    std::vector<CatalogItem> parsed;
    store::Socials socials;
    state.have_cached_catalog=fpkgi::load_text_file(kCachedCatalog,kMaxCatalogBytes,json,error)&&store::parse(json,parsed,socials,error);
    if (state.have_cached_catalog ||
        (fpkgi::load_text_file(kBundledCatalog,kMaxCatalogBytes,json,error) &&
         store::parse(json,parsed,socials,error))) {
        state.socials=socials;
        if (!parsed.empty() || !catalog_url.empty()) {
            state.items.swap(parsed);state.demo=false;state.status="Catalog loaded";return;
        }
    }
    state.items=store::demo();state.demo=true;state.status="Demo catalog";
}
void load_config(store::View& v) {
    // OpenOrbis SystemService parameter LANG (1). Language enum: es 3/20, pt-BR 17, pt-PT 7.
    int32_t system_language=1;
    if(sceSystemServiceParamGetInt(1,&system_language)==0)
        v.language=v.language_row=(system_language==3||system_language==20)?0:(system_language==17||system_language==7)?2:1;
    else v.language=v.language_row=1;
    std::string error,value;
    catalog_url = kDefaultCatalogUrl;
    const char* config_paths[] = {"/data/PSXPloitsStore/store-url.txt", kCatalogUrlFile};
    for (const char* path : config_paths) {
        if (!fpkgi::load_text_file(path,2048,value,error)) {
            boot_trace("CONFIG_READ_FAILED",error.c_str());
            continue;
        }
        while(!value.empty()&&(value.back()=='\n'||value.back()=='\r'||value.back()==' '))value.pop_back();
        if(value.compare(0,8,"https://")==0&&fpkgi::validate_http_url(value,error)) {
            catalog_url=value==kLegacyCatalogUrl?kDefaultCatalogUrl:value;
            boot_trace("CONFIG_SOURCE",path);
            break;
        }
        boot_trace("CONFIG_INVALID",path);
    }
    boot_trace("CONFIG_URL",catalog_url.c_str());
    if(fpkgi::load_text_file(kLangFile,8,value,error)&&value.size()==1&&value[0]>='0'&&value[0]<='2')
        v.language=v.language_row=value[0]-'0';
}
void save_language(int l) {
    int fd=open(kLangFile,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
    if(fd>=0){char c=static_cast<char>('0'+l);write(fd,&c,1);close(fd);}
}
store::Frame frame(SharedState& state) {
    store::Frame result;result.items=state.items;result.socials=state.socials;result.demo=state.demo;
    result.busy=state.job_running;result.status=state.status;result.current=state.current;result.total=state.total;
    result.completed=state.completed;
    result.checking_completed=state.checking_completed||(state.completed_pending&&state.completed.empty());
    result.deleting=state.deleting||!state.requested_delete.title_id.empty();
    result.code=state.last_error_code;result.installed=state.installed;
    result.pending=state.pending;result.active=state.active;result.cancelable=state.cancelable&&!state.cancel_requested&&!state.pause_requested;
    result.paused=state.paused;result.failed=state.failed;result.history=state.activity.history;result.news=state.activity.news;result.unread=state.activity.unread;
    result.checking_stats=state.checking_stats||state.stats_pending;
    result.unsent_stats=state.analytics&&!state.activity.events.empty();
    result.stats_cached=state.stats_available&&state.stats_cached;
    result.counts=state.counts;result.stats_available=state.stats_available;result.analytics=state.analytics;
    result.rate=state.cancelable?state.speed.rate:0;result.eta=state.speed.remaining(state.current,state.total);
    result.last_job_name=state.last_job_name;result.last_job_status=state.last_job_status;
    result.cover_error=state.cover_error;result.image_revision=state.image_revision;
    return result;
}
} // namespace

int main(int, char**) {
    setvbuf(stdout, 0, _IONBF, 0);
    umask(0077);
    boot_trace("ENTRY", store::kStoreVersion);
    boot_trace("DOWNLOAD_PROFILE",PSXP_VERSION " /data/pkg manual installation");
    const OrbisSysModuleInternal services[]={ORBIS_SYSMODULE_INTERNAL_SYSCORE,
        ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE,ORBIS_SYSMODULE_INTERNAL_USER_SERVICE,
        ORBIS_SYSMODULE_INTERNAL_VIDEO_OUT,ORBIS_SYSMODULE_INTERNAL_PAD,
        ORBIS_SYSMODULE_INTERNAL_NET,ORBIS_SYSMODULE_INTERNAL_NETCTL};
    for(auto id:services){
        if(id==ORBIS_SYSMODULE_INTERNAL_NET)fpkgi::load_network_module();
        else sceSysmoduleLoadModuleInternal(id);
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        boot_trace("SDL_INIT_FAILED", SDL_GetError());
        return 1;
    }
    boot_trace("SDL_INITIALIZED");

    SDL_Window* window = store::video::create_window(boot_trace);
    if (!window) {
        boot_trace("SDL_WINDOW_FAILED", SDL_GetError());
        SDL_Quit();
        return 2;
    }
    SDL_Surface* surface = SDL_GetWindowSurface(window);
    if (!surface) {
        boot_trace("SDL_SURFACE_FAILED", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 3;
    }
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(surface);
    if (!renderer) {
        boot_trace("SDL_RENDERER_FAILED", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 4;
    }
    if (!store::video::configure(window, surface, renderer, boot_trace)) {
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 6;
    }
    store::video::Presenter presenter;
    boot_trace("SDL_RENDERER_READY");

    const int32_t user_init=sceUserServiceInitialize(nullptr);
    boot_trace("USER_SERVICE_RESULT",std::to_string(user_init).c_str());
    scePadInit();
    int32_t user_id=-1, pad=-1;
    if(sceUserServiceGetInitialUser(&user_id)==0&&user_id>=0){
        pad=scePadOpen(user_id,0,0,nullptr);
    }
    SDL_Joystick* joystick=nullptr;
    if(pad<0&&SDL_InitSubSystem(SDL_INIT_JOYSTICK)==0&&SDL_NumJoysticks()>0)
        joystick=SDL_JoystickOpen(0);
    boot_trace("INPUT",pad>=0?"native":"SDL fallback");
    SharedState state;
    state.completed_pending=true;
    if (!state.mutex_ready) {
        boot_trace("MUTEX_INIT_FAILED");
        if (joystick) SDL_JoystickClose(joystick);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 5;
    }
    store::View view;
    store::UI ui(renderer,"/app0/assets/font.bmp");
    state.items=store::demo();
    ui.render(view,frame(state),state.images);
    presenter.present(window, renderer, boot_trace);
    std::string storage_error;
    bool storage_ok=ensure_directories(storage_error);
    if(storage_ok){
        state.cache_ok=ensure_private_directory(kCoverDirectory,storage_error);
        load_config(view);load_initial_catalog(state);restore_activity(state);boot_trace("STORAGE_READY");
        if(!catalog_url.empty())state.refresh_pending=true;
    }else{state.status="Storage disabled: "+storage_error;boot_trace("STORAGE_FAILED",storage_error.c_str());}
    store::PadInput pad_input;
    bool using_native=false,guard_select=false;
    uint32_t enqueued_at=SDL_GetTicks();
    uint32_t last_navigation=SDL_GetTicks(),last_render=last_navigation,last_cover_schedule=last_navigation-40;
    uint64_t last_image_revision=0;
    std::string last_status;
    uint32_t last_pad_retry=last_navigation;
    for(;;){
        std::vector<store::Input> inputs;
        SDL_Event event;
        bool quit=false;
        while(SDL_PollEvent(&event))if(event.type==SDL_QUIT)quit=true;
        const uint32_t tick=SDL_GetTicks();
        OrbisPadData data={};
        const int32_t pad_result=pad>=0?scePadReadState(pad,&data):-1;
        const bool native=pad_result==0&&data.connected;
        if(!native&&!joystick&&uint32_t(tick-last_pad_retry)>=1000){
            last_pad_retry=tick;
            if(pad_result<0&&sceUserServiceGetInitialUser(&user_id)==0&&user_id>=0){
                const int32_t opened=scePadOpen(user_id,0,0,nullptr);
                if(opened>=0)pad=opened;
            }
            if(pad<0&&SDL_NumJoysticks()>0)joystick=SDL_JoystickOpen(0);
        }
        if(native!=using_native){using_native=native;pad_input.reset();}
        uint32_t buttons=0;int x=0,y=0;
        if(native){
            buttons=data.buttons;
            x=(int(data.leftStick.x)-128)*256;
            y=(int(data.leftStick.y)-128)*256;
        }else if(joystick){
            // A single fallback snapshot, never mixed with SDL key/button events.
            const uint32_t map[]={0x4000,0x2000,0x8000,0x1000,0x400,0x800,0x100,0x200};
            for(int i=0;i<8;++i)if(SDL_JoystickGetButton(joystick,i))buttons|=map[i];
            buttons|=uint32_t(SDL_JoystickGetHat(joystick,0)&15)<<4;
            x=SDL_JoystickGetAxis(joystick,0);y=SDL_JoystickGetAxis(joystick,1);
        }else pad_input.reset();
        store::Input input_sample=store::Back;
        if(quit)inputs.push_back(store::Back);
        else if(pad_input.poll(buttons,x,y,tick,input_sample)){
            if(!guard_select||input_sample!=store::Select||uint32_t(tick-enqueued_at)>=300)
                inputs.push_back(input_sample);
        }
        if(guard_select&&uint32_t(tick-enqueued_at)>=300)guard_select=false;
        bool dirty=!inputs.empty();
        if(dirty)last_navigation=SDL_GetTicks();
        for(const auto input:inputs){
            pthread_mutex_lock(&state.mutex);
            auto action=view.input(input,frame(state));
            if(input==store::Triangle&&view.dialog==store::NoDialog&&state.background_cover&&
               (view.screen==store::Home||view.screen==store::News)){
                action=store::Refresh;
            }
            pthread_mutex_unlock(&state.mutex);
            if(view.dialog!=store::NoDialog||action==store::DeleteCompleted){
                guard_select=true;enqueued_at=SDL_GetTicks();
            }
            if(action==store::DeleteCompleted&&storage_ok){
                pthread_mutex_lock(&state.mutex);
                if(state.requested_delete.title_id.empty()&&!state.deleting){
                    state.requested_delete=view.chosen_pkg;
                    if(!state.job_running)state.status="PKG DELETING";
                }
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::RefreshStats&&storage_ok&&official_catalog()){
                pthread_mutex_lock(&state.mutex);
                if(input==store::Triangle||!state.last_stats_sync||uint32_t(tick-state.last_stats_sync)>=5000)
                    state.stats_pending=true;
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::RescanCompleted&&storage_ok){
                pthread_mutex_lock(&state.mutex);state.completed_pending=true;pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::Refresh&&storage_ok){
                pthread_mutex_lock(&state.mutex);
                state.manual_refresh_pending=true;
                pthread_mutex_unlock(&state.mutex);
            }
            const bool add_download=action==store::DownloadOnly;
            if(add_download||action==store::ResumeQueued){
                guard_select=true;enqueued_at=SDL_GetTicks();
            }
            if(add_download&&!storage_ok){
                set_status(&state,"STORAGE UNAVAILABLE",false);
            }
            if(add_download&&storage_ok&&!view.detail.pkg_url.empty()){
                pthread_mutex_lock(&state.mutex);
                if(store::append_queue(state.pending,view.detail,state.active.title_id)){
                    state.paused.erase(view.detail.title_id);
                    state.failed.erase(view.detail.title_id);
                    for(size_t i=0;i<state.pending.size();++i)
                        if(state.pending[i].title_id==view.detail.title_id)view.queue_row=int(i)+(state.active.pkg_url.empty()?0:1);
                    if(!state.job_running||state.background_cover)state.status="ADDED TO QUEUE";
                    persist_locked(state);
                }
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::CancelDownload){
                pthread_mutex_lock(&state.mutex);
                if(state.cancelable){state.cancel_requested=true;state.pause_requested=false;persist_locked(state);}
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::RemoveQueued){
                pthread_mutex_lock(&state.mutex);
                for(auto it=state.pending.begin();it!=state.pending.end();++it)if(it->title_id==view.remove_title){
                    remove(partial_file(*it).c_str());store::add_history(state.activity,*it,"canceled",history_time());
                    state.paused.erase(it->title_id);state.failed.erase(it->title_id);state.pending.erase(it);persist_locked(state);break;
                }
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::PauseDownload){
                pthread_mutex_lock(&state.mutex);
                if(state.cancelable){state.pause_requested=true;persist_locked(state);}
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::ToggleQueuedPause||action==store::ResumeQueued){
                pthread_mutex_lock(&state.mutex);
                if(store::contains_title(state.pending,view.remove_title)){
                    state.failed.erase(view.remove_title);
                    if(action==store::ResumeQueued||state.paused.count(view.remove_title))state.paused.erase(view.remove_title);
                    else state.paused.insert(view.remove_title);
                    persist_locked(state);
                }
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::ReadNews){
                pthread_mutex_lock(&state.mutex);state.activity.unread=false;persist_locked(state);pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::ToggleAnalytics&&storage_ok){
                pthread_mutex_lock(&state.mutex);state.analytics=!state.analytics;
                if(!state.analytics)state.activity.events.clear();
                std::string error;atomic_save(kAnalyticsFile,state.analytics?"1":"0",error);persist_locked(state);
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::SaveLanguage&&storage_ok)save_language(view.language);
            if(action==store::Exit){
                pthread_mutex_lock(&state.mutex);
                const bool can_exit=!state.job_running;
                if(can_exit)persist_locked(state);
                pthread_mutex_unlock(&state.mutex);
                if(!can_exit)continue;
                flush_activity(state);
                const int32_t result=sceSystemServiceLoadExec("exit",0);
                set_status(&state,"System exit request returned",false,result);
            }
        }
        // User-confirmed deletions share the worker with scans and downloads.
        bool check_completed=false,erase=false,stats=false;
        CatalogItem next,cover_item;bool have_next=false,have_cover=false,scan=false,refresh=false,manual_refresh=false,force=false;
        pthread_mutex_lock(&state.mutex);
        if(present_completion(state,view)){dirty=true;guard_select=true;enqueued_at=SDL_GetTicks();}
        if(storage_ok&&!state.job_running){
            if(!state.requested_delete.title_id.empty()){
                next=state.requested_delete;state.requested_delete=CatalogItem();erase=true;
            }
            else if(state.refresh_pending||state.manual_refresh_pending){manual_refresh=state.manual_refresh_pending;state.refresh_pending=false;state.manual_refresh_pending=false;refresh=true;}
            else if(state.completed_pending){state.completed_pending=false;check_completed=true;}
            else {
                for(auto it=state.pending.begin();it!=state.pending.end();++it)if(!state.paused.count(it->title_id)){
                    next=*it;have_next=true;break;
                }
                if(!have_next&&state.stats_pending)stats=true;
                else if(!have_next&&(dirty||uint32_t(SDL_GetTicks()-last_cover_schedule)>=40)){
                    last_cover_schedule=SDL_GetTicks();
                    const auto current=frame(state);
                    const auto visible=store::visible_covers(view,current);
                    // Touch all visible cached images first, so prefetch cannot evict them.
                    for(const auto& item:visible)if(state.images.count(item.cover_url))touch_cover(state,item.cover_url);
                    auto select_cover=[&](const std::vector<CatalogItem>& page){
                        for(const auto& item:page){
                            const auto& url=item.cover_url;
                            if(url.empty()||state.attempted_covers.count(url))continue;
                            if(state.images.count(url)&&!state.force_covers.count(url))continue;
                            cover_item=item;have_cover=true;state.attempted_covers.insert(url);
                            force=state.force_covers.erase(url)!=0;break;
                        }
                    };
                    select_cover(visible);
                    if(!have_cover&&state.scan_pending){scan=true;state.scan_pending=false;}
                    // Preload only the next page, after the visible page and
                    // essential work. Wait for navigation to settle before starting.
                    if(!have_cover&&!scan&&uint32_t(SDL_GetTicks()-last_navigation)>=250){
                        const auto adjacent=store::visible_covers(view,current,1);
                        select_cover(adjacent);
                    }
                }
            }
        }
        pthread_mutex_unlock(&state.mutex);
        if(erase)start_job(state,JobDelete,&next);
        else if(check_completed)start_job(state,JobCompleted,0);
        else if(refresh)start_job(state,JobRefresh,0,manual_refresh);
        else if(have_next)start_job(state,JobDownload,&next);
        else if(stats)start_job(state,JobStats,0);
        else if(have_cover)start_job(state,JobCovers,&cover_item,force);
        else if(scan)start_job(state,JobScan,0);
        pthread_mutex_lock(&state.mutex);
        // The large SDL software surface is expensive to redraw. Poll the pad
        // quickly and redraw immediately for input or new artwork, while static
        // screens only need occasional progress/status updates.
        const uint32_t now=SDL_GetTicks();
        const uint32_t redraw_ms=state.job_running&&!state.background_cover?100:500;
        if(dirty||last_image_revision!=state.image_revision||last_status!=state.status||uint32_t(now-last_render)>=redraw_ms){
            last_status=state.status;
            auto current_frame=frame(state);auto current_images=state.images;
            last_image_revision=state.image_revision;
            pthread_mutex_unlock(&state.mutex);
            ui.render(view,current_frame,current_images);
            const auto texture_error=ui.take_render_error();
            if(!texture_error.empty())boot_trace("COVER_TEXTURE_FAILED",texture_error.c_str());
            presenter.present(window, renderer, boot_trace);
            last_render=SDL_GetTicks();
        }else pthread_mutex_unlock(&state.mutex);
        SDL_Delay(4);
    }
}
