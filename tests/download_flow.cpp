// The same worker and menu as on the console. Only transport, display,
// controller and system APIs are simulated. No live catalog or PKG is used.
#define main console_main
#include "main.cpp"
#undef main
#include <chrono>
#include <cassert>
#include <fstream>
#include <iostream>
using namespace store;
static std::vector<uint32_t> modules;
uint32_t sceSysmoduleLoadModuleInternal(OrbisSysModuleInternal m){modules.push_back(m);return 0;}
extern "C" Uint32 SDL_GetTicks(){
    using namespace std::chrono;
    return Uint32(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}
extern "C" void SDL_Delay(Uint32 t){usleep(t*1000);}
int32_t sceKernelFchmod(int fd,mode_t mode){return fchmod(fd,mode);}
int32_t sceKernelUsleep(uint32_t n){return usleep(n);}
int32_t sceKernelFstat(int fd,OrbisKernelStat* info){return fstat(fd,info);}
fpkgi::HttpClient::HttpClient(){}
fpkgi::HttpClient::~HttpClient(){}
void fpkgi::HttpClient::shutdown(){}
bool fpkgi::HttpClient::initialize(std::string&){return true;}
static int downloads=0;
static std::string fixture;
static void put(const std::string& path,const std::string& s){
    std::ofstream out(path,std::ios::binary);
    out.write(s.data(),s.size());out.close();assert(out.good());
}
bool fpkgi::HttpClient::download(const std::string&,const char* path,uint64_t size,ProgressCallback,void*,uint64_t& got,std::string&,CancelCallback){
    assert(std::string(path).find(".part")!=std::string::npos);
    ++downloads;got=size;put(path,fixture);return true;
}
#include "boot_check.hpp"
static void wait_for_job(SharedState& s){
    for(int i=0;i<5000;i++){
        pthread_mutex_lock(&s.mutex);
        bool busy=s.job_running;
        pthread_mutex_unlock(&s.mutex);
        if(!busy){flush_activity(s);return;}
        usleep(1000);
    }
    assert(false);
}
static void submit(SharedState& s,JobType kind,const CatalogItem& i){
    if(kind==JobDownload)s.pending.push_back(i);
    assert(start_job(s,kind,&i));wait_for_job(s);
}
int main(int argc,char** argv){
    assert(argc==2);const std::string mode(argv[1]);
    if(mode=="online"||mode=="offline"){run_boot_check(mode=="offline");return 0;}
    kDataDirectory="build/store";kReadyDirectory="build/pkg";kDownloadDirectory="build/store/downloads";
    kStatsCache="build/store/stats.json";kAnalyticsFile="build/store/analytics";
    kActivityFile="build/activity.dat";kBootLogPaths[0]="build/data.log";kBootLogPaths[1]="build/usb0.log";kBootLogPaths[2]="build/usb1.log";
    std::string err;assert(ensure_directories(err)&&ready_directory(err));
    if(mode=="memory"){
        {SharedState closing;pthread_mutex_lock(&closing.mutex);
        closing.activity.baseline=true;persist_locked(closing);pthread_mutex_unlock(&closing.mutex);}
        std::string data;Activity parsed;assert(fpkgi::load_text_file(kActivityFile,kActivityLimit,data,err)&&parse_activity(data,parsed)&&parsed.baseline);
    }else{
        SharedState s;
        CatalogItem a;a.name="BTAudio4";a.title_id="BTAD00001";a.version="01.00";
        a.pkg_url="https://example.test/a.pkg";a.category="utilities";
        fixture.assign(4096,0);fixture.replace(0,4,"\x7f\x43\x4e\x54");
        fixture.replace(0x40,36,"IV0000-BTAD00001_00-PSXPLOITSSTORE01");
        fixture[0x77]=0x1a;fixture[0x78]=0x0a;fixture[0x436]=0x10;fixture[0x26]=fixture[0x2e]=8;
        a.sha256=fpkgi::sha256_bytes(fixture);a.size_bytes=fixture.size();
        const auto dest=ready_path(a);
        const std::string other="build/pkg/user.pkg";put(other,fixture);
        if(mode=="corrupt")fixture[100]^=1;
        if(mode=="mismatch"){fixture[0x47]='Q';a.sha256=fpkgi::sha256_bytes(fixture);}
        if(mode=="resume")put(partial_file(a),fixture);
        if(mode=="retained")put(dest,fixture);
        if(mode=="legacy")put(legacy_path(a),fixture);
        if(mode=="conflict")put(dest,"another package");
        s.items={a};
        s.analytics=mode!="private";
        if(mode=="custom")catalog_url="https://example.test/catalog";
        if(mode=="retry"){catalog_url=kLegacyCatalogUrl;event_response=503;}
        if(mode=="ranking")stats_response=R"({"DOWNLOADS":{"BTAD00001":"14","GONE00001":"200"}})";
        submit(s,JobDownload,a);
        if(mode=="ranking"){
            assert(s.stats_available&&!s.stats_cached&&s.counts.at(a.title_id)==14&&stats_requests==1);
            assert(events_sent.size()==1&&s.activity.events.empty());
            View ranking;ranking.screen=Popular;
            assert(visible_covers(ranking,frame(s)).size()==1);
            stats_response="broken";submit(s,JobStats,a);
            assert(s.stats_cached&&s.counts.at(a.title_id)==14);
            SharedState restart;restore_activity(restart);scan_completed(&restart);
            assert(restart.stats_available&&restart.stats_cached&&restart.counts.at(a.title_id)==14);
            View local;local.screen=MyApps;
            assert(visible_covers(local,frame(restart)).size()==1&&restart.installed.empty());
            assert(events_sent.size()==1);stats_response=R"({"DOWNLOADS":{"BTAD00001":"25"}})";
            submit(s,JobStats,a);assert(s.counts.at(a.title_id)==25&&!s.stats_cached);
            assert(events_sent.size()==1);
        }else if(mode=="retry"){
            assert(events_sent.size()==1&&s.activity.events.size()==1&&frame(s).unsent_stats);
            SharedState restart;restore_activity(restart);assert(restart.activity.events==events_sent);
            event_response=200;stats_response=R"({"DOWNLOADS":{"BTAD00001":"1"}})";
            submit(restart,JobStats,a);
            assert(events_sent.size()==2&&events_sent[0]==events_sent[1]&&restart.activity.events.empty());
            assert(restart.counts.at(a.title_id)==1&&!frame(restart).unsent_stats);
        }else if(mode=="private"||mode=="custom"){
            stats_response=R"({"DOWNLOADS":{"BTAD00001":"32"}})";
            submit(s,JobStats,a);assert(events_sent.empty()&&s.activity.events.empty());
            assert(stats_requests==(mode=="private"?1:0));
        }else if(mode=="batch"){
            assert(events_sent.size()==1);
            auto b=a;b.title_id="ABCD00002";s.pending.push_back(b);
            for(int i=0;i<5;i++)note_download(&s,a);
            submit(s,JobStats,a);assert(s.stats_pending&&events_sent.size()==1);
            s.pending.clear();submit(s,JobStats,a);
            assert(s.stats_pending&&events_sent.size()==5&&s.activity.events.size()==1);
            submit(s,JobStats,a);
            assert(!s.stats_pending&&events_sent.size()==6&&s.activity.events.empty());
        }else if(mode=="retained"||mode=="legacy"||mode=="mismatch"||mode=="corrupt"||mode=="conflict"){
            assert(events_sent.empty()&&s.activity.events.empty());
        }else assert(events_sent.size()==1);
        if(mode=="external"){
            assert(unlink(dest.c_str())==0);
            submit(s,JobCompleted,a);View local;local.screen=MyApps;
            assert(visible_covers(local,frame(s)).empty()&&s.completed.empty()&&file_exists(other));
            assert(events_sent.size()==1);
            std::cout<<"Simulated download flow passed: "<<mode<<std::endl;
            return 0;
        }
        View v;
        if(mode=="corrupt"||mode=="mismatch"||mode=="conflict"){
            assert(s.completed.empty()&&s.failed.count(a.title_id)&&!present_completion(s,v));
            assert(file_exists(dest)==(mode=="conflict"));
        }else{
            assert(s.status=="PKG READY"&&s.pending.empty()&&s.active.title_id.empty());
            assert(downloads==int(mode!="retained"&&mode!="legacy"&&mode!="resume"));
            assert(file_exists(dest)&&!file_exists(partial_file(a))&&s.completed.size()==1);
            assert(present_completion(s,v)&&v.dialog==DownloadGuide&&v.chosen_pkg.title_id==a.title_id);
            assert(!present_completion(s,v));v.input(Back,frame(s));assert(v.dialog==NoDialog);
            scan_completed(&s);assert(!present_completion(s,v));
            v.screen=Downloads;v.show_completed=true;
            v.input(Square,frame(s));assert(v.dialog==ConfirmDelete);
            if(mode=="multi"){
                auto b=a;b.name="Second";b.title_id="ABCD00002";b.pkg_url="https://example.test/b.pkg";
                fixture.replace(0x47,9,b.title_id);b.sha256=fpkgi::sha256_bytes(fixture);
                submit(s,JobDownload,b);
                assert(!present_completion(s,v)&&v.chosen_pkg.title_id==a.title_id);
                assert(v.input(Select,frame(s))==DeleteCompleted);
                submit(s,JobDelete,v.chosen_pkg);
                assert(!file_exists(dest)&&file_exists(ready_path(b))&&s.completed.size()==1);
                assert(present_completion(s,v)&&v.chosen_pkg.title_id==b.title_id);
            }else if(mode=="cancel"){
                assert(v.input(Back,frame(s))==None&&v.dialog==NoDialog&&file_exists(dest));
            }else if(mode=="stale"){
                s.completed.clear();assert(v.input(Select,frame(s))==None);
                submit(s,JobDelete,a);assert(file_exists(dest)&&s.status=="PKG DELETE FAILED");
            }else if(mode=="queue"){
                s.pending.push_back(a);assert(v.input(Select,frame(s))==None);
                submit(s,JobDelete,a);assert(file_exists(dest)&&s.status=="PKG DELETE FAILED");
            }else if(mode=="delete"||mode=="absent"||mode=="replaced"||mode=="symlink"){
                assert(v.input(Select,frame(s))==DeleteCompleted&&v.dialog==NoDialog);
                if(mode=="absent"||mode=="symlink")assert(unlink(dest.c_str())==0);
                if(mode=="symlink")assert(symlink("user.pkg",dest.c_str())==0);
                if(mode=="replaced"){fixture[200]^=1;put(dest,fixture);}
                s.installed[a.title_id].known=true;s.installed[a.title_id].exists=true;s.installed[a.title_id].version=a.version;
                submit(s,JobDelete,a);
                assert(s.installed[a.title_id].exists&&!s.deleting);
                if(mode=="delete"||mode=="absent"){
                    assert(s.completed.empty()&&!file_exists(dest));
                    assert(s.status==(mode=="delete"?"PKG DELETED":"PKG MISSING"));
                    SharedState restart;restart.items={a};scan_completed(&restart);
                    assert(restart.completed.empty()&&!present_completion(restart,v));
                    if(mode=="delete")assert(s.activity.history.front().result=="deleted");
                }else{
                    struct stat st;assert(lstat(dest.c_str(),&st)==0&&s.completed.size()==1);
                    assert(s.status==(mode=="symlink"?"PKG DELETE FAILED":"PKG CHANGED"));
                }
            }
        }
        assert(file_exists(other));
    }
    std::cout<<"Simulated download flow passed: "<<mode<<std::endl;
}
