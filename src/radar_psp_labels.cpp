#include "radar_psp_labels.h"
#include "hud_aspect_ratio.h"
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace radar_psp_labels {
namespace {
// Verified against dfbhd.exe x86. Hook call sites, not whole shared renderers.
constexpr uintptr_t kBase=0x00400000;
constexpr uintptr_t kRadarObjects=0x005099F9;
constexpr uintptr_t kSpawnObject=0x0051E009;
constexpr uintptr_t kIconQuad=0x00507466;
constexpr uintptr_t kRestoreClip=0x00509F1E;
constexpr uintptr_t kAfterCompass=0x005026B0;
bool extendedLabels=false;
constexpr uintptr_t kList=0x00D068F8;
constexpr uintptr_t kEntityBase=0x00715900;
constexpr uintptr_t kLocalPlayer=0x0096C290;
constexpr uintptr_t kFont=0x0095B9BC;
constexpr unsigned kEntries=512;
constexpr unsigned kStride=0x2c;
constexpr unsigned kEntitySize=0x29c;
template<class T> T Read(uintptr_t address) { return *reinterpret_cast<const T*>(address); }
template<class T> T Fn(uintptr_t address) { return reinterpret_cast<T>(address); }

struct Label { uintptr_t entity; uint8_t letter; bool drawn; Point center; bool projected; Point projectedCenter; };
struct State {
    Label labels[kEntries];
    unsigned count;
    int current;
    bool capturing;
    Bounds bounds;
};
thread_local State s{};
using DrawObjectsFn=void(__cdecl*)(int,int,int,int,uint32_t,uint32_t);
using DrawObjectFn=void(__cdecl*)(uintptr_t,int,int,int,int,uint32_t,uint32_t,uint32_t,uint32_t);
using DrawBuildingFn=void(__cdecl*)(uintptr_t,int,int,int,int,uint32_t,uint32_t);
using ProjectFn=void(__cdecl*)(float*,const void*);
using DrawQuadFn=int(__cdecl*)(uintptr_t,const float*,uint32_t,uint32_t);
using ClipFn=void(__cdecl*)(const void*);
using TextFn=void(__cdecl*)(uintptr_t,int,int,const char*,uint32_t,uint32_t);
using WidthFn=int(__cdecl*)(const char*,uintptr_t);
using HeightFn=int(__cdecl*)(int,uintptr_t);
using SteadyFn=int(__cdecl*)();
using MatrixFn=void(__cdecl*)(void*,const void*);
using TransformFn=void(__cdecl*)(const void*,const void*,void*);
using CompassFn=void(__cdecl*)(int,int,int,int);

Point ProjectIconCenter(uintptr_t entity) {
    // Match the native icon routine's position, including its local offset.
    int matrix[16]{},world[3]{};
    float screen[3]{};
    Fn<MatrixFn>(0x0055EEE0)(matrix,reinterpret_cast<const void*>(entity+8));
    Fn<TransformFn>(0x00560160)(matrix,reinterpret_cast<const void*>(entity+0x268),world);
    Fn<ProjectFn>(0x00540E70)(screen,world);
    return {screen[0],screen[1]};
}

void __cdecl RadarObjects(int left,int top,int right,int bottom,uint32_t angle,uint32_t alpha) {
    s.count=0;
    s.current=-1;
    s.bounds={float(left),float(top),float(right),float(bottom)};
    const auto base=Read<uintptr_t>(kEntityBase);
    uint8_t letter='A';
    if (base) {
        for (unsigned i=0;i<kEntries;++i) {
            const int id=Read<int>(kList+i*kStride);
            if (id<0 || id>65535) continue;
            const auto entity=base+uintptr_t(id)*kEntitySize;
            const auto def=Read<uintptr_t>(entity+0x24);
            if (!def || !(Read<uint32_t>(def+0x34)&0x40000)) continue;
            s.labels[s.count++]={entity,letter++,false,{},false,{}};
        }
    }
    s.capturing=true;
    Fn<DrawObjectsFn>(0x0051DEA0)(left,top,right,bottom,angle,alpha);
    s.capturing=false;
    s.current=-1;
}

void __cdecl SpawnObject(uintptr_t entity,int left,int top,int right,int bottom,
                         uint32_t angle,uint32_t alpha,uint32_t color,uint32_t icon) {
    const int previous=s.current;
    if (s.capturing) {
        s.current=-1;
        for (unsigned i=0;i<s.count;++i) {
            if (s.labels[i].entity==entity) {
                s.current=int(i);
                if (extendedLabels) {
                    auto& label=s.labels[i];
                    label.projectedCenter=ProjectIconCenter(entity);
                    label.projected=std::isfinite(label.projectedCenter.x)&&std::isfinite(label.projectedCenter.y);
                }
                break;
            }
        }
    }
    Fn<DrawObjectFn>(0x00506F00)(entity,left,top,right,bottom,angle,alpha,color,icon);
    s.current=previous;
}

int __cdecl IconQuad(uintptr_t texture,const float* quad,uint32_t color,uint32_t icon) {
    const int result=Fn<DrawQuadFn>(0x005ACEB0)(texture,quad,color,icon);
    if (result>=0 && s.capturing && s.current>=0) {
        auto& label=s.labels[s.current];
        label.center=QuadCenter(quad);
        label.drawn=true;
    }
    return result;
}

void __cdecl BuildingIcon(uintptr_t entity,int left,int top,int right,int bottom,
                          uint32_t angle,uint32_t alpha) {
    const auto beforeLines=Read<uint32_t>(0x00BF6EFC);
    const auto beforeTriangles=Read<uint32_t>(0x00BF6F00);
    Fn<DrawBuildingFn>(0x005067D0)(entity,left,top,right,bottom,angle,alpha);
    if (s.capturing && s.current>=0 &&
        (beforeLines!=Read<uint32_t>(0x00BF6EFC) || beforeTriangles!=Read<uint32_t>(0x00BF6F00))) {
        float p[3]{};
        Fn<ProjectFn>(0x00540E70)(p,reinterpret_cast<const void*>(entity+8));
        auto& label=s.labels[s.current];
        label.center={p[0],p[1]};
        label.drawn=true;
    }
}

void DrawLabels(bool extended) {
    // Extended labels are drawn after the radar restores its main viewport
    // and after the compass ring; normal labels retain the original draw path.
    const auto player=Read<uintptr_t>(kLocalPlayer);
    if (s.count && player && Read<uintptr_t>(kFont)) {
        const auto team=Read<uint8_t>(player+0xf6);
        const unsigned phase=Read<uint32_t>(0x007C72D0)-8u;
        const bool steady=Fn<SteadyFn>(0x004257B0)()!=0;
        for (unsigned i=0;i<s.count;++i) {
            const auto& label=s.labels[i];
            if (!label.letter || (!label.drawn && (!extended || !label.projected))) continue;
            Point center=label.drawn?label.center:label.projectedCenter;
            if (!std::isfinite(center.x)||!std::isfinite(center.y)) continue;
            const char text[2]={static_cast<char>(label.letter),0};
            const int w=Fn<WidthFn>(0x004F7080)(text,kFont);
            const int h=Fn<HeightFn>(0x004F70B0)(label.letter,kFont);
            if (w<=0 || h<=0 || w>256 || h>256) continue;
            const float x0=center.x-w*0.5f,y0=center.y-h*0.5f;
            const bool fullyInside=Fits(s.bounds,{x0-1,y0-1,x0+w+1,y0+h+1});
            if (!extended && !fullyInside) continue;
            // Do not resurrect an icon suppressed within the native radar.
            if (extended && !label.drawn && fullyInside) continue;
            if (extended) center=LimitToCircle(s.bounds,center);
            const float x=center.x-w*0.5f,y=center.y-h*0.5f;
            auto color=LabelColor(Read<uint8_t>(label.entity+0xf6),team,phase,steady);
            if (extended) {
                color=ExtendedColor(color,fullyInside);
                // Native alpha-preserving counterpart of 004F6DC0.
                Fn<TextFn>(0x004F6E40)(kFont,int(x),int(y),text,color,1);
            } else {
                Fn<TextFn>(0x004F6DC0)(kFont,int(x),int(y),text,color,1);
            }
        }
    }
    s.count=0;
}

void __cdecl RestoreClip(const void* rect) {
    if (!extendedLabels) DrawLabels(false);
    Fn<ClipFn>(0x005B6E30)(rect);
}

void __cdecl AfterCompass(int left,int top,int right,int bottom) {
    hud_aspect_ratio::ScopedAnchor anchor(left);
    Fn<CompassFn>(0x005091E0)(left,top,right,bottom);
    DrawLabels(true);
}

struct Patch {
    uintptr_t site;
    unsigned char expected[5];
    uintptr_t replacement;
};
}

bool Install(bool enabled, bool extended) {
    if (!enabled) return true;
    if (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=kBase) return false;
    const Patch patches[]={
        {kRadarObjects,{0xe8,0xa2,0x44,0x01,0x00},reinterpret_cast<uintptr_t>(&RadarObjects)},
        {0x0051DF19,{0xe8,0xe2,0x8f,0xfe,0xff},reinterpret_cast<uintptr_t>(&SpawnObject)},
        {0x0051DF9F,{0xe8,0x5c,0x8f,0xfe,0xff},reinterpret_cast<uintptr_t>(&SpawnObject)},
        {0x00507106,{0xe8,0xc5,0xf6,0xff,0xff},reinterpret_cast<uintptr_t>(&BuildingIcon)},
        {kSpawnObject,{0xe8,0xf2,0x8e,0xfe,0xff},reinterpret_cast<uintptr_t>(&SpawnObject)},
        {kIconQuad,{0xe8,0x45,0x5a,0x0a,0x00},reinterpret_cast<uintptr_t>(&IconQuad)},
        {kRestoreClip,{0xe8,0x0d,0xcf,0x0a,0x00},reinterpret_cast<uintptr_t>(&RestoreClip)},
        {kAfterCompass,{0xe8,0x2b,0x6b,0x00,0x00},reinterpret_cast<uintptr_t>(&AfterCompass)}
    };
    // Verify all sites before modifying any; acquire all protections first.
    constexpr unsigned capacity=sizeof(patches)/sizeof(patches[0]);
    const unsigned count=extended?capacity:capacity-1;
    for (unsigned i=0;i<count;++i)
        if (std::memcmp(reinterpret_cast<const void*>(patches[i].site),patches[i].expected,5)) return false;
    DWORD old[capacity]{};
    unsigned ready=0;
    for (;ready<count;++ready) {
        if (!VirtualProtect(reinterpret_cast<void*>(patches[ready].site),5,PAGE_EXECUTE_READWRITE,&old[ready])) break;
    }
    if (ready==count) {
        extendedLabels=extended;
        for (unsigned i=0;i<count;++i) {
            const auto& p=patches[i];
            unsigned char bytes[5]={0xe8};
            const uint32_t offset=uint32_t(p.replacement-(p.site+5));
            std::memcpy(bytes+1,&offset,4);
            std::memcpy(reinterpret_cast<void*>(p.site),bytes,5);
            FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(p.site),5);
        }
    }
    const bool installed=ready==count;
    // Multiple sites can share a page; restore in reverse acquisition order.
    while (ready) {
        --ready;
        DWORD ignored;
        VirtualProtect(reinterpret_cast<void*>(patches[ready].site),5,old[ready],&ignored);
    }
    return installed;
}
}
