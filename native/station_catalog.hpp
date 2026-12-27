#pragma once
#include <cstdint>

namespace fruit {
// Traverse a station's show table using bounded, caller-supplied reads and
// game-record lookups. A result is usable only when exactly one pair of
// sound IDs matches the requested name in this station's own shows.
struct CatalogResult {
    uint32_t first=0, second=0, track_id=0;
    unsigned matches=0,shows=0,list_failures=0,track_failures=0,invalid_tables=0;
    bool ambiguous=false, complete=false, inferred=false;
};
// 1.0.2.1, game+14D8AB0 grows capacity at +0 and increments size at +4.
template<class Read>
bool show_entries(uintptr_t value, uint32_t& count, uintptr_t& entries, Read read) {
    uint32_t capacity=0;
    return value && read(value,capacity) && read(value+4,count) && count<=capacity &&
        capacity<=128 && read(value+8,entries) && (!count || entries);
}
template<class Read, class Lookup>
CatalogResult find_in_station_catalog(uintptr_t station, uint32_t wanted, Read read, Lookup lookup) {
    CatalogResult result;
    uintptr_t buckets=0; uint32_t bucket_count=0;
    if (!read(station+0x3B8,buckets) || !read(station+0x3C0,bucket_count) ||
        !buckets || !bucket_count || bucket_count>128 || !wanted) return result;
    unsigned nodes=0, lookups=0; bool readable=true;
    for (uint32_t b=0;b<bucket_count && nodes<256 && lookups<512;++b) {
        uintptr_t node=0; if (!read(buckets+8ull*b,node)) { readable=false; continue; }
        while (node && nodes++<256 && lookups<512) {
            uintptr_t value=0,next=0;
            if (!read(node+8,value) || !read(node+0x10,next)) { readable=false; break; }
            uint32_t count=0; uintptr_t entries=0;
            if (!show_entries(value,count,entries,read)) {
                readable=false; ++result.invalid_tables;
            } else if (entries) {
                for (uint32_t i=0;i<count && lookups<512;++i) {
                    uintptr_t show=0; uint32_t head=0,list_id=0;
                    if (!read(entries+16ull*i,show) || !show || !read(show,head)) { readable=false; continue; }
                    if ((head&0xffu)!=0x11u) continue;
                    ++result.shows;
                    if (!read(show+0x44,list_id) || !list_id) { readable=false; continue; }
                    uintptr_t ids=0; uint32_t n=0;
                    if (list_id==0xffffffffu) {
                        // Original show records may carry the count and IDs
                        // inline instead of naming a separate list record.
                        if (!read(show+0x48,n) || n>1000) { readable=false; ++result.list_failures; continue; }
                        ids=show+0x4c;
                    } else {
                        if (list_id>=0xfffffffdu) { readable=false; continue; }
                        ++lookups; uintptr_t list=lookup(list_id,0x02); uint32_t list_head=0, marker=0;
                        if (!list || !read(list,list_head) || list_head!=0xAAAAAA02u ||
                            !read(list+4,marker) || marker!=0xAAu) {
                            // The original records observed in build 1.0.2.1
                            // can place the type-02 record immediately after
                            // the show. Validate its full header before use.
                            list=show+0x4c;
                            if (!read(list,list_head) || list_head!=0xAAAAAA02u ||
                                !read(list+4,marker) || marker!=0xAAu) { readable=false; ++result.list_failures; continue; }
                            result.inferred=true;
                        }
                        if (!read(list+8,n) || n>1000) { readable=false; ++result.list_failures; continue; }
                        ids=list+12;
                    }
                    for (uint32_t j=0;j<n && lookups<512;++j) {
                        uint32_t id=0; if (!read(ids+4ull*j,id) || !id || id>=0xfffffffdu) { readable=false; continue; }
                        ++lookups; const uintptr_t track=lookup(id,0x0f);
                        uint32_t h=0, marker=0, sound=0, first=0, second=0;
                        if (!track || !read(track,h) || h!=0xAAAAAA0Fu || !read(track+4,marker) || marker!=0xAAu ||
                            !read(track+8,sound)) { readable=false; ++result.track_failures; continue; }
                        if (sound!=wanted) continue;
                        if (!read(track+12,first) || !read(track+16,second) || !first || !second) { readable=false; continue; }
                        if (result.matches && (first!=result.first || second!=result.second || id!=result.track_id)) result.ambiguous=true;
                        result.track_id=id;
                        result.first=first; result.second=second; ++result.matches;
                    }
                }
            }
            node=next;
        }
    }
    result.complete=readable && nodes<256 && lookups<512;
    return result;
}
}
