#pragma once
// Fruit Music, one native show on Xbox 1.0.2.1. See NOTICE.md.
// Everything retained by the engine lives in its allocator, never in the DLL.
#include "station_plan.hpp"
#include "station_catalog.hpp"
#include <cstring>
#include <atomic>
#include <span>

namespace fruit::pilot {
using Ptr=uintptr_t;
static_assert(sizeof(Ptr)==8);
constexpr uint32_t hash=0xF3C49B5Fu; // joaat("fruit_music_pilot")
constexpr uint32_t music=0x2BE42A81u;
constexpr size_t row=0x18;
constexpr uint32_t category_id=0x002000B2u;
constexpr size_t max_tracks=1000;
struct Sequence {
    uint32_t count{};
    uint32_t ids[max_tracks]{};
};
inline size_t show_size(size_t count) { return 0x100+4*count; }
template<class T> T get(Ptr p,size_t off=0) {
    T value;
    std::memcpy(&value,reinterpret_cast<const void*>(p+off),sizeof(value));
    return value;
}
template<class T> void set(Ptr p,size_t off,T value) {
    std::memcpy(reinterpret_cast<void*>(p+off),&value,sizeof(value));
}

struct Engine {
    Ptr (*alloc)(size_t);
    void (*release)(Ptr);
    Ptr (*ctor)(Ptr,Ptr);
    void (*init)(Ptr);
    void (*add)(Ptr,Ptr,uint32_t,uint32_t,uint32_t,uint32_t);
    Ptr (*store)(int);
    void (*reference)(uint32_t,uint32_t*);
    Ptr (*resolve)(Ptr,uint32_t);

    Ptr lookup(uint32_t id,uint32_t type) const {
        // Both show lists and track IDs in this radio format use store 2.
        if ((id & 0x00F00000u)!=0x00200000u) return 0;
        uint32_t ref=UINT32_MAX;
        reference(id,&ref);
        if (ref+2u<3u) return 0;
        const Ptr s=store(2);
        const Ptr p=s ? resolve(s,ref) : 0;
        return p && get<uint8_t>(p)==type ? p : 0;
    }
};

inline Ptr category(Ptr station,size_t offset) {
    const Ptr table=get<Ptr>(station,offset);
    const auto buckets=get<uint32_t>(station,offset+8);
    if (!table || !buckets || buckets>128) return 0;
    Ptr node=get<Ptr>(table,8*(music%buckets));
    for (int guard=0; node && guard<128; ++guard,node=get<Ptr>(node,16))
        if (get<uint32_t>(node)==music) return get<Ptr>(node,8);
    return 0;
}

inline void write_show(Ptr show,const Sequence& seq) {
    std::memset(reinterpret_cast<void*>(show),0,show_size(seq.count));
    set(show,0,0xAA800011u); set(show,4,0xAAu); set(show,8,category_id);
    set(show,0x10,0xA00u);
    set(show,0x44,UINT32_MAX);
    // Keep the engine's next selection deterministic even when its history resets.
    set(show,0x48,1u);
    set(show,0x4C,seq.ids[0]);
}

struct Published {
    Ptr manager{},station{},asset{},ui{},original_ui{},show{};
    uint32_t total{},wheel{},updates{},queued{};
    Sequence sequence{};
    uint16_t rows{},capacity{};
    bool present(Ptr mgr) const {
        if (!station || !mgr || manager!=mgr) return false;
        const auto n=get<uint32_t>(mgr,0x964);
        if (n>30 || n>get<uint32_t>(mgr,0x840)) return false;
        for (unsigned i=0;i<n;++i) {
            if (get<Ptr>(mgr,0x40+8*i)==station)
                return get<Ptr>(station,0x360)==asset && get<uint32_t>(asset,8)==hash;
        }
        return false;
    }
    bool tables_ready() const {
        const Ptr shows=category(station,0x3B8), bag=category(station,0x3D0);
        if (!shows || !bag || !get<uint32_t>(bag,4) || !get<Ptr>(bag,8) ||
            get<uint32_t>(bag,0x38)!=music || get<uint32_t>(shows,4)!=1) return false;
        const Ptr entries=get<Ptr>(shows,8);
        return entries && get<Ptr>(entries)==show && show && sequence.count &&
            get<uint32_t>(show,0x48)==1 && queued<sequence.count &&
            get<uint32_t>(show,0x4C)==sequence.ids[queued];
    }
    bool prepare(uint32_t index) {
        if (index>=sequence.count || !tables_ready() || (show&3)) return false;
        auto expected=sequence.ids[queued];
        std::atomic_ref<uint32_t> slot(*reinterpret_cast<uint32_t*>(show+0x4C));
        if (!slot.compare_exchange_strong(expected,sequence.ids[index])) return false;
        queued=index;
        return true;
    }
    // Only undo our insertion if no other writer has replaced or reordered it.
    // Do not reclaim engine objects while any audio thread may still hold them.
    bool detach(Ptr mgr) const {
        if (!present(mgr) || get<Ptr>(mgr,0xF60)==station ||
            get<uint32_t>(mgr,0x840)!=total+1 || get<uint32_t>(mgr,0x964)!=wheel+1 ||
            get<Ptr>(mgr,0x40+8*wheel)!=station || get<Ptr>(mgr,8)!=ui ||
            get<uint16_t>(mgr,16)!=rows+1 || get<uint32_t>(ui,row*rows)!=hash ||
            std::memcmp(reinterpret_cast<void*>(ui),reinterpret_cast<void*>(original_ui),rows*row)) return false;
        set(mgr,0x964,wheel);
        std::memmove(reinterpret_cast<void*>(mgr+0x40+8*wheel),reinterpret_cast<void*>(mgr+0x48+8*wheel),8*(total-wheel));
        set(mgr,0x840,total);
        set(mgr,0x40+8*total,Ptr{});
        set(mgr,16,rows);
        set(mgr,18,capacity);
        set(mgr,8,original_ui);
        set(mgr,0x978,uint8_t{1});
        return true;
    }
};

enum class Result { waiting, rejected, collision, failed, ready };
struct Resolution {
    size_t index{};
    CatalogResult match{};
};
inline Result publish(const Engine& engine,Ptr mgr,std::span<const Record> tracks,Published& out,
                      Resolution& diagnostic,const char** stage=nullptr) {
    if (!mgr) return Result::waiting;
    if (tracks.empty() || tracks.size()>max_tracks) return Result::rejected;
    const bool editing=out.station!=0;
    if (editing && (!out.present(mgr) || !out.tables_ready())) return Result::waiting;
    Published p{};
    p.manager=mgr;
    p.total=get<uint32_t>(mgr,0x840);
    p.wheel=get<uint32_t>(mgr,0x964);
    p.original_ui=get<Ptr>(mgr,8);
    p.rows=get<uint16_t>(mgr,16);
    p.capacity=get<uint16_t>(mgr,18);
    if (p.total<100 || p.total>255 || p.wheel<10 || p.wheel>30 || p.wheel>p.total ||
        (!editing && (p.total==255 || p.wheel==30)) ||
        !p.original_ui || !p.rows || p.rows>200) return Result::waiting;
    Ptr sources[30]{},descriptor=0;
    uint32_t keys[30]{};
    uint32_t position=0;
    for (unsigned i=0;i<p.total;++i) {
        const Ptr station=get<Ptr>(mgr,0x40+8*i);
        if (!station) continue;
        const Ptr asset=get<Ptr>(station,0x360);
        if (!asset) continue;
        const auto key=get<uint32_t>(asset,8);
        if (key==hash && station!=out.station) return Result::collision;
        if (i>=p.wheel) continue;
        const auto pos=get<uint32_t>(asset,12);
        if (pos>position && pos<100000) position=pos;
        if (key!=hash && get<uint8_t>(asset)==0x10) {
            sources[i]=station; keys[i]=key;
        }
    }
    for (unsigned i=0;!editing && i<p.rows;++i)
        if (get<uint32_t>(p.original_ui,row*i)==hash || get<uint32_t>(p.original_ui,row*i+4)==hash)
            return Result::collision;
    if (stage) *stage="catalog";
    for (size_t k=0;k<tracks.size();++k) {
        diagnostic={k,{}};
        const auto& saved=tracks[k];
        Ptr source=0;
        for (unsigned i=0;i<p.wheel;++i) if (sources[i] && keys[i]==saved.key.station) {
            if (source) return Result::collision;
            source=sources[i];
        }
        if (!source || !saved.key.station || !saved.key.sound) return Result::rejected;
        if (!k) descriptor=get<Ptr>(source,0x360);
        diagnostic.match=find_in_station_catalog(source,saved.key.sound,
            [](Ptr a,auto& v){ if (a<65536) return false; std::memcpy(&v,reinterpret_cast<void*>(a),sizeof(v)); return true; },
            [&](uint32_t id,uint32_t type){return engine.lookup(id,type);});
        const auto& match=diagnostic.match;
        if (!match.complete || match.inferred || match.ambiguous || !match.matches || !match.track_id ||
            !saved.sound_ref || !saved.sound_ref_2 || match.first!=saved.sound_ref || match.second!=saved.sound_ref_2)
            return Result::rejected;
        p.sequence.ids[p.sequence.count++]=match.track_id;
    }

    if (editing) {
        if (stage) *stage="playlist update";
        if (out.sequence.count==p.sequence.count &&
            !std::memcmp(out.sequence.ids,p.sequence.ids,4*p.sequence.count)) return Result::ready;
        // Readers can still hold the old show. Bound retained versions to 128
        // per session and never rewrite a count/array being read by audio.
        if (out.updates>=128) return Result::failed;
        const Ptr entries=get<Ptr>(category(out.station,0x3B8),8);
        if (!entries || entries%alignof(Ptr)) return Result::failed;
        const Ptr replacement=engine.alloc(show_size(p.sequence.count));
        if (!replacement) return Result::failed;
        write_show(replacement,p.sequence);
        Ptr expected=out.show;
        std::atomic_ref<Ptr> current(*reinterpret_cast<Ptr*>(entries));
        if (!current.compare_exchange_strong(expected,replacement)) {
            engine.release(replacement); return Result::waiting;
        }
        out.show=replacement; out.sequence=p.sequence; out.queued=0; ++out.updates;
        return Result::ready;
    }

    // Empty show and secondary arrays, one music category setting.
    // Keep the show in a separate aligned area of the same metadata block.
    if (stage) *stage="engine allocation";
    const size_t bytes=0x1000+show_size(p.sequence.count);
    p.asset=engine.alloc(bytes);
    if (!p.asset) return Result::failed;
    p.ui=engine.alloc((p.rows+1)*row);
    if (!p.ui) { engine.release(p.asset); return Result::failed; }
    p.station=engine.alloc(0x660);
    if (!p.station) { engine.release(p.ui); engine.release(p.asset); return Result::failed; }
    std::memset(reinterpret_cast<void*>(p.asset),0,bytes);
    std::memcpy(reinterpret_cast<void*>(p.asset),reinterpret_cast<void*>(descriptor),0x38);
    set(p.asset,1,get<uint32_t>(descriptor,1)&~0x3Cu);
    set(p.asset,8,hash); set(p.asset,12,position+1);
    // 1.0.2.1: F3D620 locates the 12-byte category settings. F3D4F0
    // tests bit 0 (sequential), 1BE0D70 bit 1 (random first). 245EB9D
    // selects (last+1)%count. Zero at +4C uses the game's default history.
    set(p.asset,0x44,1u); set(p.asset,0x48,category_id); set(p.asset,0x50,1u);
    p.show=p.asset+0x1000;
    write_show(p.show,p.sequence);
    std::memcpy(reinterpret_cast<void*>(p.ui),reinterpret_cast<void*>(p.original_ui),p.rows*row);
    const Ptr tile=p.ui+p.rows*row;
    std::memset(reinterpret_cast<void*>(tile),0,row);
    set(tile,0,hash); set(tile,4,hash);
    set(tile,8,uint64_t{0xFFFFFEF3C49B5F01ull});
    if (stage) *stage="station constructor";
    engine.ctor(p.station,p.asset);
    if (stage) *stage="station initialization";
    engine.init(p.station);
    if (stage) *stage="add show";
    engine.add(p.station,p.show,0,0,0,0);
    if (stage) *stage="private show and bag verification";
    // As in the title's own InitStations. No shared bag or record hooks.
    bool shared=false;
    for (Ptr source:sources) if (source && (get<Ptr>(source,0x3B8)==get<Ptr>(p.station,0x3B8) ||
        get<Ptr>(source,0x3D0)==get<Ptr>(p.station,0x3D0))) shared=true;
    if (get<Ptr>(p.station,0x360)!=p.asset || !p.tables_ready() || shared ||
        get<Ptr>(mgr,8)!=p.original_ui || get<uint16_t>(mgr,16)!=p.rows ||
        get<uint32_t>(mgr,0x840)!=p.total || get<uint32_t>(mgr,0x964)!=p.wheel) {
        // No speculative destructor after construction. One attempt per session.
        engine.release(p.ui);
        return Result::failed;
    }
    if (stage) *stage="wheel insertion";
    const auto next=static_cast<uint16_t>(p.rows+1);
    set(mgr,8,p.ui); set(mgr,18,next); set(mgr,16,next);
    const Ptr insertion=mgr+0x40+8*p.wheel;
    std::memmove(reinterpret_cast<void*>(insertion+8),reinterpret_cast<void*>(insertion),8*(p.total-p.wheel));
    set(insertion,0,p.station);
    set(mgr,0x840,p.total+1);
    std::atomic_thread_fence(std::memory_order_release);
    set(mgr,0x964,p.wheel+1);
    set(mgr,0x978,uint8_t{1});
    out=p;
    return Result::ready;
}
}
