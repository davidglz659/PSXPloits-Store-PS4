#include "store_view.hpp"
#include <cassert>
#include <iostream>
using namespace store;
static fpkgi::CatalogItem item(const char* id,const char* version){
    fpkgi::CatalogItem a;a.name=std::string("Test \"")+id+"\"";a.title_id=id;a.version=version;
    a.pkg_url=std::string("https://example.test/")+id+version+".pkg";a.sha256=std::string(64,'a');a.size_bytes=12345;
    a.category="utilities";a.cover_url="https://example.test/cover.png";a.description_es="Descripción";return a;
}
int main(){
    auto a=item("ABCD00001","01.03"),b=item("ABCD00002","01.00"),c=item("ABCD00003","1.12");
    Activity act;
    observe_catalog(act,{a,b});assert(act.baseline&&act.news.empty()&&!act.unread);
    observe_catalog(act,{a,b,c});assert(act.unread&&act.news.size()==1&&act.news.count(c.title_id));
    QueueEntry q;q.item=a;q.paused=true;act.queue.push_back(q);
    q.item=b;q.paused=false;act.queue.push_back(q);
    add_history(act,a,"downloaded","2026-12-26 13:00 UTC");add_history(act,b,"installed","2026-12-26 13:01 UTC");
    auto event=event_json(a,std::string(32,'b'),"download");assert(valid_event(event));act.events.push_back(event);
    Activity restored;assert(parse_activity(serialize_activity(act),restored));
    assert(restored.queue.size()==2&&restored.queue[0].paused&&!restored.queue[1].paused&&restored.queue[0].item.name==a.name);
    assert(restored.queue[0].item.sha256==a.sha256&&restored.queue[0].item.size_bytes==a.size_bytes);
    assert(restored.history.size()==2&&restored.history.front().result=="installed"&&restored.events[0]==event);
    assert(restored.news.count(c.title_id)&&restored.unread);
    act.queue[1].failed=true;
    assert(parse_activity(serialize_activity(act),restored));
    assert(restored.queue[1].failed&&restored.queue[1].paused&&!restored.queue[0].failed);
    assert(!parse_activity("PSXP-ACTIVITY-1\nQ\t{}",restored));
    assert(!valid_event(event_json(a,"not-a-random-id","download")));
    Counts counts;assert(parse_counts("{\"DOWNLOADS\":{\"ABCD00001\":\"2\",\"ABCD00002\":\"50\"}}",counts));
    assert(!parse_counts("{\"DOWNLOADS\":{\"ABCD00001\":\"18446744073709551616\"}}",counts));
    auto newer=a;newer.version="01.04";auto demo=c;demo.pkg_url="";
    auto own=c;own.title_id=kStoreTitleId;
    Counts ties={{b.title_id,5},{a.title_id,5},{c.title_id,999},{kStoreTitleId,1000},{"GONE00001",92}};
    auto tie=popular_apps({demo,own,b,a,newer},ties);
    assert(tie.size()==2&&tie[0].version=="01.04"&&tie[1].title_id==b.title_id);
    assert(popular_apps({a,b},{{a.title_id,0}}).empty());
    auto ranked=popular_apps({a,b,c},counts);assert(ranked.size()==2&&ranked[0].title_id==b.title_id);
    assert(valid_content_range("bytes 100-999/1000",100,1000));
    assert(!valid_content_range("bytes 0-999/1000",100,1000));
    assert(!valid_content_range("bytes 100-999/1001",100,1000));
    assert(!valid_content_range("bytes 100-998/1000",100,1000));
    Frame f;f.active=a;f.pending={b};f.cancelable=true;View view;view.screen=Downloads;
    assert(view.input(Select,f)==PauseDownload);view.input(Down,f);
    assert(view.input(Select,f)==ToggleQueuedPause&&view.remove_title==b.title_id);
    assert(view.input(Triangle,f)==None&&view.screen==History);
    assert(view.input(Back,f)==None&&view.screen==Downloads);
    f.completed={c};
    assert(view.input(Right,f)==RescanCompleted&&view.show_completed);
    assert(view.input(Select,f)==None&&view.dialog==DownloadGuide);
    assert(view.input(Square,f)==None&&view.dialog==DownloadGuide);
    assert(view.input(Back,f)==None&&view.dialog==NoDialog);
    f.active={};
    assert(view.input(Square,f)==None&&view.dialog==ConfirmDelete);
    assert(view.input(Back,f)==None&&view.dialog==NoDialog);
    assert(view.input(Square,f)==None&&view.dialog==ConfirmDelete);
    f.completed.insert(f.completed.begin(),a);
    assert(view.input(Select,f)==DeleteCompleted&&view.chosen_pkg.title_id==c.title_id);
    assert(view.dialog==NoDialog);
    f.completed={c};f.checking_completed=true;
    view.input(Square,f);assert(view.dialog==NoDialog);
    f.checking_completed=false;f.deleting=true;
    view.input(Square,f);assert(view.dialog==NoDialog);
    f.deleting=false;view.input(Square,f);assert(view.dialog==ConfirmDelete);
    f.completed.clear();assert(view.input(Select,f)==None&&view.dialog==NoDialog);
    f.completed={c};
    assert(!can_queue(c,f));
    view.screen=Detail;view.detail=c;assert(view.input(Select,f)==None&&view.show_completed&&view.screen==Downloads);
    assert(view.input(Triangle,f)==None&&view.screen==History);
    view.input(Back,f);view.input(Left,f);assert(!view.show_completed);
    view.screen=Search;f.unread=true;
    assert(view.input(NextTab,f)==ReadNews&&view.screen==News);
    view.screen=Settings;
    Frame local;
    assert(view.input(Square,local)==None);
    view.language_row=3;assert(view.input(Select,f)==ToggleAnalytics);
    std::cout<<"Activity persistence, new apps, ranking, anonymous events, resume range and controls passed\n";
}
