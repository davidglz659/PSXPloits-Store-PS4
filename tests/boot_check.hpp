// Exercise console_main, including the actual startup check and scheduler.
// Only included by the Linux recovery fixture, inside its temp directory.
#pragma once
static bool boot_checked=false;
static bool boot_network=false;
static bool boot_offline=false;
extern "C" int32_t sceUserServiceGetInitialUser(int32_t* user){*user=1;return 0;}
extern "C" int32_t sceUserServiceInitialize(void*) {return 0;}
extern "C" int32_t scePadInit(){return 0;}
extern "C" int32_t scePadReadState(int32_t,OrbisPadData*){return -1;}
extern "C" int32_t scePadOpen(int32_t,int32_t,int32_t,void*){return 1;}
int sceSystemServiceParamGetInt(int,int* p){*p=0;return 0;}
int sceSystemServiceLoadExec(const char*,void*){assert(false);return -1;}
extern "C" {
int SDL_Init(Uint32){return 0;}
void SDL_Quit(){}
const char* SDL_GetError(){return "";}
SDL_Window* SDL_CreateWindow(const char*,int,int,int,int,Uint32){return reinterpret_cast<SDL_Window*>(1);}
void SDL_DestroyWindow(SDL_Window*){}
SDL_Surface* SDL_GetWindowSurface(SDL_Window*){static SDL_Surface surface{};return &surface;}
SDL_Renderer* SDL_CreateSoftwareRenderer(SDL_Surface*){return reinterpret_cast<SDL_Renderer*>(1);}
void SDL_DestroyRenderer(SDL_Renderer*){}
void SDL_RenderPresent(SDL_Renderer*){}
int SDL_UpdateWindowSurface(SDL_Window*){return 0;}
int SDL_InitSubSystem(Uint32){return -1;}
int SDL_NumJoysticks(){return 0;}
SDL_Joystick* SDL_JoystickOpen(int){return nullptr;}
void SDL_JoystickClose(SDL_Joystick*){}
int16_t SDL_JoystickGetAxis(SDL_Joystick*,int){return 0;}
Uint8 SDL_JoystickGetButton(SDL_Joystick*,int){return 0;}
Uint8 SDL_JoystickGetHat(SDL_Joystick*,int){return 0;}
int SDL_PollEvent(SDL_Event*){return 0;}
}
store::ImagePtr store::decode_image(const std::string&,std::string&){return {};}
static std::string stats_response;
static int32_t event_response=200;
static int stats_requests=0;
static std::vector<std::string> events_sent;
bool fpkgi::HttpClient::get_text(const std::string& url,size_t,std::string& body,std::string& error,bool){
    if(url.find("https://www.psxploits.com/wp-json/psxploits-store/v1/stats?ts=")==0){
        ++stats_requests;body=stats_response;return !body.empty();
    }
    if(url!=catalog_url)return false;
    assert(!boot_network);
    boot_network=true;
    if(boot_offline){error="offline fixture";return false;}
    body=R"({"DATA":{"https://example.test/a.pkg":{"title_id":"ABCD00001","name":"A","version":"1","size":"1","sha256":")"
         +std::string(64,'a')+R"("}},"SOCIALS":{}})";
    return true;
}
bool fpkgi::HttpClient::post_json(const std::string& url,const std::string& body,int32_t& status,std::string&){
    assert(url=="https://www.psxploits.com/wp-json/psxploits-store/v1/events");
    assert(store::valid_event(body));events_sent.push_back(body);
    status=event_response;return status==200;
}
store::UI::UI(SDL_Renderer* renderer,const char*):r(renderer){}
store::UI::~UI(){}
struct StopBootTest{};
void store::UI::render(store::View&,const store::Frame& f,const store::ImageMap&){
    if(f.busy)return;
    if(f.checking_completed)return;
    if(f.status.find("REMOTE CATALOG VALIDATED")==0 ||
       f.status.find("CATALOG REFRESH FAILED")==0){
        assert(boot_network);
        boot_checked=true;
        throw StopBootTest{};
    }
}
static void run_boot_check(bool offline){
    boot_offline=offline;
    kBootLogPaths[0]="build/boot-test.log";
    kBootLogPaths[1]="build/second.log";
    kBootLogPaths[2]="build/third.log";
    kDataDirectory="build/store";kCachedCatalog="build/store/catalog.json";
    kReadyDirectory="build/store/pkg";kDownloadDirectory="build/store/downloads";kCoverDirectory="build/store/covers";
    kAnalyticsFile="build/store/analytics";kStatsCache="build/store/stats.json";
    kActivityFile="build/store/activity.dat";kLangFile="build/store/language";
    kCatalogUrlFile="build/store/url";kBundledCatalog="build/bundled.json";
    try{console_main(0,nullptr);}catch(const StopBootTest&){}
    assert(boot_checked);
    const std::vector<uint32_t> expected={0x80000004u,0x80000010u,0x80000011u,0x80000022u,
        0x80000024u,0x8000001cu,0x80000009u};
    assert(modules==expected);
    assert(!downloads);
    std::ifstream log(kBootLogPaths[0]);
    const std::string text((std::istreambuf_iterator<char>(log)),std::istreambuf_iterator<char>());
    assert(text.find("COMPLETED_COUNT")!=std::string::npos);
    assert(text.find("PACKAGE_BEGIN")==std::string::npos);
    std::cout<<"Simulated startup test passed: boot without USB "<<(offline?"offline":"online")<<std::endl;
}
