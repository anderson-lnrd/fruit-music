#include <vise.h>
#include <windows.h>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

static vise_event_fn callback = nullptr;
static void* callback_user = nullptr;
static uintptr_t image_base = 0;
static std::string logs;
static std::string published;
static void VISE_CALL log_line(void*, vise_log_level_t, vise_str_view_t text) { logs.append(text.data, text.len); logs += '\n'; }
static vise_status_t VISE_CALL image(void*, vise_target_image_info_v1* out) {
    out->base_address=image_base; out->image_size=184995840; out->coff_timestamp=0x6AF783D4; return VISE_OK;
}
static vise_status_t VISE_CALL subscribe(void*, vise_str_view_t, vise_event_fn fn, void* user, vise_handle_t* handle) {
    callback=fn; callback_user=user; *handle={1,1}; return VISE_OK;
}
static vise_status_t VISE_CALL unsubscribe(void*, vise_handle_t) { callback=nullptr; return VISE_OK; }
static vise_status_t VISE_CALL emit(void*, vise_str_view_t name, vise_str_view_t payload, uint32_t) {
    if (std::string(name.data,name.len) == "fruit_music.radio.resolved") published.assign(payload.data,payload.len);
    return VISE_OK;
}
template<class T> static void put(uintptr_t address, T value) { std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(value)); }
int main(int argc, char** argv) {
    assert(argc == 2);
    HMODULE module=LoadLibraryA(argv[1]); assert(module);
    auto init=reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(module,"vise_plugin_init"));
    auto shutdown=reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(module,"vise_plugin_shutdown"));
    assert(init && shutdown);
    vise_host_api_v1 host{}; host.size=sizeof(host); host.abi_major=1; host.abi_minor=3;
    host.log=log_line; host.target_image=image; host.subscribe_event=subscribe; host.unsubscribe_event=unsubscribe; host.emit_event=emit;
    vise_plugin_info_v1 info{}; info.size=sizeof(info); assert(init(&host,&info)==VISE_OK && callback);
    image_base=reinterpret_cast<uintptr_t>(VirtualAlloc(nullptr,184995840,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)); assert(image_base);
    const unsigned char anchor[]={0x80,0x3D,0,0,0,0,0x01,0x75,0x27,0x48,0x8D,0x0D,0,0,0,0,0xBA,0x90,0xBD,0x91,0x17};
    std::memcpy(reinterpret_cast<void*>(image_base+0x496AAF),anchor,sizeof(anchor));
    auto alloc=[](size_t n){ auto p=VirtualAlloc(nullptr,n,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE); assert(p); return reinterpret_cast<uintptr_t>(p); };
    const auto radio=alloc(0x1100), station=alloc(0x700), asset=alloc(0x100), arr=alloc(16), track=alloc(0x400), meta=alloc(0x40);
    put(image_base+0x0AB5CDF8,radio); put(radio+0x840,uint32_t{1}); put(radio+0x40,station);
    put(station+0x360,asset); put(asset+8,uint32_t{0x11223344}); put(station+0x14,uint32_t{1}); put(station+0x18,arr);
    put(arr,track); put(track+0x2F8,meta); put(meta,uint32_t{0xAAAAAA0F}); put(meta+8,uint32_t{0xAABBCCDD}); put(meta+12,uint32_t{0x12345678}); put(meta+16,uint32_t{0x12345679});
    const char request[]="\"11223344:AABBCCDD\"";
    callback(callback_user,{"fruit_music.radio.probe",23},{request,sizeof(request)-1});
    assert(logs.find("runtime_tracks=1")!=std::string::npos);
    assert(logs.find("match=0")!=std::string::npos);
    assert(published.find("\"track_id\":2864434397")!=std::string::npos);
    assert(published.find("\"sound_ref\":305419896")!=std::string::npos);
    published.clear(); put(meta,uint32_t{0xAAAAAA01});
    callback(callback_user,{"fruit_music.radio.probe",23},{request,sizeof(request)-1});
    assert(published.empty());
    logs.clear(); put(meta+8,uint32_t{0x00000001});
    callback(callback_user,{"fruit_music.radio.probe",23},{request,sizeof(request)-1});
    assert(logs.find("sound not found")!=std::string::npos);
    put(meta+32,uint32_t{0xAAAAAA0F}); put(meta+36,uint32_t{0xAA});
    put(meta+40,uint32_t{0xAABBCCDD}); put(meta+44,uint32_t{0x12345678}); put(meta+48,uint32_t{0x12345679});
    logs.clear(); published.clear();
    callback(callback_user,{"fruit_music.radio.probe",23},{request,sizeof(request)-1});
    assert(logs.find("adjacent_candidates=1 (unverified)")!=std::string::npos);
    assert(logs.find("refs=12345678,12345679 (unverified)")!=std::string::npos);
    assert(published.empty()); // proximity alone does not establish station ownership
    logs.clear(); put(image_base+0x496AAF,uint8_t{0});
    callback(callback_user,{"fruit_music.radio.probe",23},{request,sizeof(request)-1});
    assert(logs.find("unsupported game build")!=std::string::npos);
    shutdown(&host); assert(!callback); FreeLibrary(module);
    std::puts("probe: match, no-match, fingerprint and cleanup OK");
}
