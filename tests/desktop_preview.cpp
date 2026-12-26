#include "store_ui.hpp"
#include <SDL2/SDL.h>
#include <map>
#include <cstdio>
#include <cassert>
int main(int argc,char** argv){
    if(SDL_Init(SDL_INIT_VIDEO)!=0)return 1;
    auto w=SDL_CreateWindow("PSXPloits Store - desktop preview",SDL_WINDOWPOS_UNDEFINED,SDL_WINDOWPOS_UNDEFINED,1280,720,SDL_WINDOW_RESIZABLE);
    if(!w)return 2;
    auto r=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE);if(!r)return 3;
    SDL_RenderSetLogicalSize(r,1920,1080);
    {
        store::UI ui(r,"assets/font.bmp");store::View v;store::Frame f;f.items=store::demo();f.status="Demo catalog";
        std::map<std::string,std::string> images;
        if(argc>1){
            store::View test;
            assert(test.input(store::Right,f.items,false)==store::None && test.selected==1);
            test.input(store::Select,f.items,false);
            assert(test.screen==store::Detail && test.detail.name=="RetroArch");
            assert(test.input(store::Select,f.items,false)==store::None && !test.confirm);
            test.input(store::Back,f.items,false);assert(test.screen==store::Home);
            test.input(store::NextTab,f.items,false);assert(test.screen==store::Categories);
            test.input(store::Right,f.items,false);test.input(store::Select,f.items,false);
            assert(test.screen==store::Home && test.visible(f.items).size()==3);
            test.input(store::NextTab,f.items,false);
            test.input(store::Down,f.items,false);
            test.input(store::Right,f.items,false);
            assert(test.category==6);
            test.input(store::Select,f.items,false);
            assert(test.screen==store::Home && test.visible(f.items).empty());
            if(argc>2 && std::string(argv[2])=="detail")v.input(store::Select,f.items,false);
            if(argc>2 && std::string(argv[2])=="settings"){v.screen=store::Settings;v.language=2;v.language_row=2;}
            if(argc>2 && std::string(argv[2])=="categories"){v.screen=store::Categories;v.category=6;}
            if(argc>2 && std::string(argv[2])=="categories-en"){v.screen=store::Categories;v.category=6;v.language=1;}
            if(argc>2 && std::string(argv[2])=="categories-pt"){v.screen=store::Categories;v.category=6;v.language=2;}
            if(argc>3){
                std::string json,error;
                if(!fpkgi::load_text_file(argv[3],2*1024*1024,json,error)||!store::parse(json,f.items,f.socials,error)){
                    std::fprintf(stderr,"%s\n",error.c_str());return 4;
                }
                f.demo=false;f.status="REMOTE CATALOG VALIDATED";
            }
            auto surface=SDL_CreateRGBSurfaceWithFormat(0,1920,1080,32,SDL_PIXELFORMAT_ARGB8888);
            auto sr=SDL_CreateSoftwareRenderer(surface);
            {store::UI screenshot(sr,"assets/font.bmp");screenshot.render(v,f,images);SDL_SaveBMP(surface,argv[1]);}
            SDL_DestroyRenderer(sr);SDL_FreeSurface(surface);
        }else for(bool running=true;running;){
            SDL_Event e;while(SDL_PollEvent(&e)){
                if(e.type==SDL_QUIT)running=false;
                if(e.type!=SDL_KEYDOWN)continue;
                store::Input input=store::Back;bool has=true;switch(e.key.keysym.sym){
                case SDLK_UP:input=store::Up;break;case SDLK_DOWN:input=store::Down;break;case SDLK_LEFT:input=store::Left;break;case SDLK_RIGHT:input=store::Right;break;
                case SDLK_RETURN:input=store::Select;break;case SDLK_ESCAPE:input=store::Back;break;case SDLK_q:input=store::PreviousTab;break;case SDLK_e:input=store::NextTab;break;case SDLK_s:input=store::Square;break;case SDLK_r:input=store::Triangle;break;
                default:has=false;
                }if(has&&v.input(input,f.items,false)==store::Exit)running=false;
            }
            ui.render(v,f,images);SDL_RenderPresent(r);SDL_Delay(33);
        }
    }
    SDL_DestroyRenderer(r);SDL_DestroyWindow(w);SDL_Quit();return 0;
}
