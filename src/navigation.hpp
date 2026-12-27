#pragma once
#include "store_view.hpp"
#include <cstdint>
#include <cstdlib>
namespace store {
class NavigationRepeat {
    bool centered=false, repeating=false, digital=false;
    Input held=Up;
    uint32_t previous_tick=0, interval=0;
public:
    bool poll(unsigned hat,int x,int y,uint32_t now,Input& input){
        const int ax=std::abs(x),ay=std::abs(y);
        const bool at_rest=ax<10500&&ay<10500;
        Input next=Up;
        if(hat){
            centered=at_rest;
            // Keep the original direction through a rolling diagonal press.
            if(repeating&&digital&&(hat&(held==Up?1:held==Right?2:held==Down?4:8)))next=held;
            else if(hat&1)next=Up;
            else if(hat&4)next=Down;
            else if(hat&8)next=Left;
            else next=Right;
        }else{
            if(at_rest){centered=true;repeating=false;return false;}
            if(!centered){repeating=false;return false;}
            if(!repeating||digital){
                if(ax<17500&&ay<17500){repeating=false;return false;}
                next=ax>ay?(x<0?Left:Right):(y<0?Up:Down);
            }else{
                // Require a decisive change of axis. Slight diagonals must
                // never alternate between rows and columns on each frame.
                const bool horizontal=held==Left||held==Right;
                const bool use_x=horizontal?ay<ax+7000:ax>=ay+7000;
                if((use_x?ax:ay)<10500){repeating=false;return false;}
                next=use_x?(x<0?Left:Right):(y<0?Up:Down);
                if(next!=held&&(use_x?ax:ay)<17500)return false;
            }
        }
        if(!repeating||next!=held||digital!=(hat!=0)){
            repeating=true;digital=hat!=0;held=next;interval=digital?290:370;
        }else{
            if(uint32_t(now-previous_tick)<interval)return false;
            if(!digital&&ax<24500&&ay<24500)return false;
            interval=digital?110:150;
        }
        previous_tick=now;input=next;return true;
    }
};

// Native OrbisPad button mask. Only one action is dispatched per sample.
// The first connected sample establishes a baseline, including after reconnect.
class PadInput {
    NavigationRepeat directions;
    uint32_t last=0;
    bool connected=false, wait_for_neutral=false;
public:
    void reset(){*this=PadInput();}
    bool poll(uint32_t buttons,int x,int y,uint32_t now,Input& out){
        const uint32_t pressed=connected?(buttons&~last):0;
        last=buttons;connected=true;
        const unsigned hat=(buttons>>4)&15;
        if(pressed&0xff00u){
            wait_for_neutral=true;last_hat=hat;
            directions=NavigationRepeat();
            if(pressed&0x2000)out=Back;
            else if(pressed&0x4000)out=Select;
            else if(pressed&0x8000)out=Square;
            else if(pressed&0x1000)out=Triangle;
            else if(pressed&0x0400)out=PreviousTab;
            else if(pressed&0x0800)out=NextTab;
            else if(pressed&0x0100)out=PreviousPage;
            else out=NextPage;
            return true;
        }
        if(wait_for_neutral){
            if(hat&&(last_hat&hat))return false;
            wait_for_neutral=false;
        }
        return directions.poll(hat,x,y,now,out);
    }
private:
    unsigned last_hat=0;
};
}
