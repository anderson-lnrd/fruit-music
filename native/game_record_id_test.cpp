#include "game_record_id.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
int main() {
    unsigned index=99;
    assert(fruit::record_store_index(0x00217C95,index) && index==2);
    assert(fruit::record_store_index(0x00217DFC,index) && index==2);
    assert(fruit::record_store_index(0x09012345,index) && index==0);
    assert(!fruit::record_store_index(0x00A12345,index));
    assert(!fruit::record_store_index(0xffffffff,index));
    std::puts("record ID: store index extraction and invalid values OK");
}
