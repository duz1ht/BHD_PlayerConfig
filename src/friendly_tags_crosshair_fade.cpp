#include "friendly_tags_crosshair_fade.h"
#include <windows.h>
#include <cstring>

namespace friendly_tags_crosshair_fade {
namespace {
constexpr uintptr_t kHook=0x0050BC61;
constexpr uint8_t kExpected[]={0xA1,0xC8,0x36,0x9F,0x00};
template<class T> T Read(uintptr_t addr) { return *reinterpret_cast<const T*>(addr); }
template<class T> T Fn(uintptr_t addr) { return reinterpret_cast<T>(addr); }
uint32_t __cdecl Fade(const int* frame,uint32_t color) {
    const auto player=Read<uintptr_t>(0x0096C290);
    const auto entry=uintptr_t(frame[-2]);
    if(!player||!entry) return color;
    const auto entity=Read<uintptr_t>(entry+0x20);
    if(!entity||Read<uint8_t>(entity+0xF6)!=Read<uint8_t>(player+0xF6)) return color;
    const int w=Read<int>(0x009F72C0),h=Read<int>(0x009F72C4),tagHeight=frame[-1];
    if(w<=0||h<=0||tagHeight<1||tagHeight>256) return color;
    double x=w/2,y=h/2;
    const bool firstPerson=Read<uintptr_t>(0x00BF01B0)==player&&Read<int>(0x007F2DD0)==0;
    const bool scoped=!firstPerson&&Fn<int(__cdecl*)()>(0x0052CE00)()&&Fn<int(__cdecl*)()>(0x00488D90)();
    if(!firstPerson&&!scoped) {
        const auto target=Fn<const void*(__cdecl*)(uintptr_t,int,int)>(0x00467950)(player,1,1);
        if(target) {
            int screen[3]{};
            Fn<void(__cdecl*)(const void*,const void*,void*)>(0x00560160)(reinterpret_cast<const void*>(0x007159EC),target,screen);
            Fn<int(__cdecl*)(int*)>(0x00502D60)(screen);
            x=std::clamp(screen[0],0,w-1);
            y=std::clamp(screen[1],0,h-1);
        }
    }
    return FadeColor(color,frame[-17]-x,frame[-16]+tagHeight*0.5-y,h);
}
void Branch(uint8_t*& p,uintptr_t target,uint8_t opcode) {
    const uint32_t relative=uint32_t(target-reinterpret_cast<uintptr_t>(p)-5);
    *p++=opcode; std::memcpy(p,&relative,4);p+=4;
}
}
bool Install(bool enabled) {
    if(!enabled) return true;
    static_assert(sizeof(void*)==4);
    if(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x00400000) return false;
    auto* hook=reinterpret_cast<uint8_t*>(kHook);
    if(std::memcmp(hook,kExpected,sizeof(kExpected))) return false;
    auto* stub=static_cast<uint8_t*>(VirtualAlloc(nullptr,64,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    if(!stub) return false;
    auto* p=stub;
    const uint8_t save[]={0x9C,0x60,0x56,0x55};
    std::memcpy(p,save,sizeof(save));p+=sizeof(save);
    Branch(p,reinterpret_cast<uintptr_t>(&Fade),0xE8);
    const uint8_t restore[]={0x83,0xC4,0x08,0x89,0x44,0x24,0x04,0x61,0x9D};
    std::memcpy(p,restore,sizeof(restore));p+=sizeof(restore);
    std::memcpy(p,kExpected,sizeof(kExpected));p+=sizeof(kExpected);
    Branch(p,kHook+sizeof(kExpected),0xE9);
    DWORD protection=0;
    if(!VirtualProtect(stub,64,PAGE_EXECUTE_READ,&protection)) {VirtualFree(stub,0,MEM_RELEASE);return false;}
    FlushInstructionCache(GetCurrentProcess(),stub,p-stub);
    if(!VirtualProtect(hook,5,PAGE_EXECUTE_READWRITE,&protection)) {VirtualFree(stub,0,MEM_RELEASE);return false;}
    p=hook;Branch(p,reinterpret_cast<uintptr_t>(stub),0xE9);
    FlushInstructionCache(GetCurrentProcess(),hook,5);
    DWORD ignored;VirtualProtect(hook,5,protection,&ignored);
    return true;
}
}
