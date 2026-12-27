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
    auto self=item(kStoreTitleId,"99.00");assert(latest_store_update({self,a}).version==self.version);
    assert(latest_store_update({item(kStoreTitleId,kStoreVersion)}).pkg_url.empty());
    std::vector<fpkgi::CatalogItem> queue;
    assert(append_queue(queue,a,""));assert(!append_queue(queue,older,""));assert(!append_queue(queue,b,b.title_id));assert(append_queue(queue,b,""));
    Frame f;f.items={a,b};f.installed=installed;View view;
    view.screen=News;
    assert(view.input(NextTab,f)==RefreshStats&&view.screen==Popular);
    assert(view.input(Triangle,f)==RefreshStats);
    f.checking_stats=true;assert(view.input(Triangle,f)==None);f.checking_stats=false;
    assert(view.input(NextTab,f)==RescanCompleted&&view.screen==MyApps);
    assert(view.input(Triangle,f)==RescanCompleted);
    assert(visible_covers(view,f).empty()&&view.input(Select,f)==None&&view.screen==MyApps);
    auto removed=item("ABCD00123","02.34");
    f.completed={removed,older};
    auto mine=visible_covers(view,f);
    assert(mine.size()==2&&mine[0].title_id==removed.title_id&&mine[1].version==older.version);
    assert(view.input(Right,f)==None&&view.input(Select,f)==None&&view.screen==Detail);
    assert(view.detail.version==older.version&&view.detail.title_id==a.title_id);
    assert(view.input(Select,f)==None&&view.screen==Downloads&&view.show_completed&&view.completed_row==1);
    f.completed.clear();view=View();view.screen=Detail;view.detail=a;
    f.busy=true;assert(view.input(Select,f)==DownloadOnly&&view.screen==Downloads);
    View fresh;fresh.detail=b;fresh.screen=Detail;
    assert(fresh.input(Square,f)==None&&fresh.input(Triangle,f)==None);
    assert(fresh.input(Select,f)==DownloadOnly&&fresh.screen==Downloads);
    View update;update.screen=Detail;update.detail=self;
    assert(update.input(Select,f)==None&&update.screen==Detail);
    View navigation;navigation.screen=Detail;navigation.detail_origin=Home;
    assert(navigation.input(NextTab,f)==None&&navigation.screen==Categories);
    view.screen=Downloads;f.active=a;f.pending={b};f.cancelable=true;
    assert(view.input(Square,f)==CancelDownload);
    f.cancelable=false;assert(view.input(Square,f)==None);
    view.input(Down,f);assert(view.input(Square,f)==RemoveQueued&&view.remove_title==b.title_id);
    View retry;retry.screen=Detail;retry.detail=b;f.paused.insert(b.title_id);
    assert(retry.input(Select,f)==ResumeQueued&&retry.screen==Downloads&&retry.queue_row==1&&retry.remove_title==b.title_id);
    retry.screen=Detail;retry.detail=a;
    assert(retry.input(Select,f)==None&&retry.screen==Downloads&&retry.queue_row==0);
    View search;Frame results;
    for(int i=0;i<18;i++){
        auto app=a;app.name="App "+std::to_string(i);results.items.push_back(app);
    }
    results.items.push_back(b);results.items.back().name="Zeta";
    search.input(NextPage,results);assert(search.selected==8);
    search.input(NextPage,results);assert(search.selected==16);
    search.input(PreviousPage,results);assert(search.selected==8);
    search.input(Square,results);assert(search.screen==Search);
    search.input(Up,results);search.input(Left,results);assert(search.key==0);
    search.input(Select,results);search.key=15;search.input(Select,results);
    assert(search.query=="AP"&&search.visible(results.items).size()==19);
    search.input(Square,results);assert(search.search_results&&search.screen==Search);
    search.input(Down,results);search.input(NextPage,results);
    search.input(Select,results);assert(search.screen==Detail&&search.detail.name=="App 8");
    search.input(Back,results);assert(search.screen==Search&&search.search_results&&search.search_row==8);
    search.input(Back,results);assert(!search.search_results&&search.query=="AP");
    search.key=6;search.input(Right,results);assert(search.search_results);
    search.input(Left,results);assert(!search.search_results&&search.key==6);
    search.query="ZZZ";search.input(Square,results);assert(!search.search_results);
    search.input(Back,results);assert(search.screen==Home&&search.visible(results.items).size()==19);
    std::string jpg("\xff\xd8\xff",3);jpg+=std::string(15,'a');std::string bytes;
    auto record=cover_record("https://example.test/a.jpg",jpg);
    assert(decode_cover_record(record,"https://example.test/a.jpg",bytes)&&bytes==jpg);
    assert(!decode_cover_record(record,"https://example.test/b.jpg",bytes));
    assert(!valid_cover("not an image"));
    // Regression: a typical 1 MiB WordPress cover must survive the size check
    // and the on-disk cache record; the bounded maximum still applies.
    assert(kCoverSlots>=128);
    std::string large_png("\x89PNG\r\n\x1a\n",8);
    large_png+=std::string("\x00\x00\x00\x0d" "IHDR" "\x00\x00\x04\x00\x00\x00\x02\x40",16);
    large_png.resize(1024*1024,'x');
    assert(valid_cover(large_png));
    auto large_record=cover_record("https://example.test/cover.png",large_png);
    assert(decode_cover_record(large_record,"https://example.test/cover.png",bytes)&&bytes==large_png);
    large_png.resize(kCoverMax+1);
    assert(!valid_cover(large_png));
    TransferRate speed;speed.reset(100);speed.sample(1100,1024);assert(speed.rate==1024&&speed.remaining(1024,4096)==3);
    std::cout<<"Runtime version, queue, controls, cache and transfer tests passed\n";
}
