// Test the same HID parser compiled into the plugin, without opening a device.
#include "ds_pad.cpp"
#include "radio_controls.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <string>
using namespace radio_ui;
static std::string labels;
static float width,height;
static void VISE_CALL box(void*,float x,float y,float w,float h,float,float,float,float,float){
    assert(x>=width*.05f && x+w<=width*.95f && y>height*.30f && y+h<height*.95f);
}
static void VISE_CALL words(void*,float,float,vise_str_view_t t,float,float,float,float,float,int32_t){
    labels.append(t.data,t.len);
}
int main(){
    for(int format:{0,1,2}){
        uint8_t report[78]{};
        report[0]=format==2?0x31:1;
        int hat=format==2?9:format==1?5:8;
        for(unsigned button:{1,2,4}){
            report[hat]=6;
            report[hat+1]=button==4?0x80:0;
            int trigger=format==2?6:format==1?8:5;
            report[trigger]=button==1?190:0;
            report[trigger+1]=button==2?190:0;
            assert(fm::parse(fm::Kind::DualSense,report,format==2?78:format==1?10:64));
            uint16_t btn=0;uint8_t a=0,b=0;
            assert(fm::ds_pad_state(&btn,&a,&b) && actions(btn|analog(0,a,b))==button);
        }
    }
    assert(actions(XINPUT_GAMEPAD_DPAD_LEFT)==0);
    assert(actions(analog(0,0,200)|XINPUT_GAMEPAD_DPAD_LEFT)==2);
    assert(actions(analog(triggerL,80,0))==1 && actions(analog(0,80,0))==0);
    assert(actions(analog(triggerL,10,0))==0 && actions(XINPUT_GAMEPAD_RIGHT_THUMB)==4);
    vise_draw_api_v1 d{};d.size=sizeof d;d.draw_text=words;d.draw_rect=box;
    for(int w:{1280,1920,2560,3440}){
        width=d.viewport_width=float(w); height=d.viewport_height=w==1280?720.f:1080.f;
        for(unsigned dev:{0,1,2}){
            until=GetTickCount64()+1000;
            for(unsigned lang:{0,1,2,4,5,11,99}){
                language=lang;
                const auto l=translated(lang);
                style=dev;labels.clear();draw(nullptr,&d);
                assert(labels.find(l.back)!=std::string::npos && labels.find(l.next)!=std::string::npos && labels.find(l.order)!=std::string::npos);
                style=dev|4;labels.clear();draw(nullptr,&d);
                assert(labels.find(l.shuffle)!=std::string::npos);
            }
            language=5;style=dev; labels.clear(); draw(nullptr,&d);
            assert(labels.find(dev==0?"HOME":dev==1?"RS":"R3")!=std::string::npos);
            assert(labels.find(dev==0?"END":dev==1?"RT":"R2")!=std::string::npos);
            assert(labels.find("ANTERIOR")!=std::string::npos);
            style=dev|12; labels.clear();draw(nullptr,&d);
            assert(labels.find("ANTERIOR")==std::string::npos);
            hide();labels.clear();draw(nullptr,&d);assert(labels.empty());
        }
    }
}
