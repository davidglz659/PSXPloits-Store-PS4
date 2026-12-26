#pragma once
#include "store_catalog.hpp"
#include "store_runtime.hpp"
#include "store_activity.hpp"
namespace store {
enum Screen {Home, Categories, Search, News, Popular, MyApps, Downloads, Settings, Detail, History};
enum Action {None, Refresh, Install, Exit, SaveLanguage, CancelDownload, RemoveQueued, CloseForUpdate, PauseDownload, ToggleQueuedPause, ReadNews, ToggleAnalytics};
enum Input {Up, Down, Left, Right, Select, Back, PreviousTab, NextTab, Square, Triangle};
struct Frame;
struct View {
    Screen screen=Home, detail_origin=Home;
    int language=0, selected=0, category=0, key=0, language_row=0;
    bool confirm=false;
    int queue_row=0,history_row=0;
    std::string remove_title, offered_update;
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
    std::vector<fpkgi::CatalogItem> pending;
    std::set<std::string> paused,news;
    std::vector<HistoryEntry> history;
    Counts counts;
    bool unread=false,stats_available=false,analytics=true;
    fpkgi::CatalogItem active,self_update;
    bool cancelable=false,exit_for_update=false;
    double rate=0;
    uint64_t eta=0,image_revision=0;
    std::string status,last_job_name,last_job_status;
    bool busy=false, demo=true;
    uint64_t current=0,total=0;
    int32_t code=0;
};
bool queued(const fpkgi::CatalogItem&,const Frame&);
bool can_queue(const fpkgi::CatalogItem&,const Frame&);
}
