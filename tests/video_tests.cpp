#include "store_video.hpp"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

static SDL_DisplayMode current{}, desktop{};
static int cx, cy, cw, ch, lw, lh, first_update, frames;
static bool failed_scale=false, fail_current=false, fail_desktop=false;
static std::vector<std::string> events;
static void capture(const char* stage, const char*) {events.push_back(stage);}
extern "C" {
int SDL_GetCurrentDisplayMode(int i, SDL_DisplayMode* m) {
    assert(i==0); *m=current; return fail_current?-1:0;
}
int SDL_GetDesktopDisplayMode(int i, SDL_DisplayMode* m) {
    assert(i==0); *m=desktop; return fail_desktop?-1:0;
}
SDL_Window* SDL_CreateWindow(const char*,int x,int y,int w,int h,Uint32) {
    cx=x;cy=y;cw=w;ch=h;
    return reinterpret_cast<SDL_Window*>(1);
}
void SDL_GetWindowPosition(SDL_Window*,int* x,int* y){*x=cx;*y=cy;}
int SDL_RenderSetLogicalSize(SDL_Renderer*,int w,int h){lw=w;lh=h;return failed_scale?-1:0;}
const char* SDL_GetError(){return "simulated failure";}
void SDL_RenderPresent(SDL_Renderer*){++frames;}
int SDL_UpdateWindowSurface(SDL_Window*){return first_update;}
}

static void check(int w,int h,const char* expected) {
    assert(std::string(store::video::output_mode().source)==expected);
    SDL_Window* window=store::video::create_window(capture);
    assert(cx==0 && cy==0 && cw==w && ch==h);
    SDL_Surface surface{};
    surface.w=w;surface.h=h;lw=lh=0;
    assert(store::video::configure(window,&surface,nullptr,capture));
    assert(lw==1920 && lh==1080);
}
int main() {
    const int modes[][2]={{720,480},{720,576},{1280,720},{1920,1080},{3840,2160}};
    for(const auto& mode:modes) {
        current.w=mode[0]; current.h=mode[1];
        check(mode[0],mode[1],"current");
    }
    desktop.w=1280;desktop.h=720;
    fail_current=true;check(1280,720,"desktop");
    fail_current=false;current.w=0;check(1280,720,"desktop");
    current.w=65535;check(1280,720,"desktop");
    desktop.h=-1;check(1920,1080,"fallback");
    fail_current=fail_desktop=true;check(1920,1080,"fallback");
    failed_scale=true;
    SDL_Surface s{};
    assert(!store::video::configure(nullptr,&s,nullptr,capture));
    assert(events.back()=="SDL_SCALE_FAILED");
    events.clear();
    store::video::Presenter p;
    for(int rc:{-1,-1,0,0,-1,0}) {
        first_update=rc;
        p.present(nullptr,nullptr,capture);
    }
    const std::vector<std::string> expected={"SDL_UPDATE_FAILED","SDL_UPDATE_RECOVERED",
        "FIRST_FRAME_PRESENTED","SDL_UPDATE_FAILED","SDL_UPDATE_RECOVERED"};
    assert(events==expected && frames==6);
    puts("Video tests passed: 5 display modes, mode fallback, scale errors and presentation recovery");
}
