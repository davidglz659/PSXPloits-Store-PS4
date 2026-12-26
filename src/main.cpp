#include "catalog.hpp"
#include "store_ui.hpp"
#include "store_catalog.hpp"
#include "store_runtime.hpp"
#include "store_activity.hpp"
#include "sha256.hpp"
#include <ctime>
#include <map>
#include "http_client.hpp"
#include "package_verify.hpp"
#include "pixel_font.hpp"
#include "pkg_installer.hpp"

#include <SDL2/SDL.h>
#include <orbis/libkernel.h>
#include <orbis/SystemService.h>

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

const int kWidth = 1920;
const int kHeight = 1080;
const char* kCatalogUrlFile = "/app0/assets/store-url.txt";
const char* kLangFile = "/data/PSXPloitsStore/language";
// Production fallback, even if a mounted configuration file cannot be read.
const char* kDefaultCatalogUrl = "https://psxploits.com/wp-json/psxploits-store/v1/catalog";
std::string catalog_url = kDefaultCatalogUrl;
bool official_catalog(){
    return catalog_url==kDefaultCatalogUrl||
           catalog_url=="https://www.psxploits.com/wp-json/psxploits-store/v1/catalog";
}
const char* kBundledCatalog = "/app0/catalog.json";
const char* kDataDirectory = "/data/PSXPloitsStore";
const char* kCachedCatalog = "/data/PSXPloitsStore/catalog.json";
const char* kDownloadDirectory = "/data/PSXPloitsStore/downloads";
const char* kCoverDirectory = "/data/PSXPloitsStore/covers";
const char* kActivityFile = "/data/PSXPloitsStore/activity.dat";
const char* kAnalyticsFile = "/data/PSXPloitsStore/analytics";
const char* kStatsCache = "/data/PSXPloitsStore/stats.json";
std::string api_url(const char* suffix){return catalog_url.substr(0,catalog_url.size()-7)+suffix;}

const size_t kMaxCatalogBytes = 2 * 1024 * 1024;
const uint64_t kFreeSpaceReserve = 64ULL * 1024ULL * 1024ULL;
const int kInstallPollLimit = 7200;
const uint32_t kInstallPollDelayUs = 500000;
const int kInstallStablePolls = 4;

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
        const int fd = open(kBootLogPaths[i],
                            O_WRONLY | O_CREAT | write_mode | O_NOFOLLOW, 0600);
        if (fd < 0) continue;
        const ssize_t ignored = write(fd, line, bytes);
        (void)ignored;
        fsync(fd);
        close(fd);
    }
}

struct SharedState {
    pthread_mutex_t mutex;
    bool mutex_ready;
    std::vector<CatalogItem> items;
    store::Socials socials;
    std::map<std::string,std::string> images;
    bool demo = true;
    store::InstalledMap installed;
    std::vector<CatalogItem> pending;
    std::set<std::string> paused;
    store::Activity activity;
    store::Counts counts;
    bool analytics=true, pause_requested=false, stats_available=false;
    bool have_cached_catalog=false;
    CatalogItem active, self_update;
    std::string last_job_name,last_job_status;
    bool cancel_requested=false, cancelable=false, exit_for_update=false;
    bool cache_ok=false;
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
        http.shutdown();
        if (mutex_ready) pthread_mutex_destroy(&mutex);
    }
};

enum JobType { JobRefresh, JobInstall };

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
void finish_job(SharedState* state) {
    pthread_mutex_lock(&state->mutex);
    state->job_running = false;
    if(!state->active.pkg_url.empty()){
        state->last_job_name=state->active.name;state->last_job_status=state->status;
        const std::string result=state->status=="DOWNLOAD PAUSED"?"paused":state->status=="DOWNLOAD CANCELED"?"canceled":
            state->status.find("INSTALL COMPLETE")==0||state->status.find("INSTALL VERIFIED")==0?"installed":
            state->status.find("STORE UPDATE QUEUED")==0?"submitted":"failed";
        if(result!="installed")store::add_history(state->activity,state->active,result,history_time());
        // A paused or interrupted transfer remains available for explicit retry.
        if(result=="paused"||state->status.find("DOWNLOAD FAILED")==0){
            if(!store::contains_title(state->pending,state->active.title_id))state->pending.insert(state->pending.begin(),state->active);
            state->paused.insert(state->active.title_id);
        }
    }
    state->cancelable=false;state->cancel_requested=false;state->pause_requested=false;state->active=CatalogItem();
    persist_locked(*state);
    state->speed.reset(SDL_GetTicks());
    state->current = 0;
    state->total = 0;
    pthread_mutex_unlock(&state->mutex);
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

bool atomic_save(const std::string& path,const std::string& value,std::string& error) {
    const std::string temporary=path+".tmp";
    const int fd=open(temporary.c_str(),O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
    if(fd<0){error="cannot create temporary file";return false;}
    size_t off=0;bool ok=true;
    while(off<value.size()){
        ssize_t n=write(fd,value.data()+off,value.size()-off);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){ok=false;break;}off+=static_cast<size_t>(n);
    }
    if(ok&&fsync(fd)!=0)ok=false;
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
void persist_locked(SharedState& state){
    // Called with the state mutex held, never while a transfer chunk is written.
    state.activity.queue.clear();
    if(!state.active.pkg_url.empty()&&!state.exit_for_update&&!state.cancel_requested){
        store::QueueEntry q;q.item=state.active;q.paused=state.pause_requested;state.activity.queue.push_back(q);
    }
    for(const auto& item:state.pending){
        if(item.title_id==state.active.title_id)continue;
        store::QueueEntry q;q.item=item;q.paused=state.paused.count(item.title_id)!=0;state.activity.queue.push_back(q);
    }
    std::string error;const std::string serialized=store::serialize_activity(state.activity);
    if(serialized.size()>store::kActivityLimit||!atomic_save(kActivityFile,serialized,error))boot_trace("ACTIVITY_SAVE_FAILED",error.c_str());
}
void restore_activity(SharedState& state){
    std::string text,error;
    if(fpkgi::load_text_file(kActivityFile,store::kActivityLimit,text,error)&&store::parse_activity(text,state.activity)){
        for(const auto& q:state.activity.queue){
            if(q.item.title_id==store::kStoreTitleId)continue; // self-update always requires fresh confirmation
            state.pending.push_back(q.item);if(q.paused)state.paused.insert(q.item.title_id);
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
void note_event(SharedState* state,const CatalogItem& item,const char* type){
    pthread_mutex_lock(&state->mutex);
    if(std::strcmp(type,"download")==0)store::add_history(state->activity,item,"downloaded",history_time());
    else if(std::strcmp(type,"install")==0)store::add_history(state->activity,item,"installed",history_time());
    if(state->analytics&&official_catalog()){
        const std::string body=store::event_json(item,event_id(),type);
        if(store::valid_event(body)){
            if(state->activity.events.size()>=128)state->activity.events.erase(state->activity.events.begin());
            state->activity.events.push_back(body);
        }
    }
    persist_locked(*state);pthread_mutex_unlock(&state->mutex);
}
void sync_analytics(SharedState* state,bool refresh_counts){
    if(!official_catalog())return;
    pthread_mutex_lock(&state->mutex);
    bool send_events=state->analytics&&!state->activity.events.empty();
    pthread_mutex_unlock(&state->mutex);
    if(!refresh_counts&&!send_events)return;
    std::string error;
    if(!state->http.initialize(error))return;
    for(int sent=0;sent<4;++sent){
        pthread_mutex_lock(&state->mutex);
        std::string body=state->analytics&&!state->activity.events.empty()?state->activity.events.front():std::string();
        pthread_mutex_unlock(&state->mutex);if(body.empty())break;
        int32_t status=0;
        bool ok=state->http.post_json(api_url("events"),body,status,error);
        if(!ok&&status!=400&&status!=410)break; // 404 older plugin: retain for a later retry
        pthread_mutex_lock(&state->mutex);
        if(!state->activity.events.empty()&&state->activity.events.front()==body){state->activity.events.erase(state->activity.events.begin());persist_locked(*state);}
        pthread_mutex_unlock(&state->mutex);
    }
    if(refresh_counts){
        std::string json;store::Counts next;
        if(state->http.get_text(api_url("stats"),512*1024,json,error)&&store::parse_counts(json,next)){
            atomic_save(kStatsCache,json,error);
            pthread_mutex_lock(&state->mutex);state->counts.swap(next);state->stats_available=true;pthread_mutex_unlock(&state->mutex);
        }
    }
}
std::string partial_file(const CatalogItem& item){
    // The full expected digest binds a partial to that exact catalog artifact.
    return std::string(kDownloadDirectory)+"/"+fpkgi::canonical_package_filename(item)+"."+item.sha256+".part";
}
uint64_t partial_size(const std::string& path,uint64_t limit){
    const int fd=open(path.c_str(),O_RDONLY|O_NOFOLLOW);
    if(fd<0)return 0;
    OrbisKernelStat info={};
    bool ok=sceKernelFstat(fd,&info)==0&&S_ISREG(info.st_mode)&&info.st_size>=0;
    close(fd);return ok&&static_cast<uint64_t>(info.st_size)<=limit?static_cast<uint64_t>(info.st_size):0;
}
bool file_exists(const std::string& path){
    const int fd=open(path.c_str(),O_RDONLY|O_NOFOLLOW);
    if(fd<0)return false;close(fd);return true;
}
store::Installed inspect_app(fpkgi::PackageInstaller& installer,const std::string& id){
    store::Installed result;
    std::string error;int32_t code=0;
    if(!installer.query_installation(id,result.exists,result.updating,error,code))return result;
    result.known=true;
    if(!result.exists)return result;
    if(id==store::kStoreTitleId){result.version=store::kStoreVersion;return result;}
    // appmeta is the PS4's local application metadata, not data from WordPress.
    const std::string paths[]={"/user/appmeta/"+id+"/param.sfo","/user/app/"+id+"/sce_sys/param.sfo"};
    for(const auto& path:paths){
        std::string data;
        if(fpkgi::load_text_file(path.c_str(),65536,data,error)&&store::parse_sfo_version(data,id,result.version))break;
    }
    return result;
}
void scan_installed(SharedState* state,const std::vector<CatalogItem>& items){
    fpkgi::PackageInstaller installer;store::InstalledMap result;
    for(const auto& item:items){
        if(item.title_id.empty()||result.count(item.title_id))continue;
        result[item.title_id]=inspect_app(installer,item.title_id);
    }
    // The executing store is known even if the system metadata query is unavailable.
    auto& self=result[store::kStoreTitleId];self.known=true;self.exists=true;self.version=store::kStoreVersion;
    pthread_mutex_lock(&state->mutex);state->installed.swap(result);pthread_mutex_unlock(&state->mutex);
}
std::string cover_path(size_t slot){
    char num[16];std::snprintf(num,sizeof(num),"/%02u.bin",static_cast<unsigned>(slot));
    return std::string(kCoverDirectory)+num;
}
void load_covers(SharedState* state,const std::vector<CatalogItem>& items,bool network,bool force){
    size_t slot=0;std::string error;
    std::map<std::string,std::string> loaded;std::set<std::string> seen;
    for(const auto& item:items){
        if(item.cover_url.empty()||!seen.insert(item.cover_url).second||slot>=store::kCoverSlots)continue;
        const std::string path=cover_path(slot++);
        std::string bytes,record;
        bool cached=state->cache_ok&&fpkgi::load_text_file(path.c_str(),store::kCoverMax+2049,record,error)&&
            store::decode_cover_record(record,item.cover_url,bytes);
        if(network&&(!cached||force)){
            std::string fresh;
            if(state->http.get_text(item.cover_url,store::kCoverMax,fresh,error)&&store::valid_cover(fresh)){
                bytes.swap(fresh);
                if(state->cache_ok)atomic_save(path,store::cover_record(item.cover_url,bytes),error);
            }
        }
        if(!bytes.empty()){
            loaded[item.cover_url]=bytes;
            if(network){
                pthread_mutex_lock(&state->mutex);
                auto it=state->images.find(item.cover_url);
                if(it==state->images.end()||it->second!=bytes){state->images[item.cover_url]=bytes;++state->image_revision;}
                pthread_mutex_unlock(&state->mutex);
            }
        }
    }
    pthread_mutex_lock(&state->mutex);
    if(state->images!=loaded){state->images.swap(loaded);++state->image_revision;}
    pthread_mutex_unlock(&state->mutex);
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
    // Scan cached entries even when the network is unavailable.
    std::vector<CatalogItem> initial;
    pthread_mutex_lock(&state->mutex);initial=state->items;pthread_mutex_unlock(&state->mutex);
    scan_installed(state,initial);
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
    state->self_update=official_catalog()?store::latest_store_update(parsed):CatalogItem();
    state->status = updated_status.str();
    state->current = state->total = 0;
    state->last_error_code = 0;
    persist_locked(*state);
    pthread_mutex_unlock(&state->mutex);
    load_covers(state,parsed,false,false);
    scan_installed(state,parsed);
    load_covers(state,parsed,true,force_covers);
    sync_analytics(state,true);
    boot_trace("REFRESH_COMPLETE");
}

void install_package(SharedState* state, const CatalogItem& item) {
    std::string error;
    const bool self=item.title_id==store::kStoreTitleId;
    fpkgi::PackageInstaller installer;
    auto installed=inspect_app(installer,item.title_id);
    bool allow_update=false;
    if(self){
        if(!official_catalog()||store::compare_versions(item.version,store::kStoreVersion)!=1){
            set_status(state,"UPDATE NOT AUTHORIZED",false);return;
        }
        allow_update=true;
    }else if(!installed.known){
        set_status(state,"INSTALLATION STATE UNKNOWN - TRY REFRESH",false);return;
    }else if(installed.exists){
        if(installed.updating||store::compare_versions(item.version,installed.version)!=1){
            set_status(state,"ALREADY INSTALLED OR VERSION UNKNOWN",false);return;
        }
        allow_update=true;
    }
    const std::string filename = fpkgi::canonical_package_filename(item);
    const std::string pkg_path = std::string(kDownloadDirectory) + "/" + filename;
    const std::string partial_path = partial_file(item);

    fpkgi::PackageVerification verification;
    if (file_exists(pkg_path)) {
        set_status(state, "VERIFYING EXISTING PACKAGE", true);
        if (!fpkgi::verify_package_file(pkg_path.c_str(), item.size_bytes, item.sha256, verification, error)) {
            set_status(state, "EXISTING PACKAGE INVALID - FILE KEPT: " + error, false);
            return;
        }
        set_status(state, "EXISTING PACKAGE VERIFIED", true);
    } else {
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
        download_phase(state,true);
        const bool downloaded_ok=state->http.download(item.pkg_url, partial_path.c_str(), item.size_bytes,
                           progress_callback, state, downloaded, error,cancel_download);
        download_phase(state,false);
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

        set_status(state, "VERIFYING PACKAGE", true);
        if (!fpkgi::verify_package_file(partial_path.c_str(), item.size_bytes, item.sha256,
                                        verification, error)) {
            if(error=="package SHA-256 mismatch"||error=="package magic mismatch (expected 7F 43 4E 54)"){
                if(remove(partial_path.c_str())==0){set_status(state,"PACKAGE VERIFY FAILED - INVALID PARTIAL REMOVED: "+error,false);return;}
            }
            set_status(state, "PACKAGE VERIFY FAILED - PARTIAL KEPT: " + error, false);
            return;
        }
        if (file_exists(pkg_path)) {
            set_status(state, "FINAL PACKAGE APPEARED DURING DOWNLOAD - BOTH FILES KEPT", false);
            return;
        }
        if (rename(partial_path.c_str(), pkg_path.c_str()) != 0) {
            set_status(state, "PACKAGE VERIFIED BUT FINAL RENAME FAILED - PARTIAL KEPT", false);
            return;
        }
        note_event(state,item,"download");
    }

    if(allow_update&&!self){
        auto latest=inspect_app(installer,item.title_id);
        if(!latest.known||!latest.exists||latest.updating||store::compare_versions(item.version,latest.version)!=1){
            set_status(state,"UPDATE STATE CHANGED - PKG KEPT",false);return;
        }
    }
    progress_callback(0, 0, state);
    set_status(state, "SUBMITTING VERIFIED PACKAGE TO BGFT", true);
    int32_t error_code = 0;
    int32_t task_id = -1;
    std::string package_title_id;
    if (!installer.enqueue(pkg_path.c_str(), item.name, item.title_id, item.size_bytes,
                           task_id, package_title_id, error, error_code,allow_update)) {
        set_status(state, "BGFT START FAILED - PKG KEPT: " + error, false, error_code);
        return;
    }

    if(self){
        // The system installation service owns the accepted task. The source
        // PKG must stay on disk while the currently running app exits.
        pthread_mutex_lock(&state->mutex);
        state->exit_for_update=true;state->self_update=CatalogItem();
        pthread_mutex_unlock(&state->mutex);
        set_status(state,"STORE UPDATE QUEUED - CLOSE STORE",false);return;
    }
    {
        std::ostringstream status;
        status << "BGFT TASK " << task_id << " INSTALLING " << package_title_id;
        set_status(state, status.str(), true);
    }

    int stable_polls = 0;
    for (int poll = 0; poll < kInstallPollLimit; ++poll) {
        uint64_t transferred = 0;
        uint64_t total = 0;
        bool bgft_completed = false;
        int32_t task_error = 0;
        if (!installer.progress(task_id, transferred, total, bgft_completed, task_error,
                                error, error_code)) {
            set_status(state, "BGFT PROGRESS FAILED - PKG KEPT: " + error, false, error_code);
            return;
        }
        progress_callback(transferred, total, state);
        if (task_error != 0) {
            set_status(state, "BGFT TASK FAILED - PKG KEPT", false, task_error);
            return;
        }

        bool exists = false;
        bool updating = true;
        if (!installer.query_installation(package_title_id, exists, updating, error, error_code)) {
            set_status(state, "INSTALL CHECK FAILED - PKG KEPT: " + error, false, error_code);
            return;
        }
        if (bgft_completed && exists && !updating) {
            ++stable_polls;
            if (stable_polls >= kInstallStablePolls) {
                auto detected=inspect_app(installer,package_title_id);
                pthread_mutex_lock(&state->mutex);
                state->installed[package_title_id]=detected;
                pthread_mutex_unlock(&state->mutex);
                if(allow_update&&store::compare_versions(detected.version,item.version)!=0){
                    set_status(state,"UPDATE VERSION NOT VERIFIED - PKG KEPT",false);return;
                }
                note_event(state,item,"install");
                if (remove(pkg_path.c_str()) != 0) {
                    set_status(state, "INSTALL VERIFIED - LOCAL PKG DELETE FAILED", false);
                } else {
                    set_status(state, "INSTALL COMPLETE - VERIFIED LOCAL PKG DELETED", false);
                }
                return;
            }
        } else {
            stable_polls = 0;
        }
        sceKernelUsleep(kInstallPollDelayUs);
    }
    set_status(state, "INSTALL VERIFY TIMEOUT - PKG KEPT", false);
}

void* job_main(void* raw) {
    JobArgs* args = static_cast<JobArgs*>(raw);
    SharedState* state = args->state;
    const JobType type = args->type;
    const CatalogItem item = args->item;
    const bool force_covers=args->force_covers;
    delete args;

    if (type == JobRefresh) refresh_catalog(state,force_covers);
    else {install_package(state,item);sync_analytics(state,false);}
    finish_job(state);
    return 0;
}

bool start_job(SharedState& state, JobType type, const CatalogItem* item,bool force_covers=false) {
    pthread_mutex_lock(&state.mutex);
    if (state.job_running) {
        pthread_mutex_unlock(&state.mutex);
        return false;
    }
    state.job_running = true;
    state.active=item?*item:CatalogItem();state.cancel_requested=false;state.pause_requested=false;state.cancelable=false;
    state.speed.reset(SDL_GetTicks());
    state.current = state.total = 0;
    state.last_error_code = 0;
    state.status = type == JobRefresh ? "STARTING CATALOG REFRESH" : "STARTING DOWNLOAD";
    persist_locked(state);
    pthread_mutex_unlock(&state.mutex);

    JobArgs* args = new JobArgs;
    args->state = &state;
    args->type = type;args->force_covers=force_covers;
    if (item) args->item = *item;
    pthread_t thread;
    if (pthread_create(&thread, 0, job_main, args) != 0) {
        delete args;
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
            catalog_url=value;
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
    result.code=state.last_error_code;result.installed=state.installed;
    result.pending=state.pending;result.active=state.active;result.cancelable=state.cancelable&&!state.cancel_requested&&!state.pause_requested;
    result.paused=state.paused;result.history=state.activity.history;result.news=state.activity.news;result.unread=state.activity.unread;
    result.counts=state.counts;result.stats_available=state.stats_available;result.analytics=state.analytics;
    result.rate=state.cancelable?state.speed.rate:0;result.eta=state.speed.remaining(state.current,state.total);
    result.last_job_name=state.last_job_name;result.last_job_status=state.last_job_status;
    result.self_update=state.self_update;result.exit_for_update=state.exit_for_update;result.image_revision=state.image_revision;
    return result;
}
} // namespace

int main(int, char**) {
    setvbuf(stdout, 0, _IONBF, 0);
    umask(0077);
    boot_trace("ENTRY", store::kStoreVersion);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) {
        boot_trace("SDL_INIT_FAILED", SDL_GetError());
        return 1;
    }
    boot_trace("SDL_INITIALIZED");

    SDL_Window* window = SDL_CreateWindow("PSXPloits Store", SDL_WINDOWPOS_UNDEFINED,
                                          SDL_WINDOWPOS_UNDEFINED, kWidth, kHeight, 0);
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
    boot_trace("SDL_RENDERER_READY");

    SDL_Joystick* joystick = SDL_NumJoysticks() > 0 ? SDL_JoystickOpen(0) : 0;
    SharedState state;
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
    SDL_UpdateWindowSurface(window);
    boot_trace("FIRST_FRAME_PRESENTED");
    std::string storage_error;
    bool storage_ok=ensure_directories(storage_error);
    if(storage_ok){
        state.cache_ok=ensure_private_directory(kCoverDirectory,storage_error);
        load_config(view);load_initial_catalog(state);restore_activity(state);boot_trace("STORAGE_READY");
        load_covers(&state,state.items,false,false);
        if(!catalog_url.empty())start_job(state,JobRefresh,0);
    }else{state.status="Storage disabled: "+storage_error;boot_trace("STORAGE_FAILED",storage_error.c_str());}
    for(;;){
        SDL_Event event;
        while(SDL_PollEvent(&event)){
            store::Input input=store::Back;bool has=false;
            if(event.type==SDL_QUIT){input=store::Back;has=true;}
            else if(event.type==SDL_KEYDOWN){has=true;switch(event.key.keysym.sym){
                case SDLK_UP:input=store::Up;break;case SDLK_DOWN:input=store::Down;break;
                case SDLK_LEFT:input=store::Left;break;case SDLK_RIGHT:input=store::Right;break;
                case SDLK_RETURN:input=store::Select;break;case SDLK_ESCAPE:input=store::Back;break;
                case SDLK_q:input=store::PreviousTab;break;case SDLK_e:input=store::NextTab;break;
                case SDLK_s:input=store::Square;break;case SDLK_r:input=store::Triangle;break;
                default:has=false;break;}}
            else if(event.type==SDL_JOYHATMOTION){auto h=event.jhat.value;has=true;
                if(h&SDL_HAT_UP)input=store::Up;else if(h&SDL_HAT_DOWN)input=store::Down;
                else if(h&SDL_HAT_LEFT)input=store::Left;else if(h&SDL_HAT_RIGHT)input=store::Right;else has=false;}
            else if(event.type==SDL_JOYBUTTONDOWN){has=true;switch(event.jbutton.button){
                case 0:input=store::Select;break;case 1:input=store::Back;break;case 2:input=store::Square;break;case 3:input=store::Triangle;break;
                case 4:input=store::PreviousTab;break;case 5:input=store::NextTab;break;
                default:has=false;break;}}
            if(!has)continue;
            pthread_mutex_lock(&state.mutex);
            auto action=view.input(input,frame(state));
            pthread_mutex_unlock(&state.mutex);
            if(action==store::Refresh&&storage_ok)start_job(state,JobRefresh,0,true);
            if(action==store::Install&&storage_ok&&!view.detail.pkg_url.empty()){
                pthread_mutex_lock(&state.mutex);
                if(!state.exit_for_update&&state.active.title_id!=store::kStoreTitleId&&store::append_queue(state.pending,view.detail,state.active.title_id)){
                    // Keep the self-update last: it requires the app to close.
                    std::stable_partition(state.pending.begin(),state.pending.end(),[](const CatalogItem& i){return i.title_id!=store::kStoreTitleId;});
                    if(!state.job_running)state.status="ADDED TO QUEUE";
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
                    state.paused.erase(it->title_id);state.pending.erase(it);persist_locked(state);break;
                }
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::PauseDownload){
                pthread_mutex_lock(&state.mutex);
                if(state.cancelable){state.pause_requested=true;persist_locked(state);}
                pthread_mutex_unlock(&state.mutex);
            }
            if(action==store::ToggleQueuedPause){
                pthread_mutex_lock(&state.mutex);
                if(store::contains_title(state.pending,view.remove_title)){
                    if(state.paused.count(view.remove_title))state.paused.erase(view.remove_title);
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
            if(action==store::CloseForUpdate){
                pthread_mutex_lock(&state.mutex);bool ready=state.exit_for_update&&!state.job_running;pthread_mutex_unlock(&state.mutex);
                if(ready){const int32_t result=sceSystemServiceLoadExec("exit",0);set_status(&state,"System exit request returned",false,result);}
            }
            if(action==store::SaveLanguage&&storage_ok)save_language(view.language);
            if(action==store::Exit){
                pthread_mutex_lock(&state.mutex);persist_locked(state);pthread_mutex_unlock(&state.mutex);
                const int32_t result=sceSystemServiceLoadExec("exit",0);
                set_status(&state,"System exit request returned",false,result);
            }
        }
        // Single worker, FIFO downloads; do not start a new job while an update needs the store to close.
        CatalogItem next;bool have_next=false;
        pthread_mutex_lock(&state.mutex);
        if(!state.job_running&&!state.exit_for_update&&!state.pending.empty()){
            for(auto it=state.pending.begin();it!=state.pending.end();++it)if(!state.paused.count(it->title_id)){
                next=*it;state.pending.erase(it);have_next=true;break;
            }
        }
        pthread_mutex_unlock(&state.mutex);
        if(have_next)start_job(state,JobInstall,&next);
        pthread_mutex_lock(&state.mutex);
        if(!state.job_running&&!state.exit_for_update&&state.pending.empty()&&view.screen==store::Home&&
            !state.self_update.pkg_url.empty()&&view.offered_update!=state.self_update.version){
            view.offered_update=state.self_update.version;view.detail=state.self_update;
            view.detail_origin=store::Home;view.screen=store::Detail;view.confirm=true;
        }
        ui.render(view,frame(state),state.images);
        pthread_mutex_unlock(&state.mutex);
        SDL_UpdateWindowSurface(window);
        SDL_Delay(33);
    }
}
