#include "radar_viewport_fix.h"
#include "hud_aspect_ratio.h"
#include <windows.h>
#include <cstring>

namespace radar_viewport_fix {
namespace {
constexpr uintptr_t kBase=0x00400000;
constexpr uintptr_t kDraw=0x005AA0D0;
constexpr uintptr_t kClip=0x005B75A0;
constexpr uintptr_t kBounds=0x00ECD608;
using DrawFn=int(__cdecl*)(int,const Vertex*,int);
using DrawIndexedFn=int(__cdecl*)(int,const Vertex*,int,const uint16_t*,int);
using ClipFn=int(__cdecl*)(Vertex*,int*,uint16_t*,uint16_t*,int);
using SetViewportFn=int(__stdcall*)(void*,const void*);
thread_local bool active=false;
bool clipEnabled=false;
struct Viewport { uint32_t x,y,width,height; float minZ,maxZ; };
static_assert(sizeof(Viewport)==24);

int __stdcall Begin(void* device,const void* viewport) {
    // The independent radar clipping fix keeps the main physical viewport.
    active=clipEnabled;
    if (clipEnabled) return 0;
    auto** table=*reinterpret_cast<void***>(device);
    auto set=reinterpret_cast<SetViewportFn>(table[40]);
    const auto c=hud_aspect_ratio::ActiveCanvas();
    if ((!c.left && !c.top) || !viewport) return set(device,viewport);
    auto translated=*static_cast<const Viewport*>(viewport);
    translated.x+=c.left;
    translated.y+=c.top;
    return set(device,&translated);
}
int __stdcall End(void* device,const void* viewport) {
    active=false;
    // Preserve the original restore operation, including the depth range.
    auto** table=*reinterpret_cast<void***>(device);
    return reinterpret_cast<SetViewportFn>(table[40])(device,viewport);
}
int __cdecl ClipDraw(int kind,const Vertex* vertices,int count) {
    const auto draw=reinterpret_cast<DrawFn>(kDraw);
    if (!active || (kind!=2 && kind!=3 && kind!=4) || count<=0 || count>4096)
        return draw(kind,vertices,count);
    const auto* limits=reinterpret_cast<const volatile float*>(kBounds);
    const Bounds b{limits[0],limits[1],limits[2],limits[3]};
    if (!(b.right>b.left && b.bottom>b.top)) return draw(kind,vertices,count);
    bool allInside=true;
    for (int i=0;i<count;++i) if (!Inside(vertices[i],b)) {allInside=false;break;}
    if (allInside) return draw(kind,vertices,count);
    // Keep batch order and vertex attributes. Primitive IDs are D3D8 line
    // list (2), line strip (3), triangle list (4).
    Vertex out[48];
    int used=0,result=0;
    if (kind==4) {
        const auto clip=reinterpret_cast<ClipFn>(kClip);
        for (int i=0;i+2<count;i+=3) {
            Vertex tmp[24];
            uint16_t in[3]={0,1,2},idx[16];
            int vc=3;
            tmp[0]=vertices[i];tmp[1]=vertices[i+1];tmp[2]=vertices[i+2];
            const int n=clip(tmp,&vc,in,idx,0);
            if (n<3||n>8||vc<3||vc>24) continue;
            for (int j=1;j+1<n;++j) {
                if (idx[0]>=vc||idx[j]>=vc||idx[j+1]>=vc) continue;
                out[used++]=tmp[idx[0]];out[used++]=tmp[idx[j]];out[used++]=tmp[idx[j+1]];
                if (used==48) {result=draw(4,out,used);used=0;}
            }
        }
        if (used) result=draw(4,out,used);
    } else {
        for (int i=0;i+1<count;i+=(kind==2?2:1)) {
            if (!ClipLine(vertices[i],vertices[i+1],b,out[used],out[used+1])) continue;
            used+=2;
            if (used==48) {result=draw(2,out,used);used=0;}
        }
        if (used) result=draw(2,out,used);
    }
    return result;
}
int __cdecl ClipMedic(int kind,const Vertex* vertices,int vertexCount,const uint16_t* indices,int indexCount) {
    const auto draw=reinterpret_cast<DrawIndexedFn>(0x005AA320);
    // The same cross renderer is used elsewhere in the HUD. Only affect the radar pass.
    if (!active || kind!=4 || vertexCount!=12 || indexCount!=18)
        return draw(kind,vertices,vertexCount,indices,indexCount);
    const auto* limits=reinterpret_cast<const volatile float*>(kBounds);
    const Bounds b{limits[0],limits[1],limits[2],limits[3]};
    if (!(b.right>b.left && b.bottom>b.top)) return draw(kind,vertices,vertexCount,indices,indexCount);
    bool allInside=true;
    for (int i=0;i<vertexCount;++i) if (!Inside(vertices[i],b)) {allInside=false;break;}
    if (allInside) return draw(kind,vertices,vertexCount,indices,indexCount);
    Vertex expanded[18];
    if (!ExpandTriangles(vertices,vertexCount,indices,indexCount,expanded,18)) return 0;
    return ClipDraw(4,expanded,indexCount);
}

struct Patch {uintptr_t site;unsigned size;unsigned char expected[6];uintptr_t replacement;};
}

bool Install(bool enabled,bool preserveAspect) {
    if (!enabled && !preserveAspect) return true;
    if (reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=kBase) return false;
    const auto draw=reinterpret_cast<uintptr_t>(&ClipDraw);
    const Patch patches[]={
        {0x00509836,6,{0xff,0x91,0xa0,0,0,0},reinterpret_cast<uintptr_t>(&Begin)},
        {0x00509F33,6,{0xff,0x91,0xa0,0,0,0},reinterpret_cast<uintptr_t>(&End)},
        {0x0050678B,5,{0xe8,0x40,0x39,0x0a,0},draw},
        {0x005067A4,5,{0xe8,0x27,0x39,0x0a,0},draw},
        {0x00506BC7,5,{0xe8,0x04,0x35,0x0a,0},draw},
        {0x00506BE0,5,{0xe8,0xeb,0x34,0x0a,0},draw},
        {0x00509EBE,5,{0xe8,0x0d,0x02,0x0a,0},draw},
        {0x00509ED7,5,{0xe8,0xf4,0x01,0x0a,0},draw},
        {0x00506E1A,5,{0xe8,0xb1,0x32,0x0a,0},draw},
        {0x00509B1C,5,{0xe8,0xaf,0x05,0x0a,0},draw},
        {0x00509DED,5,{0xe8,0xde,0x02,0x0a,0},draw},
        {0x0050B964,5,{0xe8,0xb7,0xe9,0x09,0},reinterpret_cast<uintptr_t>(&ClipMedic)}
    };
    constexpr unsigned capacity=sizeof(patches)/sizeof(patches[0]);
    const unsigned count=enabled?capacity:2;
    for (unsigned i=0;i<count;++i) {
        const auto& p=patches[i];
        if (std::memcmp(reinterpret_cast<const void*>(p.site),p.expected,p.size)) return false;
    }
    DWORD old[capacity]{};
    unsigned ready=0;
    for (;ready<count;++ready)
        if (!VirtualProtect(reinterpret_cast<void*>(patches[ready].site),patches[ready].size,PAGE_EXECUTE_READWRITE,&old[ready])) break;
    const bool installed=ready==count;
    if (installed) {
        clipEnabled=enabled;
        for (unsigned i=0;i<count;++i) {
            const auto& p=patches[i];
            unsigned char bytes[6]={0xe8,0,0,0,0,0x90};
            const uint32_t offset=uint32_t(p.replacement-(p.site+5));
            std::memcpy(bytes+1,&offset,4);
            std::memcpy(reinterpret_cast<void*>(p.site),bytes,p.size);
            FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(p.site),p.size);
        }
    }
    while (ready) {
        --ready;
        DWORD ignored;
        VirtualProtect(reinterpret_cast<void*>(patches[ready].site),patches[ready].size,old[ready],&ignored);
    }
    return installed;
}
}
