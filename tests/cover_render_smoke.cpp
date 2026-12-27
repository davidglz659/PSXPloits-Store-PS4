#include "store_ui.hpp"
#include <iostream>
#include <fstream>
#include <iterator>
#include <cassert>
#include <map>
#include <string>
static std::string read(const char* p){std::ifstream s(p,std::ios::binary);return {std::istreambuf_iterator<char>(s),std::istreambuf_iterator<char>()};}
int main(int argc,char** argv){
    if(argc!=4)return 2;
    std::string root=argv[1],prefix=argv[2],cover_path=argv[3];
    assert(SDL_Init(0)==0);
    SDL_Surface* s=SDL_CreateRGBSurface(0,1920,1080,32,0xff0000,0xff00,0xff,0xff000000);assert(s);
    SDL_Renderer* r=SDL_CreateSoftwareRenderer(s);assert(r);
    {
        store::UI ui(r,(root+"/assets/font.bmp").c_str());
        store::Frame f;store::View v;
        f.items=store::demo();
        f.demo=false;f.status="REMOTE CATALOG VALIDATED: 8 PACKAGES";
        // Visual test fixtures only -- no package URLs from this program are used by the console.
        for(size_t i=0;i<f.items.size();++i){
            auto& a=f.items[i];a.title_id="TEST0000"+std::to_string(i);a.pkg_url="https://example.test/fixture"+std::to_string(i)+".pkg";a.size_bytes=15424432+10000000*i;a.version="01.02";a.developer="Homebrew";a.sha256=std::string(64,'a');
        }
        f.items[2].cover_url="example-cover";f.items[2].featured="yes";
        f.items[2].developer="OrbisWeb";
        store::ImageMap images; std::string error;
        images["example-cover"]=store::decode_image(read(cover_path.c_str()),error); assert(images["example-cover"]); f.items[0].cover_url="png-cover"; images["png-cover"]=store::decode_image(read((root+"/assets/brand.png").c_str()),error); assert(images["png-cover"]);
        // Local preview links are illustrative. Production links still come solely from WordPress.
        f.socials.youtube="https://www.youtube.com/";f.socials.telegram="https://t.me/DAVIIDGLZ";
        auto capture=[&](const std::string& name){
            ui.render(v,f,images);assert(ui.take_render_error().empty());SDL_RenderPresent(r);
            const auto path=prefix+"-"+name+".bmp";assert(SDL_SaveBMP(s,path.c_str())==0);
        };
        v.selected=2;capture("inicio");
        v.screen=store::Categories;v.category=6;capture("categorias");
        v.screen=store::Search;capture("buscar");
        v.input(store::Square,f);v.input(store::Down,f);capture("resultados");
        ++f.image_revision;capture("resultados-cache");
        v.query="ZZZZZZ";capture("vacio");
        v.screen=store::Detail;v.detail=f.items[2];capture("ficha");
        v.language=2;capture("ficha-pt");
        v.language=1;capture("ficha-en");
        v.language=0;v.screen=store::Downloads;f.active=f.items[2];f.pending={f.items[1],f.items[3]};f.paused.insert(f.items[3].title_id);
        f.cancelable=true;f.current=4427731;f.total=f.active.size_bytes;f.rate=2200000;f.eta=12;f.status="DOWNLOADING OrbisWeb";f.busy=true;capture("descargas");f.failed.insert(f.items[3].title_id);capture("reintento");
        f.completed={f.items[0],f.items[4]};
        f.completed[0].name="BTAudio4";f.completed[0].title_id="BTAD00001";f.completed[0].cover_url="";
        f.completed[1].name="Resonance";f.completed[1].title_id="DCST00001";
        v.show_completed=true;capture("completadas");
        f.active={};f.busy=false;f.status="";f.total=0;f.cancelable=false;
        for(int lang=0;lang<3;lang++){
            v.language=lang;
            v.input(store::Select,f);assert(v.dialog==store::DownloadGuide);
            capture("goldhen-"+std::to_string(lang));v.input(store::Select,f);
            v.input(store::Square,f);assert(v.dialog==store::ConfirmDelete);
            capture("borrar-"+std::to_string(lang));v.input(store::Back,f);
        }
        v.language=0;f.last_job_name="BTAudio4";
        f.last_job_status="PKG DELETED";capture("borrado");
        f.last_job_status="PKG CHANGED";capture("cambio");
        v.input(store::Select,f);v.chosen_pkg.name=std::string(120,'W');
        v.chosen_pkg.version="01.00";capture("largo");v.input(store::Back,f);
        f.last_job_name.clear();f.last_job_status.clear();
        for(int lang=0;lang<3;lang++){
            v.language=lang;v.selected=0;
            v.screen=store::MyApps;capture("mis-apps-"+std::to_string(lang));
            v.screen=store::Popular;f.stats_available=true;
            f.counts={{f.items[0].title_id,1},{f.items[2].title_id,329},{f.items[4].title_id,32}};
            capture("ranking-"+std::to_string(lang));
        }
        v.language=0;f.unsent_stats=true;capture("pendientes");f.unsent_stats=false;
        f.counts.clear();capture("sin-descargas");
        f.checking_stats=true;capture("consultando");f.checking_stats=false;
        v.screen=store::Settings;v.language=2;v.language_row=2;capture("ajustes-pt");
        v.screen=store::Settings;v.language=0;capture("ajustes");
        v.language=1;capture("ajustes-en");v.language=0;
        v.screen=store::History;
        store::Activity a;store::add_history(a,f.items[2],"failed","2026-12-26 18:02");store::add_history(a,f.items[1],"installed","2026-12-26 18:01");f.history=a.history;capture("historial");
        v.screen=store::Detail;v.detail=f.items[2];capture("descargar");
    }
    SDL_DestroyRenderer(r);SDL_FreeSurface(s);SDL_Quit();
}
