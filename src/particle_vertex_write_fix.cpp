#include "particle_vertex_write_fix.h"
#include <windows.h>

namespace particle_vertex_write_fix {
namespace {
using TransformFn=float*(__stdcall*)(float*,const float*,const float*);

// Preserve the original transform dispatch and its intermediate float
// rounding. The original x87 addition order is retained, but its input
// now comes from cacheable stack memory, not the locked WRITEONLY buffer.
float* TransformAndStore(TransformFn transform,float* destination,
                         const float* local,const float* matrix,
                         const float* center) {
    alignas(16) float relative[4]{};
    transform(relative,local,matrix);
#if defined(_MSC_VER) && defined(_M_IX86)
    __asm {
        mov eax,center
        mov edx,destination
        lea ecx,relative
        fld dword ptr [eax]
        fadd dword ptr [ecx]
        fstp dword ptr [edx]
        fld dword ptr [eax+4]
        fadd dword ptr [ecx+4]
        fstp dword ptr [edx+4]
        fld dword ptr [eax+8]
        fadd dword ptr [ecx+8]
        fstp dword ptr [edx+8]
    }
#else
    destination[0]=center[0]+relative[0];
    destination[1]=center[1]+relative[1];
    destination[2]=center[2]+relative[2];
#endif
    return destination;
}
float* __stdcall WriteVertex(float* destination,const float* local,const float* matrix) {
    return TransformAndStore(reinterpret_cast<TransformFn>(0x005789d4),
        destination,local,matrix,reinterpret_cast<const float*>(0x00ee0e20));
}
}
bool Install(bool enabled) {
    if(!enabled) return true;
#if defined(_MSC_VER) && defined(_M_IX86)
    auto* base=reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    if(reinterpret_cast<uintptr_t>(base)!=0x00400000) return false;
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<=0) return false;
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
       nt->OptionalHeader.SizeOfImage<0x001789da) return false;
    constexpr uint8_t kThunk[]={0xff,0x25,0xb8,0x80,0x65,0x00};
    constexpr uint8_t kTail[]={0xd9,0x40,0x04,0xd8,0x40,0x14,0xd9,0x5e,0x14};
    if(std::memcmp(reinterpret_cast<const void*>(0x005789d4),kThunk,sizeof(kThunk))) return false;
    uint8_t patches[kPathCount][kMaxPatchSize]{};
    // Validate all three paths before changing any instruction.
    for(size_t i=0;i<kPathCount;++i) {
        const auto& path=kPaths[i];
        if(std::memcmp(reinterpret_cast<const void*>(path.resume),kTail,sizeof(kTail)) ||
           !BuildPatch(path,reinterpret_cast<const uint8_t*>(path.site),path.size,
                       reinterpret_cast<uintptr_t>(&WriteVertex),patches[i])) return false;
    }
    // Protect each unique page once. The oriented path crosses a page
    // boundary and shares its final page with the velocity-aligned path.
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const uintptr_t pageSize=info.dwPageSize;
    if(!pageSize) return false;
    struct Page {uintptr_t address; DWORD old;};
    Page pages[kPathCount*2]{};
    size_t count=0;
    for(const auto& path:kPaths) {
        const uintptr_t first=path.site-path.site%pageSize;
        const uintptr_t last=(path.resume-1)-(path.resume-1)%pageSize;
        for(uintptr_t address=first;address<=last;address+=pageSize) {
            bool known=false;
            for(size_t j=0;j<count;++j) if(pages[j].address==address) known=true;
            if(!known) {
                if(count>=kPathCount*2) return false;
                pages[count++].address=address;
            }
        }
    }
    size_t ready=0;
    for(;ready<count;++ready)
        if(!VirtualProtect(reinterpret_cast<void*>(pages[ready].address),pageSize,
                           PAGE_EXECUTE_READWRITE,&pages[ready].old)) break;
    const bool installed=ready==count;
    if(installed) for(size_t i=0;i<kPathCount;++i) {
        const auto& path=kPaths[i];
        auto* site=reinterpret_cast<void*>(path.site);
        std::memcpy(site,patches[i],path.size);
        FlushInstructionCache(GetCurrentProcess(),site,path.size);
    }
    while(ready) {
        --ready;
        DWORD ignored=0;
        VirtualProtect(reinterpret_cast<void*>(pages[ready].address),pageSize,
                       pages[ready].old,&ignored);
    }
    return installed;
#else
    return false;
#endif
}
}
