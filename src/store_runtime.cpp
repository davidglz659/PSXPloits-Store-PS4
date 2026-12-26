#include "store_runtime.hpp"
#include <algorithm>
#include <limits>
#include <set>
namespace store {
namespace {
bool parts(const std::string& s,std::vector<unsigned>& out) {
    if(s.empty()||s.size()>16)return false;
    unsigned value=0;bool digit=false;
    for(char c:s){
        if(c=='.'){if(!digit)return false;out.push_back(value);value=0;digit=false;}
        else if(c>='0'&&c<='9'){if(value>99999999U)return false;value=value*10+unsigned(c-'0');digit=true;}
        else return false;
    }
    if(!digit)return false;
    out.push_back(value);return true;
}
uint16_t le16(const std::string& s,size_t p){return uint16_t(uint8_t(s[p]))|uint16_t(uint8_t(s[p+1]))<<8;}
uint32_t le32(const std::string& s,size_t p){return uint32_t(le16(s,p))|uint32_t(le16(s,p+2))<<16;}
uint32_t be32(const std::string& s,size_t p){return uint32_t(uint8_t(s[p]))<<24|uint32_t(uint8_t(s[p+1]))<<16|uint32_t(uint8_t(s[p+2]))<<8|uint8_t(s[p+3]);}
}
int compare_versions(const std::string& a,const std::string& b){
    std::vector<unsigned> x,y;if(!parts(a,x)||!parts(b,y))return -2;
    x.resize(std::max(x.size(),y.size()),0);y.resize(x.size(),0);
    return x==y?0:x<y?-1:1;
}
bool parse_sfo_version(const std::string& s,const std::string& expected,std::string& version){
    version.clear();
    if(s.size()<20||s.size()>65536||s.compare(0,4,std::string("\0PSF",4))!=0)return false;
    size_t keys=le32(s,8),data=le32(s,12),n=le32(s,16);
    if(n>512||keys<20+n*16||keys>data||data>s.size())return false;
    std::string title,appver;
    for(size_t i=0;i<n;++i){
        size_t e=20+16*i,k=le16(s,e),len=le32(s,e+4),capacity=le32(s,e+8),d=le32(s,e+12);
        if(k>=data-keys||len>capacity||d>s.size()-data||capacity>s.size()-data-d)return false;
        size_t end=s.find('\0',keys+k);if(end==std::string::npos||end>=data)return false;
        std::string key=s.substr(keys+k,end-keys-k);
        if(key!="TITLE_ID"&&key!="APP_VER")continue;
        if(le16(s,e+2)!=0x0204||!len||len>128)return false;
        size_t stop=s.find('\0',data+d);if(stop==std::string::npos||stop>=data+d+len)return false;
        std::string value=s.substr(data+d,stop-data-d);
        auto& dst=key=="TITLE_ID"?title:appver;if(!dst.empty())return false;dst=value;
    }
    if(title!=expected||compare_versions(appver,appver)!=0)return false;
    version=appver;return true;
}
ItemStatus item_status(const fpkgi::CatalogItem& a,const InstalledMap& m){
    auto it=m.find(a.title_id);if(it==m.end()||!it->second.known)return Unknown;
    const auto& i=it->second;
    if(!i.exists)return Available;
    if(i.updating)return Updating;
    return compare_versions(a.version,i.version)==1?UpdateAvailable:InstalledApp;
}
std::vector<fpkgi::CatalogItem> my_apps(const std::vector<fpkgi::CatalogItem>& v,const InstalledMap& m){
    std::vector<fpkgi::CatalogItem> result;
    std::map<std::string,size_t> positions;
    for(const auto& a:v){
        auto status=item_status(a,m);
        if(status!=InstalledApp&&status!=UpdateAvailable&&status!=Updating)continue;
        auto found=positions.find(a.title_id);
        if(found==positions.end()){positions[a.title_id]=result.size();result.push_back(a);}
        else if(compare_versions(a.version,result[found->second].version)==1)result[found->second]=a;
    }
    std::stable_sort(result.begin(),result.end(),[&](const fpkgi::CatalogItem& a,const fpkgi::CatalogItem& b){
        return item_status(a,m)==UpdateAvailable&&item_status(b,m)!=UpdateAvailable;
    });
    return result;
}
fpkgi::CatalogItem latest_store_update(const std::vector<fpkgi::CatalogItem>& v){
    fpkgi::CatalogItem best;
    for(const auto& a:v)if(a.title_id==kStoreTitleId&&!a.pkg_url.empty()&&a.sha256.size()==64&&
        compare_versions(a.version,kStoreVersion)==1&&(best.pkg_url.empty()||compare_versions(a.version,best.version)==1))best=a;
    return best;
}
bool contains_title(const std::vector<fpkgi::CatalogItem>& q,const std::string& id){
    for(const auto& a:q)if(a.title_id==id)return true;
    return false;
}
bool append_queue(std::vector<fpkgi::CatalogItem>& q,const fpkgi::CatalogItem& a,const std::string& active){
    if(q.size()>=32||a.pkg_url.empty()||a.title_id.empty()||active==a.title_id||contains_title(q,a.title_id))return false;
    q.push_back(a);return true;
}
bool valid_cover(const std::string& b){
    if(b.size()>kCoverMax||b.size()<12)return false;
    if(b.compare(0,8,std::string("\x89PNG\r\n\x1a\n",8))==0){
        if(b.size()<33||be32(b,8)!=13||b.compare(12,4,"IHDR")!=0)return false;
        uint32_t w=be32(b,16),h=be32(b,20);return w&&h&&w<=2048&&h<=2048;
    }
    return uint8_t(b[0])==0xff&&uint8_t(b[1])==0xd8&&uint8_t(b[2])==0xff;
}
std::string cover_record(const std::string& url,const std::string& data){
    if(url.empty()||url.size()>2048||url.find('\n')!=std::string::npos||!valid_cover(data))return {};
    return url+"\n"+data;
}
bool decode_cover_record(const std::string& s,const std::string& url,std::string& data){
    data.clear();if(s.size()>kCoverMax+2049||s.size()<=url.size()||s.compare(0,url.size(),url)!=0||s[url.size()]!='\n')return false;
    std::string b=s.substr(url.size()+1);if(!valid_cover(b))return false;data.swap(b);return true;
}
void TransferRate::reset(uint32_t now){tick=now;previous=0;rate=0;}
void TransferRate::sample(uint32_t now,uint64_t current){
    uint32_t elapsed=now-tick;
    if(current<previous){reset(now);previous=current;return;}
    if(elapsed<500)return;
    const double measured=double(current-previous)*1000.0/elapsed;
    rate=rate>0?rate*0.7+measured*0.3:measured;
    previous=current;tick=now;
}
uint64_t TransferRate::remaining(uint64_t current,uint64_t total) const{
    if(current>=total||rate<1)return 0;
    const double seconds=double(total-current)/rate;
    return seconds>=double(std::numeric_limits<uint64_t>::max())?std::numeric_limits<uint64_t>::max():uint64_t(seconds+0.999);
}
}
