#include "bandwidth_saving_policy.h"
#include "bandwidth_policy_config.h"
#include <windows.h>
#include <array>
#include <cstring>

namespace bandwidth_saving_policy {
namespace {
constexpr std::uintptr_t kBase = 0x400000;
constexpr std::uintptr_t kServer = 0x009F2190;
constexpr std::uintptr_t kMultiplayer = 0x009F2188;
constexpr std::uintptr_t kPlayers = 0x009ED600;
constexpr std::uintptr_t kEntityPool = 0x00715900;
constexpr std::uintptr_t kHintSite = 0x004AE86A;
constexpr std::uintptr_t kOrdinaryPriority = 0x004AEA1D;
constexpr std::size_t kPlayerStride = 0xAF33C;
constexpr std::size_t kEntityStride = 0x29C;
constexpr std::uint8_t kHintBytes[]{0x83,0xFB,0x02,0x89,0x5D,0xF8,0x7E,0x08,
    0xBB,0x02,0x00,0x00,0x00,0x89,0x5D,0xF8};
constexpr std::uintptr_t kDistanceSite = 0x004AEABE;
constexpr std::uintptr_t kScoreSite = 0x004AEB8C;
constexpr std::uintptr_t kTrajectoryCall = 0x004AF635;
constexpr std::uintptr_t kNativeTrajectory = 0x004A33D0;
constexpr std::uintptr_t kNativeSend = 0x0049FCD0;
constexpr std::uintptr_t kLocalConnection = 0x0065DCB4;
constexpr std::uintptr_t kTransportPending = 0x00ECE278;
constexpr std::uint8_t kPlayerLimitBytes[]{0x83,0xFF,0x0A,0x0F,0x8D,0xA9,0,0,0};
constexpr std::uint8_t kWorldLimitBytes[]{0x83,0xF8,0x08,0x89,0x45,0xF8,0x7D,0x1B};
constexpr std::uint8_t kEventLimitBytes[]{0x83,0xFE,0x0C,0x7D,0x52};
constexpr std::uint8_t kPlayerSendBytes[]{0xE8,0xC5,0x0E,0xFF,0xFF};
constexpr std::uint8_t kWorldSendBytes[]{0xE8,0x75,0x07,0xFF,0xFF};
constexpr std::uint8_t kEventSendBytes[]{0xE8,0x1A,0x06,0xFF,0xFF};

constexpr std::uint8_t kDistanceBytes[]{
    0x81,0xFB,0xE8,0x03,0,0,0x0F,0x8F,0x05,0x01,0,0};
constexpr std::uint8_t kScoreBytes[]{
    0xB8,0x67,0x66,0x66,0x66,0xF7,0xEB,0xC1,0xFA,0x02,0x8B,0xC2,
    0xC1,0xE8,0x1F,0x03,0xD0,0x83,0xFA,0x64,0x7E,0x05,0xBA,0x64,0,0,0,
    0xB8,0x64,0,0,0,0x2B,0xC2,0x0F,0xAF,0xC1,0x85,0xFF,0x74,0x03,
    0x8D,0x04,0x40,0x8B,0x4D,0xE8,0x85,0xC9,0x74,0x07,0x8D,0x0C,0x40,
    0x8B,0xC1,0xD1,0xF8};
constexpr std::uint8_t kTrajectoryBytes[]{0xE8,0x96,0x3D,0xFF,0xFF};
static_assert(sizeof(kScoreBytes) == 0x3A);

SpatialSettings g_settings{};
bool g_installed = false;
volatile LONG g_admitted[3]{};
volatile LONG g_rejected[3]{};

bool IsServer() {
    return Active(*reinterpret_cast<const int*>(kServer) != 0,
                  *reinterpret_cast<const int*>(kMultiplayer) != 0);
}

int __cdecl Score(int distance, int angle, int visible, int differentTeam,
                 const std::uint8_t* recipient, int candidateIndex) {
    const auto* list = *reinterpret_cast<const int* const*>(kPlayers);
    const int count = list ? list[0] : 0;
    const int cursor = recipient ? recipient[0x68C7] : -1;
    return PlayerScore(g_settings, distance, angle, visible != 0, differentTeam != 0,
                       candidateIndex, cursor, count);
}

// Reproduce only the forced-priority prefix for non-original hint budgets.
// Native ordinary scoring and the downstream selection/serialization remain intact.
int __cdecl ApplyClientPriority(std::uint8_t* recipient) {
    if (!IsServer() || !recipient || g_settings.clientPriorityBudget == kNativeClientPriorityBudget)
        return 0;
    const auto read32=[](const std::uint8_t* p) { std::uint32_t v; std::memcpy(&v,p,4); return v; };
    const auto* list=*reinterpret_cast<const std::uint8_t* const*>(kPlayers);
    if (!list) return 0;
    const auto count=read32(list);
    auto* records=reinterpret_cast<std::uint8_t*>(read32(list+4));
    if (!records || count==0 || count>kMaxPriorityPlayers) return 0;
    const auto start=reinterpret_cast<std::uintptr_t>(records);
    const auto target=reinterpret_cast<std::uintptr_t>(recipient);
    if (target<start || target-start>=count*kPlayerStride || (target-start)%kPlayerStride!=0) return 0;
    const auto ownEntity=read32(recipient+0x18);
    if (!ownEntity) return 0;
    const auto entityBase=*reinterpret_cast<const std::uintptr_t*>(kEntityPool);
    if (!entityBase) return 0;
    std::array<PriorityCandidate,kMaxPriorityPlayers> candidates{};
    for (std::uint32_t i=0;i<count;++i) {
        const auto* record=records+i*kPlayerStride;
        const auto entity=read32(record+0x18);
        if (record==recipient || !record[0x68C4] || read32(record+0x68E8)!=8 || !entity || entity==ownEntity)
            continue;
        if (*reinterpret_cast<const std::uint8_t*>(entity+0x20)&2) continue;
        candidates[i].eligible=true;
        if (entity>=entityBase && (entity-entityBase)%kEntityStride==0 && (entity-entityBase)/kEntityStride<256)
            candidates[i].entityId=static_cast<int>((entity-entityBase)/kEntityStride);
    }
    const auto plan=PlanClientPriority(candidates,static_cast<int>(count),recipient[0x68C7],
        recipient+0x6930,recipient[0x692F],g_settings.clientPriorityBudget,g_settings.budgets.player);
    for (std::uint32_t i=0;i<count;++i) {
        const int score=plan.forced[i] ? kForcedPriority : 0;
        std::memcpy(records+i*kPlayerStride+0xADB38,&score,sizeof(score));
    }
    recipient[0x68C7]=static_cast<std::uint8_t>(plan.cursor);
    recipient[0x692F]=0; // consume the pending list even when disabled
    return 1;
}

int __cdecl ScoreTrajectory(void* event, void* recipient) {
    using Native = int (__cdecl*)(void*, void*);
    const int native = reinterpret_cast<Native>(kNativeTrajectory)(event, recipient);
    return IsServer() ? TrajectoryScore(native, g_settings.trajectory) : native;
}

// Only extra entries are subject to admission; native entries retain their
// existing send behavior. The serialized size is known at these call sites.
int __cdecl AdmitExtra(int pathValue, int index, const std::uint8_t* recipient, int payload) {
    const auto path = static_cast<BudgetPath>(pathValue);
    if (index < NativeBudget(path)) return 1;
    const bool allowed = IsServer() && recipient && index < g_settings.budgets.Limit(path)
        && *reinterpret_cast<const int*>(recipient+0x10) != *reinterpret_cast<const int*>(kLocalConnection)
        && *reinterpret_cast<const int*>(kTransportPending) >= 0
        && *reinterpret_cast<const int*>(kTransportPending) <= 2047
        && ExtraFits(path,InspectBudgetQueue(recipient+0x6964),payload);
    InterlockedIncrement(allowed ? &g_admitted[pathValue] : &g_rejected[pathValue]);
    return allowed ? 1 : 0;
}

std::uint32_t Hash(std::uintptr_t address, std::size_t size) {
    auto* p = reinterpret_cast<const std::uint8_t*>(address);
    std::uint32_t hash = 2166136261u;
    while (size--) hash = (hash ^ *p++) * 16777619u;
    return hash;
}

void Relative(std::uint8_t* p, std::uintptr_t destination) {
    const auto delta = static_cast<std::uint32_t>(destination - reinterpret_cast<std::uintptr_t>(p + 4));
    std::memcpy(p, &delta, 4);
}

// Small x86 stubs keep the native distance/angle/LOS calculation and use
// its actual intermediate registers. No x87 values are live at either site.
struct Emitter {
    std::uint8_t* p;
    void Byte(std::uint8_t b) { *p++ = b; }
    void Dword(std::uint32_t d) { std::memcpy(p, &d, 4); p += 4; }
    void Bytes(const std::uint8_t* b, std::size_t n) { std::memcpy(p,b,n); p += n; }
    void Jump(std::uintptr_t target) { Byte(0xE9); Relative(p,target); p += 4; }
    void Call(std::uintptr_t target) { Byte(0xE8); Relative(p,target); p += 4; }
    std::uint8_t* JeZero(std::uintptr_t address) {
        Byte(0x83); Byte(0x3D); Dword(static_cast<std::uint32_t>(address)); Byte(0);
        Byte(0x0F); Byte(0x84); auto* rel=p; Dword(0); return rel;
    }
};

void BuildDistance(std::uint8_t* code) {
    Emitter e{code};
    auto* notServer = e.JeZero(kServer);
    auto* notMultiplayer = e.JeZero(kMultiplayer);
    e.Jump(kDistanceSite + sizeof(kDistanceBytes));
    const auto fallback = reinterpret_cast<std::uintptr_t>(e.p);
    Relative(notServer, fallback); Relative(notMultiplayer, fallback);
    e.Bytes(kDistanceBytes, 6); // cmp ebx,1000
    e.Byte(0x0F); e.Byte(0x8F); Relative(e.p,0x004AEBCF); e.p += 4;
    e.Jump(kDistanceSite + sizeof(kDistanceBytes));
}

void BuildScore(std::uint8_t* code) {
    Emitter e{code};
    auto* notServer = e.JeZero(kServer);
    auto* notMultiplayer = e.JeZero(kMultiplayer);
    // push index, recipient, different team, LOS, angle weight, distance.
    const std::uint8_t args[]{0xFF,0x75,0xFC,0xFF,0x75,0x08,0xFF,0x75,0xE8,0x57,0x51,0x53};
    e.Bytes(args,sizeof(args));
    e.Call(reinterpret_cast<std::uintptr_t>(&Score));
    const std::uint8_t cleanup[]{0x83,0xC4,0x18};
    e.Bytes(cleanup,sizeof(cleanup));
    e.Jump(kScoreSite + sizeof(kScoreBytes));
    const auto fallback = reinterpret_cast<std::uintptr_t>(e.p);
    Relative(notServer,fallback); Relative(notMultiplayer,fallback);
    // All short branches in the original arithmetic block are internal or
    // point to its end. Copying the complete block preserves them.
    e.Bytes(kScoreBytes,sizeof(kScoreBytes));
    e.Jump(kScoreSite + sizeof(kScoreBytes));
}

void BuildClientPriority(std::uint8_t* code) {
    Emitter e{code};
    // At the native prefix EDX is the recipient. EBP locals and all GPRs
    // are restored; the ordinary scoring block initializes its own counters.
    e.Byte(0x60); // pushad
    e.Byte(0x52); // push edx
    e.Call(reinterpret_cast<std::uintptr_t>(&ApplyClientPriority));
    const std::uint8_t result[]{0x83,0xC4,0x04,0x85,0xC0,0x61,0x74,0x05};
    e.Bytes(result,sizeof(result));
    e.Jump(kOrdinaryPriority);
    // Original short JLE targets the end of this complete copied block.
    e.Bytes(kHintBytes,sizeof(kHintBytes));
    e.Jump(kHintSite+sizeof(kHintBytes));
}

struct BudgetSite {
    BudgetPath path;
    std::uintptr_t limitAddress, endAddress, sendAddress, periodicReturn;
    const std::uint8_t* limitBytes;
    std::size_t limitSize;
    const std::uint8_t* sendBytes;
    std::uint8_t compareRegister;
};
constexpr BudgetSite kBudgetSites[]{
    {BudgetPath::Player,0x4AED79,0x4AEE2B,0x4AEE06,0x4AE0C5,kPlayerLimitBytes,sizeof(kPlayerLimitBytes),kPlayerSendBytes,0xFF},
    {BudgetPath::Trajectory,0x4AF673,0x4AF6CA,0x4AF6B1,0x4AE0CB,kEventLimitBytes,sizeof(kEventLimitBytes),kEventSendBytes,0xFE},
    {BudgetPath::World,0x4AF562,0x4AF585,0x4AF556,0x4AE0DD,kWorldLimitBytes,sizeof(kWorldLimitBytes),kWorldSendBytes,0xF8},
};

void BuildBudgetLimit(const BudgetSite& site, int limit, std::uint8_t* code) {
    Emitter e{code};
    // World increments EAX and stores it before its conditional branch.
    if (site.path == BudgetPath::World) {
        const std::uint8_t store[]{0x89,0x45,0xF8}; e.Bytes(store,sizeof(store));
    }
    auto* notServer=e.JeZero(kServer);
    auto* notMultiplayer=e.JeZero(kMultiplayer);
    // Preserve native budgets in incidental calls (spawn/attachment paths).
    e.Byte(0x81); e.Byte(0x7D); e.Byte(0x04); e.Dword(static_cast<std::uint32_t>(site.periodicReturn));
    e.Byte(0x0F); e.Byte(0x85); auto* notPeriodic=e.p; e.Dword(0);
    auto compareAndBranch=[&](int value) {
        e.Byte(0x83); e.Byte(site.compareRegister); e.Byte(static_cast<std::uint8_t>(value));
        e.Byte(0x0F); e.Byte(0x8D); Relative(e.p,site.endAddress); e.p+=4;
        e.Jump(site.limitAddress+site.limitSize);
    };
    compareAndBranch(limit);
    const auto fallback=reinterpret_cast<std::uintptr_t>(e.p);
    Relative(notServer,fallback); Relative(notMultiplayer,fallback); Relative(notPeriodic,fallback);
    compareAndBranch(NativeBudget(site.path));
}

void BuildBudgetSend(const BudgetSite& site, std::uint8_t* code) {
    Emitter e{code};
    // Entry is a replacement CALL with the five native arguments still on the
    // stack. PUSHAD saves every GPR; payload is then at ESP+0x34.
    e.Byte(0x60);
    const std::uint8_t payload[]{0xFF,0x74,0x24,0x34}; e.Bytes(payload,sizeof(payload));
    if (site.path == BudgetPath::World) {
        const std::uint8_t args[]{0xFF,0x75,0x08,0xFF,0x75,0xF8}; e.Bytes(args,sizeof(args));
    } else {
        e.Byte(0x53); // recipient EBX
        e.Byte(site.path == BudgetPath::Player ? 0x57 : 0x56); // index EDI or ESI
    }
    e.Byte(0x6A); e.Byte(static_cast<std::uint8_t>(site.path));
    e.Call(reinterpret_cast<std::uintptr_t>(&AdmitExtra));
    const std::uint8_t result[]{0x83,0xC4,0x10,0x85,0xC0,0x61,0x74,0x05};
    e.Bytes(result,sizeof(result));
    e.Jump(kNativeSend); // tail call: original return address and arguments intact
    e.Byte(0x33); e.Byte(0xC0); e.Byte(0xC3); // reject only the extra entry
}

struct Patch {
    std::uintptr_t address;
    const std::uint8_t* expected;
    std::size_t size;
    std::uintptr_t destination;
    std::uint8_t opcode;
};

bool SupportedImage() {
    auto* base = reinterpret_cast<const std::uint8_t*>(GetModuleHandleW(nullptr));
    if (reinterpret_cast<std::uintptr_t>(base) != kBase) return false;
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 || dos->e_lfanew > 4096) return false;
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
    return nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.Machine == IMAGE_FILE_MACHINE_I386
        && nt->OptionalHeader.SizeOfImage == 0xB72000
        && Hash(0x4AE850,0x3AB) == 0x4953BFDAu
        && Hash(0x4AF590,0x149) == 0x30D4EBD8u
        && Hash(kNativeTrajectory,0x130) == 0xFC1D3DF3u
        && Hash(0x4AEC00,0x230) == 0x4C379AB9u
        && Hash(0x4AF220,0x36C) == 0x62063EDDu
        && Hash(0x432640,0x150) == 0xBD115573u
        && Hash(0x4A4030,0x1C0) == 0x0A69E838u;
}
} // namespace

QueueLoad InspectBudgetQueue(const std::uint8_t* queue) {
    if (!queue || queue[0x18]) return {};
    const auto read32=[](const std::uint8_t* p) { std::uint32_t v; std::memcpy(&v,p,4); return v; };
    const auto free=read32(queue+8), used=read32(queue+0x14);
    if (free>kQueueNodes || used>kQueueNodes || free+used!=kQueueNodes) return {};
    constexpr std::uintptr_t stride=0x29C;
    const auto start=reinterpret_cast<std::uintptr_t>(queue+0x2C);
    const auto end=start+stride*kQueueNodes;
    const auto inPool=[&](std::uintptr_t n){return n>=start && n<end && (n-start)%stride==0;};
    const auto freeHead=static_cast<std::uintptr_t>(read32(queue));
    if (free) {
        if (!inPool(freeHead)) return {};
        const auto* head=reinterpret_cast<const std::uint8_t*>(freeHead);
        if (read32(head)!=reinterpret_cast<std::uintptr_t>(queue) || read32(head+4)!=0 || head[0x17]) return {};
    } else if (freeHead!=0) return {};
    std::uintptr_t node=read32(queue+0x0C), previous=0;
    int unsent=0;
    for (std::uint32_t i=0;i<used;++i) {
        if (!inPool(node) || node==freeHead) return {};
        const auto* p=reinterpret_cast<const std::uint8_t*>(node);
        if (read32(p)!=reinterpret_cast<std::uintptr_t>(queue) || read32(p+4)!=previous || !p[0x17]) return {};
        std::uint16_t size; std::memcpy(&size,p+0x14,2);
        if (size>kMaxPayload) return {};
        if (read32(p+0x0C)==0) unsent+=size+kPackingAllowance;
        previous=node; node=read32(p+8);
    }
    if (node!=0 || previous!=read32(queue+0x10)) return {};
    return {static_cast<int>(free),unsent,true};
}

BudgetCounters ReadBudgetCounters() {
    BudgetCounters result{};
    for (int i=0;i<3;++i) {
        result.admitted[i]=static_cast<std::uint32_t>(InterlockedCompareExchange(&g_admitted[i],0,0));
        result.rejected[i]=static_cast<std::uint32_t>(InterlockedCompareExchange(&g_rejected[i],0,0));
    }
    return result;
}

SpatialSettings Read(const wchar_t* path) {
    return bandwidth_policy_config::ToSettings(bandwidth_policy_config::ReadValues(path));
}

bool Install(SpatialSettings settings) {
    static_assert(sizeof(void*) == 4);
    settings = Normalize(settings);
    if (settings.Original()) return !g_installed;
    if (g_installed || !SupportedImage()) return false;

    constexpr std::size_t codeSize = 1152;
    auto* code = static_cast<std::uint8_t*>(VirtualAlloc(nullptr,codeSize,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    if (!code) return false;
    BuildDistance(code);
    BuildScore(code+64);
    BuildClientPriority(code+1024);
    for (std::size_t i=0;i<3;++i) {
        const auto& site=kBudgetSites[i];
        BuildBudgetLimit(site,settings.budgets.Limit(site.path),code+256+i*256);
        BuildBudgetSend(site,code+384+i*256);
    }
    DWORD old = 0;
    if (!VirtualProtect(code,codeSize,PAGE_EXECUTE_READ,&old)) {
        VirtualFree(code,0,MEM_RELEASE); return false;
    }
    FlushInstructionCache(GetCurrentProcess(),code,codeSize);

    std::array<Patch,10> patches{};
    std::size_t count=0;
    if (settings.distance != 100)
        patches[count++]={kDistanceSite,kDistanceBytes,sizeof(kDistanceBytes),reinterpret_cast<std::uintptr_t>(code),0xE9};
    if (!settings.PlayerOriginal())
        patches[count++]={kScoreSite,kScoreBytes,sizeof(kScoreBytes),reinterpret_cast<std::uintptr_t>(code+64),0xE9};
    if (settings.trajectory != 100)
        patches[count++]={kTrajectoryCall,kTrajectoryBytes,sizeof(kTrajectoryBytes),reinterpret_cast<std::uintptr_t>(&ScoreTrajectory),0xE8};

    for (std::size_t i=0;i<3;++i) {
        const auto& site=kBudgetSites[i];
        if (settings.budgets.Limit(site.path)==NativeBudget(site.path)) continue;
        patches[count++]={site.limitAddress,site.limitBytes,site.limitSize,reinterpret_cast<std::uintptr_t>(code+256+i*256),0xE9};
        patches[count++]={site.sendAddress,site.sendBytes,5,reinterpret_cast<std::uintptr_t>(code+384+i*256),0xE8};
    }

    if (settings.clientPriorityBudget != kNativeClientPriorityBudget)
        patches[count++]={kHintSite,kHintBytes,sizeof(kHintBytes),reinterpret_cast<std::uintptr_t>(code+1024),0xE9};

    // Validate every site and acquire all protections before changing any byte.
    for (std::size_t i=0;i<count;++i) {
        const auto& p=patches[i];
        if (std::memcmp(reinterpret_cast<const void*>(p.address),p.expected,p.size)!=0) {
            VirtualFree(code,0,MEM_RELEASE); return false;
        }
    }
    std::array<DWORD,10> protections{};
    std::size_t ready=0;
    for (;ready<count;++ready) {
        const auto& p=patches[ready];
        if (!VirtualProtect(reinterpret_cast<void*>(p.address),p.size,PAGE_EXECUTE_READWRITE,&protections[ready])) break;
    }
    const bool success=ready==count;
    if (success) {
        g_settings=settings;
        for (std::size_t i=0;i<count;++i) {
            const auto& p=patches[i];
            auto* target=reinterpret_cast<std::uint8_t*>(p.address);
            target[0]=p.opcode; Relative(target+1,p.destination);
            std::memset(target+5,0x90,p.size-5);
            FlushInstructionCache(GetCurrentProcess(),target,p.size);
        }
        g_installed=true;
    }
    while (ready) {
        --ready;
        const auto& p=patches[ready];
        DWORD ignored=0;
        VirtualProtect(reinterpret_cast<void*>(p.address),p.size,protections[ready],&ignored);
    }
    if (!success) VirtualFree(code,0,MEM_RELEASE);
    return success;
}
} // namespace bandwidth_saving_policy
