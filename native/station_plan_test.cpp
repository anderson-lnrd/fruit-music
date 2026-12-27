#include "station_plan.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
int main() {
    using namespace fruit;
    Playlist p{"playlist-1", "Minha rádio", {{1,10},{2,20},{1,10}}};
    std::unordered_map<TrackKey,Record,KeyHash> index;
    index[{1,10}]={{1,10},101,102};
    auto missing=build_plan(p,index);
    assert(!ready(missing) && missing.tracks.empty() && missing.unresolved.size()==1 && missing.unresolved[0]==1);
    index[{2,20}]={{2,20},201,202};
    auto complete=build_plan(p,index);
    assert(ready(complete) && complete.tracks.size()==3);
    assert(complete.tracks[0].sound_ref==101 && complete.tracks[1].sound_ref==201 && complete.tracks[2].sound_ref==101);
    index[{2,20}].sound_ref=0;
    assert(!ready(build_plan(p,index)));
    assert(!ready(build_plan(Playlist{"empty","Vazia",{}},index)));
    std::puts("station plan: order, duplicates, missing and invalid references OK");
}
