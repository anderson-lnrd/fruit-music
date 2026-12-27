// Fruit Music native playlist station, Xbox build 1.0.2.1.
#include <vise.h>
#include "station_plan.hpp"
#include <utility>
#include "pilot_game.hpp"
#include "radio_controls.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>

namespace {
const vise_host_api_v1* host=nullptr;
vise_handle_t subscriptions[5]{};
fruit::Plan pending;
fruit::pilot::Published published{};
std::string active_id;
unsigned pending_revision=0,active_revision=0,retries=0;
bool dirty=false;
bool retiring=false;
unsigned retired=0;
bool stopped=false, announced=false;
std::vector<fruit::Playlist> staging;
std::unordered_map<fruit::TrackKey,fruit::Record,fruit::KeyHash> records;
bool receiving=false;
void log(const char* msg) { if (host && host->log) host->log(host->ctx,VISE_LOG_INFO,{msg,std::strlen(msg)}); }
std::string string_payload(vise_str_view_t payload) {
    if (!payload.data || payload.len < 2 || payload.len > 512 || payload.data[0] != '"' || payload.data[payload.len-1] != '"') return {};
    return std::string(payload.data+1,payload.len-2);
}
void VISE_CALL on_begin(void*,vise_str_view_t,vise_str_view_t payload) {
    if (string_payload(payload)!="v1") return;
    staging.clear(); records.clear(); receiving=true;
}
void VISE_CALL on_playlist(void*,vise_str_view_t,vise_str_view_t payload) {
    if (!receiving) return;
    if (staging.size()>=128) { receiving=false; return; }
    const auto text=string_payload(payload);
    const auto colon=text.find(':');
    const auto id=text.substr(0,colon);
    if (id.empty() || id.size()>64 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos) { receiving=false; return; }
    std::string name;
    if (colon!=std::string::npos) {
        const auto hex=text.substr(colon+1);
        if (hex.size()>384 || hex.size()%2 || hex.find_first_not_of("0123456789ABCDEF")!=std::string::npos) { receiving=false; return; }
        for (size_t i=0;i<hex.size();i+=2) {
            const auto digit=[](char c)->unsigned { return c<='9' ? unsigned(c-'0') : unsigned(c-'A'+10); };
            const char ch=static_cast<char>((digit(hex[i])<<4)|digit(hex[i+1]));
            if (!ch) { receiving=false; return; }
            name+=ch;
        }
    }
    staging.push_back({id,name,{}});
}
void VISE_CALL on_track(void*,vise_str_view_t,vise_str_view_t payload) {
    if (!receiving) return;
    if (staging.empty()) { receiving=false; return; }
    const auto text=string_payload(payload);
    if (text.size()!=35 || text[8]!=':' || text[17]!=':' || text[26]!=':' ||
        text.find_first_not_of("0123456789abcdefABCDEF:")!=std::string::npos) { receiving=false; return; }
    unsigned int station=0,sound=0,first=0,second=0; char tail=0;
    if (std::sscanf(text.c_str(),"%8x:%8x:%8x:%8x%c",&station,&sound,&first,&second,&tail)!=4 || staging.back().tracks.size()>=1000) { receiving=false; return; }
    fruit::TrackKey key{station,sound};
    staging.back().tracks.push_back(key);
    if (station && sound && first && second) records[key]={key,first,second};
}
void VISE_CALL on_end(void*,vise_str_view_t,vise_str_view_t payload) {
    if (!receiving) return;
    receiving=false;
    const auto end=string_payload(payload);
    unsigned revision=0;
    char tail=0;
    if (end!="v1" && (std::sscanf(end.c_str(),"v1:%u%c",&revision,&tail)!=1 || !revision)) return;
    pending={}; dirty=false; retries=0;
    bool chosen=false;
    for (const auto& playlist:staging) {
        auto plan=fruit::build_plan(playlist,records);
        char message[192];
        std::snprintf(message,sizeof(message),"Fruit station planner: %s total=%zu unresolved=%zu records=%s name_bytes=%zu",
            playlist.id.c_str(),playlist.tracks.size(),plan.unresolved.size(),fruit::ready(plan)?"prepared":"pending",plan.name.size());
        log(message);
        if (chosen || playlist.tracks.empty()) continue;
        if (fruit::ready(plan)) {
            chosen=true;
            pending=std::move(plan); pending_revision=revision; dirty=true;
        } else log("Fruit playlist: incomplete snapshot");
    }
    // Playlist IDs share one wheel slot. publish() validates the new sequence
    // and atomically swaps the show, including while the station is selected.
    retiring=published.station && !chosen;
    if(published.station && (retiring || active_id!=pending.id)) {
        radio_ui::hide();active_revision=0;
    }
}
void VISE_CALL on_pilot(void*,vise_str_view_t,vise_str_view_t payload) {
    using namespace fruit::pilot;
    const auto command=string_payload(payload);
    if (!host || !host->target_image || !host->emit_event) return;
    if(command=="hide"){radio_ui::hide();return;}
    if(command.starts_with("language:")){
        unsigned lang=0; char tail=0;
        if(std::sscanf(command.c_str(),"language:%u%c",&lang,&tail)==1)radio_ui::language=lang;
        return;
    }
    if (command=="remove" && !published.station) return;
    if (stopped && command!="remove") return;
    bool finding=command.starts_with("find:");
    if (!finding && !published.station && (receiving || !dirty)) return;
    vise_target_image_info_v1 image{};
    image.size=sizeof(image);
    if (host->target_image(host->ctx,&image)!=VISE_OK) return;
    if (image.image_size!=184995840 || image.coff_timestamp!=0x6AF783D4 || !image.base_address) {
        stopped=true; log("Fruit pilot: unsupported build"); return;
    }
    if(finding){
        Search query{};
        unsigned token=0;
        if(std::sscanf(command.c_str(),"find:%u:%u",&token,&query.slot)!=2 || query.slot>=30)return;
        auto ids=command.substr(command.rfind(':')+1);
        if(ids.empty() || ids.size()>40 || ids.size()%8 || ids.find_first_not_of("0123456789ABCDEF")!=std::string::npos)return;
        for(size_t i=0;i<ids.size();i+=8)std::sscanf(ids.c_str()+i,"%8x",&query.sounds[query.count++]);
        Resolution diag{};const char* where="catalog search";
        const auto state=run(image.base_address,Action::discover,{},published,diag,where,0,&query);
        if(state==Result::ready && (query.sound || query.segment)){
            constexpr char event[]="fruit_music.found";char json[240];
            int n=std::snprintf(json,sizeof(json),"{\"token\":%u,\"alias\":%u,\"station_id\":%u,\"track_id\":%u,\"sound_ref\":%u,\"sound_ref_2\":%u,\"segment\":%u}",token,query.alias,query.station,query.sound,query.first,query.second,unsigned(query.segment));
            host->emit_event(host->ctx,{event,sizeof(event)-1},{json,size_t(n)},VISE_EVENT_EMIT_NONE);
        }else if(state==Result::failed && !query.slot)log("Fruit catalog: title table check failed");
        return;
    }
    if(command!="tick" && command!="remove"){
        unsigned rev=0,index=0,manual=0,request=0;
        char junk=0;
        if(!published.station || !published.sequence.count || !active_revision)return;
        if(std::sscanf(command.c_str(),"frame:%u:%u%c",&rev,&index,&junk)==2 && rev==active_revision){
            if(published.sequence.count<2)return;
            auto button=radio_ui::poll(image.base_address,published,index);
            if(button){
                constexpr char event[]="fruit_music.control";
                char json[96];
                int len=std::snprintf(json,sizeof(json),"{\"revision\":%u,\"button\":%u,\"device\":%u,\"at\":%llu}",rev,button,radio_ui::device,GetTickCount64());
                log(json);
                host->emit_event(host->ctx,{event,sizeof(event)-1},{json,size_t(len)},VISE_EVENT_EMIT_NONE);
            }
        } else if(std::sscanf(command.c_str(),"queue:%u:%u:%u:%u%c",&rev,&index,&manual,&request,&junk)==4 && request &&
                  rev==active_revision && index && index<=published.sequence.count && manual<=1){
            Resolution diag{};
            const char* where="prepare";
            if(run(image.base_address,Action::prepare,{},published,diag,where,index-1)!=Result::ready){
                log("Fruit queue: station changed, request rejected");return;
            }
            char msg[128];
            std::snprintf(msg,sizeof(msg),"Fruit queue: prepared index=%u object=%08X skip=%u request=%u at=%llu",index,published.sequence.ids[index-1],manual,request,GetTickCount64());
            log(msg);
            constexpr char event[]="fruit_music.prepared";
            int len=std::snprintf(msg,sizeof(msg),"{\"revision\":%u,\"index\":%u,\"skip\":%u,\"request\":%u}",rev,index,manual,request);
            host->emit_event(host->ctx,{event,sizeof(event)-1},{msg,size_t(len)},VISE_EVENT_EMIT_NONE);
        }
        return;
    }
    const auto action=(command=="remove" || retiring)?Action::remove:dirty && !receiving?Action::start:Action::check;
    const char* stage="initialization";
    Resolution diagnostic{};
    const auto result=run(image.base_address,action,pending.tracks,published,diagnostic,stage);
    char line[240];
    if (action==Action::remove) {
        stopped=command=="remove";
        if (result==Result::ready) {
            log("Fruit pilot: wheel restored"); published={};active_id.clear();active_revision=0;retiring=false;
            constexpr char event[]="fruit_music.detached";
            host->emit_event(host->ctx,{event,sizeof(event)-1},{"true",4},VISE_EVENT_EMIT_NONE);
            if(++retired>=128){stopped=true;log("Fruit pilot: session allocation limit");}
        } else if(!announced){log("Fruit pilot: waiting for safe removal");announced=true;}
        return;
    }
    if (result==Result::failed || result==Result::collision) {
        stopped=true;
        std::snprintf(line,sizeof(line),"Fruit pilot: suspended at %s",result==Result::collision?"station or UI collision":stage);
        log(line);
        return;
    }
    if (result==Result::waiting) {
        if (!announced) log(published.station?"Fruit pilot: station or tables changed, no duplicate insertion":"Fruit pilot: waiting for radio registry");
        announced=true; return;
    }
    if (result==Result::rejected) {
        const auto& m=diagnostic.match;
        const auto& key=pending.tracks[diagnostic.index].key;
        if (!retries || retries==4) {
            std::snprintf(line,sizeof(line),"Fruit playlist: blocked index=%zu source=%08X sound=%08X matches=%u complete=%d ambiguous=%d inferred=%d list_fail=%u track_fail=%u",
                diagnostic.index+1,key.station,key.sound,m.matches,m.complete,m.ambiguous,m.inferred,m.list_failures,m.track_failures);
            log(line);
        }
        if (++retries>=5) {
            dirty=false; retiring=published.station!=0;
            constexpr char event[]="fruit_music.unavailable";
            int n=std::snprintf(line,sizeof(line),"{\"revision\":%u}",pending_revision);
            host->emit_event(host->ctx,{event,sizeof(event)-1},{line,size_t(n)},VISE_EVENT_EMIT_NONE);
        }
        return;
    }
    if (action==Action::start) {
        dirty=false;
        active_id=pending.id; active_revision=pending_revision;
        std::snprintf(line,sizeof(line),"Fruit playlist: registered station=%08X slot=%u id=%s tracks=%u sequential=1 updates=%u",
            fruit::pilot::hash,published.wheel,active_id.c_str(),published.sequence.count,published.updates);
        log(line);
        for (size_t i=0;i<pending.tracks.size();++i) {
            const auto& key=pending.tracks[i].key;
            std::snprintf(line,sizeof(line),"Fruit playlist: index=%zu source=%08X sound=%08X track_id=%08X",
                i+1,key.station,key.sound,published.sequence.ids[i]);
            log(line);
        }
    }
    announced=false;
    constexpr char name[]="fruit_music.pilot.ready";
    const int n=std::snprintf(line,sizeof(line),"{\"station\":%u,\"id\":\"%s\",\"revision\":%u,\"count\":%u}",
        fruit::pilot::hash,active_id.c_str(),active_revision,published.sequence.count);
    host->emit_event(host->ctx,{name,sizeof(name)-1},{line,static_cast<size_t>(n)},VISE_EVENT_EMIT_NONE);
}
}
extern "C" VISE_PLUGIN_EXPORT vise_status_t VISE_CALL vise_plugin_init(const vise_host_api_v1* api,vise_plugin_info_v1* info) {
    if (!api || !info || api->abi_major!=1 || api->abi_minor<3 ||
        api->size < offsetof(vise_host_api_v1,emit_event)+sizeof(api->emit_event) ||
        !api->subscribe_event || !api->unsubscribe_event || !api->log) return VISE_ERR_NOT_SUPPORTED;
    info->size=sizeof(*info); info->abi_major=1; info->abi_minor=3;
    info->name={"Fruit Station Planner",21}; info->version={"0.7.1",5}; info->author={"Fruit Music",11};
    host=api;
    const char* names[]={"fruit_music.plan.begin","fruit_music.plan.playlist","fruit_music.plan.track","fruit_music.plan.end","fruit_music.pilot"};
    vise_event_fn fns[]={on_begin,on_playlist,on_track,on_end,on_pilot};
    for (size_t i=0;i<5;++i) {
        const auto rc=api->subscribe_event(api->ctx,{names[i],std::strlen(names[i])},fns[i],nullptr,&subscriptions[i]);
        if (rc!=VISE_OK) {
            for(size_t j=0;j<i;++j) api->unsubscribe_event(api->ctx,subscriptions[j]);
            host=nullptr; return rc;
        }
    }
    if(api->abi_minor>=4 && api->size>=offsetof(vise_host_api_v1,unregister_hud)+sizeof(void*) &&
       api->register_hud && api->unregister_hud &&
       api->register_hud(api->ctx,radio_ui::draw,nullptr,&radio_ui::handle)==VISE_OK)
        log("Fruit controls: HUD registered");
    else log("Fruit controls: HUD unavailable");
    if(api->target_image)radio_ui::start();
    log("Fruit station planner: 0.7.1 catalog titles enabled");
    return VISE_OK;
}
extern "C" VISE_PLUGIN_EXPORT void VISE_CALL vise_plugin_shutdown(const vise_host_api_v1* api) {
    radio_ui::hide();
    fm::ds_pad_stop();
    if(host && host==api && radio_ui::handle.id)api->unregister_hud(api->ctx,radio_ui::handle);
    radio_ui::handle={};
    if (host && api==host) for (auto& s:subscriptions) { if(s.id) host->unsubscribe_event(host->ctx,s); s={}; }
    staging.clear(); records.clear(); pending={}; receiving=false; host=nullptr;
    published={}; active_id.clear(); pending_revision=active_revision=retries=0;
    dirty=false; stopped=false; announced=false;
    retiring=false;retired=0;
}
