#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "pilot_game.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <array>
using namespace fruit::pilot;
constexpr uint32_t song=0x12345678, id=0x00200123;
static int allocations=0,fail=0;
static bool missing_bag=false;
static Ptr allocate(size_t n) {
    if (++allocations==fail) return 0;
    return reinterpret_cast<Ptr>(std::calloc(1,n));
}
static void release(Ptr p) { std::free(reinterpret_cast<void*>(p)); }
static Ptr construct(Ptr s,Ptr settings) {
    assert(get<uint32_t>(settings,0x3C)==0 && get<uint32_t>(settings,8)==fruit::pilot::hash);
    set(s,0x360,settings); return s;
}
static void init(Ptr s) { assert(get<Ptr>(s,0x360)); }
static Ptr table(Ptr s,unsigned offset) {
    const Ptr buckets=allocate(88),node=allocate(24),value=allocate(104);
    set(s,offset,buckets); set(s,offset+8,11u); set(buckets,8*(music%11),node);
    set(node,0,music); set(node,8,value);
    return value;
}
static void add(Ptr s,Ptr show,uint32_t,uint32_t,uint32_t,uint32_t) {
    auto v=table(s,0x3B8),entries=allocate(16);
    set(v,0,1u); set(v,4,1u); set(v,8,entries); set(entries,0,show);
    if (missing_bag) return;
    v=table(s,0x3D0); set(v,4,1u); set(v,8,allocate(16)); set(v,0x38,music);
}
static uint32_t track[]={0xAAAAAA0F,0xAA,song,0x210002,0x210003};
static Ptr store(int n){assert(n==2);return 1;}
static uint32_t other[]={0xAAAAAA0F,0xAA,song+1,0x210004,0x210005};
static void reference(uint32_t i,uint32_t* ref){assert(i==id || i==id+1);*ref=23+i-id;}
static Ptr resolve(Ptr s,uint32_t r){assert(s==1 && (r==23 || r==24));return reinterpret_cast<Ptr>(r==23?track:other);}
static Result publish(const Engine& e,Ptr mgr,const fruit::Record& r,Published& p) {
    Resolution diag{};
    return publish(e,mgr,std::span(&r,1),p,diag);
}
int main(){
    const Engine e{allocate,release,construct,init,add,store,reference,resolve};
    const auto mgr=allocate(4096),ui=allocate(24*24),source=allocate(0x660),settings=allocate(128),show=allocate(96);
    set(mgr,8,ui); set(mgr,16,uint16_t{24}); set(mgr,18,uint16_t{24});
    set(mgr,0x840,141u); set(mgr,0x964,22u);
    set(mgr,0x40+8*3,source); set(mgr,0x40+8*22,allocate(0x660));
    set(source,0x360,settings); set(settings,0,0x10u); set(settings,8,12u);
    set(show,0,0xAA800011u); set(show,0x44,UINT32_MAX); set(show,0x48,1u); set(show,0x4C,id);
    add(source,show,0,0,0,0);
    Search search{};search.slot=3;search.count=2;search.sounds[0]=song+1;search.sounds[1]=song;
    discover(e,mgr,search);
    assert(search.station==12 && search.sound==song && search.first==track[3] && search.second==track[4]);
    // Flower In A Hurricane has only the catalogue title label 7159S.
    constexpr unsigned flower=0x13F5A293u;
    assert(title_label(7159)==flower);
    const Ptr runtime=allocate(0x310),array=allocate(8),labels=allocate(16);
    set(source,0x14,1u);set(source,0x18,array);set(array,0,runtime);
    set(runtime,0x2f8,reinterpret_cast<Ptr>(track));set(runtime,0xbc,1u);set(runtime,0xc0,labels);
    set(labels,4,7159u);
    Search test{};test.slot=3;test.count=1;test.sounds[0]=flower;
    discover(e,mgr,test,false);assert(!test.sound);
    set(runtime,0xbc,2u);set(labels,8,20000u);set(labels,12,2555u);
    discover(e,mgr,test);assert(!test.sound && test.segment);
    set(runtime,0xbc,1u);set(runtime,0x2f8,reinterpret_cast<Ptr>(other));
    discover(e,mgr,test);assert(!test.sound);
    set(runtime,0x2f8,reinterpret_cast<Ptr>(track));
    discover(e,mgr,test);
    assert(test.station==12 && test.alias==flower && test.sound==song && test.first==track[3]);
    fruit::Record wanted{{12,song},track[3],track[4]};
    Published p{};
    assert(publish(e,0,wanted,p)==Result::waiting);
    set(mgr,0x964,30u);
    assert(publish(e,mgr,wanted,p)==Result::waiting);
    set(mgr,0x964,22u); set(ui,0,fruit::pilot::hash);
    assert(publish(e,mgr,wanted,p)==Result::collision);
    set(ui,0,0u);
    ++wanted.sound_ref;
    assert(publish(e,mgr,wanted,p)==Result::rejected);
    --wanted.sound_ref;
    for (fail=1;fail<=3;++fail) {
        allocations=0;
        assert(publish(e,mgr,wanted,p)==Result::failed && !p.station && get<Ptr>(mgr,8)==ui);
    }
    fail=0;
    missing_bag=true;
    assert(publish(e,mgr,wanted,p)==Result::failed && !p.station);
    missing_bag=false;
    std::array<uint8_t,4096> original{};
    std::memcpy(original.data(),reinterpret_cast<void*>(mgr),4096);
    assert(publish(e,mgr,wanted,p)==Result::ready && p.present(mgr) && p.tables_ready());
    Search own{};own.slot=22;own.count=1;own.sounds[0]=song;
    discover(e,mgr,own);assert(!own.sound);
    assert(p.sequence.ids[0]==id && p.sequence.count==1 && get<uint32_t>(mgr,0x964)==23 && get<uint32_t>(mgr,0x840)==142);
    assert(get<uint32_t>(p.asset,0x44)==1 && get<uint32_t>(p.asset,0x48)==category_id && get<uint32_t>(p.asset,0x50)==1);
    assert(get<Ptr>(mgr,0x40+22*8)==p.station && get<Ptr>(mgr,0x40+23*8)!=0);
    assert(get<uint16_t>(mgr,16)==25 && get<uint32_t>(p.ui,24*24)==fruit::pilot::hash);
    assert(!p.present(allocate(4096)));
    auto c=fruit::find_in_station_catalog(p.station,song,[](Ptr a,auto& v){std::memcpy(&v,reinterpret_cast<void*>(a),sizeof v);return true;},
        [&](uint32_t i,uint32_t t){return e.lookup(i,t);});
    assert(c.complete && !c.inferred && !c.ambiguous && c.matches==1 && c.track_id==id);
    Published duplicate{};
    assert(publish(e,mgr,wanted,duplicate)==Result::collision);
    set(mgr,0xF60,p.station);
    assert(!p.detach(mgr));
    set(mgr,0xF60,Ptr{});
    set(mgr,0x840,144u);
    assert(!p.detach(mgr));
    set(mgr,0x840,142u);
    assert(p.detach(mgr) && !p.present(mgr));
    original[0x978]=1;
    assert(!std::memcmp(original.data(),reinterpret_cast<void*>(mgr),4096));
    const auto src2=allocate(0x660),settings2=allocate(128),show2=allocate(96);
    set(mgr,0x40+8*5,src2); set(src2,0x360,settings2);
    set(settings2,0,0x10u); set(settings2,8,15u);
    set(show2,0,0xAA800011u); set(show2,0x44,UINT32_MAX); set(show2,0x48,1u); set(show2,0x4C,id+1);
    add(src2,show2,0,0,0,0);
    fruit::Record second{{15,song+1},other[3],other[4]};
    std::vector<fruit::Record> list{wanted,second};
    Published full{};
    Resolution diagnostic{};
    assert(publish(e,mgr,list,full,diagnostic)==Result::ready);
    assert(get<uint32_t>(full.show,0x48)==1 && get<uint32_t>(full.show,0x4C)==id);
    assert(get<uint64_t>(full.ui,row*full.rows+8)==0xFFFFFEF3C49B5F01ull);
    for(unsigned i=1;i<=500;++i) {
        assert(full.prepare(i%2) && full.tables_ready());
        assert(get<uint32_t>(full.show,0x4C)==id+i%2);
    }
    assert(!full.prepare(2) && full.updates==0);
    auto before=full.show;
    list[1].sound_ref++;
    assert(publish(e,mgr,list,full,diagnostic)==Result::rejected && diagnostic.index==1 && full.show==before);
    list={second,wanted};
    set(mgr,0xF60,full.station);
    assert(!full.detach(mgr));
    const auto slot=full.station;
    fail=allocations+1;
    assert(publish(e,mgr,list,full,diagnostic)==Result::failed && full.show==before);
    fail=0;
    assert(publish(e,mgr,list,full,diagnostic)==Result::ready && full.tables_ready() && full.show!=before);
    assert(full.station==slot && get<Ptr>(mgr,0xF60)==slot && full.present(mgr));
    set(mgr,0xF60,Ptr{});
    assert(get<uint32_t>(before,0x4C)==id && get<uint32_t>(full.show,0x4C)==id+1);
    assert(publish(e,mgr,list,full,diagnostic)==Result::ready && full.updates==1);
    list.resize(1000,wanted);
    assert(publish(e,mgr,list,full,diagnostic)==Result::ready && full.prepare(999) && get<uint32_t>(full.show,0x4C)==id);
    list.push_back(wanted);
    assert(publish(e,mgr,list,full,diagnostic)==Result::rejected && full.sequence.count==1000);
    assert(full.detach(mgr));
    std::puts("pilot: original track ID, private tables, full UI, collisions, failures and restoration OK");
}
