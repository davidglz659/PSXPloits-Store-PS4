#include "store_catalog.hpp"
#include <cassert>
#include <iostream>
int main(){
    using namespace store;
    Socials s;std::string e;std::vector<fpkgi::CatalogItem> items;
    assert(parse("{\"DATA\":{},\"SOCIALS\":{\"youtube\":\"https://example.test/channel\"}}",items,s,e));
    assert(items.empty() && s.youtube=="https://example.test/channel");
    assert(s.website=="https://www.psxploits.com");
    assert(parse("{\"DATA\":{},\"SOCIALS\":{\"website\":\"https://www.psxploits.com\"}}",items,s,e));
    assert(s.website=="https://www.psxploits.com");
    assert(parse("{\"DATA\":{},\"SOCIALS\":{\"website\":\"https://example.test/official\"}}",items,s,e));
    assert(s.website=="https://example.test/official");
    assert(!parse("{\"DATA\":{},\"SOCIALS\":{\"website\":\"http://example.test\"}}",items,s,e));
    assert(!parse("{\"DATA\":{},\"SOCIALS\":{\"website\":1}}",items,s,e));
    assert(parse("{\"DATA\":{},\"SOCIALS\":{\"website\":\"\"}}",items,s,e));
    assert(s.website=="https://www.psxploits.com");
    assert(!parse("{\"DATA\":{},\"SOCIALS\":{\"youtube\":\"http://example.test\"}}",items,s,e));
    assert(!parse("{\"DATA\":{\"https://example.test/a.pkg\":{\"title_id\":\"ABCD00001\",\"name\":\"A\",\"version\":\"1\",\"size\":\"1\"}}}",items,s,e));
    const std::string valid="{\"DATA\":{\"https://example.test/a.pkg\":{\"title_id\":\"ABCD00001\",\"name\":\"A\",\"version\":\"1\",\"size\":\"1\",\"category\":\"ports\",\"sha256\":\""+std::string(64,'a')+"\",\"description_en\":\"English\"}},\"SOCIALS\":{}}";
    assert(parse(valid,items,s,e));assert(items.size()==1 && items[0].category=="ports");
    assert(language_description(items[0],0)=="English");assert(filter(items,"ports","a").size()==1);assert(filter(items,"emulators","").empty());
    std::string stores=valid;
    stores.replace(stores.find("\"ports\""),7,"\"pkg_stores\"");
    assert(parse(stores,items,s,e));
    assert(items.size()==1 && items[0].category=="pkg_stores");
    assert(filter(items,"pkg_stores","a").size()==1);
    assert(filter(items,"ports","").empty());
    for(const auto& item:demo())assert(item.pkg_url.empty());
    std::cout<<"PSXPloits Store catalog tests passed\n";
}
