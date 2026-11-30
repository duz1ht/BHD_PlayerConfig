#include "audio_volume_fix.h"
#include <windows.h>
#include <cstring>
#include <cstdint>

namespace audio_volume_fix {
namespace {
constexpr uintptr_t kSite = 0x00562F82;
constexpr uintptr_t kNativeResume = 0x00562F90;
constexpr uintptr_t kFixedResume = 0x005630C1;
constexpr unsigned char kExpected[] = {
    0x8B,0x41,0x08,0x40,0x0F,0xAF,0x46,0x0C,0xC1,0xE8,0x08,0x89,0x45,0xF4
};
constexpr unsigned char kTail[] = {0x8B,0x45,0xF8,0x8B,0x55,0x08,0x83,0xC0,0x18};
extern "C" int __cdecl FixLayer(uintptr_t caller, const uint32_t* params,
                                 const uint32_t* sample, const uint16_t* group,
                                 uint32_t* output) {
    uint32_t referenceGain;
    switch (caller) {
        case 0x004BE8FC: referenceGain = 254; break; // SFX * per-call gain (Rotor or 255) >> 8
        case 0x004BE30B: case 0x004BE38F: case 0x004BE3E3:
        case 0x004BE5BE: case 0x00563271: referenceGain = 255; break;
        default: return 0;
    }
    const uint32_t gain = params[2];
    // Leave the exact original path in place at maximum and for unspatialized layers.
    // Limit to the verified 8-bit inputs and normal positive distance ranges.
    if (gain >= referenceGain || !group[2] || group[2] >= 0x8000 ||
        group[3] >= 0x8000 || params[4] >= 0x80000000u ||
        sample[3] > 255 || sample[4] > 255) return 0;
    const auto result = Compute(sample[3], sample[4], group[2], group[3],
                                params[4], gain, referenceGain);
    output[-2] = result.volume;
    output[-1] = result.auxiliary;
    return 1;
}

#if defined(_MSC_VER) && defined(_M_IX86)
__declspec(naked) void LayerHook() {
    __asm {
        pushfd
        pushad
        push dword ptr [ebp-8]
        push edi
        push esi
        push ecx
        push dword ptr [ebp+4]
        call FixLayer
        add esp,20
        test eax,eax
        jz native
        popad
        popfd
        push 005630C1h
        ret
    native:
        popad
        popfd
        mov eax,[ecx+8]
        inc eax
        imul eax,[esi+0Ch]
        shr eax,8
        mov [ebp-0Ch],eax
        push 00562F90h
        ret
    }
}
#endif
}
bool Install(bool enabled) {
    if (!enabled) return true;
#if defined(_MSC_VER) && defined(_M_IX86)
    auto* site = reinterpret_cast<unsigned char*>(kSite);
    if (std::memcmp(site,kExpected,sizeof(kExpected)) ||
        std::memcmp(reinterpret_cast<const void*>(kFixedResume),kTail,sizeof(kTail)))
        return false;
    unsigned char replacement[sizeof(kExpected)];
    std::memset(replacement,0x90,sizeof(replacement));
    replacement[0]=0xE9;
    const uint32_t rel = uint32_t(reinterpret_cast<uintptr_t>(&LayerHook) - (kSite+5));
    std::memcpy(replacement+1,&rel,sizeof(rel));
    DWORD old=0;
    if (!VirtualProtect(site,sizeof(replacement),PAGE_EXECUTE_READWRITE,&old)) return false;
    std::memcpy(site,replacement,sizeof(replacement));
    FlushInstructionCache(GetCurrentProcess(),site,sizeof(replacement));
    DWORD ignored;
    VirtualProtect(site,sizeof(replacement),old,&ignored);
    return true;
#else
    return false;
#endif
}
}
