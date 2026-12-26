#pragma once
#include <SDL2/SDL.h>
#include "store_view.hpp"
#include <map>
namespace store {
class UI {
    SDL_Renderer* r;
    SDL_Texture* font=nullptr;
    uint64_t image_revision=0;
    std::map<std::string,SDL_Texture*> textures;
    void text(int,int,int,const std::string&,SDL_Color,int maxWidth=0);
    int width(int,const std::string&);
    void rect(int,int,int,int,SDL_Color);
    void border(int,int,int,int,SDL_Color,int=3);
    void social(int,int,const Socials&,int);
    void cover(const fpkgi::CatalogItem&,int,int,int,int,const std::map<std::string,std::string>&);
public:
    explicit UI(SDL_Renderer*,const char*);
    ~UI();
    void render(View&,const Frame&,const std::map<std::string,std::string>&);
};
}
