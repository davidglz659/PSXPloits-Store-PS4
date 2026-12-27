#include "store_activity.hpp"
#include "store_catalog.hpp"
#include "mini_json.hpp"
#include <algorithm>
#include <sstream>
#include <limits>
namespace store {
namespace {
bool title(const std::string& s){
    if(s.size()!=9)return false;
    for(size_t i=0;i<9;++i)if(i<4?(s[i]<'A'||s[i]>'Z'):(s[i]<'0'||s[i]>'9'))return false;
    return true;
}
bool hex(const std::string& s,size_t size){
    if(s.size()!=size)return false;
    for(char c:s)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    return true;
}
bool decimal(const std::string& s,uint64_t& n){
    n=0;if(s.empty()||s.size()>20)return false;
    for(char c:s){if(c<'0'||c>'9'||n>(std::numeric_limits<uint64_t>::max()-unsigned(c-'0'))/10)return false;n=n*10+unsigned(c-'0');}
    return true;
}
bool field(const fpkgi::Json& j,const char* key,std::string& value,size_t max){
    auto p=j.get(key);if(!p||!p->is_string()||p->as_string().size()>max)return false;value=p->as_string();return true;
}
std::string catalog_line(const fpkgi::CatalogItem& a){
    std::string row="{\"DATA\":{"+json_string(a.pkg_url)+":{";
    const std::pair<const char*,std::string> fields[]={
        {"title_id",a.title_id},{"name",a.name},{"version",a.version},{"size",std::to_string(a.size_bytes)},{"sha256",a.sha256},
        {"cover_url",a.cover_url},{"developer",a.developer},{"category",a.category},{"description_es",a.description_es},
        {"description_en",a.description_en},{"description_pt",a.description_pt},{"featured",a.featured},{"region",a.region},
        {"min_fw",a.min_fw},{"release",a.release}};
    bool first=true;
    for(const auto& f:fields)if(!f.second.empty()){if(!first)row+=",";first=false;row+=json_string(f.first)+":"+json_string(f.second);}
    return row+"}}}";
}
}
std::string json_string(const std::string& s){
    std::string r="\"";const char* h="0123456789abcdef";
    for(unsigned char c:s){
        if(c=='"'||c=='\\'){r+='\\';r+=char(c);}
        else if(c<32){r+="\\u00";r+=h[c>>4];r+=h[c&15];}
        else r+=char(c);
    }
    return r+"\"";
}
// Stored separately from the account of the live queue, for backward compatibility.
std::string completed_record(const fpkgi::CatalogItem& item){return catalog_line(item);}
std::string serialize_activity(const Activity& a){
    std::string s="PSXP-ACTIVITY-1\n";s+=a.baseline?"B\t1\n":"B\t0\n";s+=a.unread?"U\t1\n":"U\t0\n";
    for(const auto& id:a.seen)s+="S\t"+id+"\n";
    for(const auto& id:a.news)s+="N\t"+id+"\n";
    for(const auto& q:a.queue)s+=std::string(q.failed?"F\t":q.paused?"P\t":"Q\t")+catalog_line(q.item)+"\n";
    for(const auto& h:a.history)s+="H\t{\"name\":"+json_string(h.name)+",\"version\":"+json_string(h.version)+",\"result\":"+json_string(h.result)+",\"when\":"+json_string(h.when)+"}\n";
    for(const auto& ev:a.events)s+="E\t"+ev+"\n";
    return s;
}
bool parse_activity(const std::string& s,Activity& out){
    if(s.size()>kActivityLimit)return false;
    Activity a;std::istringstream input(s);std::string line;
    if(!std::getline(input,line)||line!="PSXP-ACTIVITY-1")return false;
    std::set<std::string> titles;
    while(std::getline(input,line)){
        if(line.size()<3||line[1]!='\t')return false;
        const std::string v=line.substr(2);
        try{
            switch(line[0]){
            case 'B':if(v!="0"&&v!="1")return false;a.baseline=v=="1";break;
            case 'U':if(v!="0"&&v!="1")return false;a.unread=v=="1";break;
            case 'S':if(!title(v)||a.seen.size()>=4096)return false;a.seen.insert(v);break;
            case 'N':if(!title(v)||a.news.size()>=128)return false;a.news.insert(v);break;
            case 'F':case 'P':case 'Q':{
                if(a.queue.size()>=33)return false;
                Socials socials;std::string e;std::vector<fpkgi::CatalogItem> parsed;
                if(!parse(v,parsed,socials,e)||parsed.size()!=1||!titles.insert(parsed[0].title_id).second)return false;
                QueueEntry q;q.item=parsed[0];q.paused=line[0]!='Q';q.failed=line[0]=='F';a.queue.push_back(q);break;
            }
            case 'H':{
                if(a.history.size()>=100)return false;
                auto j=fpkgi::parse_json(v);HistoryEntry h;
                if(!field(j,"name",h.name,96)||!field(j,"version",h.version,16)||!field(j,"result",h.result,32)||!field(j,"when",h.when,32))return false;
                a.history.push_back(h);break;
            }
            case 'E':if(a.events.size()>=128||!valid_event(v))return false;a.events.push_back(v);break;
            default:return false;
            }
        }catch(...){return false;}
    }
    out=a;return true;
}
void observe_catalog(Activity& a,const std::vector<fpkgi::CatalogItem>& items){
    std::set<std::string> next;
    for(const auto& item:items)if(title(item.title_id)&&!item.pkg_url.empty())next.insert(item.title_id);
    for(auto it=a.news.begin();it!=a.news.end();)if(!next.count(*it))it=a.news.erase(it);else ++it;
    if(a.baseline)for(const auto& id:next)if(!a.seen.count(id)&&id!=kStoreTitleId){
        if(a.news.size()>=128)a.news.erase(a.news.begin());
        a.news.insert(id);a.unread=true;
    }
    if(a.news.empty())a.unread=false;
    a.seen.swap(next);a.baseline=true;
}
void add_history(Activity& a,const fpkgi::CatalogItem& item,const std::string& result,const std::string& when){
    HistoryEntry h;h.name=item.name;h.version=item.version;h.result=result;h.when=when;
    a.history.insert(a.history.begin(),h);if(a.history.size()>100)a.history.resize(100);
}
std::string event_json(const fpkgi::CatalogItem& a,const std::string& id,const std::string& type){
    return "{\"id\":"+json_string(id)+",\"type\":"+json_string(type)+",\"title_id\":"+json_string(a.title_id)+",\"version\":"+json_string(a.version)+",\"sha256\":"+json_string(a.sha256)+"}";
}
bool valid_event(const std::string& s){
    if(s.size()>512)return false;
    try{
        auto j=fpkgi::parse_json(s);std::string id,t,title_id,version,sha;
        if(!j.is_object()||j.as_object().size()!=5||!field(j,"id",id,32)||!hex(id,32)||!field(j,"type",t,16)||
           !field(j,"title_id",title_id,9)||!title(title_id)||!field(j,"version",version,16)||version.empty()||
           !field(j,"sha256",sha,64)||!hex(sha,64))return false;
        return t=="download"||t=="install";
    }catch(...){return false;}
}
bool parse_counts(const std::string& s,Counts& out){
    if(s.size()>512*1024)return false;
    try{
        auto j=fpkgi::parse_json(s);auto p=j.get("DOWNLOADS");
        if(!p||!p->is_object()||p->as_object().size()>4096)return false;
        Counts v;for(const auto& i:p->as_object()){
            uint64_t n=0;if(!title(i.first)||!i.second.is_string()||!decimal(i.second.as_string(),n))return false;
            v[i.first]=n;
        }out.swap(v);return true;
    }catch(...){return false;}
}
static uint64_t count(const Counts& c,const std::string& id){auto it=c.find(id);return it==c.end()?0:it->second;}
std::vector<fpkgi::CatalogItem> popular_apps(const std::vector<fpkgi::CatalogItem>& items,const Counts& c){
    std::vector<fpkgi::CatalogItem> out;std::map<std::string,size_t> indexes;
    for(const auto& a:items)if(!a.pkg_url.empty()&&count(c,a.title_id)>0&&a.title_id!=kStoreTitleId){
        auto it=indexes.find(a.title_id);
        if(it==indexes.end()){indexes[a.title_id]=out.size();out.push_back(a);}
        else if(compare_versions(a.version,out[it->second].version)==1)out[it->second]=a;
    }
    std::stable_sort(out.begin(),out.end(),[&](const fpkgi::CatalogItem& a,const fpkgi::CatalogItem& b){
        const auto x=count(c,a.title_id),y=count(c,b.title_id);
        if(x!=y)return x>y;
        return a.name==b.name?a.title_id<b.title_id:a.name<b.name;
    });return out;
}
std::vector<fpkgi::CatalogItem> news_apps(const std::vector<fpkgi::CatalogItem>& items,const std::set<std::string>& ids){
    std::vector<fpkgi::CatalogItem> out;std::set<std::string> seen;
    for(const auto& a:items)if(ids.count(a.title_id)&&seen.insert(a.title_id).second)out.push_back(a);
    return out;
}
bool valid_content_range(const std::string& s,uint64_t offset,uint64_t expected){
    if(!expected||offset>=expected||s.compare(0,6,"bytes ")!=0)return false;
    auto dash=s.find('-',6),slash=s.find('/',6);if(dash==std::string::npos||slash==std::string::npos||dash>=slash)return false;
    uint64_t start=0,end=0,total=0;
    return decimal(s.substr(6,dash-6),start)&&decimal(s.substr(dash+1,slash-dash-1),end)&&
        decimal(s.substr(slash+1),total)&&start==offset&&end==expected-1&&total==expected;
}
}
