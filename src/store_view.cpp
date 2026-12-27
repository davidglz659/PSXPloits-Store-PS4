#include "store_view.hpp"
#include <algorithm>
namespace store {
using fpkgi::CatalogItem;
static const char* cats[]={"","utilities","emulators","multimedia","ports","network","pkg_stores"};
static const int category_count=sizeof(cats)/sizeof(cats[0]),category_columns=4;
static const char* keyboard="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 <-";
std::vector<CatalogItem> View::visible(const std::vector<CatalogItem>& a) const {return filter(a,cats[category],"");}
// Navigation, artwork and rendering must agree about the exact package at each position.
std::vector<CatalogItem> grid_items(const View& v,const Frame& f){
    switch(v.screen){
    case MyApps: return f.completed; // includes retained versions even if removed from the catalog
    case Popular: return popular_apps(f.items,f.counts);
    case News: return news_apps(f.items,f.news);
    case Home: return v.visible(f.items);
    default: return {};
    }
}
std::vector<CatalogItem> visible_covers(const View& v,const Frame& f,int page_offset){
    if(v.screen==Detail)return page_offset?std::vector<CatalogItem>():std::vector<CatalogItem>{v.detail};
    std::vector<CatalogItem> list;
    size_t page_size=8;int selected=v.selected;
    if(v.screen!=Downloads)list=grid_items(v,f);
    else{
        if(v.show_completed){
            list=f.completed;selected=v.completed_row;page_size=7;
        }else{
        if(!f.active.pkg_url.empty())list.push_back(f.active);
        list.insert(list.end(),f.pending.begin(),f.pending.end());
        selected=v.queue_row;page_size=7;
        }
    }
    if(list.empty())return {};
    size_t index=std::min(size_t(std::max(0,selected)),list.size()-1);
    const int page=static_cast<int>(index/page_size)+page_offset;
    if(page<0||size_t(page)*page_size>=list.size())return {};
    const size_t first=size_t(page)*page_size;
    return {list.begin()+first,list.begin()+std::min(list.size(),first+page_size)};
}
int completed_index(const CatalogItem& item,const std::vector<CatalogItem>& list){
    for(size_t i=0;i<list.size();++i){
        const auto& c=list[i];
        if(c.title_id==item.title_id&&c.version==item.version&&c.sha256==item.sha256&&c.size_bytes==item.size_bytes)
            return static_cast<int>(i);
    }
    return -1;
}
std::string ready_filename(const CatalogItem& item){
    const auto name=fpkgi::canonical_package_filename(item);
    return "PSXP_"+name.substr(0,name.size()-4)+"_"+item.sha256.substr(0,12)+".pkg";
}
bool queued(const CatalogItem& a,const Frame& f){
    return (!a.title_id.empty()&&a.title_id==f.active.title_id)||contains_title(f.pending,a.title_id);
}
bool can_queue(const CatalogItem& a,const Frame& f){
    if(a.title_id==kStoreTitleId||a.title_id.compare(0,4,"PXTS")==0)return false;
    if(completed_index(a,f.completed)>=0||a.pkg_url.empty()||queued(a,f)||f.pending.size()>=32)return false;
    auto status=item_status(a,f.installed);
    return status==Available||status==Unknown||status==UpdateAvailable;
}
Action View::input(Input in,const std::vector<CatalogItem>& all,bool busy){
    Frame f;f.items=all;f.busy=busy;return input(in,f);
}
static void page_move(Input input,int& row,int count,int size){
    if(input==NextPage && (row/size+1)*size<count)row=std::min(row+size,count-1);
    if(input==PreviousPage && row>=size)row-=size;
}
Action View::input(Input in,const Frame& f) {
    const auto& all=f.items;bool busy=f.busy;
    if(dialog!=NoDialog){
        if(in==Back){dialog=NoDialog;return None;}
        if(in==Select){
            const auto prior=dialog;dialog=NoDialog;
            if(prior==ConfirmDelete&&!f.checking_completed&&!f.deleting&&!queued(chosen_pkg,f)){
                const int i=completed_index(chosen_pkg,f.completed);
                if(i>=0&&ready_filename(chosen_pkg)==ready_filename(f.completed[i]))return DeleteCompleted;
            }
        }
        return None;
    }
    if(screen==Detail){
        if(in==PreviousTab||in==NextTab)screen=detail_origin;
        else {
            if(in==Back)screen=detail_origin;
            else if(in==Select&&completed_index(detail,f.completed)>=0){
                screen=Downloads;show_completed=true;completed_row=completed_index(detail,f.completed);
            }
            else if(in==Select&&queued(detail,f)){
                screen=Downloads;show_completed=false;queue_row=0;
                for(size_t i=0;i<f.pending.size();++i){
                    if(f.pending[i].title_id!=detail.title_id)continue;
                    queue_row=int(i)+(f.active.pkg_url.empty()?0:1);
                    remove_title=detail.title_id;
                    if(f.paused.count(remove_title))return ResumeQueued;
                    break;
                }
            }
            else if(in==Select&&can_queue(detail,f)){
                screen=Downloads;show_completed=false;queue_row=0;return DownloadOnly;
            }
            return None;
        }
    }
    if(in==PreviousTab||in==NextTab){
        int tab=screen==History?Downloads:static_cast<int>(screen);
        screen=static_cast<Screen>((tab+(in==NextTab?1:7))%8);selected=0;queue_row=0;
        if(screen==Popular&&!f.checking_stats)return RefreshStats;
        if(screen==MyApps&&!f.deleting&&!f.checking_completed)return RescanCompleted;
        return screen==News&&f.unread?ReadNews:None;
    }
    if(in==Back){
        if(screen==Search&&search_results){search_results=false;return None;}
        if(screen==History){screen=Downloads;return None;}
        if(screen!=Home){screen=Home;selected=0;return None;}
        if(category){category=0;selected=0;return None;}
        return busy?None:Exit;
    }
    if(screen==Home||screen==MyApps||screen==News||screen==Popular){
        auto list=grid_items(*this,f);
        int n=static_cast<int>(list.size()); if(n)selected=std::max(0,std::min(selected,n-1));else selected=0;
        page_move(in,selected,n,8);
        if(in==Triangle){
            if(screen==Popular)return f.checking_stats?None:RefreshStats;
            if(screen==MyApps)return !f.deleting&&!f.checking_completed?RescanCompleted:None;
            if(!busy)return Refresh;
        }
        if(in==Square&&screen==Home){screen=Search;return None;}
        if(n){if(in==Left&&selected>0)--selected; if(in==Right&&selected+1<n)++selected; if(in==Up&&selected>=4)selected-=4;if(in==Down&&(selected/4+1)*4<n)selected=std::min(selected+4,n-1);
            if(in==Select){detail=list[selected];detail_origin=screen;screen=Detail;}}
    }else if(screen==Downloads){
        if(in==Triangle){screen=History;history_row=0;return None;}
        if(in==Left||in==Right){
            show_completed=in==Right;
            return show_completed&&!f.deleting&&!f.checking_completed?RescanCompleted:None;
        }
        if(show_completed){
            const int count=int(f.completed.size());
            completed_row=count?std::max(0,std::min(completed_row,count-1)):0;
            page_move(in,completed_row,count,7);
            if(in==Up&&completed_row>0)--completed_row;
            if(in==Down&&completed_row+1<count)++completed_row;
            if(count&&(in==Select||in==Square)){
                chosen_pkg=f.completed[completed_row];
                if(in==Select)dialog=DownloadGuide;
                else if(!f.checking_completed&&!f.deleting&&!queued(chosen_pkg,f))dialog=ConfirmDelete;
            }
            return None;
        }
        const int n=static_cast<int>(f.pending.size())+(f.active.pkg_url.empty()?0:1);
        queue_row=n?std::max(0,std::min(queue_row,n-1)):0;
        page_move(in,queue_row,n,7);
        if(in==Up&&queue_row>0)--queue_row;
        if(in==Down&&queue_row+1<n)++queue_row;
        if((in==Square||in==Select)&&n){
            if(!f.active.pkg_url.empty()&&queue_row==0)return f.cancelable?(in==Select?PauseDownload:CancelDownload):None;
            size_t index=static_cast<size_t>(queue_row-(f.active.pkg_url.empty()?0:1));
            if(index<f.pending.size()){remove_title=f.pending[index].title_id;return in==Select?ToggleQueuedPause:RemoveQueued;}
        }
    }else if(screen==History){
        int n=static_cast<int>(f.history.size());
        history_row=n?std::max(0,std::min(history_row,n-1)):0;
        page_move(in,history_row,n,7);
        if(in==Down&&history_row+1<n)++history_row;
        if(in==Up&&history_row>0)--history_row;
        if(in==Triangle)screen=Downloads;
    }else if(screen==Categories){
        if(in==Left&&category>0)--category;
        if(in==Right&&category<category_count-1)++category;
        if(in==Up&&category>=category_columns)category-=category_columns;
        if(in==Down&&category<category_columns&&category_count>category_columns)
            category=std::min(category+category_columns,category_count-1);
        if(in==Select){selected=0;screen=Home;}
    }else if(screen==Search){
        const auto matches=filter(all,"",query);
        const int n=int(matches.size());
        search_row=n?std::max(0,std::min(search_row,n-1)):0;
        if(!n)search_results=false;
        if(in==Triangle){
            if(!query.empty())query.pop_back();
            search_row=0;
        }else if(in==Square){
            search_results=n&&!search_results;
        }else if(search_results){
            if(in==Left)search_results=false;
            if(in==Up&&search_row>0)--search_row;
            if(in==Down&&search_row+1<n)++search_row;
            page_move(in,search_row,n,7);
            if(in==Select){detail=matches[search_row];detail_origin=Search;screen=Detail;}
        }else{
            if(in==Left&&key%7>0)--key;
            if(in==Right){
                if(key%7==6||key==38)search_results=n>0;
                else ++key;
            }
            if(in==Up&&key>=7)key-=7;
            if(in==Down&&key<35)key=std::min(38,key+7);
            if(in==NextPage&&n)search_results=true;
            if(in==Select){
                const char c=keyboard[key];
                if(c=='<'){if(!query.empty())query.pop_back();}
                else if(c=='-')query.clear();
                else if(query.size()<32)query+=c;
                search_row=0;
            }
        }
    }else if(screen==Settings){
        if(in==Up)language_row=(language_row+3)%4;
        if(in==Down)language_row=(language_row+1)%4;
        if(in==Select){if(language_row==3)return ToggleAnalytics;language=language_row;return SaveLanguage;}
    }
    return None;
}
}
