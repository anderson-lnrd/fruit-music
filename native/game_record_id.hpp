#pragma once
#include <cstdint>
namespace fruit {
// In game build 1.0.2.1, ID-to-entry (game+0x4E66290) extracts bits
// 20..23 with BEXTR and rejects store indexes greater than nine.
inline bool record_store_index(uint32_t id, unsigned& index) {
    if (id>=0xfffffffeu) return false;
    index=(id>>20)&0x0fu;
    return index<=9;
}
}
