#pragma once
#include "pilot.hpp"
#include <windows.h>
#include <cstdio>
namespace fruit::pilot {
enum class Action { start, check, remove, prepare, discover };
struct Search {
    unsigned slot{}, count{}, sounds[5]{};
    unsigned station{}, sound{}, first{}, second{};
    unsigned alias{};
    bool segment{};
};
// Same lowercase title label used by the game's "%dS" display lookup.
inline uint32_t title_label(uint32_t id){
    if(id<2 || id>0x7fffffff)return 0;
    char label[16];
    int n=std::snprintf(label,sizeof label,"%us",id);
    uint32_t h=0;
    for(int i=0;i<n;++i){h+=uint8_t(label[i]);h+=h<<10;h^=h>>6;}
    h+=h<<3;h^=h>>11;return h+(h<<15);
}
inline bool match_title(const Engine& e,Ptr station,unsigned key,Ptr item,Search& s){
    if(!item || item<65536)return false;
    const auto count=get<uint32_t>(item,0xbc);
    const Ptr entries=get<Ptr>(item,0xc0);
    if(!count || count>256 || entries<65536 || (entries&3))return false;
    uint32_t requested=0,prev=0,unique=0;
    bool mixed=false;
    for(unsigned i=0;i<count;++i){
        const auto offset=get<uint32_t>(entries,i*8);
        if(offset<prev)return false;
        prev=offset;
        const auto id=get<uint32_t>(entries,i*8+4);
        if(id<2)continue;
        if(unique && unique!=id)mixed=true;
        unique=id;
        const auto label=title_label(id);
        for(unsigned j=0;j<s.count && j<5;++j)if(label && label==s.sounds[j])requested=label;
    }
    if(!requested)return false;
    if(mixed){s.segment=true;return false;}
    const Ptr meta=get<Ptr>(item,0x2f8);
    if(meta<65536 || get<uint32_t>(meta)!=0xAAAAAA0Fu || get<uint32_t>(meta,4)!=0xAAu)return false;
    const auto sound=get<uint32_t>(meta,8);
    if(!sound)return false;
    const auto match=find_in_station_catalog(station,sound,
        [](Ptr a,auto& v){if(a<65536)return false;std::memcpy(&v,reinterpret_cast<void*>(a),sizeof v);return true;},
        [&](uint32_t id,uint32_t type){return e.lookup(id,type);});
    if(!match.complete || match.inferred || match.ambiguous || !match.matches || !match.track_id ||
       get<uint32_t>(meta,12)!=match.first || get<uint32_t>(meta,16)!=match.second)return false;
    s.station=key;s.sound=sound;s.alias=requested;s.first=match.first;s.second=match.second;
    return true;
}
inline void discover(const Engine& e,Ptr mgr,Search& s,bool readTitles=true){
    unsigned wheel=get<uint32_t>(mgr,0x964);
    if(wheel>30 || wheel<10 || s.slot>=wheel || wheel>get<uint32_t>(mgr,0x840))return;
    Ptr station=get<Ptr>(mgr,0x40+8*s.slot);
    if(!station)return;
    Ptr asset=get<Ptr>(station,0x360);
    if(!asset || get<uint8_t>(asset)!=0x10)return;
    unsigned key=get<uint32_t>(asset,8);
    if(!key || key==hash)return;
    for(unsigned i=0;i<s.count && i<5;++i){
        auto m=find_in_station_catalog(station,s.sounds[i],
            [](Ptr a,auto& v){if(a<65536)return false;std::memcpy(&v,reinterpret_cast<void*>(a),sizeof v);return true;},
            [&](uint32_t id,uint32_t type){return e.lookup(id,type);});
        if(m.complete && !m.inferred && !m.ambiguous && m.matches && m.track_id && m.first && m.second){
            s.station=key;s.sound=s.sounds[i];s.alias=s.sound;s.first=m.first;s.second=m.second;return;
        }
    }
    // Loaded tracks are read under the radio lock. Never promote an adjacent
    // asset, a title from a multi-song programme or a guessed station.
    if(!readTitles)return;
    const auto n=get<uint32_t>(station,0x14);
    const auto array=get<Ptr>(station,0x18);
    if(!n || n>256 || array<65536 || (array&7))return;
    for(unsigned i=0;i<n;++i)if(match_title(e,station,key,get<Ptr>(array,8*i),s))return;
}
inline bool registry_writable(Ptr mgr) {
    MEMORY_BASIC_INFORMATION region{};
    if ((mgr&7) || !VirtualQuery(reinterpret_cast<void*>(mgr),&region,sizeof(region)) ||
        region.State!=MEM_COMMIT || (region.Protect&PAGE_GUARD) ||
        !(region.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_WRITECOPY))) return false;
    return mgr+0xF68<=reinterpret_cast<Ptr>(region.BaseAddress)+region.RegionSize;
}
struct Binding {
    Engine engine;
    void (*enter)(Ptr);
    void (*leave)(Ptr);
};
inline bool bind(Ptr base,Binding& b) {
    struct Check { unsigned offset; const char* signature; };
    constexpr Check checks[]={
        {0x4F97130,"ba10000000e93650e0ffcccc"},
        {0x4D9C130,"e91b000000cccccccccccccc"},
        {0x1984410,"41565657534883ec38c5f829"},
        {0x242ECB0,"415741564154565755534881"},
        {0x14D88E0,"41574156565755534883ec38"},
        {0x4DDB100,"4863c1488d1596328702488b"},
        {0x4DD3330,"564883ec304889d6488d5424"},
        {0x4DD3390,"8d420283f803730331c0c30f"},
        {0x4B40,"41574156565755534883ec28"},
        {0x4D9DAB0,"488b01ff4910752a49b80000"},
        // Category layout, sequential flag, random-start flag, wrap and inline IDs.
        {0x0F3D620,"56575348c742303c00000048"},
        {0x0F3D5D3,"4b8d446d008a4487082401eb"},
        {0x1BE0DE2,"418a4486082402d0e8ebb949"},
        {0x245EB9D,"31d2ffc041f7f4488d045248"},
        {0x1D2973F,"438b4cae4c4889dae8e49b0a"}
    };
    constexpr auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
    for (auto [offset,sig]:checks) for (unsigned i=0;i<12;++i)
        if (get<uint8_t>(base,offset+i)!=(digit(sig[i*2])*16+digit(sig[i*2+1]))) return false;
    b.engine.alloc=reinterpret_cast<decltype(Engine::alloc)>(base+checks[0].offset);
    b.engine.release=reinterpret_cast<decltype(Engine::release)>(base+checks[1].offset);
    b.engine.ctor=reinterpret_cast<decltype(Engine::ctor)>(base+checks[2].offset);
    b.engine.init=reinterpret_cast<decltype(Engine::init)>(base+checks[3].offset);
    b.engine.add=reinterpret_cast<decltype(Engine::add)>(base+checks[4].offset);
    b.engine.store=reinterpret_cast<decltype(Engine::store)>(base+checks[5].offset);
    b.engine.reference=reinterpret_cast<decltype(Engine::reference)>(base+checks[6].offset);
    b.engine.resolve=reinterpret_cast<decltype(Engine::resolve)>(base+checks[7].offset);
    b.enter=reinterpret_cast<decltype(b.enter)>(base+checks[8].offset);
    b.leave=reinterpret_cast<decltype(b.leave)>(base+checks[9].offset);
    return true;
}
// VISE event callbacks are dispatched on the script tick. No engine calls from
// module initialization, the overlay, an audio callback or DLL shutdown.
inline Result run(Ptr base,Action action,std::span<const Record> tracks,Published& state,Resolution& diagnostic,const char*& stage,unsigned index=0,Search* search=nullptr) {
    Binding b{};
    Result result=Result::failed;
    __try {
        stage="build signatures";
        if (!base || !bind(base,b)) return Result::failed;
        stage="title lock";
        const Ptr lock=base+0xAAD44E0;
        b.enter(lock);
        __try {
            const Ptr mgr=get<Ptr>(base,0xAB5CDF8);
            stage="radio registry memory";
            if (!mgr) result=Result::waiting;
            else if (!registry_writable(mgr)) result=Result::failed;
            else if (action==Action::discover && search) {
                // Guard the optional title reader separately from normal playback.
                const bool titles=get<uint32_t>(base,0x2462C49)==0x00BC8E8Bu &&
                   get<uint32_t>(base,0x2462C4F)==0xC0968B48u &&
                   get<uint32_t>(base,0xFBBECF)==0xD2448B42u;
                discover(b.engine,mgr,*search,titles);result=Result::ready;
            }
            else if (action==Action::start) result=publish(b.engine,mgr,tracks,state,diagnostic,&stage);
            else if (action==Action::remove) result=state.detach(mgr)?Result::ready:Result::waiting;
            else if (state.present(mgr) && state.tables_ready()) {
                result=action==Action::prepare && !state.prepare(index)?Result::waiting:Result::ready;
            }
            else result=Result::waiting;
        } __finally { b.leave(lock); }
    } __except(EXCEPTION_EXECUTE_HANDLER) { return Result::failed; }
    return result;
}
}
