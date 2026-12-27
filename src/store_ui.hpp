#pragma once
#include <SDL2/SDL.h>
#include "store_view.hpp"
#include "cover_image.hpp"
#include <map>
namespace store {
class UI {
    SDL_Renderer* r;
    SDL_Texture* font=nullptr;
    SDL_Texture* brand=nullptr;
    SDL_Texture* backdrop=nullptr;
    uint64_t image_revision=0;
    std::map<std::string,SDL_Texture*> textures;
    ImageMap texture_sources;
    std::string render_error;
    void text(int,int,int,const std::string&,SDL_Color,int maxWidth=0);
    int width(int,const std::string&);
    void rect(int,int,int,int,SDL_Color);
    void border(int,int,int,int,SDL_Color,int=3);
    void round(int,int,int,int,int,SDL_Color);
    void tile(int,int,int,int,bool=false);
    void centered(int,int,int,int,const std::string&,SDL_Color);
    void stroke(int,int,int,int,SDL_Color,int=2);
    void category_icon(int,int,int,SDL_Color,int=1);
    void social(int,int,const Socials&,int);
    void cover(const fpkgi::CatalogItem&,int,int,int,int,const ImageMap&);
    void progress(int,int,int,int,uint64_t,uint64_t);
    void button_hint(int&,int,int,const std::string&);
public:
    explicit UI(SDL_Renderer*,const char*);
    ~UI();
    std::string take_render_error(){std::string value;value.swap(render_error);return value;}
    void render(View&,const Frame&,const ImageMap&);
};
}
