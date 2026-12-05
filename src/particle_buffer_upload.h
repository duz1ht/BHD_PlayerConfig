#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace particle_buffer_upload {
constexpr int kCapacity=10000;
constexpr int kVertexBytes=112;
constexpr int kIndexBytes=12;
constexpr int kCommandCapacity=32768;
struct Command {
    enum Kind:uint32_t { Material, Draw } kind;
    uintptr_t material;
    int first,count;
};
struct Range {
    int begin=kCapacity,end=0;
    bool Add(int first,int count) {
        if(first<0||count<0||first>kCapacity||count>kCapacity-first)return false;
        if(!count)return true;
        if(first<begin)begin=first;
        if(first+count>end)end=first+count;
        return true;
    }
    bool Empty()const{return end<=begin;}
};
struct CallSite{uintptr_t address,target;uint8_t bytes[5];};
constexpr CallSite kProjection[]={
 {0x54fee4,0x550850,{0xe8,0x67,0x09,0,0}},
 {0x54ff68,0x550850,{0xe8,0xe3,0x08,0,0}}
};
constexpr CallSite kAcquire[]={
 {0x554a17,0x550110,{0xe8,0xf4,0xb6,0xff,0xff}},
 {0x554bc3,0x550110,{0xe8,0x48,0xb5,0xff,0xff}},
 {0x55abb8,0x550110,{0xe8,0x53,0x55,0xff,0xff}},
 {0x55ad13,0x550110,{0xe8,0xf8,0x53,0xff,0xff}},
 {0x55b47d,0x550110,{0xe8,0x8e,0x4c,0xff,0xff}},
 {0x55b7cd,0x550110,{0xe8,0x3e,0x49,0xff,0xff}}
};
constexpr CallSite kSwitch[]={
 {0x554bae,0x54fd40,{0xe8,0x8d,0xb1,0xff,0xff}},
 {0x55acfb,0x54fd40,{0xe8,0x40,0x50,0xff,0xff}},
 {0x55b7b8,0x54fd40,{0xe8,0x83,0x45,0xff,0xff}}
};
inline bool MakePatch(const CallSite& s,const uint8_t* source,uintptr_t dest,uint8_t* out){
    if(!source||!dest||!out||std::memcmp(source,s.bytes,5))return false;
    out[0]=0xe8;
    const uint32_t rel=static_cast<uint32_t>(dest-s.address-5);
    std::memcpy(out+1,&rel,4);return true;
}
struct Telemetry {
    uint32_t magic,version;
    volatile int32_t projections,fallbacks,uploads,draws,zeroFlushes,uploadFailures;
};
bool Install(bool enabled,bool telemetry=false);
}
