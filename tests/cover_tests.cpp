#include "cover_image.hpp"
#include "store_view.hpp"
#include "navigation.hpp"
#include <cassert>
#include <fstream>
#include <iterator>
#include <iostream>
static std::string read(const char* path){
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
int main(){
    std::string err;
    auto jpg=read("tests/fixtures/cover.jpg");
    auto image=store::decode_image(jpg,err);
    assert(image&&image->width==640&&image->height==360&&image->rgba.size()==640*360*4);
    auto png=read("assets/brand.png");
    image=store::decode_image(png,err);
    assert(image&&image->width==640&&image->height==640&&image->rgba.size()==640*640*4);
    assert(!store::decode_image("<html>error</html>",err)&&!err.empty());
    assert(!store::decode_image(jpg.substr(0,20),err));
    png[16]=0x7f;assert(!store::decode_image(png,err));
    // No downloading artwork outside the selected page, including detail and queue views.
    store::Frame frame;store::View v;
    for(int i=0;i<57;++i){
        fpkgi::CatalogItem a;a.name=std::to_string(i);a.cover_url=a.name;frame.items.push_back(a);
    }
    auto page=store::visible_covers(v,frame);
    assert(page.size()==8&&page.front().name=="0"&&page.back().name=="7");
    auto next_page=store::visible_covers(v,frame,1);
    assert(next_page.size()==8&&next_page.front().name=="8");
    assert(store::visible_covers(v,frame,-1).empty());
    v.selected=56;page=store::visible_covers(v,frame);
    assert(page.size()==1&&page[0].name=="56");
    v.screen=store::Detail;v.detail=frame.items[12];page=store::visible_covers(v,frame);
    assert(page.size()==1&&page[0].name=="12");
    v.screen=store::Settings;assert(store::visible_covers(v,frame).empty());
    v.screen=store::Downloads;frame.pending=frame.items;v.queue_row=14;
    page=store::visible_covers(v,frame);assert(page.size()==7&&page.front().name=="14");
    assert(store::visible_covers(v,frame,1).front().name=="21");
    store::NavigationRepeat repeat;store::Input input=store::Back;
    assert(!repeat.poll(0,-32768,-32768,0,input)); // uncalibrated
    assert(!repeat.poll(0,2000,-5000,100,input));
    assert(repeat.poll(0,20000,0,110,input)&&input==store::Right);
    assert(!repeat.poll(0,20000,0,550,input)); // modest pressure: one step
    assert(repeat.poll(0,30000,0,560,input)&&input==store::Right);
    assert(!repeat.poll(0,27000,29000,640,input)); // diagonal jitter
    assert(repeat.poll(0,28000,29000,710,input)&&input==store::Right);
    assert(repeat.poll(0,5000,28000,720,input)&&input==store::Down);
    assert(repeat.poll(1,27000,0,730,input)&&input==store::Up);
    assert(!repeat.poll(0,27000,0,740,input)); // no ghost step after D-pad
    assert(!repeat.poll(0,0,0,750,input));
    assert(repeat.poll(4,0,0,0xfffffff0U,input)&&input==store::Down);
    assert(!repeat.poll(4,0,0,273,input));
    assert(repeat.poll(4,0,0,274,input)&&input==store::Down);
    assert(!repeat.poll(4,0,0,383,input));
    assert(repeat.poll(4,0,0,384,input));
    store::PadInput pad;
    assert(!pad.poll(0,0,0,0,input));
    assert(pad.poll(0x4000,0,0,50,input)&&input==store::Select);
    for(unsigned t=60;t<800;t+=10)assert(!pad.poll(0x4000,0,0,t,input));
    assert(!pad.poll(0,0,0,800,input));
    assert(pad.poll(0x800,0,0,810,input)&&input==store::NextTab);
    assert(!pad.poll(0x800,0,0,820,input));
    assert(pad.poll(0x200,0,0,830,input)&&input==store::NextPage);
    assert(pad.poll(0x100,0,0,840,input)&&input==store::PreviousPage);
    assert(pad.poll(0x400,0,0,850,input)&&input==store::PreviousTab);
    assert(pad.poll(0x20,0,0,860,input)&&input==store::Right);
    assert(!pad.poll(0x30,0,0,880,input));
    pad.reset();assert(!pad.poll(0x4000,0,0,905,input));
    std::cout<<"PNG/JPEG decoding, invalid artwork and visible-page tests passed\n";
}
