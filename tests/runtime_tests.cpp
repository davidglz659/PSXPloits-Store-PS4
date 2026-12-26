#include "store_view.hpp"
#include <cassert>
#include <iostream>
using namespace store;
static fpkgi::CatalogItem item(const char* id,const char* version){
    fpkgi::CatalogItem a;a.name=id;a.title_id=id;a.version=version;a.pkg_url=std::string("https://example.test/")+id+version+".pkg";a.sha256=std::string(64,'a');return a;
}
static void le(std::string& s,size_t p,unsigned n,int bytes){for(int i=0;i<bytes;++i)s[p+i]=char(n>>(8*i));}
static std::string sfo(){
    std::string s(128,'\0');s.replace(0,4,std::string("\0PSF",4));le(s,8,52,4);le(s,12,80,4);le(s,16,2,4);
    le(s,20,0,2);le(s,22,0x204,2);le(s,24,10,4);le(s,28,12,4);le(s,32,0,4);
    le(s,36,9,2);le(s,38,0x204,2);le(s,40,6,4);le(s,44,8,4);le(s,48,12,4);
    s.replace(52,9,std::string("TITLE_ID\0",9));s.replace(61,8,std::string("APP_VER\0",8));s.replace(80,10,std::string("ABCD00001\0",10));s.replace(92,6,std::string("01.02\0",6));return s;
}
int main(){
    assert(compare_versions("01.10","01.9")==1);
    assert(compare_versions("1","01.00")==0);
    assert(compare_versions("1.0-beta","1.0")==-2);
    assert(compare_versions("01..2","1")==-2);
    std::string v;assert(parse_sfo_version(sfo(),"ABCD00001",v)&&v=="01.02");
    assert(!parse_sfo_version(sfo(),"ABCD00002",v));
    auto bad=sfo();le(bad,48,0xffffffff,4);assert(!parse_sfo_version(bad,"ABCD00001",v));
    auto a=item("ABCD00001","01.03"),older=item("ABCD00001","01.01"),b=item("ABCD00002","01.00");
    InstalledMap installed;installed[a.title_id].known=true;installed[a.title_id].exists=true;installed[a.title_id].version="01.02";
    assert(item_status(a,installed)==UpdateAvailable&&item_status(older,installed)==InstalledApp&&item_status(b,installed)==Unknown);
    assert(my_apps({older,a,b},installed).size()==1&&my_apps({older,a,b},installed)[0].version=="01.03");
    auto self=item(kStoreTitleId,"99.00");assert(latest_store_update({self,a}).version==self.version);
    assert(latest_store_update({item(kStoreTitleId,kStoreVersion)}).pkg_url.empty());
    std::vector<fpkgi::CatalogItem> queue;
    assert(append_queue(queue,a,""));assert(!append_queue(queue,older,""));assert(!append_queue(queue,b,b.title_id));assert(append_queue(queue,b,""));
    Frame f;f.items={a,b};f.installed=installed;View view;
    view.screen=MyApps;
    assert(view.input(Select,f)==None&&view.screen==Detail);
    assert(view.input(Select,f)==None&&view.confirm);
    f.busy=true;assert(view.input(Select,f)==Install&&!view.confirm);
    view.screen=Downloads;f.active=a;f.pending={b};f.cancelable=true;
    assert(view.input(Square,f)==CancelDownload);
    f.cancelable=false;assert(view.input(Square,f)==None);
    view.input(Down,f);assert(view.input(Square,f)==RemoveQueued&&view.remove_title==b.title_id);
    f.exit_for_update=true;f.busy=false;assert(view.input(Select,f)==CloseForUpdate);
    std::string jpg("\xff\xd8\xff",3);jpg+=std::string(15,'a');std::string bytes;
    auto record=cover_record("https://example.test/a.jpg",jpg);
    assert(decode_cover_record(record,"https://example.test/a.jpg",bytes)&&bytes==jpg);
    assert(!decode_cover_record(record,"https://example.test/b.jpg",bytes));
    assert(!valid_cover("not an image"));
    TransferRate speed;speed.reset(100);speed.sample(1100,1024);assert(speed.rate==1024&&speed.remaining(1024,4096)==3);
    std::cout<<"Runtime version, queue, controls, cache and transfer tests passed\n";
}
