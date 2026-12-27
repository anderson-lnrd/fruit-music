#pragma once
#include <Xinput.h>
#include <algorithm>
#include "ds_pad.hpp"
#include <atomic>
#include <vise.h>
#include "pilot.hpp"

// HUD component layout adapted from VODKA Custom Radio wheel_probe.cpp (GPL-3.0).
namespace radio_ui {
using namespace fruit::pilot;
inline vise_handle_t handle{};
inline std::atomic<ULONGLONG> until{};
inline std::atomic<unsigned> style{};
inline std::atomic<unsigned> language{};
struct Labels { const char *back,*next,*shuffle,*order; };
inline Labels translated(unsigned id){
    switch(id){
        case 5:return {"ANTERIOR","PR\xC3\x93XIMA","ALEAT\xC3\x93RIO","SEQUENCIAL"};
        case 1:return {"PR\xC3\x89""C\xC3\x89""DENT","SUIVANT","AL\xC3\x89""ATOIRE","DANS L'ORDRE"};
        case 2:return {"ZUR\xC3\x9C""CK","WEITER","ZUFALL","REIHENFOLGE"};
        case 4:case 11:return {"ANTERIOR","SIGUIENTE","ALEATORIO","EN ORDEN"};
        default:return {"PREVIOUS","NEXT","SHUFFLE","IN ORDER"};
    }
}
inline unsigned previous=0;
inline bool armed=false;
inline unsigned device=0;
inline std::atomic<unsigned> pulse{};
inline std::atomic<ULONGLONG> flash{};
inline int keys[]={VK_HOME,VK_END,VK_INSERT};
constexpr int triggerL=65536,triggerR=131072;
inline int masks[]={triggerL,triggerR,XINPUT_GAMEPAD_RIGHT_THUMB};
inline std::atomic<int> offset{};
inline void start(){
    HMODULE mod{};
    wchar_t file[MAX_PATH]{};
    if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&start),&mod) && GetModuleFileNameW(mod,file,MAX_PATH)<MAX_PATH){
        std::wstring path=std::wstring(file)+L".ini";
        auto option=[&](auto name,int fallback){return int(GetPrivateProfileIntW(L"Controls",name,fallback,path.c_str()));};
        offset=std::clamp(option(L"OffsetY",0),-50,300);
        const wchar_t* names[]={L"Previous",L"Next",L"Mode"};
        for(int i=0;i<3;++i){
            auto k=option((std::wstring(L"Key")+names[i]).c_str(),keys[i]);
            auto m=option((std::wstring(L"Pad")+names[i]).c_str(),masks[i]);
            if(k>0 && k<255)keys[i]=k;
            if(m>0 && m<=triggerR && !(m&(m-1)))masks[i]=m;
        }
    }
    fm::ds_pad_start(nullptr);
}
inline unsigned actions(unsigned b){
    return ((b&masks[0])?1u:0u)|((b&masks[1])?2u:0u)|((b&masks[2])?4u:0u);
}
// Ignore a trigger already held for driving when opening the wheel.
// Require a deliberate pull, with a separate release threshold.
inline unsigned analog(unsigned old,unsigned left,unsigned right){
    return (left>=((old&triggerL)?58u:160u)?triggerL:0u) |
           (right>=((old&triggerR)?58u:160u)?triggerR:0u);
}
inline bool component(Ptr base,uint32_t name) {
        const auto hud=get<Ptr>(base,0x999ABD8);
        if(!hud)return false;
        const auto items=get<Ptr>(hud,0x20);
        unsigned lo=0,hi=get<uint16_t>(hud,0x28);
        if(!items||hi>4096)return false;
        while(lo<hi){
            unsigned mid=(lo+hi)/2;
            auto entry=items+16*mid;
            auto key=get<uint32_t>(entry);
            if(key<name){lo=mid+1;continue;}
            if(key>name){hi=mid;continue;}
            auto obj=get<Ptr>(entry,8);
            return obj && get<Ptr>(get<Ptr>(obj),0x28)==base+0x4DF8430 &&
                get<uint8_t>(obj,0x3A)==2 && !get<uint16_t>(obj,0x38) &&
                (get<uint32_t>(obj,0x34)&3)!=1 && items==get<Ptr>(hud,0x20);
        }
    return false;
}
inline bool visible(Ptr base, const Published& p) {
    __try {
        const auto mgr=get<Ptr>(base,0xAB5CDF8);
        if(!mgr || mgr!=p.manager || !p.station || get<Ptr>(mgr,0xF60)!=p.station ||
           get<Ptr>(p.station,0x360)!=p.asset || get<uint32_t>(p.asset,8)!=fruit::pilot::hash)return false;
        return component(base,0x2C790E9C) && !component(base,0x01C46AD2);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
inline void hide(){until=0;armed=false;}
inline unsigned poll(Ptr base,const Published& p,unsigned flags) {
    DWORD pid=0;
    GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    auto now=GetTickCount64();
    if(pid!=GetCurrentProcessId() || !visible(base,p)){hide();return 0;}
    if(now>until.load())armed=false;
    unsigned kb=0,xb=0,xl=0,xr=0;
    for(int i=0;i<3;++i)if(GetAsyncKeyState(keys[i])&0x8000)kb|=1u<<i;
    // Disconnected XInput slots can block. Probe them once per second.
    static ULONGLONG probe[4]{};
    for(unsigned i=0;i<4;++i){
        if(now<probe[i])continue;
        XINPUT_STATE state{};
        if(XInputGetState(i,&state)==ERROR_SUCCESS){
            xb|=state.Gamepad.wButtons;
            xl=std::max(xl,unsigned(state.Gamepad.bLeftTrigger));
            xr=std::max(xr,unsigned(state.Gamepad.bRightTrigger));
        }
        else probe[i]=now+1000;
    }
    uint16_t sony=0;uint8_t lt=0,rt=0;
    fm::ds_pad_state(&sony,&lt,&rt);
    static unsigned xt=0,st=0;
    xt=analog(armed?xt:0,xl,xr);st=analog(armed?st:0,lt,rt);
    auto ps=actions(sony|st),xs=actions(xb|xt);
    if(kb || (GetAsyncKeyState('Q')&0x8000))device=0;
    else if(ps || (sony&XINPUT_GAMEPAD_DPAD_LEFT))device=2;
    else if(xs || (xb&XINPUT_GAMEPAD_DPAD_LEFT))device=1;
    style=device|(flags<<2);
    until=now+155;
    const unsigned down=kb|ps|xs;
    const auto edge=armed?(down&~previous):0;
    previous=down;armed=true;
    if((edge!=1 && edge!=2 && edge!=4) || (edge==1 && (flags&2)))return 0;
    // A DualSense can also appear as a virtual Xbox controller.
    static unsigned last=0;static ULONGLONG at=0;
    if(last==edge && now-at<95)return 0;
    last=edge;at=now;pulse=edge;flash=now+160;
    return edge;
}
inline const char* padName(int m,bool ps){
    switch(m){
        case triggerL:return ps?"L2":"LT";case triggerR:return ps?"R2":"RT";
        case 1:return "UP";case 2:return "DN";case 4:return "LEFT";case 8:return "RIGHT";
        case 16:return ps?"OPT":"MENU";case 32:return ps?"SHARE":"VIEW";
        case 64:return ps?"L3":"LS";case 128:return ps?"R3":"RS";
        case 256:return ps?"L1":"LB";case 512:return ps?"R1":"RB";
        case 4096:return ps?"X":"A";case 8192:return ps?"O":"B";
        case 16384:return ps?"SQ":"X";case 32768:return ps?"TR":"Y";
        default:return "?";
    }
}
inline void VISE_CALL draw(void*,const vise_draw_api_v1* d){
    const auto now=GetTickCount64();
    if(!d || now>=until.load() || !d->draw_text || !d->draw_rect)return;
    unsigned mode=style.load(),dev=mode&3;
    float h=d->viewport_height,w=d->viewport_width;
    float s=std::min(w/1920.f,h/1080.f);
    if(s<=0 || w<480 || h<320)return;
    // Below the reference progress row, relative to the top safe area.
    float y=std::max(h*.32f,h*.05f+320*s)+offset.load()*s;
    auto text=[&](float x,float yy,const char* label,float color,int align,float size){
        vise_str_view_t str{label,std::strlen(label)};
        if(d->size>=offsetof(vise_draw_api_v1,measure_text_px) && d->draw_text_px)
            d->draw_text_px(d->ctx,x,yy-size*s*.53f,str,size*s,VISE_TEXT_WEIGHT_BOLD,color,color,color,1,align);
        else d->draw_text(d->ctx,x,yy-size*s*.53f,str,s,color,color,color,1,align);
    };
    const auto words=translated(language.load());
    const char* labels[]={words.back,words.next,mode&4?words.shuffle:words.order};
    bool noBack=mode&8;
    for(int i=noBack?1:0;i<3;++i){
        float x=w*.5f+(i*192-(noBack?256:350))*s;
        bool hit=now<flash.load() && pulse.load()==(1u<<i);
        float kw=(dev?28:56)*s;
        char name[24]{};
        const char* key=padName(masks[i],dev==2);
        if(!dev){
            if(keys[i]==VK_HOME)key="HOME";
            else if(keys[i]==VK_END)key="END";
            else if(keys[i]==VK_INSERT)key="INS";
            else if(GetKeyNameTextA(MapVirtualKeyA(keys[i],MAPVK_VK_TO_VSC)<<16,name,23)>0){name[5]=0;key=name;}
            else key="?";
        }
        d->draw_rect(d->ctx,x-kw/2-s,y-14*s,kw+2*s,29*s,0,0,0,.65f,dev?15*s:5*s);
        d->draw_rect(d->ctx,x-kw/2,y-13*s,kw,26*s,1,hit?.24f:1,hit?.39f:1,1,dev?14*s:4*s);
        if(dev && masks[i]<=2 && d->draw_line){
            float sign=masks[i]==1?-1.f:1.f;
            for(int side:{-1,1})d->draw_line(d->ctx,x+side*6*s,y-sign*2*s,x,y+sign*4*s,.05f,.05f,.05f,1,3*s);
        }else text(x,y,key,.045f,1,dev?14:16);
        x+=kw/2+9*s;
        for(int dx:{-1,1})for(int dy:{-1,1})text(x+dx*s,y+dy*s,labels[i],.03f,0,18);
        text(x,y,labels[i],1,0,18);
    }
}
}
