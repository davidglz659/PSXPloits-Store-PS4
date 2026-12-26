#include "store_catalog.hpp"
#include "mini_json.hpp"
#include <algorithm>
#include <cctype>
namespace store {
static bool https(const std::string& u) {
    std::string error; return u.compare(0,8,"https://")==0 && fpkgi::validate_http_url(u,error);
}
bool parse(const std::string& json, std::vector<fpkgi::CatalogItem>& out, Socials& socials, std::string& error) {
    std::vector<fpkgi::CatalogItem> v;
    if (!fpkgi::parse_catalog(json,v,error)) return false;
    for (const auto& a:v) {
        if (!https(a.pkg_url) || a.sha256.size()!=64 ||
            (!a.cover_url.empty() && !https(a.cover_url)) || a.region=="HB-Store") {
            error="Store requires independent HTTPS links and SHA-256 for every package"; return false;
        }
        if (!a.category.empty() && a.category!="utilities" && a.category!="emulators" &&
            a.category!="multimedia" && a.category!="ports" && a.category!="network" && a.category!="pkg_stores") {
            error="Unknown category: "+a.category; return false;
        }
        if (!a.featured.empty() && a.featured!="yes" && a.featured!="no") {error="Invalid featured"; return false;}
    }
    Socials s;
    try {
        auto root=fpkgi::parse_json(json); auto p=root.get("SOCIALS");
        if (p) {
            if (!p->is_object()) {error="Invalid SOCIALS";return false;}
            for (const auto& kv:p->as_object()) {
                if ((kv.first!="youtube" && kv.first!="telegram" && kv.first!="website") || !kv.second.is_string()) {error="Invalid social field";return false;}
                auto u=kv.second.as_string();
                if (!u.empty() && (!https(u) || u.size()>200)) {error="Invalid social URL";return false;}
                if (kv.first=="youtube") s.youtube=u;
                else if (kv.first=="telegram") s.telegram=u;
                else if (!u.empty()) s.website=u;
            }
        }
    } catch (const std::exception& e) {error=e.what();return false;}
    std::stable_sort(v.begin(),v.end(),[](const fpkgi::CatalogItem& a,const fpkgi::CatalogItem& b){
        if ((a.featured=="yes")!=(b.featured=="yes")) return a.featured=="yes";
        return a.name<b.name;
    });
    out.swap(v); socials=s; return true;
}
std::vector<fpkgi::CatalogItem> demo() {
    struct D {const char* name;const char* cat; const char* en;const char* es;const char* pt;};
    const D d[]={
      {"Apollo Save Tool","utilities","Manage your saved games.","Gestiona tus partidas guardadas.","Gerencie seus jogos salvos."},
      {"RetroArch","emulators","A collection of retro emulation cores.","Colección de núcleos de emulación.","Coleção de núcleos de emulação."},
      {"OrbisWeb","network","A web browser for homebrew consoles.","Navegador web para consolas homebrew.","Navegador web para consoles homebrew."},
      {"PS4 Temperature","utilities","View console temperature.","Consulta la temperatura de la consola.","Veja a temperatura do console."},
      {"PS4-Xplorer","utilities","Browse files on your console.","Explora archivos de tu consola.","Explore arquivos do console."},
      {"pSNES","emulators","Super Nintendo emulation.","Emulación de Super Nintendo.","Emulação de Super Nintendo."},
      {"PlayTube","multimedia","Example of a multimedia app.","Ejemplo de aplicación multimedia.","Exemplo de aplicativo multimídia."},
      {"OpenBOR","ports","An open beat-em-up game engine.","Motor abierto de juegos beat-em-up.","Motor aberto de jogos beat-em-up."}};
    std::vector<fpkgi::CatalogItem> v;
    for (auto& x:d) {fpkgi::CatalogItem a;a.name=x.name;a.category=x.cat;a.description_en=x.en;a.description_es=x.es;a.description_pt=x.pt;v.push_back(a);}
    return v;
}
static std::string lower(std::string s) {for(auto& x:s)x=static_cast<char>(std::tolower(static_cast<unsigned char>(x)));return s;}
std::vector<fpkgi::CatalogItem> filter(const std::vector<fpkgi::CatalogItem>& v,const std::string& category,const std::string& query) {
    std::vector<fpkgi::CatalogItem> out; auto q=lower(query);
    for(const auto& a:v) if ((category.empty() || a.category==category || (category=="utilities"&&a.category.empty())) &&
        (q.empty() || lower(a.name+" "+a.developer).find(q)!=std::string::npos)) out.push_back(a);
    return out;
}
std::string language_description(const fpkgi::CatalogItem& a,int lang) {
    const std::string* p=lang==0?&a.description_es:lang==2?&a.description_pt:&a.description_en;
    return p->empty()?a.description_en:*p;
}
}
