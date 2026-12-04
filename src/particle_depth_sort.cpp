#include "particle_depth_sort.h"
#include <windows.h>

namespace particle_depth_sort {
namespace {
using Comparator=int(__cdecl*)(const void*,const void*,const void*);
using NativeSort=int(__cdecl*)(void*,void*,int,int,int,Comparator,void*);
constexpr uintptr_t kCall=0x005511f5;
constexpr uintptr_t kNative=0x004c79f0;
constexpr uintptr_t kComparator=0x00550dd0;
constexpr uint8_t kExpected[]={0xe8,0xf6,0x67,0xf7,0xff};
constexpr uint8_t kContext[]={0x8b,0x53,0x6c,0x6a,0x00,0x68,0xd0,0x0d,0x55,0x00,0x6a,0x02,0x6a,0x08,0x52,0x50,0x56};
constexpr uint8_t kCompareBytes[]={0x55,0x8b,0xec,0x8b,0x4d,0x08,0xd9,0x01,0x8b,0x55,0x0c,0xd8,0x1a,0xdf,0xe0,0xf6,0xc4,0x41,0x75,0x07,0xb8,0x01,0x00,0x00,0x00,0x5d,0xc3,0xd9,0x01,0xd8,0x1a,0xdf,0xe0,0xf6,0xc4,0x01,0x74,0x05,0x83,0xc8,0xff,0x5d,0xc3,0x33,0xc0,0x5d,0xc3};
constexpr uint8_t kPartitionPrefix[]={0x55,0x8b,0xec,0x83,0xec,0x10,0x53,0x8b,0x5d,0x14,0x56,0x57,0x8b,0x45,0x1c,0x8b,0x7d,0x20,0x3b,0xc7};
int __cdecl SortParticles(void* a,void* b,int n,int stride,int indexStride,Comparator compare,void* context) {
    auto native=reinterpret_cast<NativeSort>(kNative);
    if(stride!=8 || indexStride!=2 || reinterpret_cast<uintptr_t>(compare)!=kComparator ||
       context!=nullptr || n<0 || (n>0 && (!a || !b)) ||
       (n>1 && !CanSpecialize(static_cast<const Record*>(a),n)))
        return native(a,b,n,stride,indexStride,compare,context);
    Sort(static_cast<Record*>(a),static_cast<uint16_t*>(b),n);
    return 1;
}
}
bool Install(bool enabled) {
    if(!enabled) return true;
#if defined(_M_IX86) || defined(__i386__)
    if(!IsProcessorFeaturePresent(PF_XMMI_INSTRUCTIONS_AVAILABLE)) return false;
    auto* base=reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    if(reinterpret_cast<uintptr_t>(base)!=0x400000) return false;
    auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0) return false;
    auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
       nt->OptionalHeader.SizeOfImage<0x1511fa) return false;
    auto* site=reinterpret_cast<uint8_t*>(kCall);
    if(std::memcmp(site,kExpected,sizeof(kExpected)) ||
       std::memcmp(site-sizeof(kContext),kContext,sizeof(kContext)) ||
       std::memcmp(reinterpret_cast<const void*>(kComparator),kCompareBytes,sizeof(kCompareBytes)) ||
       std::memcmp(reinterpret_cast<const void*>(0x004c7760),kPartitionPrefix,sizeof(kPartitionPrefix))) return false;
    uint8_t patch[5]={0xe8};
    const uint32_t relative=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&SortParticles)-(kCall+5));
    std::memcpy(patch+1,&relative,4);
    DWORD old=0,ignored=0;
    if(!VirtualProtect(site,sizeof(patch),PAGE_EXECUTE_READWRITE,&old)) return false;
    std::memcpy(site,patch,sizeof(patch));
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(patch));
    VirtualProtect(site,sizeof(patch),old,&ignored);
    return true;
#else
    return false;
#endif
}
}
