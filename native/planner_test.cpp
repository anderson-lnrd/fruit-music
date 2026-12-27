#include <vise.h>
#include <windows.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
static std::unordered_map<std::string,vise_event_fn> callbacks;
static std::string logs;
static vise_hud_fn draw=nullptr;
static vise_status_t VISE_CALL hud(void*,vise_hud_fn fn,void*,vise_handle_t* h){
    draw=fn; *h={10,1}; return VISE_OK;
}
static vise_status_t VISE_CALL unhook(void*,vise_handle_t h){
    assert(h.id==10); draw=nullptr; return VISE_OK;
}
static void VISE_CALL log_line(void*,vise_log_level_t,vise_str_view_t msg) { logs.append(msg.data,msg.len); logs+='\n'; }
static vise_status_t VISE_CALL subscribe(void*,vise_str_view_t name,vise_event_fn fn,void*,vise_handle_t* handle) {
    callbacks[std::string(name.data,name.len)]=fn; *handle={static_cast<uint32_t>(callbacks.size()),1}; return VISE_OK;
}
static vise_status_t VISE_CALL unsubscribe(void*,vise_handle_t) { return VISE_OK; }
static void emit(const char* name,const char* json) {
    auto it=callbacks.find(name); assert(it!=callbacks.end());
    it->second(nullptr,{name,std::strlen(name)},{json,std::strlen(json)});
}
int main(int argc,char** argv) {
    assert(argc==2);
    auto module=LoadLibraryA(argv[1]); assert(module);
    auto init=reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(module,"vise_plugin_init"));
    auto stop=reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(module,"vise_plugin_shutdown")); assert(init&&stop);
    vise_host_api_v1 host{}; host.size=sizeof(host); host.abi_major=1; host.abi_minor=3;
    host.log=log_line; host.subscribe_event=subscribe; host.unsubscribe_event=unsubscribe;
    vise_plugin_info_v1 info{}; info.size=sizeof(info); assert(init(&host,&info)==VISE_OK);
    emit("fruit_music.plan.begin","\"v1\""); emit("fruit_music.plan.playlist","\"fruit-abc-1\"");
    emit("fruit_music.plan.track","\"00000001:00000002:00000003:00000004\"");
    emit("fruit_music.plan.track","\"00000005:00000006:00000000:00000000\"");
    emit("fruit_music.plan.end","\"v1\"");
    assert(logs.find("total=2 unresolved=1 records=pending")!=std::string::npos);
    logs.clear(); emit("fruit_music.plan.begin","\"v1\""); emit("fruit_music.plan.playlist","\"fruit-abc-1:4D696E6861204D7573696361\"");
    emit("fruit_music.plan.track","\"00000001:00000002:00000003:00000004\"");
    emit("fruit_music.plan.track","\"00000005:00000006:00000007:00000008\"");
    emit("fruit_music.plan.end","\"v1\""); assert(logs.find("total=2 unresolved=0 records=prepared")!=std::string::npos);
    assert(logs.find("name_bytes=12")!=std::string::npos);
    logs.clear(); emit("fruit_music.plan.begin","\"v1\""); emit("fruit_music.plan.playlist","\"fruit-abc-1:1Z\"");
    emit("fruit_music.plan.end","\"v1\""); assert(logs.empty());
    logs.clear(); emit("fruit_music.plan.begin","\"v1\""); emit("fruit_music.plan.playlist","\"BAD/ID\"");
    emit("fruit_music.plan.end","\"v1\""); assert(logs.empty());
    stop(&host);
    host.abi_minor=4;host.register_hud=hud;host.unregister_hud=unhook;
    assert(init(&host,&info)==VISE_OK && draw);
    vise_draw_api_v1 d{}; d.size=sizeof d;
    draw(nullptr,&d);
    stop(&host);assert(!draw);
    FreeLibrary(module); std::puts("live planner: partial, ready, invalid input and HUD registration OK");
}
