#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace particle_batching {
struct MaterialKey {
    uint32_t mode;
    uint32_t renderMaterial;
};
// A different descriptor is compatible only if its mode and the actual
// renderer material object are identical. Never equate null/unknown objects.
inline bool Equivalent(const MaterialKey* current,const MaterialKey* next) {
    return current && next && current->renderMaterial &&
           current->mode==next->mode && current->renderMaterial==next->renderMaterial;
}
struct Site { uintptr_t address; uint8_t expected[15]; uintptr_t equal; };
constexpr Site kSites[]={
    {0x00554ba4,{0x39,0x41,0x70,0x74,0x2a,0x8b,0x75,0xe0,0x56,0x50,0xe8,0x8d,0xb1,0xff,0xff},0x00554bd3},
    {0x0055acf1,{0x39,0x41,0x70,0x74,0x2d,0x8b,0x55,0xfc,0x52,0x50,0xe8,0x40,0x50,0xff,0xff},0x0055ad23},
    {0x0055b7ae,{0x39,0x41,0x70,0x74,0x2a,0x8b,0x75,0xf8,0x56,0x50,0xe8,0x83,0x45,0xff,0xff},0x0055b7dd},
};
inline bool BuildPatch(const Site& site,const uint8_t* bytes,size_t size,uintptr_t target,uint8_t* out) {
    if(!bytes || !out || size<sizeof(site.expected) || !target ||
       std::memcmp(bytes,site.expected,sizeof(site.expected))) return false;
    out[0]=0xe9;
    const uint32_t rel=static_cast<uint32_t>(target-(site.address+5));
    std::memcpy(out+1,&rel,4);
    return true;
}
struct Counters {
    uint32_t magic,version;
    uint32_t candidates,merged,rejected;
};
constexpr uint32_t kMagic=0x31425450; // PTB1
bool Install(bool enabled,bool telemetry);
}
