#include "particle_batching.h"
#include <windows.h>
#include <cwchar>

namespace particle_batching {
#if defined(_MSC_VER) && defined(_M_IX86)
namespace {
static_assert(sizeof(MaterialKey)==8);
static_assert(sizeof(Counters)==20);
constexpr uint8_t kSwitchSignature[]={
    0x55,0x8b,0xec,0x56,0x57,0x8b,0xf9,0x8b,0x87,0x88,0x00,0x00,0x00,0x85,0xc0,0x74,
    0x11,0x8b,0x8f,0x84,0x00,0x00,0x00,0x8b,0x45,0x0c,0x2b,0xc8,0x89,0x8f,0x84,0x00,
    0x00,0x00,0x6a,0x00,0x8b,0xcf,0xe8,0xa5,0x09,0x00,0x00,0xe8,0x10,0xb2,0x05,0x00,
    0x8b,0x75,0x08,0x85,0xf6,0x75,0x26,0x68,0x00,0x00,0x50,0x10,0x6a,0x02,0xe8,0x5d,
    0x95,0x05,0x00,0x83,0xc4,0x04,0x50,0xe8,0x14,0x9f,0x05,0x00,0x83,0xc4,0x08,0x89,
    0x77,0x70,0x5f,0xb8,0x01,0x00,0x00,0x00,0x5e,0x5d,0xc2,0x08,0x00,0x6a,0x00,0x6a,
    0x03,0x6a,0x01,0xe8,0x28,0xae,0x05,0x00,0x8b,0x06,0x83,0xc4,0x0c,0x48,0x83,0xf8,
    0x05,0x77,0x13,0xff,0x24,0x85,0xf0,0xfd,0x54,0x00,0x6a,0x02,0xeb,0x0a,0x6a,0x03,
    0xeb,0x06,0x6a,0x01,0xeb,0x02,0x6a,0x00,0xe8,0x23,0xae,0x05,0x00,0x8b,0x4e,0x04,
    0x83,0xc4,0x04,0x68,0x00,0x00,0x50,0x00,0x51,0xe8,0xc2,0x9e,0x05,0x00,0x83,0xc4,
    0x08,0x89,0x77,0x70,0x5f,0xb8,0x01,0x00,0x00,0x00,0x5e,0x5d,0xc2,0x08,0x00
};
HANDLE g_mapping=nullptr;
Counters* g_counters=nullptr;
void InitTelemetry() {
    wchar_t name[96]{};
    swprintf_s(name,L"Local\\BHDParticleBatching_%lu",GetCurrentProcessId());
    g_mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Counters),name);
    if(!g_mapping)return;
    g_counters=static_cast<Counters*>(MapViewOfFile(g_mapping,FILE_MAP_WRITE,0,0,sizeof(Counters)));
    if(!g_counters){CloseHandle(g_mapping);g_mapping=nullptr;return;}
    *g_counters={kMagic,1,0,0,0};
}
void Count(uint32_t& n){InterlockedIncrement(reinterpret_cast<volatile LONG*>(&n));}
int __cdecl CheckEquivalent(const uint8_t* manager,const MaterialKey* next) {
    const auto* current=*reinterpret_cast<const MaterialKey* const*>(manager+0x70);
    // Native debug bounds rendering can interleave other draw state. Do
    // not widen batching on that path. Preserve the native null path too.
    const bool same=*reinterpret_cast<const uint32_t*>(manager+0x26c)==0 &&
                    Equivalent(current,next);
    if(g_counters) {
        Count(g_counters->candidates);
        if(same)Count(g_counters->merged);else Count(g_counters->rejected);
    }
    return same?1:0;
}
uintptr_t equal0=kSites[0].equal, different0=kSites[0].address+5;
uintptr_t equal1=kSites[1].equal, different1=kSites[1].address+5;
uintptr_t equal2=kSites[2].equal, different2=kSites[2].address+5;
// EAX: requested descriptor, ECX: particle manager. Keep all registers,
// stack, and x87 state intact; recreate CMP flags on the semantic equal
// path, preserve the actual native CMP flags on the unequal path.
#define BATCH_THUNK(name,eq,ne) \
    __declspec(naked) void name(){ \
        __asm { cmp dword ptr [ecx+70h],eax } \
        __asm { je already_equal } \
        __asm { pushfd } \
        __asm { pushad } \
        __asm { push eax } \
        __asm { push ecx } \
        __asm { call CheckEquivalent } \
        __asm { add esp,8 } \
        __asm { test eax,eax } \
        __asm { jz not_equal } \
        __asm { popad } \
        __asm { popfd } \
        __asm { cmp eax,eax } \
        __asm { already_equal: } \
        __asm { jmp dword ptr [eq] } \
        __asm { not_equal: } \
        __asm { popad } \
        __asm { popfd } \
        __asm { jmp dword ptr [ne] } \
    }
BATCH_THUNK(Thunk0,equal0,different0)
BATCH_THUNK(Thunk1,equal1,different1)
BATCH_THUNK(Thunk2,equal2,different2)
#undef BATCH_THUNK
}
#endif

bool Install(bool enabled,bool telemetry){
    if(!enabled)return true;
#if defined(_MSC_VER) && defined(_M_IX86)
    auto* base=reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    if(reinterpret_cast<uintptr_t>(base)!=0x400000)return false;
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0)return false;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.SizeOfImage<0x15b7bd)return false;
    if(std::memcmp(reinterpret_cast<const void*>(0x0054fd40),kSwitchSignature,sizeof(kSwitchSignature)))return false;
    constexpr size_t count=sizeof(kSites)/sizeof(kSites[0]);
    const uintptr_t targets[]={reinterpret_cast<uintptr_t>(&Thunk0),reinterpret_cast<uintptr_t>(&Thunk1),reinterpret_cast<uintptr_t>(&Thunk2)};
    uint8_t patches[count][5]{};
    for(size_t i=0;i<count;++i)
        if(!BuildPatch(kSites[i],reinterpret_cast<const uint8_t*>(kSites[i].address),sizeof(kSites[i].expected),targets[i],patches[i]))return false;
    DWORD old[count]{};
    size_t ready=0;
    for(;ready<count;++ready)
        if(!VirtualProtect(reinterpret_cast<void*>(kSites[ready].address),5,PAGE_EXECUTE_READWRITE,&old[ready]))break;
    const bool installed=ready==count;
    if(installed){
        if(telemetry)InitTelemetry();
        for(size_t i=0;i<count;++i){
            auto* p=reinterpret_cast<void*>(kSites[i].address);
            std::memcpy(p,patches[i],5);
            FlushInstructionCache(GetCurrentProcess(),p,5);
        }
    }
    while(ready){--ready;DWORD ignored;VirtualProtect(reinterpret_cast<void*>(kSites[ready].address),5,old[ready],&ignored);}
    return installed;
#else
    (void)telemetry;
    return false;
#endif
}
}
