#include "store_view.hpp"
#include <algorithm>
namespace store {
using fpkgi::CatalogItem;
static const char* cats[]={"","utilities","emulators","multimedia","ports","network","pkg_stores"};
static const int category_count=sizeof(cats)/sizeof(cats[0]),category_columns=4;
static const char* keyboard="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 <-";
std::vector<CatalogItem> View::visible(const std::vector<CatalogItem>& a) const {return filter(a,cats[category],query);}
bool queued(const CatalogItem& a,const Frame& f){
    return (!a.title_id.empty()&&a.title_id==f.active.title_id)||contains_title(f.pending,a.title_id);
}
bool can_queue(const CatalogItem& a,const Frame& f){
    if(a.pkg_url.empty()||queued(a,f)||f.pending.size()>=32||f.exit_for_update||f.active.title_id==kStoreTitleId)return false;
    if(a.title_id==kStoreTitleId)return !f.self_update.pkg_url.empty()&&a.version==f.self_update.version&&a.pkg_url==f.self_update.pkg_url;
    auto status=item_status(a,f.installed);
    return status==Available||status==Unknown||status==UpdateAvailable;
}
Action View::input(Input in,const std::vector<CatalogItem>& all,bool busy){
    Frame f;f.items=all;f.busy=busy;return input(in,f);
}
Action View::input(Input in,const Frame& f) {
    const auto& all=f.items;bool busy=f.busy;
    if(f.exit_for_update){if(!busy&&(in==Select||in==Back))return CloseForUpdate;return None;}
    if(confirm){if(in==Back){confirm=false;return None;}if(in==Select){confirm=false;if(can_queue(detail,f))return Install;}return None;}
    if(screen==Detail){if(in==Back){screen=detail_origin;}else if(in==Select&&can_queue(detail,f))confirm=true;return None;}
    if(in==PreviousTab||in==NextTab){
        int tab=screen==History?Downloads:static_cast<int>(screen);
        screen=static_cast<Screen>((tab+(in==NextTab?1:7))%8);selected=0;queue_row=0;
        return screen==News&&f.unread?ReadNews:None;
    }
    if(in==Back){
        if(screen==History){screen=Downloads;return None;}
        if(screen!=Home){screen=Home;selected=0;return None;}
        if(category||!query.empty()){category=0;query.clear();selected=0;return None;}
        return busy?None:Exit;
    }
    if(screen==Home||screen==MyApps||screen==News||screen==Popular){
        auto list=screen==MyApps?my_apps(all,f.installed):screen==News?news_apps(all,f.news):screen==Popular?popular_apps(all,f.counts):visible(all);
        int n=static_cast<int>(list.size()); if(n)selected=std::max(0,std::min(selected,n-1));else selected=0;
        if(in==Triangle&&!busy)return Refresh;
        if(in==Square&&screen==Home){screen=Search;return None;}
        if(n){if(in==Left&&selected>0)--selected; if(in==Right&&selected+1<n)++selected; if(in==Up&&selected>=4)selected-=4;if(in==Down&&selected+4<n)selected+=4;
            if(in==Select){detail=list[selected];detail_origin=screen;screen=Detail;}}
    }else if(screen==Downloads){
        const int n=static_cast<int>(f.pending.size())+(f.active.pkg_url.empty()?0:1);
        queue_row=n?std::max(0,std::min(queue_row,n-1)):0;
        if(in==Up&&queue_row>0)--queue_row;
        if(in==Down&&queue_row+1<n)++queue_row;
        if(in==Triangle){screen=History;history_row=0;return None;}
        if((in==Square||in==Select)&&n){
            if(!f.active.pkg_url.empty()&&queue_row==0)return f.cancelable?(in==Select?PauseDownload:CancelDownload):None;
            size_t index=static_cast<size_t>(queue_row-(f.active.pkg_url.empty()?0:1));
            if(index<f.pending.size()){remove_title=f.pending[index].title_id;return in==Select?ToggleQueuedPause:RemoveQueued;}
        }
    }else if(screen==History){
        int n=static_cast<int>(f.history.size());
        history_row=n?std::max(0,std::min(history_row,n-1)):0;
        if(in==Down&&history_row+1<n)++history_row;
        if(in==Up&&history_row>0)--history_row;
        if(in==Triangle)screen=Downloads;
    }else if(screen==Categories){
        if(in==Left&&category>0)--category;
        if(in==Right&&category<category_count-1)++category;
        if(in==Up&&category>=category_columns)category-=category_columns;
        if(in==Down&&category<category_columns&&category_count>category_columns)
            category=std::min(category+category_columns,category_count-1);
        if(in==Select){query.clear();selected=0;screen=Home;}
    }else if(screen==Search){
        if(in==Left)key=(key+38)%39;
        if(in==Right)key=(key+1)%39;
        if(in==Up)key=(key+32)%39;
        if(in==Down)key=(key+7)%39;
        if(in==Select){char c=keyboard[key];if(c=='<'){if(!query.empty())query.pop_back();}else if(c=='-'){query.clear();}else if(query.size()<32)query+=c;}
        if(in==Triangle&&!query.empty())query.pop_back();
        if(in==Square){category=0;selected=0;screen=Home;}
    }else if(screen==Settings){
        if(in==Up)language_row=(language_row+3)%4;
        if(in==Down)language_row=(language_row+1)%4;
        if(in==Select){if(language_row==3)return ToggleAnalytics;language=language_row;return SaveLanguage;}
    }
    return None;
}
}
