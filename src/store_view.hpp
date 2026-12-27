#pragma once
#include "store_catalog.hpp"
#include "store_runtime.hpp"
#include "store_activity.hpp"
namespace store {
enum Screen {Home, Categories, Search, News, Popular, MyApps, Downloads, Settings, Detail, History};
enum Action {None, Refresh, DownloadOnly, Exit, SaveLanguage, CancelDownload, RemoveQueued,
             PauseDownload, ToggleQueuedPause, ResumeQueued, ReadNews, ToggleAnalytics,
             RescanCompleted, DeleteCompleted, RefreshStats};
enum PackageDialog {NoDialog, DownloadGuide, ConfirmDelete};
enum Input {Up, Down, Left, Right, Select, Back, PreviousTab, NextTab, Square, Triangle, PreviousPage, NextPage};
struct Frame;
struct View {
    Screen screen=Home, detail_origin=Home;
    int language=0, selected=0, category=0, key=0, language_row=0;
    bool search_results=false;
    int search_row=0;
    int queue_row=0,history_row=0,completed_row=0;
    bool show_completed=false;
    PackageDialog dialog=NoDialog;
    fpkgi::CatalogItem chosen_pkg;
    std::string remove_title;
    std::string query;
    fpkgi::CatalogItem detail;
    std::vector<fpkgi::CatalogItem> visible(const std::vector<fpkgi::CatalogItem>&) const;
    Action input(Input,const Frame&);
    Action input(Input,const std::vector<fpkgi::CatalogItem>&,bool);
};
struct Frame {
    std::vector<fpkgi::CatalogItem> items;
    Socials socials;
    InstalledMap installed;
    std::vector<fpkgi::CatalogItem> pending,completed;
    bool checking_completed=false,deleting=false;
    std::set<std::string> paused,failed,news;
    std::vector<HistoryEntry> history;
    Counts counts;
    bool checking_stats=false,stats_cached=false,unsent_stats=false;
    bool unread=false,stats_available=false,analytics=true;
    fpkgi::CatalogItem active;
    bool cancelable=false;
    double rate=0;
    uint64_t eta=0,image_revision=0;
    std::string status,last_job_name,last_job_status,cover_error;
    bool busy=false, demo=true;
    uint64_t current=0,total=0;
    int32_t code=0;
};
std::vector<fpkgi::CatalogItem> grid_items(const View&,const Frame&);
std::vector<fpkgi::CatalogItem> visible_covers(const View&,const Frame&,int page_offset=0);
int completed_index(const fpkgi::CatalogItem&,const std::vector<fpkgi::CatalogItem>&);
std::string ready_filename(const fpkgi::CatalogItem&);
bool queued(const fpkgi::CatalogItem&,const Frame&);
bool can_queue(const fpkgi::CatalogItem&,const Frame&);
}
