#include "station_catalog.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>

template<class T> void put(uint8_t* p,size_t off,T n) { std::memcpy(p+off,&n,sizeof n); }
int main() {
    uint8_t station[0x400]{},buckets[16]{},node[0x18]{},value[0x28]{},entries[16]{},show[0x100]{},list[20]{},track[20]{},other[20]{};
    put(station,0x3B8,reinterpret_cast<uintptr_t>(buckets)); put(station,0x3C0,uint32_t{2});
    put(buckets,0,reinterpret_cast<uintptr_t>(node)); put(node,8,reinterpret_cast<uintptr_t>(value));
    put(value,0,uint32_t{3}); put(value,4,uint32_t{1}); put(value,8,reinterpret_cast<uintptr_t>(entries));
    put(entries,0,reinterpret_cast<uintptr_t>(show)); put(show,0,uint32_t{0xAA800011}); put(show,0x44,uint32_t{100});
    put(list,0,uint32_t{0xAAAAAA02}); put(list,4,uint32_t{0xAA}); put(list,8,uint32_t{2}); put(list,12,uint32_t{101}); put(list,16,uint32_t{102});
    put(track,0,uint32_t{0xAAAAAA0F}); put(track,4,uint32_t{0xAA}); put(track,8,uint32_t{123}); put(track,12,uint32_t{42}); put(track,16,uint32_t{43});
    std::memcpy(other,track,20);
    auto read=[](uintptr_t a,auto& out){ if (!a) return false; std::memcpy(&out,reinterpret_cast<void*>(a),sizeof(out)); return true; };
    auto lookup=[&](uint32_t id,uint32_t type)->uintptr_t {
        if (id==100 && type==2) return reinterpret_cast<uintptr_t>(list);
        if (id==101 && type==15) return reinterpret_cast<uintptr_t>(track);
        if (id==102 && type==15) return reinterpret_cast<uintptr_t>(other);
        return 0;
    };
    auto result=fruit::find_in_station_catalog(reinterpret_cast<uintptr_t>(station),123,read,lookup);
    assert(result.complete && result.matches==2 && result.ambiguous);
    put(list,16,uint32_t{101});
    result=fruit::find_in_station_catalog(reinterpret_cast<uintptr_t>(station),123,read,lookup);
    assert(result.complete && result.matches==2 && !result.ambiguous && result.track_id==101 && result.first==42 && result.second==43);
    put(value,4,uint32_t{4});
    assert(!fruit::find_in_station_catalog(reinterpret_cast<uintptr_t>(station),123,read,lookup).complete);
    put(value,4,uint32_t{1}); put(list,16,uint32_t{102});
    put(other,16,uint32_t{44});
    result=fruit::find_in_station_catalog(reinterpret_cast<uintptr_t>(station),123,read,lookup);
    assert(result.complete && result.ambiguous);
    result=fruit::find_in_station_catalog(reinterpret_cast<uintptr_t>(station),999,read,lookup);
    assert(result.complete && !result.matches);
    put(other,16,uint32_t{43}); put(show,0x44,uint32_t{0xffffffff}); put(show,0x48,uint32_t{2});
    put(show,0x4c,uint32_t{101}); put(show,0x50,uint32_t{102});
    result=fruit::find_in_station_catalog(reinterpret_cast<uintptr_t>(station),123,read,lookup);
    assert(result.complete && result.matches==2 && !result.inferred);
    put(show,0x44,uint32_t{999}); std::memcpy(show+0x4c,list,sizeof(list));
    result=fruit::find_in_station_catalog(reinterpret_cast<uintptr_t>(station),123,read,lookup);
    assert(result.complete && result.matches==2 && result.inferred);
    put(node,0x10,reinterpret_cast<uintptr_t>(node));
    result=fruit::find_in_station_catalog(reinterpret_cast<uintptr_t>(station),123,read,lookup);
    assert(!result.complete);
    std::puts("station catalogue: matching, ambiguity, absence and bounds OK");
}
