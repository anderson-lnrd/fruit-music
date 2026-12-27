// Diagnostic for Fruit Music on GTA VI Xbox 1.0.2.1 / VISE.
// Reads memory and calls the game's record lookup; no hooks, direct game
// writes, radio control or audio file access.
#include <vise.h>
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "station_catalog.hpp"
#include "game_record_id.hpp"

namespace {
const vise_host_api_v1* host = nullptr;
vise_handle_t subscription{};

void log(const char* message) {
    if (host && host->log) host->log(host->ctx, VISE_LOG_INFO, {message, std::strlen(message)});
}

bool read_bytes(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000 || address > 0x00007fffffffffffULL || size > 4096 || address + size < address) return false;
    __try { std::memcpy(out, reinterpret_cast<const void*>(address), size); return true; }
    __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template<class T> bool read_value(uintptr_t address, T& value) { return read_bytes(address, &value, sizeof(value)); }

uintptr_t game_store(uintptr_t address, unsigned index) {
    __try { return reinterpret_cast<uintptr_t>(reinterpret_cast<void*(__fastcall*)(int)>(address)(index)); }
    __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
uintptr_t game_record_by_ref(uintptr_t base, uintptr_t store, uint32_t id, uint32_t* observed=nullptr) {
    __try {
        uint32_t ref=0xffffffffu;
        reinterpret_cast<void(__fastcall*)(uint32_t,uint32_t*)>(base+0x4DD3330)(id,&ref);
        if (observed) *observed=ref;
        if (ref+2u<3u) return 0;
        return reinterpret_cast<uintptr_t>(reinterpret_cast<void*(__fastcall*)(void*,uint32_t)>(base+0x4DD3390)(reinterpret_cast<void*>(store),ref));
    } __except(EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// A small, bounded trace of the exact catalogue lookup path.  The runtime
// track array is often only a currently-loaded window, so a miss there must
// be distinguished from a failure to resolve a show-owned track record.
// This remains diagnostic-only: it neither retains pointers nor changes game
// memory.
void inspect_catalog_lookups(uintptr_t base, uintptr_t station, uint32_t station_hash) {
    static uint32_t inspected[8]{};
    static unsigned inspected_count=0;
    for (unsigned i=0;i<inspected_count;++i) if (inspected[i]==station_hash) return;
    if (inspected_count>=8) return;
    inspected[inspected_count++]=station_hash;
    uintptr_t buckets=0; uint32_t bucket_count=0;
    if (!read_value(station+0x3B8,buckets) || !read_value(station+0x3C0,bucket_count) ||
        !buckets || !bucket_count || bucket_count>128) return;
    uintptr_t stores[10]{};
    unsigned nodes=0, samples=0;
    for (uint32_t b=0;b<bucket_count && nodes<128 && samples<8;++b) {
        uintptr_t node=0; if (!read_value(buckets+8ull*b,node)) continue;
        while (node && nodes++<128 && samples<8) {
            uintptr_t value=0,next=0,entries=0; uint32_t count=0;
            if (!read_value(node+8,value) || !read_value(node+0x10,next)) break;
            if (fruit::show_entries(value,count,entries,[](uintptr_t p,auto& v){return read_value(p,v);}) && entries) {
                for (uint32_t i=0;i<count && samples<8;++i) {
                    uintptr_t show=0, ids=0; uint32_t head=0,list_id=0,n=0;
                    if (!read_value(entries+16ull*i,show) || !show || !read_value(show,head) || (head&0xffu)!=0x11u ||
                        !read_value(show+0x44,list_id)) continue;
                    if (list_id==0xffffffffu) {
                        if (!read_value(show+0x48,n) || n>1000) continue;
                        ids=show+0x4c;
                    } else {
                        unsigned list_index=0;
                        if (!fruit::record_store_index(list_id,list_index)) continue;
                        if (!stores[list_index]) stores[list_index]=game_store(base+0x4DDB100,list_index);
                        const auto list=stores[list_index] ? game_record_by_ref(base,stores[list_index],list_id) : uintptr_t{0};
                        uint32_t list_head=0, marker=0;
                        if (!list || !read_value(list,list_head) || !read_value(list+4,marker) ||
                            list_head!=0xAAAAAA02u || marker!=0xAAu || !read_value(list+8,n) || n>1000) continue;
                        ids=list+12;
                    }
                    for (uint32_t j=0;j<n && samples<8;++j) {
                        uint32_t id=0, ref=0xffffffffu, record_head=0;
                        if (!read_value(ids+4ull*j,id) || !id) continue;
                        unsigned index=0; uintptr_t record=0;
                        const bool valid_index=fruit::record_store_index(id,index);
                        if (valid_index) {
                            if (!stores[index]) stores[index]=game_store(base+0x4DDB100,index);
                            if (stores[index]) record=game_record_by_ref(base,stores[index],id,&ref);
                            if (record) read_value(record,record_head);
                        }
                        char line[256];
                        std::snprintf(line,sizeof(line),"Fruit probe: lookup station=%08X list=%08X track=%08X store=%u ref=%08X record=%s head=%08X",
                            station_hash,list_id,id,valid_index?index:99u,ref,record?"yes":"no",record_head);
                        log(line); ++samples;
                    }
                }
            }
            node=next;
        }
    }
}
// Log a bounded sample of original show headers once per source station.
// This does not persist or interpret the contents as audio.
void inspect_shows(uintptr_t station, uint32_t station_hash) {
    static uint32_t inspected[8]{};
    static unsigned inspected_count=0;
    for (unsigned i=0;i<inspected_count;++i) if (inspected[i]==station_hash) return;
    if (inspected_count>=8) return;
    inspected[inspected_count++]=station_hash;
    uintptr_t buckets=0; uint32_t count=0;
    if (!read_value(station+0x3B8,buckets) || !read_value(station+0x3C0,count) || !buckets || !count || count>128) return;
    unsigned nodes=0,shown=0;
    for (uint32_t b=0;b<count && nodes<128 && shown<32;++b) {
        uintptr_t node=0; if (!read_value(buckets+8ull*b,node)) continue;
        while (node && nodes++<128 && shown<32) {
            uintptr_t value=0,next=0,entries=0; uint32_t n=0,key=0;
            if (!read_value(node,key) || !read_value(node+8,value) || !read_value(node+0x10,next)) break;
            if (fruit::show_entries(value,n,entries,[](uintptr_t p,auto& v){return read_value(p,v);}) && entries) {
                for (uint32_t i=0;i<n && shown<32;++i) {
                    uintptr_t show=0; uint32_t words[20]{};
                    if (!read_value(entries+16ull*i,show) || !show || !read_bytes(show,words,sizeof(words)) || (words[0]&0xffu)!=0x11u) continue;
                    char line[512];
                    std::snprintf(line,sizeof(line),"Fruit probe: show station=%08X category=%08X words=%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X",
                        station_hash,key,words[0],words[1],words[2],words[3],words[4],words[5],words[6],words[7],words[8],words[9],
                        words[10],words[11],words[12],words[13],words[14],words[15],words[16],words[17],words[18],words[19]);
                    log(line); ++shown;
                }
            }
            node=next;
        }
    }
}
bool catalog_functions_match(uintptr_t base) {
    constexpr uint8_t store_head[]={0x48,0x63,0xC1,0x48,0x8D,0x15,0x96,0x32,0x87,0x02,0x48,0x8B};
    constexpr uint8_t id_ref_head[]={0x56,0x48,0x83,0xEC,0x30,0x48,0x89,0xD6,0x48,0x8D,0x54,0x24};
    constexpr uint8_t ref_record_head[]={0x8D,0x42,0x02,0x83,0xF8,0x03,0x73,0x03,0x31,0xC0,0xC3,0x0F};
    uint8_t a[12]{},c[12]{},d[12]{};
    return read_bytes(base+0x4DDB100,a,sizeof(a)) &&
        read_bytes(base+0x4DD3330,c,sizeof(c)) && read_bytes(base+0x4DD3390,d,sizeof(d)) &&
        !std::memcmp(a,store_head,sizeof(a)) &&
        !std::memcmp(c,id_ref_head,sizeof(c)) && !std::memcmp(d,ref_record_head,sizeof(d));
}

void publish(uint32_t station, uint32_t sound, uint32_t first, uint32_t second) {
    char result[240];
    const int length=std::snprintf(result,sizeof(result),
        "{\"version\":1,\"build\":\"1.0.2.1\",\"station_id\":%u,\"track_id\":%u,\"sound_ref\":%u,\"sound_ref_2\":%u}",
        station,sound,first,second);
    constexpr char event[]="fruit_music.radio.resolved";
    if (length > 0 && static_cast<size_t>(length) < sizeof(result))
        host->emit_event(host->ctx,{event,sizeof(event)-1},{result,static_cast<size_t>(length)},VISE_EVENT_EMIT_NONE);
}

bool fingerprint(uintptr_t base) {
    constexpr unsigned char expected[] = {0x80,0x3D,0,0,0,0,0x01,0x75,0x27,0x48,0x8D,0x0D,0,0,0,0,0xBA,0x90,0xBD,0x91,0x17};
    constexpr char mask[] = "xx????xxxxxx????xxxxx";
    unsigned char bytes[sizeof(expected)]{};
    if (!read_bytes(base + 0x496AAF, bytes, sizeof(bytes))) return false;
    for (size_t i=0; i<sizeof(bytes); ++i) {
        if (i == 7 && (bytes[i] == 0x75 || bytes[i] == 0xEB)) continue;
        if (mask[i] == 'x' && bytes[i] != expected[i]) return false;
    }
    return true;
}

void VISE_CALL probe(void*, vise_str_view_t, vise_str_view_t payload) {
    if (!host || !host->target_image || !payload.data || payload.len > 40) return;
    char text[41]{};
    std::memcpy(text, payload.data, payload.len);
    unsigned int wanted_station=0, wanted_sound=0;
    if (std::sscanf(text, "\"%8x:%8x\"", &wanted_station, &wanted_sound) != 2 || !wanted_station || !wanted_sound) return;
    vise_target_image_info_v1 image{}; image.size = sizeof(image);
    if (host->target_image(host->ctx, &image) != VISE_OK || image.coff_timestamp != 0x6AF783D4 ||
        image.image_size != 184995840 || !fingerprint(static_cast<uintptr_t>(image.base_address))) {
        log("Fruit probe: unsupported game build; no memory inspected"); return;
    }
    uintptr_t radio=0;
    if (!read_value(static_cast<uintptr_t>(image.base_address)+0x0AB5CDF8, radio) || !radio) { log("Fruit probe: radio unavailable"); return; }
    uint32_t count=0;
    if (!read_value(radio+0x840, count) || count == 0 || count > 255) { log("Fruit probe: station list unavailable"); return; }
    uintptr_t station=0;
    for (uint32_t i=0; i<count; ++i) {
        uintptr_t entry=0, asset=0; uint32_t hash=0;
        if (read_value(radio+0x40+8ULL*i, entry) && entry && read_value(entry+0x360, asset) && asset &&
            read_value(asset+8, hash) && hash == wanted_station) { station=entry; break; }
    }
    if (!station) { log("Fruit probe: source station not found"); return; }
    uint32_t tracks=0; uintptr_t array=0;
    if (!read_value(station+0x14, tracks) || tracks > 256 || !read_value(station+0x18, array)) {
        log("Fruit probe: runtime track array unavailable"); return;
    }
    char line[256];
    std::snprintf(line, sizeof(line), "Fruit probe: station=%08X sound=%08X runtime_tracks=%u", wanted_station, wanted_sound, tracks); log(line);
    unsigned found=0;
    uintptr_t anchors[256]{}; unsigned anchor_count=0;
    for (uint32_t i=0; i<tracks; ++i) {
        uintptr_t track=0, metadata=0; uint32_t sound=0;
        if (!array || !read_value(array+8ULL*i, track) || !track || !read_value(track+0x2F8, metadata) || !metadata ||
            !read_value(metadata+8, sound)) continue;
        anchors[anchor_count++]=metadata;
        if (sound != wanted_sound) continue;
        uint32_t words[8]{};
        if (!read_bytes(metadata, words, sizeof(words))) continue;
        std::snprintf(line, sizeof(line), "Fruit probe: match=%u meta=%08X,%08X,%08X,%08X,%08X,%08X,%08X,%08X", i,
            words[0],words[1],words[2],words[3],words[4],words[5],words[6],words[7]);
        log(line); ++found;
        // Publish only a validated, plain-value description, never a live pointer.
        // The 0x0f record holds the observed name hash and two sound references.
        if ((words[0] & 0xffu) == 0x0fu && words[2] == wanted_sound && words[3] && words[4] && host->emit_event) {
            publish(wanted_station,wanted_sound,words[3],words[4]);
        }
    }
    if (!found) {
        // The catalogue path resolves only IDs already referenced by this
        // station's show table, never arbitrary guessed IDs.
        const uintptr_t base=static_cast<uintptr_t>(image.base_address);
        inspect_shows(station,wanted_station);
        if (catalog_functions_match(base)) {
            inspect_catalog_lookups(base,station,wanted_station);
            {
                uintptr_t stores[10]{};
                const auto result=fruit::find_in_station_catalog(station,wanted_sound,
                    [](uintptr_t address,auto& value){ return read_value(address,value); },
                    [&](uint32_t id,uint32_t){
                        unsigned index=0;
                        if (!fruit::record_store_index(id,index)) return uintptr_t{0};
                        if (!stores[index]) stores[index]=game_store(base+0x4DDB100,index);
                        return stores[index] ? game_record_by_ref(base,stores[index],id) : uintptr_t{0};
                    });
                std::snprintf(line,sizeof(line),"Fruit probe: catalog matches=%u ambiguous=%u complete=%u inferred=%u shows=%u list_fail=%u track_fail=%u invalid=%u",result.matches,result.ambiguous?1u:0u,result.complete?1u:0u,result.inferred?1u:0u,result.shows,result.list_failures,result.track_failures,result.invalid_tables);
                log(line);
                if (result.complete && result.matches && !result.ambiguous && !result.inferred) {
                    publish(wanted_station,wanted_sound,result.first,result.second);
                    return;
                }
            }
        } else log("Fruit probe: catalogue lookup signatures differ; skipped");
        // Diagnostic only: report whether another matching record is adjacent
        // to a loaded station record. Association with the station is not yet
        // proven, so this must never be published as a resolved track.
        unsigned candidates=0; uint32_t candidate_first=0,candidate_second=0; bool different=false;
        for (unsigned i=0; i<anchor_count; ++i) {
            uint8_t bytes[4096]{};
            const uintptr_t page=anchors[i] & ~uintptr_t(4095);
            bool duplicate=false;
            for (unsigned j=0;j<i;++j) if ((anchors[j] & ~uintptr_t(4095))==page) duplicate=true;
            if (duplicate || !read_bytes(page,bytes,sizeof(bytes))) continue;
            for (size_t off=0;off+20<=sizeof(bytes);++off) {
                uint32_t w[5]; std::memcpy(w,bytes+off,sizeof(w));
                if (w[0]==0xAAAAAA0Fu && w[1]==0xAAu && w[2]==wanted_sound && w[3] && w[4]) {
                    if (candidates && (candidate_first!=w[3] || candidate_second!=w[4])) different=true;
                    candidate_first=w[3]; candidate_second=w[4]; ++candidates;
                }
            }
        }
        std::snprintf(line,sizeof(line),"Fruit probe: sound not found in loaded runtime tracks; adjacent_candidates=%u (unverified)",candidates);
        log(line);
        if (candidates && !different) {
            std::snprintf(line,sizeof(line),"Fruit probe: candidate station=%08X sound=%08X refs=%08X,%08X (unverified)",wanted_station,wanted_sound,candidate_first,candidate_second);
            log(line);
        }
    }
}
}

extern "C" VISE_PLUGIN_EXPORT vise_status_t VISE_CALL vise_plugin_init(const vise_host_api_v1* api, vise_plugin_info_v1* info) {
    if (!api || !info || api->abi_major != 1 || api->abi_minor < 3 ||
        api->size < offsetof(vise_host_api_v1, emit_event) + sizeof(api->emit_event) ||
        !api->subscribe_event || !api->unsubscribe_event || !api->emit_event || !api->target_image || !api->log) return VISE_ERR_NOT_SUPPORTED;
    info->size = sizeof(*info); info->abi_major=1; info->abi_minor=3;
    info->name={"Fruit Radio Probe",17}; info->version={"0.1.0",5}; info->author={"Fruit Music",11};
    constexpr char event[] = "fruit_music.radio.probe";
    host=api;
    const auto status=api->subscribe_event(api->ctx,{event,sizeof(event)-1},probe,nullptr,&subscription);
    if (status != VISE_OK) { host=nullptr; return status; }
    log("Fruit probe: read-only diagnostic ready");
    return VISE_OK;
}

extern "C" VISE_PLUGIN_EXPORT void VISE_CALL vise_plugin_shutdown(const vise_host_api_v1* api) {
    if (host && api == host && subscription.id) host->unsubscribe_event(host->ctx, subscription);
    subscription={}; host=nullptr;
}
