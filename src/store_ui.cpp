#include "store_ui.hpp"
#include "font_metrics.hpp"
#include "pixel_font.hpp"
#include "qrcodegen.hpp"
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_THREAD_LOCALS
#define STBI_MAX_DIMENSIONS 2048
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <cmath>
namespace store {
using fpkgi::CatalogItem;
static const SDL_Color bg={10,16,29,255},panel={19,29,48,255},card={25,39,62,255},line={44,62,86,255},white={239,245,251,255},muted={151,177,200,255},cyan={57,230,209,255},navy={9,49,66,255},red={239,92,112,255};
static const char* cats[]={"","utilities","emulators","multimedia","ports","network","pkg_stores"};
static const int category_count = sizeof(cats)/sizeof(cats[0]);
static const int category_columns = 4;
static const char* keyboard="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 <-";
static const char* tr(int l,const char* es,const char* en,const char* pt) {return l==0?es:l==2?pt:en;}
static const char* category_name(int idx,int l) {
    switch(idx){case 0:return tr(l,"Todas","All","Todas");case 1:return tr(l,"Herramientas","Utilities","Ferramentas");case 2:return tr(l,"Emuladores","Emulators","Emuladores");case 3:return "Multimedia";case 4:return "Ports";case 5:return tr(l,"Internet y red","Network","Internet e rede");case 6:return tr(l,"Tiendas de PKGs","PKG stores","Lojas de PKGs");default:return tr(l,"Todas","All","Todas");}
}
static int category_idx(const std::string& c){for(int i=1;i<category_count;++i)if(c==cats[i])return i;return 1;}
static std::vector<int> glyphs(const std::string& s){
    std::vector<int> out;for(size_t i=0;i<s.size();++i){unsigned char c=s[i];if(c<128)out.push_back(c>=32?c:' ');
        else if((c==0xc2||c==0xc3)&&i+1<s.size()&&(static_cast<unsigned char>(s[i+1])&0xc0)==0x80){out.push_back(((c&31)<<6)|(static_cast<unsigned char>(s[++i])&63));}
        else {if((c&0xc0)!=0x80)out.push_back('?');}}
    return out;
}
UI::UI(SDL_Renderer* renderer,const char* path):r(renderer){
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
        } SDL_FreeSurface(s);
    }
}
UI::~UI(){for(auto& i:textures)if(i.second)SDL_DestroyTexture(i.second);if(font)SDL_DestroyTexture(font);}
void UI::rect(int x,int y,int w,int h,SDL_Color c){SDL_SetRenderDrawColor(r,c.r,c.g,c.b,c.a);SDL_Rect a={x,y,w,h};SDL_RenderFillRect(r,&a);}
void UI::border(int x,int y,int w,int h,SDL_Color c,int t){rect(x,y,w,t,c);rect(x,y+h-t,w,t,c);rect(x,y,t,h,c);rect(x+w-t,y,t,h,c);}
int UI::width(int size,const std::string& s){int w=0;for(int g:glyphs(s)){if(g<32||g>255)g='?';w+=std::max(1,glyph_widths[g-32]*size/38);}return w;}
void UI::text(int x,int y,int size,const std::string& s,SDL_Color c,int max){
    if(!font){fpkgi::draw_text(r,x,y,std::max(1,size/8),s.substr(0,max?static_cast<size_t>(max/(6*std::max(1,size/8))):s.size()),c);return;}
    SDL_SetTextureColorMod(font,c.r,c.g,c.b);int start=x;
    for(int g:glyphs(s)){if(g<32||g>255)g='?';int n=g-32,advance=std::max(1,glyph_widths[n]*size/38);
        if(max&&x-start+advance>max)break;SDL_Rect src={n%16*48,n/16*56,48,56};SDL_Rect dst={x,y,48*size/38,56*size/38};SDL_RenderCopy(r,font,&src,&dst);x+=advance;}
}
void UI::cover(const CatalogItem& a,int x,int y,int w,int h,const std::map<std::string,std::string>& images){
    static const SDL_Color colors[]={{27,64,92,255},{26,85,87,255},{69,53,112,255},{103,53,78,255},{97,75,43,255},{31,66,126,255},{28,90,88,255}};
    const int idx=category_idx(a.category);auto c=colors[idx];rect(x,y,w,h,c);
    auto bytes=images.find(a.cover_url);
    if(bytes!=images.end()&&!bytes->second.empty()){
        auto it=textures.find(a.cover_url);
        if(it==textures.end()){
            if(textures.size()>=48){for(auto& t:textures)if(t.second)SDL_DestroyTexture(t.second);textures.clear();}
            int iw=0,ih=0,n=0;auto p=stbi_load_from_memory(reinterpret_cast<const unsigned char*>(bytes->second.data()),static_cast<int>(bytes->second.size()),&iw,&ih,&n,4);
            SDL_Texture* t=nullptr;
            if(p){SDL_Surface* s=SDL_CreateRGBSurfaceFrom(p,iw,ih,32,iw*4,0xff,0xff00,0xff0000,0xff000000);if(s){t=SDL_CreateTextureFromSurface(r,s);SDL_FreeSurface(s);}stbi_image_free(p);}
            it=textures.emplace(a.cover_url,t).first;
        }
        if(it->second){int iw,ih;SDL_QueryTexture(it->second,nullptr,nullptr,&iw,&ih);if(iw>0&&ih>0){double scale=std::min(double(w)/iw,double(h)/ih);int tw=int(iw*scale),th=int(ih*scale);SDL_Rect dst={x+(w-tw)/2,y+(h-th)/2,tw,th};SDL_RenderCopy(r,it->second,nullptr,&dst);return;}}
    }
    // Distinct original abstract placeholder artwork, no third-party logos.
    for(int k=0;k<6;++k){int xx=x+w/2+k*w/12;int yy=y+k*h/12;SDL_Color cc={static_cast<Uint8>(c.r+std::min(35,k*5)),static_cast<Uint8>(c.g+std::min(35,k*5)),static_cast<Uint8>(c.b+std::min(35,k*5)),255};rect(xx,yy,std::max(1,w/16),h-k*h/8,cc);}
    std::string letters;for(char ch:a.name){if(ch==' '){continue;}if(letters.size()<2&&static_cast<unsigned char>(ch)<128)letters+=ch;}
    int size=std::min(h/2,112);text(x+24,y+h/2-size/2,size,letters,white,w-48);
}
void UI::social(int x,int y,const Socials& s,int l){
    rect(x,y,348,602,panel);
    text(x+22,y+22,25,tr(l,"Sígueme en redes","Follow me on","Siga-me nas"),white,310);
    text(x+22,y+54,25,tr(l,"sociales","social media","redes sociais"),white);
    const std::string urls[]={s.youtube,s.telegram,s.website};
    const char* names[]={"YouTube","Telegram",tr(l,"Web oficial","Official website","Site oficial")};
    for(int i=0;i<3;++i){
        int yy=y+100+i*158;
        int title_size=i==2?23:27;
        while(title_size>17&&width(title_size,names[i])>174)--title_size;
        text(x+20,yy,title_size,names[i],i==0?white:cyan,174);
        if(urls[i].empty()){text(x+20,yy+43,19,tr(l,"Sin configurar","Not configured","Não configurado"),muted);continue;}
        try{
            static std::map<std::string,qrcodegen::QrCode> matrices;
            auto found=matrices.find(urls[i]);
            if(found==matrices.end()){
                if(matrices.size()>=8)matrices.clear();
                found=matrices.emplace(urls[i],qrcodegen::QrCode::encodeText(urls[i].c_str(),qrcodegen::QrCode::Ecc::MEDIUM)).first;
            }
            const auto& q=found->second;
            int cell=std::max(1,134/(q.getSize()+8)),size=(q.getSize()+8)*cell;
            int qx=x+194,qy=yy-2;rect(qx,qy,size,size,white);
            for(int j=0;j<q.getSize();++j)for(int k=0;k<q.getSize();++k)if(q.getModule(k,j))rect(qx+(k+4)*cell,qy+(j+4)*cell,cell,cell,bg);
            if(i==2){
                std::string domain=urls[i].substr(8);
                text(x+20,yy+39,16,domain,white,174);
                text(x+20,yy+73,19,tr(l,"Escanea el QR","Scan the QR","Escaneie o QR"),muted,174);
            }else text(x+20,yy+46,19,tr(l,"Escanea el QR","Scan the QR","Escaneie o QR"),muted,166);
        }catch(...){text(x+20,yy+44,19,tr(l,"Enlace no válido","Invalid link","Link inválido"),muted);}
    }
}
static std::string bytes(uint64_t n){std::ostringstream s;if(!n)return "-";if(n>=1048576)s<<std::fixed<<std::setprecision(1)<<double(n)/1048576<<" MB";else s<<n/1024<<" KB";return s.str();}
void UI::render(View& v,const Frame& f,const std::map<std::string,std::string>& imgs){
    if(image_revision!=f.image_revision){for(auto& t:textures)if(t.second)SDL_DestroyTexture(t.second);textures.clear();image_revision=f.image_revision;}
    int l=v.language;
    rect(0,0,1920,1080,bg);rect(0,0,1920,112,panel);rect(0,110,1920,2,line);
    rect(60,29,10,53,cyan);text(86,28,44,"PSXPloits",white);text(319,41,26,"STORE",cyan);
    const char* tabs[]={tr(l,"Inicio","Home","Início"),tr(l,"Categorías","Categories","Categorias"),tr(l,"Buscar","Search","Buscar"),tr(l,"Novedades","New","Novidades"),tr(l,"Populares","Popular","Populares"),tr(l,"Mis apps","My apps","Meus apps"),tr(l,"Descargas","Downloads","Downloads"),tr(l,"Ajustes","Settings","Ajustes")};
    for(int i=0;i<8;++i){int xx=470+i*169;int tab=v.screen==Detail?static_cast<int>(v.detail_origin):v.screen==History?Downloads:static_cast<int>(v.screen);bool sel=i==tab;
        text(xx,42,21,tabs[i],sel?white:muted,162);if(sel)rect(xx,95,154,4,cyan);if(i==News&&f.unread)rect(xx+144,29,9,9,cyan);}
    text(1830,50,16,"L/R",muted,80);
    if(v.screen==Home||v.screen==MyApps||v.screen==News||v.screen==Popular){
        auto list=v.screen==MyApps?my_apps(f.items,f.installed):v.screen==News?news_apps(f.items,f.news):v.screen==Popular?popular_apps(f.items,f.counts):v.visible(f.items);if(list.empty())v.selected=0;else v.selected=std::max(0,std::min(v.selected,int(list.size())-1));
        std::string heading=v.query.empty()?(v.category?category_name(v.category,l):tr(l,"Descubre homebrew","Discover homebrew","Descubra homebrew")):tr(l,"Resultados: ","Results: ","Resultados: ")+v.query;
        if(v.screen==MyApps)heading=tr(l,"Mis aplicaciones","My applications","Meus aplicativos");
        if(v.screen==News)heading=tr(l,"Novedades","New applications","Novidades");
        if(v.screen==Popular)heading=tr(l,"Más descargadas","Most downloaded","Mais baixados");
        text(60,138,46,heading,white,1450);
        std::string subtitle=f.demo?tr(l,"Vista de demostración · sin descargas","Demo preview · no downloads","Demonstração · sem downloads"):v.screen==MyApps?tr(l,"Aplicaciones del catálogo instaladas en esta PS4","Catalog apps installed on this PS4","Apps do catálogo instalados neste PS4"):tr(l,"Explora aplicaciones para tu PS4","Explore apps for your PS4","Explore aplicativos para seu PS4");
        if(v.screen==News)subtitle=tr(l,"Últimas aplicaciones nuevas detectadas","Recently detected new apps","Últimos novos apps detectados");
        else if(v.screen==Popular)subtitle=tr(l,"Clasificación por descargas verificadas","Ranked by verified downloads","Ranking por downloads verificados");
        else if(v.screen==Home&&f.unread)subtitle=std::to_string(f.news.size())+tr(l," aplicaciones nuevas · Novedades"," new apps · New"," novos apps · Novidades");
        if(!f.self_update.pkg_url.empty()&&v.screen==Home)subtitle=std::string(tr(l,"Nueva versión de la Store: ","Store update available: ","Nova versão da Store: "))+f.self_update.version+tr(l," · Mis apps"," · My apps"," · Meus apps");
        text(62,202,23,subtitle,(!f.self_update.pkg_url.empty()||f.demo||f.unread)?cyan:muted,1430);
        int page=v.selected/8,first=page*8;
        for(int i=0;i<8&&first+i<int(list.size());++i){auto& a=list[first+i];int x=60+(i%4)*365,y=255+(i/4)*314;bool active=first+i==v.selected;
            rect(x,y,341,290,active?navy:card);cover(a,x+8,y+8,325,186,imgs);text(x+15,y+202,29,a.name,white,312);auto status=item_status(a,f.installed);
            const char* label=queued(a,f)?tr(l,"En cola","Queued","Na fila"):status==UpdateAvailable?tr(l,"Actualización disponible","Update available","Atualização disponível"):status==InstalledApp?tr(l,"Instalada","Installed","Instalado"):status==Updating?tr(l,"Actualizando","Updating","Atualizando"):category_name(category_idx(a.category),l);
            std::string info=label;
            if(v.screen==Popular){auto count=f.counts.find(a.title_id);if(count!=f.counts.end())info=std::to_string(count->second)+tr(l," descargas"," downloads"," downloads");}
            text(x+15,y+245,20,info,v.screen==Popular||status==UpdateAvailable||status==InstalledApp||queued(a,f)?cyan:muted,312);if(active)border(x,y,341,290,cyan,4);}
        if(list.empty()){
            const char* empty=v.screen==MyApps?tr(l,"No hay aplicaciones del catálogo detectadas.","No catalog apps detected.","Nenhum app do catálogo detectado."):
                v.screen==News?tr(l,"Aún no hay aplicaciones nuevas.","No new applications yet.","Ainda não há novos aplicativos."):
                v.screen==Popular?(f.stats_available?tr(l,"Todavía no hay descargas registradas.","No recorded downloads yet.","Ainda não há downloads registrados."):tr(l,"Estadísticas no disponibles; actualiza el catálogo.","Stats unavailable; refresh catalog.","Estatísticas indisponíveis; atualize o catálogo.")):
                tr(l,"No hay resultados.","No results.","Nenhum resultado.");
            text(64,310,32,empty,muted,1420);
        }
        else text(64,896,21,std::to_string(page+1)+" / "+std::to_string((list.size()+7)/8),muted);
        social(1512,255,f.socials,l);
    }else if(v.screen==Categories){
        text(60,148,46,tabs[1],white);
        for(int i=0;i<category_count;++i){
            int x=60+i%category_columns*365,y=250+i/category_columns*246;
            rect(x,y,341,216,i==v.category?navy:card);
            text(x+20,y+83,31,category_name(i,l),white,301);
            if(i==v.category)border(x,y,341,216,cyan,4);
        }
        social(1512,250,f.socials,l);
    }else if(v.screen==Search){
        text(60,148,46,tabs[2],white);rect(60,225,1390,75,panel);text(85,240,34,v.query.empty()?tr(l,"Escribe un nombre","Enter an app name","Digite um nome"):v.query,white,1330);
        for(int i=0;i<39;++i){int x=60+i%7*146,y=326+i/7*82;rect(x,y,132,68,i==v.key?navy:card);char ch=keyboard[i];text(x+17,y+14,25,ch==' '?tr(l,"Espacio","Space","Espaço"):ch=='<'?tr(l,"Borrar","Delete","Apagar"):ch=='-'?tr(l,"Limpiar","Clear","Limpar"):std::string(1,ch),white,118);if(i==v.key)border(x,y,132,68,cyan);}
        text(1120,340,26,tr(l,"Coincidencias","Matches","Resultados"),white);auto matches=filter(f.items,"",v.query);for(int i=0;i<7&&i<int(matches.size());++i)text(1120,403+i*47,22,matches[i].name,muted,340);
        social(1512,250,f.socials,l);
    }else if(v.screen==Downloads){
        text(60,148,46,tabs[6],white);
        const int active_count=f.active.pkg_url.empty()?0:1;
        const int n=active_count+static_cast<int>(f.pending.size());
        v.queue_row=n?std::max(0,std::min(v.queue_row,n-1)):0;
        text(60,207,23,std::to_string(f.pending.size())+tr(l," en espera"," waiting"," aguardando"),muted);
        if(!n)text(60,310,32,tr(l,"No hay descargas pendientes.","No pending downloads.","Nenhum download pendente."),muted);
        const int first=(v.queue_row/7)*7;
        for(int i=first;i<n&&i<first+7;++i){
            const bool active=i<active_count;
            const auto& a=active?f.active:f.pending[static_cast<size_t>(i-active_count)];
            const int y=265+(i-first)*89;
            rect(60,y,1390,77,i==v.queue_row?navy:card);
            text(80,y+12,27,a.name,white,930);
            std::string state=active?(f.cancelable?tr(l,"Descargando","Downloading","Baixando"):tr(l,"Procesando","Processing","Processando")):
                f.paused.count(a.title_id)?tr(l,"En pausa","Paused","Pausado"):tr(l,"En espera","Waiting","Aguardando");
            if(active&&f.total)state+=" "+std::to_string(int(100*std::min(1.0,double(f.current)/f.total)))+"%";
            text(1080,y+23,22,state,cyan,350);
            text(80,y+46,18,a.version+"  ·  "+bytes(a.size_bytes),muted,950);
            if(i==v.queue_row)border(60,y,1390,77,cyan);
        }
        if(!f.last_job_name.empty()){
            std::string result=f.last_job_status;
            if(result.find("INSTALL COMPLETE")==0)result=tr(l,"Instalación completada","Installation complete","Instalação concluída");
            else if(result=="DOWNLOAD CANCELED")result=tr(l,"Cancelada","Canceled","Cancelado");
            text(60,900,20,f.last_job_name+" · "+result,muted,1390);
        }
        social(1512,250,f.socials,l);
    }else if(v.screen==History){
        text(60,148,46,tr(l,"Historial de descargas","Download history","Histórico de downloads"),white);
        if(f.history.empty())text(60,310,32,tr(l,"Sin actividad registrada.","No activity recorded.","Nenhuma atividade registrada."),muted);
        int n=static_cast<int>(f.history.size());v.history_row=n?std::max(0,std::min(v.history_row,n-1)):0;
        int first=(v.history_row/7)*7;
        for(int i=first;i<n&&i<first+7;++i){
            const auto& h=f.history[static_cast<size_t>(i)];int y=241+(i-first)*92;
            rect(60,y,1390,80,i==v.history_row?navy:card);
            text(80,y+9,27,h.name+"  "+h.version,white,905);
            text(80,y+46,18,h.when,muted,920);
            const char* label=h.result=="downloaded"?tr(l,"Descarga verificada","Download verified","Download verificado"):
                h.result=="installed"?tr(l,"Instalada","Installed","Instalado"):h.result=="paused"?tr(l,"En pausa","Paused","Pausado"):
                h.result=="canceled"?tr(l,"Cancelada","Canceled","Cancelado"):h.result=="submitted"?tr(l,"Enviada a PS4","Submitted to PS4","Enviado ao PS4"):tr(l,"Error","Failed","Falha");
            text(1050,y+23,23,label,h.result=="failed"?red:cyan,380);
            if(i==v.history_row)border(60,y,1390,80,cyan);
        }
        social(1512,250,f.socials,l);
    }else if(v.screen==Settings){
        text(60,148,46,tabs[7],white);text(60,225,29,tr(l,"Idioma de la aplicación","App language","Idioma do aplicativo"),muted);
        const char* names[]={"Español","English","Português (Brasil)"};
        for(int i=0;i<3;++i){int y=290+i*106;rect(60,y,1260,90,i==v.language_row?navy:card);text(90,y+24,33,names[i],white);if(i==l)text(1080,y+29,22,tr(l,"Activo","Active","Ativo"),cyan);if(i==v.language_row)border(60,y,1260,90,cyan);}
        rect(60,625,1260,100,v.language_row==3?navy:card);
        text(85,642,26,tr(l,"Estadísticas anónimas","Anonymous statistics","Estatísticas anônimas"),white,950);
        text(85,679,19,tr(l,"Envía eventos de descargas verificadas e instalaciones","Send verified download and install events","Envia eventos de downloads e instalações verificados"),muted,1050);
        text(1080,655,22,f.analytics?tr(l,"Activadas","Enabled","Ativadas"):tr(l,"Desactivadas","Disabled","Desativadas"),cyan,225);
        if(v.language_row==3)border(60,625,1260,100,cyan);
        text(60,755,23,std::string("PSXPloits Store ")+kStoreVersion,muted);
        social(1512,250,f.socials,l);
    }else{
        const auto& a=v.detail;text(60,148,46,a.name,white,1420);cover(a,60,238,540,470,imgs);
        text(650,242,27,category_name(category_idx(a.category),l),cyan);
        text(650,301,25,tr(l,"Desarrollador: ","Developer: ","Desenvolvedor: ")+(a.developer.empty()?std::string("-"):a.developer),white,785);
        text(650,350,25,tr(l,"Versión: ","Version: ","Versão: ")+(a.version.empty()?std::string("-"):a.version)+"    "+tr(l,"Tamaño: ","Size: ","Tamanho: ")+bytes(a.size_bytes),muted,785);
        std::string desc=language_description(a,l);std::istringstream ss(desc);std::string word,row;int yy=417;
        while(ss>>word){if(width(28,row+" "+word)>785){text(650,yy,28,row,white,785);yy+=43;row.clear();}row+=(row.empty()?"":" ")+word;if(yy>650)break;}if(!row.empty()&&yy<=650)text(650,yy,28,row,white,785);
        auto status=item_status(a,f.installed);
        auto installed=f.installed.find(a.title_id);
        if(installed!=f.installed.end()&&installed->second.exists)
            text(650,390,21,std::string(tr(l,"Instalada: ","Installed: ","Instalado: "))+(installed->second.version.empty()?"?":installed->second.version),cyan,790);
        bool enabled=can_queue(a,f);
        const char* label=a.pkg_url.empty()?tr(l,"Demostración: no descargable","Demo: not downloadable","Demo: sem download"):queued(a,f)?tr(l,"En cola","Queued","Na fila"):status==InstalledApp?tr(l,"Ya instalada","Already installed","Já instalado"):status==Updating?tr(l,"Actualización en curso","Updating","Atualizando"):status==UpdateAvailable?tr(l,"Actualizar","Update","Atualizar"):tr(l,"Añadir a descargas","Add to downloads","Adicionar aos downloads");
        rect(650,716,680,78,enabled?cyan:card);text(676,737,30,label,enabled?bg:muted,630);
        social(1512,250,f.socials,l);
    }
    rect(0,941,1920,139,panel);rect(0,941,1920,2,line);
    std::string help=v.screen==Search?tr(l,"X Escribir    Cuadrado Buscar    O Volver","X Type    Square Search    O Back","X Digitar    Quadrado Buscar    O Voltar"):v.screen==Home?tr(l,"X Abrir    Cuadrado Buscar    Triángulo Actualizar    O Atrás","X Open    Square Search    Triangle Refresh    O Back","X Abrir    Quadrado Buscar    Triângulo Atualizar    O Voltar"):tr(l,"X Seleccionar    O Volver","X Select    O Back","X Selecionar    O Voltar");
    if(v.screen==MyApps||v.screen==News||v.screen==Popular)help=tr(l,"X Abrir    Triángulo Actualizar    O Atrás","X Open    Triangle Refresh    O Back","X Abrir    Triângulo Atualizar    O Voltar");
    if(v.screen==Downloads)help=tr(l,"X Pausar/Reanudar    Cuadrado Cancelar    Triángulo Historial    O Atrás","X Pause/Resume    Square Cancel    Triangle History    O Back","X Pausar/Retomar    Quadrado Cancelar    Triângulo Histórico    O Voltar");
    if(v.screen==History)help=tr(l,"Arriba/Abajo Navegar    O Volver a descargas","Up/Down Browse    O Back to downloads","Cima/Baixo Navegar    O Voltar aos downloads");
    text(60,957,23,help,white,1780);
    std::string status=f.status;
    if(f.demo&&status=="Demo catalog")status=tr(l,"Catálogo de demostración","Demo catalog","Catálogo de demonstração");
    else if(status=="Catalog loaded")status=tr(l,"Catálogo cargado","Catalog loaded","Catálogo carregado");
    else if(status.find("REFRESHING CATALOG")==0||status.find("STARTING CATALOG")==0)status=tr(l,"Actualizando catálogo...","Refreshing catalog...","Atualizando catálogo...");
    else if(status.find("REMOTE CATALOG VALIDATED")==0)status=tr(l,"Catálogo validado","Catalog validated","Catálogo validado");
    else if(status.find("DOWNLOADING ")==0||status=="STARTING DOWNLOAD")status=tr(l,"Descargando paquete...","Downloading package...","Baixando pacote...");
    else if(status.find("VERIFYING ")==0)status=tr(l,"Verificando paquete...","Verifying package...","Verificando pacote...");
    else if(status.find("BGFT TASK ")==0&&f.busy)status=tr(l,"Instalando paquete...","Installing package...","Instalando pacote...");
    else if(status.find("INSTALL COMPLETE")==0)status=tr(l,"Instalación completada","Installation complete","Instalação concluída");
    if(f.code){std::ostringstream ec;ec<<"  0x"<<std::hex<<static_cast<uint32_t>(f.code);status+=ec.str();}
    if(status=="DOWNLOAD PAUSED")status=tr(l,"Descarga en pausa","Download paused","Download pausado");
    if(status=="DOWNLOAD CANCELED")status=tr(l,"Descarga cancelada","Download canceled","Download cancelado");
    if(f.cancelable&&f.rate>=1){
        status+="  ·  "+bytes(static_cast<uint64_t>(f.rate))+"/s";
        if(f.eta)status+="  ·  ETA "+std::to_string(f.eta/60)+"m "+std::to_string(f.eta%60)+"s";
    }
    text(60,1002,19,status,muted,1400);
    if(f.total){rect(1470,1007,390,16,bg);rect(1470,1007,int(390*std::min(1.0,double(f.current)/f.total)),16,cyan);}
    if(v.confirm){rect(450,325,1020,370,panel);border(450,325,1020,370,cyan);
        bool self=v.detail.title_id==kStoreTitleId;
        text(490,369,38,self?tr(l,"Actualizar PSXPloits Store","Update PSXPloits Store","Atualizar PSXPloits Store"):tr(l,"Confirmar descarga","Confirm download","Confirmar download"),white,940);
        text(490,445,29,v.detail.name+"  "+v.detail.version,muted,940);
        if(self)text(490,497,23,tr(l,"La Store deberá cerrarse tras enviar la instalación.","Close the Store after installation is queued.","Feche a Store após enviar a instalação."),muted,940);
        text(490,576,26,tr(l,"X Confirmar    O Cancelar","X Confirm    O Cancel","X Confirmar    O Cancelar"),cyan);}
    if(f.exit_for_update){rect(450,325,1020,370,panel);border(450,325,1020,370,cyan);text(490,375,35,tr(l,"Actualización enviada a PS4","Update submitted to PS4","Atualização enviada ao PS4"),white,940);
        text(490,451,25,tr(l,"Cierra la Store y verifica la instalación en el sistema.","Close the Store and verify installation in the system.","Feche a Store e verifique a instalação no sistema."),muted,940);
        text(490,570,26,tr(l,"X Cerrar Store","X Close Store","X Fechar Store"),cyan);}
}
}
