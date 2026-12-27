#include "store_ui.hpp"
#include "font_metrics.hpp"
#include "pixel_font.hpp"
#include "qrcodegen.hpp"
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <cmath>

namespace store {
using fpkgi::CatalogItem;
// PSXPloits: midnight navy, electric blue, ice cyan and brushed silver.
static const SDL_Color bg={5,11,25,255},panel={12,23,43,255},card={14,28,52,255},
    line={32,57,90,255},white={238,246,255,255},muted={155,176,207,255},
    cyan={0,220,255,255},blue={32,109,245,255},navy={13,47,83,255},
    silver={194,213,235,255},red={255,106,125,255},amber={255,205,111,255},
    ink={4,10,21,255},black={0,0,0,255};
static const SDL_Color category_colors[]={{76,150,255,255},{53,167,251,255},{147,133,255,255},{242,112,162,255},{255,177,100,255},{12,215,221,255},{74,172,255,255}};
static const char* cats[]={"","utilities","emulators","multimedia","ports","network","pkg_stores"};
static const int category_count=sizeof(cats)/sizeof(cats[0]),category_columns=4;
static const char* keyboard="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 <-";
static const char* tr(int l,const char* es,const char* en,const char* pt){return l==0?es:l==2?pt:en;}
static const char* package_text(const std::string& code,int l){
    if(code=="PKG READY")return tr(l,"PKG guardado en /data/pkg/ · Instala con GoldHEN","PKG saved in /data/pkg/ · Install with GoldHEN","PKG salvo em /data/pkg/ · Instale com o GoldHEN");
    if(code=="PKG DELETED")return tr(l,"PKG borrado del disco","PKG deleted from disk","PKG excluído do disco");
    if(code=="PKG MISSING")return tr(l,"El archivo ya no está en el disco","The file is no longer on disk","O arquivo não está mais no disco");
    if(code=="PKG DELETING")return tr(l,"Comprobando el PKG antes de borrarlo...","Checking the PKG before deleting it...","Verificando o PKG antes de excluir...");
    if(code=="PKG CHANGED")return tr(l,"El archivo ha cambiado. Se conserva el PKG.","File changed. PKG kept.","O arquivo mudou. PKG mantido.");
    if(code=="PKG DELETE FAILED")return tr(l,"No se pudo borrar el PKG. Comprueba el archivo.","Could not delete the PKG. Check the file.","Não foi possível excluir o PKG. Verifique o arquivo.");
    return nullptr;
}
static const char* category_name(int idx,int l){
    switch(idx){case 0:return tr(l,"Todas","All","Todas");case 1:return tr(l,"Herramientas","Utilities","Ferramentas");case 2:return tr(l,"Emuladores","Emulators","Emuladores");case 3:return "Multimedia";case 4:return "Ports";case 5:return tr(l,"Internet y red","Network","Internet e rede");case 6:return tr(l,"Tiendas de PKGs","PKG stores","Lojas de PKGs");default:return tr(l,"Todas","All","Todas");}
}
static int category_idx(const std::string& c){for(int i=1;i<category_count;++i)if(c==cats[i])return i;return 1;}
static std::vector<int> glyphs(const std::string& s){
    std::vector<int> out;for(size_t i=0;i<s.size();++i){unsigned char c=s[i];if(c<128)out.push_back(c>=32?c:' ');
        else if((c==0xc2||c==0xc3)&&i+1<s.size()&&(static_cast<unsigned char>(s[i+1])&0xc0)==0x80){out.push_back(((c&31)<<6)|(static_cast<unsigned char>(s[++i])&63));}
        else {if((c&0xc0)!=0x80)out.push_back('?');}}
    return out;
}
static SDL_Color mix(SDL_Color a,SDL_Color b,double t){
    t=std::max(0.0,std::min(1.0,t));
    return {static_cast<Uint8>(a.r+(b.r-a.r)*t),static_cast<Uint8>(a.g+(b.g-a.g)*t),static_cast<Uint8>(a.b+(b.b-a.b)*t),255};
}
static int advance(int g,int size){if(g<32||g>255)g='?';return std::max(1,glyph_widths[g-32]*size/38);}
static SDL_Texture* image_texture(SDL_Renderer* r,const ImagePtr& image){
    if(!image||image->rgba.empty())return nullptr;
    SDL_Surface* surface=SDL_CreateRGBSurfaceFrom(
        const_cast<unsigned char*>(image->rgba.data()),image->width,image->height,32,image->width*4,
        0xff,0xff00,0xff0000,0xff000000);
    if(!surface)return nullptr;
    auto* texture=SDL_CreateTextureFromSurface(r,surface);
    SDL_FreeSurface(surface);
    if(texture)SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
    return texture;
}
static bool fit_texture(SDL_Renderer* r,SDL_Texture* t,int x,int y,int w,int h){
    int iw=0,ih=0;if(!t||SDL_QueryTexture(t,nullptr,nullptr,&iw,&ih)!=0||iw<=0||ih<=0)return false;
    const double scale=std::min(double(w)/iw,double(h)/ih);
    int tw=std::max(1,int(iw*scale)),th=std::max(1,int(ih*scale));
    SDL_Rect dst={x+(w-tw)/2,y+(h-th)/2,tw,th};return SDL_RenderCopy(r,t,nullptr,&dst)==0;
}
UI::UI(SDL_Renderer* renderer,const char* path):r(renderer){
    // SDL2 uses linear sampling for the logo, cover artwork, and scaled font.
    SDL_SetHint("SDL_RENDER_SCALE_QUALITY","1");
    SDL_Surface* s=SDL_LoadBMP(path);
    if(s){
        SDL_Surface* a=SDL_CreateRGBSurface(0,s->w,s->h,32,0xff,0xff00,0xff0000,0xff000000);
        if(a){SDL_LockSurface(s);SDL_LockSurface(a);
            for(int y=0;y<s->h;++y)for(int x=0;x<s->w;++x){
                const auto* p=static_cast<const unsigned char*>(s->pixels)+y*s->pitch+x*s->format->BytesPerPixel;
                auto* d=static_cast<unsigned char*>(a->pixels)+y*a->pitch+x*4;
                d[0]=d[1]=d[2]=255;d[3]=p[0];
            }
            SDL_UnlockSurface(a);SDL_UnlockSurface(s);font=SDL_CreateTextureFromSurface(r,a);SDL_FreeSurface(a);
            if(font)SDL_SetTextureBlendMode(font,SDL_BLENDMODE_BLEND);
        }SDL_FreeSurface(s);
    }
    // Local brand image, included in the PKG; no network dependency.
    const std::string font_path=path;
    const size_t slash=font_path.find_last_of("/\\");
    const std::string brand_path=(slash==std::string::npos?std::string():font_path.substr(0,slash+1))+"brand.png";
    std::string raw,error;
    if(fpkgi::load_text_file(brand_path.c_str(),4*1024*1024,raw,error))brand=image_texture(r,decode_image(raw,error));
    // Static background is created once at startup (not a per-frame pixel shader).
    SDL_Surface* b=SDL_CreateRGBSurface(0,960,540,32,0xff,0xff00,0xff0000,0xff000000);
    if(b){
        SDL_LockSurface(b);
        for(int y=0;y<b->h;++y)for(int x=0;x<b->w;++x){
            const double dx=(x-700.0)/750.0,dy=(y-100.0)/465.0;
            const double glow=std::max(0.0,1.0-dx*dx-dy*dy);
            const double dx2=(x-80.0)/440.0,dy2=(y-360.0)/300.0;
            const double side=std::max(0.0,1.0-dx2*dx2-dy2*dy2);
            auto* p=static_cast<unsigned char*>(b->pixels)+y*b->pitch+x*4;
            p[0]=static_cast<Uint8>(5+5*glow+3*side);
            p[1]=static_cast<Uint8>(10+14*glow+8*side);
            p[2]=static_cast<Uint8>(24+29*glow+18*side);p[3]=255;
        }
        SDL_UnlockSurface(b);backdrop=SDL_CreateTextureFromSurface(r,b);SDL_FreeSurface(b);
    }
}
UI::~UI(){for(auto& i:textures)if(i.second)SDL_DestroyTexture(i.second);if(font)SDL_DestroyTexture(font);if(brand)SDL_DestroyTexture(brand);if(backdrop)SDL_DestroyTexture(backdrop);}
void UI::rect(int x,int y,int w,int h,SDL_Color c){if(w<=0||h<=0)return;SDL_SetRenderDrawColor(r,c.r,c.g,c.b,c.a);SDL_Rect a={x,y,w,h};SDL_RenderFillRect(r,&a);}
void UI::border(int x,int y,int w,int h,SDL_Color c,int t){rect(x,y,w,t,c);rect(x,y+h-t,w,t,c);rect(x,y,t,h,c);rect(x+w-t,y,t,h,c);}
void UI::round(int x,int y,int w,int h,int radius,SDL_Color c){
    radius=std::min(radius,std::min(w,h)/2);
    if(radius<=0){rect(x,y,w,h,c);return;}
    rect(x,y+radius,w,h-2*radius,c);
    for(int row=0;row<radius;++row){
        const int offset=radius-static_cast<int>(std::sqrt(double(radius*radius-(radius-row-1)*(radius-row-1))));
        rect(x+offset,y+row,w-2*offset,1,c);
        rect(x+offset,y+h-1-row,w-2*offset,1,c);
    }
}
void UI::tile(int x,int y,int w,int h,bool active){
    round(x,y+5,w,h,13,ink);
    if(active)round(x-4,y-4,w+8,h+8,15,{17,65,112,255});
    round(x,y,w,h,12,active?cyan:line);
    const int margin=active?3:1;
    round(x+margin,y+margin,w-2*margin,h-2*margin,11,active?navy:card);
    if(active)round(x+18,y+h-5,w-36,3,1,blue);
}
void UI::stroke(int x,int y,int x2,int y2,SDL_Color c,int t){
    SDL_SetRenderDrawColor(r,c.r,c.g,c.b,c.a);
    for(int i=0;i<t;++i){const int d=i-t/2;if(std::abs(x2-x)>std::abs(y2-y))SDL_RenderDrawLine(r,x,y+d,x2,y2+d);else SDL_RenderDrawLine(r,x+d,y,x2+d,y2);}
}
int UI::width(int size,const std::string& s){int w=0;for(int g:glyphs(s))w+=advance(g,size);return w;}
void UI::text(int x,int y,int size,const std::string& s,SDL_Color c,int max){
    if(max<0)return;
    if(!font){fpkgi::draw_text(r,x,y,std::max(1,size/8),s.substr(0,max?static_cast<size_t>(max/(6*std::max(1,size/8))):s.size()),c);return;}
    auto chars=glyphs(s);
    if(max>0&&width(size,s)>max){
        int used=0;size_t n=0;const int dots=3*advance('.',size);
        while(n<chars.size()&&used+advance(chars[n],size)+dots<=max){used+=advance(chars[n],size);++n;}
        chars.resize(n);if(dots<=max)chars.insert(chars.end(),3,'.');
    }
    SDL_SetTextureColorMod(font,c.r,c.g,c.b);
    for(int g:chars){
        if(g<32||g>255)g='?';
        const int n=g-32;
        SDL_Rect src={n%16*48,n/16*56,48,56};SDL_Rect dst={x,y,48*size/38,56*size/38};
        SDL_RenderCopy(r,font,&src,&dst);x+=advance(g,size);
    }
}
void UI::centered(int x,int y,int w,int size,const std::string& s,SDL_Color c){const int n=std::min(w,width(size,s));text(x+(w-n)/2,y,size,s,c,w);}
void UI::category_icon(int idx,int x,int y,SDL_Color c,int scale){
    // Compact original controller-friendly line icons, scaled from a 48px grid.
    auto box=[&](int a,int b,int w,int h){rect(x+a*scale,y+b*scale,w*scale,h*scale,c);};
    auto ln=[&](int a,int b,int d,int e){stroke(x+a*scale,y+b*scale,x+d*scale,y+e*scale,c,3*scale);};
    auto outline=[&](int a,int b,int w,int h){border(x+a*scale,y+b*scale,w*scale,h*scale,c,3*scale);};
    switch(idx){
    case 0: for(int i=0;i<4;++i)outline(4+i%2*22,4+i/2*22,17,17);break;
    case 1: ln(8,40,32,16);ln(24,7,24,17);ln(24,17,32,24);ln(32,24,42,18);ln(42,18,42,8);ln(42,8,34,14);ln(34,14,30,10);ln(30,10,35,3);box(5,36,7,7);break;
    case 2: outline(3,10,42,27);ln(3,25,3,42);ln(3,42,14,32);ln(45,25,45,42);ln(45,42,34,32);box(9,21,15,3);box(15,15,3,15);box(32,17,4,4);box(38,23,4,4);break;
    case 3: outline(3,7,42,34);ln(19,15,19,33);ln(19,15,32,24);ln(32,24,19,33);break;
    case 4: ln(24,2,43,13);ln(43,13,43,34);ln(43,34,24,45);ln(24,45,5,34);ln(5,34,5,13);ln(5,13,24,2);ln(5,13,24,24);ln(24,24,43,13);ln(24,24,24,45);break;
    case 5: ln(24,7,9,38);ln(24,7,39,38);ln(9,38,39,38);box(19,2,10,10);box(4,33,10,10);box(34,33,10,10);break;
    case 6: outline(7,15,34,30);ln(16,16,16,8);ln(16,8,22,3);ln(22,3,27,3);ln(27,3,33,8);ln(33,8,33,16);break;
    }
}
void UI::cover(const CatalogItem& a,int x,int y,int w,int h,const ImageMap& images){
    const int idx=category_idx(a.category);const auto accent=category_colors[idx];
    rect(x,y,w,h,ink);
    auto bytes=images.find(a.cover_url);
    if(bytes!=images.end()&&bytes->second){
        auto it=textures.find(a.cover_url);
        if(it==textures.end()){
            if(textures.size()>=16){for(auto& t:textures)if(t.second)SDL_DestroyTexture(t.second);textures.clear();texture_sources.clear();}
            it=textures.emplace(a.cover_url,image_texture(r,bytes->second)).first;
            texture_sources[a.cover_url]=bytes->second;
            if(!it->second)render_error=a.title_id+": "+SDL_GetError();
        }
        if(it->second){
            if(fit_texture(r,it->second,x,y,w,h))return;
            render_error=a.title_id+": "+SDL_GetError();SDL_DestroyTexture(it->second);it->second=nullptr;
        }
    }
    // An intentional fallback, not an imitation of the app's artwork.
    for(int k=0;k<16;++k){const int y1=y+k*h/16,y2=y+(k+1)*h/16;rect(x,y1,w,y2-y1,mix(ink,accent,0.12+0.12*(15-k)/15.0));}
    stroke(x+w*2/3,y+1,x+w-2,y+h/3,mix(ink,accent,.4));
    stroke(x+w-2,y+h/3,x+w-2,y+h*3/4,mix(ink,accent,.4));
    stroke(x+1,y+h*3/4,x+w/3,y+h-2,mix(ink,accent,.4));
    if(h>=54&&w>=48)category_icon(idx,x+(w-48)/2,y+(h>=92?h/2-37:(h-48)/2),accent,1);
    if(h>=92){std::string label;for(char ch:a.name)if(ch!=' '&&label.size()<2&&static_cast<unsigned char>(ch)<128)label+=ch;
        centered(x+4,y+h/2+17,w-8,std::min(32,h/4),label,white);}
}
void UI::progress(int x,int y,int w,int h,uint64_t current,uint64_t total){
    round(x,y,w,h,h/2,ink);
    if(total){int fill=int(std::max(0.0,std::min(1.0,double(current)/total))*w);
        if(fill>0)round(x,y,fill,h,h/2,cyan);}
}
void UI::social(int x,int y,const Socials& s,int l){
    round(x,y,348,650,14,line);round(x+1,y+1,346,648,13,panel);
    rect(x+20,y+20,4,50,blue);
    text(x+34,y+10,25,tr(l,"Sígueme en redes","Follow me on","Siga-me nas"),white,295);
    text(x+34,y+42,25,tr(l,"sociales","social media","redes sociais"),white,295);
    const std::string urls[]={s.youtube,s.telegram,s.website};
    const char* names[]={"YouTube","Telegram",tr(l,"Web oficial","Official website","Site oficial")};
    const SDL_Color colors[]={{255,100,110,255},{98,196,255,255},cyan};
    for(int i=0;i<3;++i){
        const int yy=y+92+i*177;
        round(x+12,yy,324,164,10,mix(card,panel,.2));
        rect(x+20,yy+22,3,35,colors[i]);
        int title_size=24;while(title_size>18&&width(title_size,names[i])>151)--title_size;
        text(x+30,yy+17,title_size,names[i],colors[i],150);
        if(urls[i].empty()){
            text(x+30,yy+59,18,tr(l,"Sin configurar","Not configured","Não configurado"),muted,275);
            continue;
        }
        try{
            static std::map<std::string,qrcodegen::QrCode> matrices;
            auto found=matrices.find(urls[i]);
            if(found==matrices.end()){if(matrices.size()>=8)matrices.clear();found=matrices.emplace(urls[i],qrcodegen::QrCode::encodeText(urls[i].c_str(),qrcodegen::QrCode::Ecc::MEDIUM)).first;}
            const auto& q=found->second;
            int cell=std::max(1,138/(q.getSize()+8)),size=(q.getSize()+8)*cell;
            int qx=x+192+(138-size)/2,qy=yy+(164-size)/2;
            rect(qx,qy,size,size,white);
            // Merge consecutive dark cells; scannable quiet zone is kept.
            for(int j=0;j<q.getSize();++j){int k=0;while(k<q.getSize()){
                if(!q.getModule(k,j)){++k;continue;}
                const int start=k;while(k<q.getSize()&&q.getModule(k,j))++k;
                rect(qx+(start+4)*cell,qy+(j+4)*cell,(k-start)*cell,cell,black);
            }}
            if(i==2){std::string domain=urls[i].substr(8);if(domain.compare(0,4,"www.")==0)domain.erase(0,4);text(x+30,yy+57,17,domain,silver,155);}
            text(x+30,yy+(i==2?100:68),19,tr(l,"Escanea el QR","Scan the QR","Escaneie o QR"),muted,155);
        }catch(...){text(x+30,yy+59,18,tr(l,"Enlace no válido","Invalid link","Link inválido"),muted,155);}
    }
}
static std::string bytes(uint64_t n){std::ostringstream s;if(!n)return "-";if(n>=1073741824ULL)s<<std::fixed<<std::setprecision(1)<<double(n)/1073741824.0<<" GB";else if(n>=1048576)s<<std::fixed<<std::setprecision(1)<<double(n)/1048576<<" MB";else s<<n/1024<<" KB";return s.str();}
void UI::button_hint(int& x,int y,int key,const std::string& label){
    // Icons are rendered in SDL, so the bitmap font needs no Unicode symbols.
    const SDL_Color c=key==0?cyan:key==1?silver:key==2?SDL_Color{223,154,255,255}:SDL_Color{105,232,194,255};
    round(x,y,33,33,8,line);round(x+1,y+1,31,31,7,panel);
    const int cx=x+16,cy=y+16;
    if(key==0){stroke(cx-6,cy-6,cx+6,cy+6,c,2);stroke(cx-6,cy+6,cx+6,cy-6,c,2);}
    else if(key==1){for(int i=0;i<16;++i){const double a=i*6.28318530718/16,b=(i+1)*6.28318530718/16;stroke(cx+int(8*std::cos(a)),cy+int(8*std::sin(a)),cx+int(8*std::cos(b)),cy+int(8*std::sin(b)),c,2);}}
    else if(key==2)border(cx-7,cy-7,15,15,c,2);
    else {stroke(cx,cy-9,cx-8,cy+6,c,2);stroke(cx-8,cy+6,cx+8,cy+6,c,2);stroke(cx+8,cy+6,cx,cy-9,c,2);}
    text(x+44,y+2,22,label,white);x+=44+width(22,label)+35;
}
void UI::render(View& v,const Frame& f,const ImageMap& imgs){
    if(image_revision!=f.image_revision){
        // Preserve unchanged textures when another cover arrives.
        for(auto it=textures.begin();it!=textures.end();){
            auto source=imgs.find(it->first);
            if(source!=imgs.end()&&source->second==texture_sources[it->first]){++it;continue;}
            if(it->second)SDL_DestroyTexture(it->second);
            texture_sources.erase(it->first);
            it=textures.erase(it);
        }
        image_revision=f.image_revision;
    }
    const int l=v.language;
    if(backdrop){SDL_Rect screen={0,0,1920,1080};SDL_RenderCopy(r,backdrop,nullptr,&screen);}else rect(0,0,1920,1080,bg);
    // Fine, low-contrast fixed circuit details at the edges of the workspace.
    const SDL_Color circuit={15,36,64,255};
    stroke(0,335,28,335,circuit);stroke(28,335,45,352,circuit);stroke(45,352,45,540,circuit);
    stroke(1920,150,1887,150,circuit);stroke(1887,150,1874,163,circuit);stroke(1874,163,1874,220,circuit);
    stroke(0,894,31,894,circuit);stroke(31,894,45,880,circuit);
    rect(0,0,1920,120,bg);rect(0,118,1920,2,line);
    rect(60,118,290,2,blue);
    if(brand)fit_texture(r,brand,55,10,106,100);
    else {round(61,23,84,78,10,navy);centered(61,46,84,27,"PSX",cyan);}
    text(172,23,35,"PSXPloits",white,220);
    text(173,66,21,"S T O R E",cyan,190);
    const char* tabs[]={tr(l,"Inicio","Home","Início"),tr(l,"Categorías","Categories","Categorias"),tr(l,"Buscar","Search","Buscar"),tr(l,"Novedades","New","Novidades"),tr(l,"Populares","Popular","Populares"),tr(l,"Mis apps","My apps","Meus apps"),tr(l,"Descargas","Downloads","Downloads"),tr(l,"Ajustes","Settings","Ajustes")};
    round(386,42,37,35,7,line);centered(386,45,37,19,"L1",silver);
    const int tab=v.screen==Detail?static_cast<int>(v.detail_origin):v.screen==History?Downloads:static_cast<int>(v.screen);
    for(int i=0;i<8;++i){
        const int xx=435+i*172;const bool sel=i==tab;
        if(sel){round(xx,32,158,56,10,navy);round(xx+16,85,126,4,2,cyan);}
        centered(xx+4,42,150,23,tabs[i],sel?white:muted);
        if(i==News&&f.unread)round(xx+142,29,9,9,4,cyan);
    }
    round(1822,42,37,35,7,line);centered(1822,45,37,19,"R1",silver);

    if(v.screen==Home||v.screen==MyApps||v.screen==News||v.screen==Popular){
        auto list=grid_items(v,f);
        v.selected=list.empty()?0:std::max(0,std::min(v.selected,int(list.size())-1));
        std::string heading=v.category?category_name(v.category,l):tr(l,"Descubre homebrew","Discover homebrew","Descubra homebrew");
        if(v.screen==MyApps)heading=tr(l,"Mis aplicaciones","My applications","Meus aplicativos");
        if(v.screen==News)heading=tr(l,"Novedades","New applications","Novidades");
        if(v.screen==Popular)heading=tr(l,"Más descargadas","Most downloaded","Mais baixados");
        text(60,132,50,heading,white,1120);
        std::string subtitle=f.demo?tr(l,"Vista de demostración · sin descargas","Demo preview · no downloads","Demonstração · sem downloads"):
            tr(l,"Explora aplicaciones para tu PS4","Explore apps for your PS4","Explore aplicativos para seu PS4");
        if(v.screen==News)subtitle=tr(l,"Últimas aplicaciones nuevas detectadas","Recently detected new apps","Últimos novos apps detectados");
        else if(v.screen==MyApps)subtitle=f.checking_completed?
            tr(l,"Revisando /data/pkg/...","Checking /data/pkg/...","Verificando /data/pkg/..."):
            tr(l,"PKG descargados con la tienda en /data/pkg/","Store downloads in /data/pkg/","Downloads da loja em /data/pkg/");
        else if(v.screen==Popular)subtitle=f.checking_stats?
            tr(l,"Actualizando las descargas de la comunidad...","Updating community downloads...","Atualizando downloads da comunidade..."):
            f.unsent_stats?tr(l,"Hay descargas sin sincronizar · Pulsa Triángulo para reintentar","Downloads pending sync · Press Triangle to retry","Downloads pendentes · Pressione Triângulo para tentar de novo"):
            f.stats_cached?tr(l,"Últimos datos guardados · Pulsa Triángulo para actualizar","Saved totals · Press Triangle to refresh","Dados salvos · Pressione Triângulo para atualizar"):
            tr(l,"Descargas verificadas de la comunidad","Verified community downloads","Downloads verificados da comunidade");
        else if(v.screen==Home&&f.unread)subtitle=std::to_string(f.news.size())+tr(l," aplicaciones nuevas · Novedades"," new apps · New"," novos apps · Novidades");
        text(62,202,23,subtitle,(f.demo||f.unread)?cyan:muted,1160);
        const std::string count=std::to_string(list.size())+(v.screen==MyApps?" PKG":list.size()==1?" app":" apps");
        const int cw=width(22,count)+42;
        round(1500-cw,191,cw,37,10,panel);text(1520-cw,194,22,count,silver,cw-40);
        const int page=v.selected/8,first=page*8;
        for(int i=0;i<8&&first+i<int(list.size());++i){
            const auto& a=list[first+i];const int x=60+(i%4)*365,y=255+(i/4)*314;const bool active=first+i==v.selected;
            tile(x,y,341,290,active);
            cover(a,x+8,y+8,325,186,imgs);
            if(a.featured=="yes"&&v.screen==Home){
                const char* featured=tr(l,"Destacada","Featured","Destaque");
                const int fw=width(17,featured)+20;
                round(x+18,y+18,fw,29,5,navy);text(x+28,y+20,17,featured,cyan,fw-20);
            }
            text(x+16,y+204,29,a.name,white,308);
            const auto status=item_status(a,f.installed);
            const bool in_queue=queued(a,f);
            const char* label=completed_index(a,f.completed)>=0&&status!=InstalledApp?tr(l,"Descargada","Downloaded","Baixado"):in_queue?tr(l,"En cola","Queued","Na fila"):status==UpdateAvailable?tr(l,"Actualización disponible","Update available","Atualização disponível"):status==InstalledApp?tr(l,"Instalada","Installed","Instalado"):status==Updating?tr(l,"Actualizando","Updating","Atualizando"):category_name(category_idx(a.category),l);
            std::string info=label;
            if(v.screen==MyApps)info="PKG "+a.version;
            if(v.screen==Popular){
                const auto n=f.counts.at(a.title_id);
                info="#"+std::to_string(first+i+1)+"  ·  "+std::to_string(n)+
                    (n==1?tr(l," descarga"," download"," download"):tr(l," descargas"," downloads"," downloads"));
            }
            const SDL_Color accent=v.screen==Popular||status==UpdateAvailable||in_queue?cyan:status==InstalledApp?SDL_Color{129,233,193,255}:category_colors[category_idx(a.category)];
            round(x+16,y+255,7,7,3,accent);
            text(x+30,y+243,21,info,accent,296);
        }
        if(list.empty()){
            const char* empty=v.screen==MyApps?(f.checking_completed?
                tr(l,"Buscando descargas...","Looking for downloads...","Procurando downloads..."):
                tr(l,"No hay descargas de la tienda en /data/pkg/.","No store downloads in /data/pkg/.","Nenhum download da loja em /data/pkg/.")):
                v.screen==News?tr(l,"Aún no hay aplicaciones nuevas.","No new applications yet.","Ainda não há novos aplicativos."):
                v.screen==Popular?(f.checking_stats?tr(l,"Consultando el ranking...","Loading the ranking...","Carregando o ranking..."):f.stats_available?tr(l,"Todavía no hay descargas registradas.","No recorded downloads yet.","Ainda não há downloads registrados."):tr(l,"Sin datos. Pulsa Triángulo para reintentar.","No data. Press Triangle to retry.","Sem dados. Pressione Triângulo para tentar de novo.")):
                tr(l,"No hay resultados.","No results.","Nenhum resultado.");
            tile(60,255,1401,290);
            centered(83,365,1355,30,empty,muted);
        }else{
            text(60,887,21,std::string(tr(l,"Página ","Page ","Página "))+std::to_string(page+1)+" / "+std::to_string((list.size()+7)/8),muted);
            // Page indicator reflects actual catalog pagination.
            const int pages=static_cast<int>((list.size()+7)/8);
            if(pages>1&&pages<=18)for(int j=0;j<pages;++j)round(280+j*23,902,j==page?16:9,7,3,j==page?cyan:line);
        }
    }else if(v.screen==Categories){
        text(60,132,50,tabs[1],white);
        text(60,202,23,tr(l,"Elige una categoría del catálogo","Choose a catalog category","Escolha uma categoria do catálogo"),muted);
        for(int i=0;i<category_count;++i){
            const int x=60+i%category_columns*365,y=255+i/category_columns*286;
            tile(x,y,341,260,i==v.category);
            const auto accent=category_colors[i];
            round(x+20,y+20,74,74,12,mix(ink,accent,.19));
            category_icon(i,x+33,y+33,accent);
            const auto app_count=std::count_if(f.items.begin(),f.items.end(),[&](const CatalogItem& a){return i==0||category_idx(a.category)==i;});
            text(x+20,y+126,29,category_name(i,l),white,302);
            text(x+20,y+184,21,std::to_string(app_count)+(app_count==1?tr(l," aplicación"," application"," aplicativo"):tr(l," aplicaciones"," applications"," aplicativos")),muted,302);
            if(i==v.category)rect(x+20,y+232,64,4,cyan);
        }
    }else if(v.screen==Search){
        text(60,132,50,tabs[2],white);
        tile(60,222,1401,85);
        text(85,242,32,v.query.empty()?tr(l,"Escribe un nombre","Enter an app name","Digite um nome"):v.query,v.query.empty()?muted:white,1330);
        auto matches=filter(f.items,"",v.query);
        const int count=int(matches.size());
        v.search_row=count?std::max(0,std::min(v.search_row,count-1)):0;
        if(!count)v.search_results=false;
        for(int i=0;i<39;++i){
            const int x=60+i%7*146,y=326+i/7*82;
            tile(x,y,132,68,!v.search_results&&i==v.key);
            const char ch=keyboard[i];
            const std::string key=ch==' '?tr(l,"Espacio","Space","Espaço"):ch=='<'?tr(l,"Borrar","Delete","Apagar"):ch=='-'?tr(l,"Limpiar","Clear","Limpar"):std::string(1,ch);
            centered(x+7,y+15,118,25,key,white);
        }
        round(1112,326,349,520,12,line);round(1113,327,347,518,11,panel);
        text(1130,345,25,tr(l,"Resultados","Results","Resultados"),white,315);
        const int first=v.search_row/7*7;
        text(1130,386,20,std::to_string(count?first+1:0)+" - "+std::to_string(std::min(count,first+7))+" / "+std::to_string(count),cyan,315);
        if(!count)text(1130,444,21,tr(l,"Sin resultados","No matches","Sem resultados"),muted,310);
        for(int i=first;i<std::min(count,first+7);++i){
            const int y=429+(i-first)*56;
            const bool focus=v.search_results&&i==v.search_row;
            if(focus)round(1123,y,327,51,7,cyan);
            else rect(1130,y+51,310,1,line);
            text(1136,y+9,21,matches[i].name,focus?ink:silver,302);
        }
        text(60,864,22,v.search_results?matches[v.search_row].name:tr(l,"Cuadrado para seleccionar resultados","Square to select results","Quadrado para selecionar resultados"),cyan,1390);
    }else if(v.screen==Downloads){
        text(60,132,50,tabs[6],white);
        const int active_count=f.active.pkg_url.empty()?0:1,n=active_count+static_cast<int>(f.pending.size());
        v.queue_row=n?std::max(0,std::min(v.queue_row,n-1)):0;
        const int done=int(f.completed.size());
        for(int i=0;i<2;++i){
            const bool focus=v.show_completed==(i==1);
            const int x=60+i*325;
            const std::string name=i?tr(l,"Completadas","Completed","Concluídos"):tr(l,"En curso","In progress","Em andamento");
            round(x,201,310,44,10,focus?cyan:navy);
            centered(x,205,310,23,name+"  "+std::to_string(i?done:n),focus?ink:silver);
        }
        const char* overview=f.deleting?tr(l,"Borrado pendiente","Deletion pending","Exclusão pendente"):f.checking_completed?tr(l,"Comprobando archivos...","Checking files...","Verificando arquivos..."):
            v.show_completed?tr(l,"Disco interno   /data/pkg","Internal storage   /data/pkg","Armazenamento interno   /data/pkg"):
            tr(l,"Izquierda / Derecha para cambiar de lista","Left / Right to switch lists","Esquerda / Direita para mudar a lista");
        text(740,207,22,overview,muted,715);
        if(v.show_completed){
            v.completed_row=done?std::max(0,std::min(v.completed_row,done-1)):0;
            if(!done){
                tile(60,255,1401,290);
                centered(85,352,1350,30,f.checking_completed?tr(l,"Buscando paquetes...","Looking for packages...","Buscando pacotes..."):
                    tr(l,"Aquí aparecerán tus descargas verificadas.","Your verified downloads will appear here.","Seus downloads verificados aparecerão aqui."),muted);
            }
            const int first=v.completed_row/7*7;
            for(int i=first;i<done&&i<first+7;++i){
                const auto& a=f.completed[i];const int y=255+(i-first)*89;
                tile(60,y,1401,79,i==v.completed_row);cover(a,70,y+8,111,63,imgs);
                text(198,y+5,26,a.name,white,802);
                text(198,y+38,19,a.version+"   ·   "+bytes(a.size_bytes)+"   ·   "+a.title_id,muted,780);
                const auto st=item_status(a,f.installed);
                const char* label=st==InstalledApp?tr(l,"Instalada","Installed","Instalado"):
                    tr(l,"Ver guía de GoldHEN","GoldHEN guide","Guia do GoldHEN");
                round(1060,y+18,370,43,12,navy);
                centered(1060,y+23,370,21,label,st==InstalledApp?silver:cyan);
            }
        }else{
        if(!n){tile(60,255,1401,290);centered(85,362,1350,30,tr(l,"No hay descargas pendientes.","No pending downloads.","Nenhum download pendente."),muted);}
        const int first=(v.queue_row/7)*7;
        for(int i=first;i<n&&i<first+7;++i){
            const bool active=i<active_count;
            const auto& a=active?f.active:f.pending[static_cast<size_t>(i-active_count)];
            const int y=255+(i-first)*89;tile(60,y,1401,79,i==v.queue_row);
            cover(a,70,y+8,111,63,imgs);
            text(198,y+5,26,a.name,white,790);
            text(198,y+38,19,a.version+"  ·  "+bytes(a.size_bytes)+"  ·  /data/pkg/",muted,795);
            const bool paused=f.paused.count(a.title_id)>0;
            const char* phase=f.cancelable?tr(l,"Descargando","Downloading","Baixando"):
                f.status.find("VERIFYING ")==0?tr(l,"Verificando PKG","Verifying PKG","Verificando PKG"):
                tr(l,"Preparando","Preparing","Preparando");
            const std::string state=active?phase:
                f.failed.count(a.title_id)?tr(l,"Error · X reintentar","Failed · X retry","Erro · X tentar"):paused?tr(l,"En pausa · X reanudar","Paused · X resume","Pausado · X retomar"):tr(l,"En espera","Waiting","Aguardando");
            if(active&&f.total){
                text(1050,y+5,21,state,cyan,290);
                const std::string pct=std::to_string(int(100*std::min(1.0,double(f.current)/f.total)))+"%";
                text(1437-width(21,pct),y+5,21,pct,white,90);
                progress(1050,y+40,387,10,f.current,f.total);
            }else text(1050,y+21,22,state,paused?amber:cyan,385);
        }
        }
        if(!f.last_job_name.empty()){
            std::string result=f.last_job_status;
            if(const auto translated=package_text(result,l))result=translated;
            else if(result.find("PKG EXPORT FAILED")==0)result=tr(l,"No se pudo guardar en /data/pkg","Could not save to /data/pkg","Não foi possível salvar em /data/pkg");
            else if(result=="DOWNLOAD CANCELED")result=tr(l,"Cancelada","Canceled","Cancelado");
            text(60,893,20,f.last_job_name+" · "+result,silver,1400);
        }
    }else if(v.screen==History){
        text(60,132,50,tr(l,"Historial de descargas","Download history","Histórico de downloads"),white);
        text(60,202,23,std::to_string(f.history.size())+tr(l," operaciones registradas"," recorded operations"," operações registradas"),muted);
        if(f.history.empty()){tile(60,255,1401,290);centered(80,360,1360,30,tr(l,"Sin actividad registrada.","No activity recorded.","Nenhuma atividade registrada."),muted);}
        const int n=static_cast<int>(f.history.size());v.history_row=n?std::max(0,std::min(v.history_row,n-1)):0;
        const int first=(v.history_row/7)*7;
        for(int i=first;i<n&&i<first+7;++i){
            const auto& h=f.history[static_cast<size_t>(i)];const int y=255+(i-first)*89;
            tile(60,y,1401,79,i==v.history_row);
            text(83,y+6,27,h.name+"  "+h.version,white,900);text(83,y+41,18,h.when,muted,900);
            const char* label=h.result=="deleted"?tr(l,"PKG borrado","PKG deleted","PKG excluído"):
                h.result=="downloaded"?tr(l,"Descarga verificada","Download verified","Download verificado"):
                h.result=="installed"?tr(l,"Instalada","Installed","Instalado"):h.result=="paused"?tr(l,"En pausa","Paused","Pausado"):
                h.result=="canceled"?tr(l,"Cancelada","Canceled","Cancelado"):h.result=="submitted"?tr(l,"Enviada a PS4","Submitted to PS4","Enviado ao PS4"):tr(l,"Error","Failed","Falha");
            text(1050,y+21,22,label,h.result=="failed"?red:h.result=="paused"?amber:cyan,380);
        }
    }else if(v.screen==Settings){
        text(60,132,50,tabs[7],white);text(60,202,23,tr(l,"Idioma de la aplicación","App language","Idioma do aplicativo"),muted);
        const char* names[]={"Español","English","Português (Brasil)"};
        for(int i=0;i<3;++i){
            int y=255+i*111;tile(60,y,1401,90,i==v.language_row);
            text(87,y+20,32,names[i],white,960);
            round(1345,y+28,28,28,14,line);round(1348,y+31,22,22,11,panel);
            if(i==l){round(1352,y+35,14,14,7,cyan);text(1200,y+25,22,tr(l,"Activo","Active","Ativo"),cyan,115);}
        }
        tile(60,615,1401,124,v.language_row==3);
        text(87,628,29,tr(l,"Estadísticas anónimas","Anonymous statistics","Estatísticas anônimas"),white,960);
        text(87,674,20,tr(l,"Envía eventos de descargas verificadas","Send verified download events","Envia eventos de downloads verificados"),muted,1070);
        const char* analytics=f.analytics?tr(l,"Activadas","Enabled","Ativadas"):tr(l,"Desactivadas","Disabled","Desativadas");
        text(1140,650,22,analytics,f.analytics?cyan:muted,200);
        tile(60,758,1401,158);
        text(87,768,24,tr(l,"Paquetes descargados","Downloaded packages","Pacotes baixados"),white,850);
        const std::string app_label=std::string("PSXPloits Store  v")+kStoreVersion;
        text(1430-width(21,app_label),770,21,app_label,silver,520);
        rect(87,809,1345,1,line);
        text(87,821,22,tr(l,"Descargas / Completadas   ·   X para ver la guía de GoldHEN   ·   Cuadrado para borrar el PKG",
              "Downloads / Completed   ·   X for the GoldHEN guide   ·   Square to delete the PKG",
              "Downloads / Concluídos   ·   X para ver o guia do GoldHEN   ·   Quadrado para excluir o PKG"),cyan,1330);
        text(87,862,22,"GoldHEN   /   Debug Settings   /   Package Source     ·     HDD:/data/pkg/",muted,1330);
    }else{
        const auto& a=v.detail;text(60,132,50,a.name,white,1400);
        text(62,202,23,category_name(category_idx(a.category),l),category_colors[category_idx(a.category)]);
        tile(60,255,570,650);
        cover(a,70,265,550,309,imgs);
        rect(84,594,522,1,line);
        text(84,607,21,tr(l,"Desarrollador","Developer","Desenvolvedor"),muted,510);
        text(84,637,27,a.developer.empty()?std::string("-"):a.developer,white,510);
        text(84,701,21,tr(l,"Versión","Version","Versão"),muted,235);
        text(84,733,26,a.version.empty()?std::string("-"):a.version,white,235);
        text(340,701,21,tr(l,"Tamaño","Size","Tamanho"),muted,240);
        text(340,733,26,bytes(a.size_bytes),white,240);
        const auto status=item_status(a,f.installed);
        const auto installed=f.installed.find(a.title_id);
        if(installed!=f.installed.end()&&installed->second.exists)
            text(84,817,21,std::string(tr(l,"Instalada: ","Installed: ","Instalado: "))+(installed->second.version.empty()?"?":installed->second.version),cyan,500);
        tile(650,255,811,650);
        text(675,268,28,tr(l,"Información","About","Informações"),white,755);
        rect(675,320,760,1,line);
        std::string desc=language_description(a,l);std::istringstream ss(desc);std::string word,row;int yy=343;bool truncated=false;
        while(ss>>word){
            const std::string test=row+(row.empty()?"":" ")+word;
            if(width(27,test)>750&&!row.empty()){
                text(676,yy,27,row,white,750);yy+=43;row.clear();
                if(yy>679){truncated=true;break;}
            }
            row+=(row.empty()?"":" ")+word;
        }
        if(!row.empty()&&yy<=679)text(676,yy,27,row,white,750);
        if(truncated)text(676,720,20,"...",muted,750);
        const bool enabled=completed_index(a,f.completed)>=0||can_queue(a,f)||queued(a,f);
        const char* label=completed_index(a,f.completed)>=0?tr(l,"Ver en Completadas","View completed","Ver concluídos"):a.pkg_url.empty()?tr(l,"Demostración: no descargable","Demo: not downloadable","Demo: sem download"):queued(a,f)?(f.paused.count(a.title_id)?tr(l,"Reintentar / reanudar","Retry / resume","Tentar / retomar"):tr(l,"Ver descargas","View downloads","Ver downloads")):status==InstalledApp?tr(l,"Ya instalada","Already installed","Já instalado"):status==Updating?tr(l,"Actualización en curso","Updating","Atualizando"):status==UpdateAvailable?tr(l,"Descargar actualización","Download update","Baixar atualização"):tr(l,"Descargar PKG","Download PKG","Baixar PKG");
        if(enabled){round(675,777,761,87,12,blue);round(678,780,755,81,10,cyan);centered(733,796,655,30,label,ink);
            stroke(710,799,710,827,ink,3);stroke(700,818,710,828,ink,3);stroke(710,828,720,818,ink,3);rect(697,833,26,3,ink);
        }else{round(675,777,761,87,12,line);centered(691,797,729,29,label,muted);}
    }

    social(1512,255,f.socials,l);
    // Consistent controller legend and transfer diagnostics on every screen.
    rect(0,941,1920,139,bg);rect(0,941,1920,2,line);rect(60,941,90,2,blue);
    int hint_x=60;
    if(v.screen==Search){button_hint(hint_x,956,0,v.search_results?tr(l,"Abrir","Open","Abrir"):tr(l,"Escribir","Type","Digitar"));button_hint(hint_x,956,2,v.search_results?tr(l,"Teclado","Keyboard","Teclado"):tr(l,"Resultados","Results","Resultados"));button_hint(hint_x,956,3,tr(l,"Borrar","Delete","Apagar"));}
    else if(v.screen==Detail&&can_queue(v.detail,f)&&v.detail.title_id!=kStoreTitleId){
        button_hint(hint_x,956,0,tr(l,"Descargar PKG","Download PKG","Baixar PKG"));
    }
    else if(v.screen==Downloads&&v.show_completed){
        button_hint(hint_x,956,0,tr(l,"Guía de GoldHEN","GoldHEN guide","Guia do GoldHEN"));
        button_hint(hint_x,956,2,tr(l,"Borrar PKG","Delete PKG","Excluir PKG"));
        button_hint(hint_x,956,3,tr(l,"Historial","History","Histórico"));
        text(1090,961,20,tr(l,"Izquierda  En curso","Left  In progress","Esquerda  Em andamento"),muted,360);
    }
    else if(v.screen==Downloads){button_hint(hint_x,956,0,tr(l,"Pausar / Reanudar","Pause / Resume","Pausar / Retomar"));button_hint(hint_x,956,2,tr(l,"Cancelar","Cancel","Cancelar"));button_hint(hint_x,956,3,tr(l,"Historial","History","Histórico"));}
    else if(v.screen==Home||v.screen==MyApps||v.screen==News||v.screen==Popular){button_hint(hint_x,956,0,tr(l,"Abrir","Open","Abrir"));if(v.screen==Home)button_hint(hint_x,956,2,tr(l,"Buscar","Search","Buscar"));button_hint(hint_x,956,3,
        v.screen==MyApps?tr(l,"Revisar PKG","Check PKGs","Verificar PKGs"):
        v.screen==Popular?tr(l,"Actualizar ranking","Refresh ranking","Atualizar ranking"):
        tr(l,"Actualizar catálogo","Refresh catalog","Atualizar catálogo"));}
    else if(v.screen!=History)button_hint(hint_x,956,0,tr(l,"Seleccionar","Select","Selecionar"));
    button_hint(hint_x,956,1,tr(l,"Atrás","Back","Voltar"));
    if(v.screen!=Detail&&v.screen!=Categories&&v.screen!=Settings&&(v.screen!=Search||v.search_results))
        text(1460,961,20,tr(l,"L2 / R2  Página","L2 / R2  Page","L2 / R2  Página"),muted,275);
    const std::string version=std::string("v")+kStoreVersion;
    text(1860-width(20,version),961,20,version,muted);
    rect(60,1000,1800,1,line);
    std::string status=f.status;
    if(const auto translated=package_text(status,l))status=translated;
    else if(f.demo&&status=="Demo catalog")status=tr(l,"Catálogo de demostración","Demo catalog","Catálogo de demonstração");
    else if(status=="Catalog loaded")status=tr(l,"Catálogo cargado","Catalog loaded","Catálogo carregado");
    else if(status.find("REFRESHING CATALOG")==0||status.find("STARTING CATALOG")==0)status=tr(l,"Actualizando catálogo...","Refreshing catalog...","Atualizando catálogo...");
    else if(status.find("REMOTE CATALOG VALIDATED")==0)status=tr(l,"Catálogo validado","Catalog validated","Catálogo validado");
    else if(status.find("DOWNLOADING ")==0||status=="STARTING DOWNLOAD")status=tr(l,"Descargando paquete...","Downloading package...","Baixando pacote...");
    else if(status=="LOADING COVERS")status=tr(l,"Cargando carátulas...","Loading covers...","Carregando capas...");
    else if(status.find("PKG EXPORT FAILED")==0)status=tr(l,"No se puede guardar en /data/pkg. Comprueba el espacio y los permisos.","Cannot save to /data/pkg. Check storage and permissions.","Não foi possível salvar em /data/pkg. Verifique o espaço e as permissões.");
    else if(status.find("VERIFYING ")==0)status=tr(l,"Verificando paquete...","Verifying package...","Verificando pacote...");
    if(f.code&&status.find("0x")==std::string::npos){std::ostringstream ec;ec<<"  0x"<<std::hex<<static_cast<uint32_t>(f.code);status+=ec.str();}
    if(status=="DOWNLOAD PAUSED")status=tr(l,"Descarga en pausa","Download paused","Download pausado");
    if(status=="DOWNLOAD CANCELED")status=tr(l,"Descarga cancelada","Download canceled","Download cancelado");
    if(f.cancelable&&f.rate>=1){
        status+="  ·  "+bytes(static_cast<uint64_t>(f.rate))+"/s";
        if(f.eta)status+="  ·  ETA "+std::to_string(f.eta/60)+"m "+std::to_string(f.eta%60)+"s";
    }
    if(!f.demo&&f.active.pkg_url.empty()&&(v.screen==Home||v.screen==Detail||v.screen==News||v.screen==Popular||v.screen==MyApps)){
        const auto visible=visible_covers(v,f);
        if(!visible.empty()){
            size_t ready=0,missing=0;
            for(const auto& item:visible){
                if(item.cover_url.empty())++missing;
                else {auto t=textures.find(item.cover_url);if(t!=textures.end()&&t->second)++ready;}
            }
            status+="  |  "+std::string(tr(l,"Carátulas ","Covers ","Capas "))+std::to_string(ready)+"/"+std::to_string(visible.size());
            if(missing)status+=" ("+std::to_string(missing)+tr(l," sin URL"," without URL"," sem URL")+")";
            if(!f.cover_error.empty())status+="  |  "+f.cover_error;
        }
    }
    const bool failed=f.code||f.status.find("FAILED")!=std::string::npos||f.status.find("UNAVAILABLE")!=std::string::npos;
    const SDL_Color indicator=failed?red:f.busy?cyan:muted;
    round(60,1025,10,10,5,indicator);
    text(84,1014,20,status,failed?red:muted,f.total?1350:1760);
    if(f.total){progress(1470,1025,390,11,f.current,f.total);}
    if(v.dialog!=NoDialog){
        const auto& a=v.chosen_pkg;
        const bool remove=v.dialog==ConfirmDelete;
        const SDL_Color accent=remove?amber:cyan;
        // Render over a quiet field so every line is legible from a TV.
        rect(0,0,1920,1080,bg);
        round(256,126,1408,828,28,accent);
        round(259,129,1402,822,26,panel);
        if(brand)fit_texture(r,brand,1465,164,126,126);
        text(324,166,22,remove?tr(l,"DESCARGAS   /   COMPLETADAS","DOWNLOADS   /   COMPLETED","DOWNLOADS   /   CONCLUÍDOS"):
            tr(l,"DESCARGA COMPLETADA","DOWNLOAD COMPLETE","DOWNLOAD CONCLUÍDO"),accent,1050);
        text(322,208,47,remove?tr(l,"¿Borrar este PKG?","Delete this PKG?","Excluir este PKG?"):
            tr(l,"Instalar con GoldHEN","Install with GoldHEN","Instalar com o GoldHEN"),white,1100);
        text(324,284,29,a.name,silver,775);
        const auto info=a.version+"   ·   "+bytes(a.size_bytes);
        text(1595-std::min(460,width(26,info)),287,26,info,muted,460);
        rect(324,353,1272,2,line);
        if(!remove){
            const auto step=[&](int n,int y,const std::string& label){
                round(324,y,48,48,24,navy);
                centered(324,y+5,48,26,std::to_string(n),cyan);
                text(402,y+3,28,label,white,1190);
            };
            step(1,386,tr(l,"Abre GoldHEN y entra en Debug Settings.","Open GoldHEN and go to Debug Settings.","Abra o GoldHEN e entre em Debug Settings."));
            step(2,463,tr(l,"En Package Source, selecciona","In Package Source, select","Em Package Source, selecione"));
            round(402,525,364,55,10,navy);
            text(424,532,28,"HDD:/data/pkg/",cyan,330);
            step(3,611,tr(l,"Abre Package Installer y selecciona este archivo.","Open Package Installer and select this file.","Abra o Package Installer e selecione este arquivo."));
        }else{
            text(324,397,32,tr(l,"Se eliminará el archivo de /data/pkg/.","The file will be deleted from /data/pkg/.","O arquivo será excluído de /data/pkg/."),white,1272);
            text(324,472,27,tr(l,"Si ya instalaste la aplicación, seguirá instalada.","If the app is installed, it will stay installed.","Se o aplicativo já estiver instalado, ele continuará instalado."),silver,1272);
            text(324,545,26,tr(l,"Espera a que termine cualquier instalación en GoldHEN.","Wait for any GoldHEN installation to finish first.","Aguarde a conclusão de qualquer instalação pelo GoldHEN."),amber,1272);
            text(324,625,23,tr(l,"ARCHIVO SELECCIONADO","SELECTED FILE","ARQUIVO SELECIONADO"),muted,1100);
        }
        const std::string filename=ready_filename(a);
        round(324,683,1272,132,12,navy);
        int y=698;
        for(size_t offset=0;offset<filename.size();){
            size_t take=std::min(size_t(100),filename.size()-offset);
            while(take>1&&width(23,filename.substr(offset,take))>1212)--take;
            text(350,y,23,filename.substr(offset,take),silver,1218);
            offset+=take;y+=33;
        }
        int x=324;
        if(remove){
            button_hint(x,862,1,tr(l,"Cancelar","Cancel","Cancelar"));
            button_hint(x,862,0,tr(l,"Borrar PKG","Delete PKG","Excluir PKG"));
        }else button_hint(x,862,0,tr(l,"Entendido","Got it","Entendi"));
        const auto tip=remove?tr(l,"Esta acción no se puede deshacer.","This action cannot be undone.","Esta ação não pode ser desfeita."):
            tr(l,"Vuelve a ver esta guía en Descargas / Completadas.","See this guide again in Downloads / Completed.","Veja este guia em Downloads / Concluídos.");
        text(1595-width(21,tip),867,21,tip,muted,850);
    }
}
}
