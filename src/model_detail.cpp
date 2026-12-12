#include "model_detail.h"

#include <windows.h>

#include <array>
#include <cstring>

namespace model_detail {
namespace {

constexpr std::uintptr_t kImageBase = 0x00400000;
constexpr std::uintptr_t kNativeObjectDetail = 0x009F20B8;
constexpr std::size_t kTrampolineSize = 32;

struct Site {
    std::uintptr_t address;
    std::array<std::uint8_t, 5> expected;
    std::uintptr_t greaterTarget = 0;
};

// These signatures include the first comparison with the model's LOD thresholds.
// Each site is after the native minimum-visibility comparison.
constexpr std::array<Site, 3> kSites{{
    {0x004F3D4A, {0x3B, 0x46, 0x20, 0x7F, 0x31}, 0x004F3D80},
    {0x005218EB, {0x8B, 0x4E, 0x20, 0x3B, 0xC1}},
    {0x00521EB8, {0x8B, 0x4E, 0x20, 0x3B, 0xC1}},
}};

Profile activeProfile = Profile::Original;

int __cdecl ScaleForRender(int metric) {
    return ScaleMetric(metric, *reinterpret_cast<const int*>(kNativeObjectDetail), activeProfile);
}

void WriteRelative(std::uint8_t* displacement, std::uintptr_t target) {
    const auto delta = static_cast<std::uint32_t>(target - reinterpret_cast<std::uintptr_t>(displacement + 4));
    std::memcpy(displacement, &delta, sizeof(delta));
}

void BuildTrampoline(const Site& site, std::uint8_t* code) {
    // Save ECX and EDX, pass EAX to ScaleForRender, then keep its result in EAX.
    const std::uint8_t prologue[]{0x51, 0x52, 0x50, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x04, 0x5A, 0x59};
    std::memcpy(code, prologue, sizeof(prologue));
    WriteRelative(code + 4, reinterpret_cast<std::uintptr_t>(&ScaleForRender));
    auto* next = code + sizeof(prologue);

    const std::size_t compareBytes = site.greaterTarget ? 3 : site.expected.size();
    std::memcpy(next, site.expected.data(), compareBytes);
    next += compareBytes;
    if (site.greaterTarget) {
        // Replay the relocated short JG as a near JG.
        *next++ = 0x0F;
        *next++ = 0x8F;
        WriteRelative(next, site.greaterTarget);
        next += 4;
    }
    *next++ = 0xE9;
    WriteRelative(next, site.address + site.expected.size());
}

}  // namespace

bool Install(Profile profile) {
    if (profile == Profile::Original) return true;
    static_assert(sizeof(void*) == 4);
    const auto* base = reinterpret_cast<const std::uint8_t*>(GetModuleHandleW(nullptr));
    if (reinterpret_cast<std::uintptr_t>(base) != kImageBase) return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->OptionalHeader.SizeOfImage < kNativeObjectDetail - kImageBase + sizeof(int)) return false;

    for (const auto& site : kSites) {
        if (std::memcmp(reinterpret_cast<const void*>(site.address),
                        site.expected.data(), site.expected.size()) != 0) return false;
    }

    constexpr auto size = kSites.size() * kTrampolineSize;
    auto* code = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!code) return false;
    for (std::size_t i = 0; i < kSites.size(); ++i) {
        BuildTrampoline(kSites[i], code + i * kTrampolineSize);
    }
    DWORD writable = 0;
    if (!VirtualProtect(code, size, PAGE_EXECUTE_READ, &writable)) {
        VirtualFree(code, 0, MEM_RELEASE);
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), code, size);

    std::array<DWORD, kSites.size()> protections{};
    std::size_t ready = 0;
    for (; ready < kSites.size(); ++ready) {
        const auto& site = kSites[ready];
        if (!VirtualProtect(reinterpret_cast<void*>(site.address), site.expected.size(),
                            PAGE_EXECUTE_READWRITE, &protections[ready])) break;
    }
    const bool installed = ready == kSites.size();
    if (installed) {
        activeProfile = profile;
        for (std::size_t i = 0; i < kSites.size(); ++i) {
            auto* target = reinterpret_cast<std::uint8_t*>(kSites[i].address);
            *target = 0xE9;
            WriteRelative(target + 1, reinterpret_cast<std::uintptr_t>(code + i * kTrampolineSize));
            FlushInstructionCache(GetCurrentProcess(), target, kSites[i].expected.size());
        }
    }
    while (ready) {
        --ready;
        const auto& site = kSites[ready];
        DWORD ignored = 0;
        VirtualProtect(reinterpret_cast<void*>(site.address), site.expected.size(), protections[ready], &ignored);
    }
    if (!installed) VirtualFree(code, 0, MEM_RELEASE);
    return installed;
}

}  // namespace model_detail
