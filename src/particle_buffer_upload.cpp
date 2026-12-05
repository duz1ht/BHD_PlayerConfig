#include "particle_buffer_upload.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cwchar>

namespace particle_buffer_upload {
#if defined(_MSC_VER) && defined(_M_IX86)
namespace {
using Manager=uint8_t;
using NativeProjection=void(__thiscall*)(Manager*);
using NativeAcquire=void(__thiscall*)(Manager*,int,void**,void**,uint16_t*);
using NativeSwitch=int(__thiscall*)(Manager*,void*,int);
using GetDevice=void*(__cdecl*)();
constexpr uintptr_t kNativeProjection=0x550850,kNativeAcquire=0x550110,kNativeSwitch=0x54fd40,kGetDevice=0x5aaf80;
template<class T>T& Field(Manager* m,size_t offset){return *reinterpret_cast<T*>(m+offset);}
template<class Fn> Fn Method(void* object,size_t byteOffset){
    return reinterpret_cast<Fn>((*reinterpret_cast<uintptr_t**>(object))[byteOffset/sizeof(uintptr_t)]);
}
using Lock=HRESULT(__stdcall*)(void*,UINT,UINT,void**,DWORD);
using Unlock=HRESULT(__stdcall*)(void*);
using SetIndices=HRESULT(__stdcall*)(void*,void*,UINT);
using SetShader=HRESULT(__stdcall*)(void*,DWORD);
using SetStream=HRESULT(__stdcall*)(void*,UINT,void*,UINT);
using SetState=HRESULT(__stdcall*)(void*,DWORD,DWORD);
using Draw=HRESULT(__stdcall*)(void*,DWORD,UINT,UINT,UINT,UINT);
constexpr DWORD kDiscard=0x2000;

struct Session {
    Manager* manager=nullptr;
    void* device=nullptr;
    void* vb=nullptr;
    void* ib=nullptr;
    DWORD thread=0;
    int used=0;
    Range range{};
    alignas(64) uint8_t vertices[kCapacity*kVertexBytes]{};
    alignas(64) uint8_t indices[kCapacity*kIndexBytes]{};
    Command commands[kCommandCapacity]{};
};
Session g{};
HANDLE g_mapping=nullptr;
Telemetry* g_stats=nullptr;
void Count(volatile int32_t& v){InterlockedIncrement(reinterpret_cast<volatile LONG*>(&v));}
void InitTelemetry(){
    wchar_t name[96]{};
    swprintf_s(name,L"Local\\BHDParticleBufferUpload_%lu",GetCurrentProcessId());
    g_mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Telemetry),name);
    if(!g_mapping)return;
    g_stats=static_cast<Telemetry*>(MapViewOfFile(g_mapping,FILE_MAP_WRITE,0,0,sizeof(Telemetry)));
    if(!g_stats){CloseHandle(g_mapping);g_mapping=nullptr;return;}
    g_stats->magic=0x31554250;g_stats->version=1;
    g_stats->projections=g_stats->fallbacks=g_stats->uploads=g_stats->draws=g_stats->zeroFlushes=g_stats->uploadFailures=0;
}
#ifdef PARTICLE_BUFFER_UPLOAD_TEST
void (*g_testMaterial)(void*)=nullptr;
#endif
bool Active(Manager* m){return g.manager==m && g.thread==GetCurrentThreadId();}

bool Upload(const Range& r){
    if(r.Empty())return true;
    void *v=nullptr,*i=nullptr;
    // A discard starts a new backing allocation. Keep original absolute
    // indices and upload the used interval at the same native offsets.
    if(FAILED(Method<Lock>(g.vb,0x2c)(g.vb,0,r.end*kVertexBytes,&v,kDiscard)))return false;
    if(!v){Method<Unlock>(g.vb,0x30)(g.vb);return false;}
    if(FAILED(Method<Lock>(g.ib,0x2c)(g.ib,0,r.end*kIndexBytes,&i,kDiscard))){
        Method<Unlock>(g.vb,0x30)(g.vb);return false;
    }
    if(!i){Method<Unlock>(g.ib,0x30)(g.ib);Method<Unlock>(g.vb,0x30)(g.vb);return false;}
    std::memcpy(static_cast<uint8_t*>(v)+r.begin*kVertexBytes,g.vertices+r.begin*kVertexBytes,(r.end-r.begin)*kVertexBytes);
    std::memcpy(static_cast<uint8_t*>(i)+r.begin*kIndexBytes,g.indices+r.begin*kIndexBytes,(r.end-r.begin)*kIndexBytes);
    const HRESULT a=Method<Unlock>(g.vb,0x30)(g.vb);
    const HRESULT b=Method<Unlock>(g.ib,0x30)(g.ib);
    const bool ok=SUCCEEDED(a)&&SUCCEEDED(b);
    if(ok&&g_stats)Count(g_stats->uploads);
    return ok;
}
void ReplayDraw(const Command& c){
    void* d=g.device;
    Method<SetIndices>(d,0x154)(d,g.ib,0);
    Method<SetShader>(d,0x130)(d,0x1c2);
    Method<SetStream>(d,0x14c)(d,0,g.vb,0x1c);
    Method<SetState>(d,0xc8)(d,0x99,0);
    if(c.count){
        Method<Draw>(d,0x11c)(d,4,c.first*4,c.count*4,c.first*6,c.count*2);
        if(g_stats)Count(g_stats->draws);
    }else if(g_stats)Count(g_stats->zeroFlushes);
}
void Replay(){
    if(!g.used)return;
    // Native material application is retained. An empty scratch manager
    // causes its internal native flush to perform no GPU buffer work.
    alignas(16) uint8_t scratch[0x280]{};
    Field<int>(scratch,0x7c)=kCapacity;
    const bool uploaded=Upload(g.range);
    if(!uploaded&&g_stats)Count(g_stats->uploadFailures);
    for(int i=0;i<g.used;++i){
        const auto& c=g.commands[i];
        if(c.kind==Command::Material){
#ifdef PARTICLE_BUFFER_UPLOAD_TEST
            if(g_testMaterial)g_testMaterial(reinterpret_cast<void*>(c.material));
            else
#endif
            reinterpret_cast<NativeSwitch>(kNativeSwitch)(scratch,reinterpret_cast<void*>(c.material),0);
        }else if(uploaded||c.count==0){
            ReplayDraw(c);
        }else{
            // Device/driver failure: retry the original-sized range rather
            // than submit a draw referencing stale or unwritten geometry.
            Range one;
            if(one.Add(c.first,c.count)&&Upload(one))ReplayDraw(c);
        }
    }
    g.used=0;g.range=Range{};
}
void Append(Command c){
    if(g.used==kCommandCapacity)Replay();
    if(c.kind==Command::Draw)g.range.Add(c.first,c.count);
    g.commands[g.used++]=c;
}
void Flush(Manager* m,bool reset){
    const bool had=Field<int>(m,0x88)!=0;
    int& start=Field<int>(m,0x80);
    int& pending=Field<int>(m,0x84);
    if(had){
        Field<int>(m,0x88)=0;
        if(pending>=0)Append({Command::Draw,0,start,pending}); // zero-quad flushes still apply native draw state
        Field<int>(m,0x9c)+=pending;
        ++Field<int>(m,0xa0);
    }
    start+=pending;
    pending=0;
    if(start>=kCapacity||reset){
        Replay(); // never overwrite staged geometry before its draw
        start=0;
        if(had)Field<int>(m,0x74)=0;
    }else if(had){
        Field<int>(m,0x74)=1;
    }
}
void StopOptimized(Manager* m){
    Flush(m,false);Replay();g.manager=nullptr;
    Field<void*>(m,0x94)=nullptr;
    Field<void*>(m,0x98)=nullptr;
}
void __fastcall AcquireHook(Manager* m,void*,int count,void** v,void** i,uint16_t* base){
    if(!Active(m)){reinterpret_cast<NativeAcquire>(kNativeAcquire)(m,count,v,i,base);return;}
    int& start=Field<int>(m,0x80);
    int& pending=Field<int>(m,0x84);
    int& reserved=Field<int>(m,0x78);
    if(count<0||count>kCapacity||start<0||pending<0||start>kCapacity||pending>kCapacity-start){
        StopOptimized(m);reinterpret_cast<NativeAcquire>(kNativeAcquire)(m,count,v,i,base);return;
    }
    // Reproduce the original allocator's flush conditions and logical ring
    // positions. Only the physical Lock/Unlock is deferred to Replay().
    if(reserved-start-pending<=count)Flush(m,false);
    if(kCapacity-start-pending<=count)Flush(m,false);
    if(kCapacity-start-pending<=count)Flush(m,true);
    if(count>kCapacity-start-pending){
        StopOptimized(m);reinterpret_cast<NativeAcquire>(kNativeAcquire)(m,count,v,i,base);return;
    }
    if(reserved-start-pending<count)reserved+=count;
    const int first=start+pending;
    *v=g.vertices+first*kVertexBytes;
    *i=g.indices+first*kIndexBytes;
    *base=static_cast<uint16_t>(first);
    if(!Field<int>(m,0x88)){
        Field<void*>(m,0x94)=*v;
        Field<void*>(m,0x98)=*i;
    }
    Field<int>(m,0x88)=1;
    pending+=count;
}
int __fastcall SwitchHook(Manager* m,void*,void* material,int remaining){
    if(!Active(m))return reinterpret_cast<NativeSwitch>(kNativeSwitch)(m,material,remaining);
    if(Field<int>(m,0x88)){
        int& pending=Field<int>(m,0x84);
        // Native callers reserve a run and subtract its unused suffix.
        // Its geometry and indices are still generated by the original code.
        pending-=remaining;
    }
    Flush(m,false);
    Append({Command::Material,reinterpret_cast<uintptr_t>(material),0,0});
    Field<void*>(m,0x70)=material;
    return 1;
}
bool Supported(Manager* m){
    if(Field<int>(m,0x26c)||Field<int>(m,0x88)||Field<int>(m,0x84)||
       Field<int>(m,0x7c)!=kCapacity||Field<int>(m,0x80)<0||
       Field<int>(m,0x80)>=kCapacity||!Field<void*>(m,0x8c)||!Field<void*>(m,0x90))return false;
    const int count=Field<int>(m,0x18);
    if(count<=0||count>100000||Field<int>(m,8)!=32||Field<int>(m,0x10)<count)return false;
    auto* entries=Field<uint8_t*>(m,0);
    if(!entries)return false;
    // Only verified particle emitter vtables. A new/unknown emitter or
    // native debug renderer keeps the entire projection on its original path.
    for(int j=0;j<count;++j){
        auto* effect=*reinterpret_cast<uint8_t**>(entries+j*32);
        if(!effect||Field<Manager*>(effect,8)!=m)return false;
        const auto* table=*reinterpret_cast<const uintptr_t**>(effect);
        if(!table)return false;
        const uintptr_t render=table[0x28/4];
        if((render!=0x554960&&render!=0x55aad0&&render!=0x55b3c0)||table[0x2c/4]!=0x555500)return false;
        const int n=Field<int>(effect,0xf8);
        if(n<0||n>kCapacity)return false;
    }
    return true;
}
void __fastcall ProjectionHook(Manager* m,void*){
    auto native=reinterpret_cast<NativeProjection>(kNativeProjection);
    if(g.manager||!Supported(m)){if(g_stats)Count(g_stats->fallbacks);native(m);return;}
    void* d=reinterpret_cast<GetDevice>(kGetDevice)();
    if(!d){if(g_stats)Count(g_stats->fallbacks);native(m);return;}
    g.device=d;g.vb=Field<void*>(m,0x8c);g.ib=Field<void*>(m,0x90);
    g.thread=GetCurrentThreadId();g.used=0;g.range=Range{};g.manager=m;
    if(g_stats)Count(g_stats->projections);
    native(m);
    if(Active(m))StopOptimized(m);
}
struct Patch {const CallSite* site;uintptr_t dest;};
constexpr uint8_t kProjectionPrefix[]={0x55,0x8b,0xec,0x81,0xec,0x10,0x01,0x00,0x00,0x53,0x56,0x57,0x8b,0xf9,0x8b,0x47,0x18};
constexpr uint8_t kAcquirePrefix[]={0x55,0x8b,0xec,0x83,0xec,0x0c,0x8b,0x45,0x0c,0x53,0x56,0x8b,0xf1,0x8b,0x4d,0x10};
constexpr uint8_t kFlushPrefix[]={0x55,0x8b,0xec,0x51,0x53,0x56,0x57,0x8b,0xf1,0x33,0xdb,0xe8,0x60,0xa8,0x05,0x00};
constexpr uint8_t kSwitchPrefix[]={0x55,0x8b,0xec,0x56,0x57,0x8b,0xf9,0x8b,0x87,0x88,0x00,0x00,0x00,0x85,0xc0,0x74,0x11};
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
       nt->OptionalHeader.SizeOfImage<0x2121d0)return false;
    if(std::memcmp(reinterpret_cast<void*>(kNativeProjection),kProjectionPrefix,sizeof(kProjectionPrefix))||
       std::memcmp(reinterpret_cast<void*>(kNativeAcquire),kAcquirePrefix,sizeof(kAcquirePrefix))||
       std::memcmp(reinterpret_cast<void*>(0x550710),kFlushPrefix,sizeof(kFlushPrefix))||
       std::memcmp(reinterpret_cast<void*>(kNativeSwitch),kSwitchPrefix,sizeof(kSwitchPrefix)))return false;
    std::array<Patch,11> sites{};size_t n=0;
    for(auto& s:kProjection)sites[n++]={&s,reinterpret_cast<uintptr_t>(&ProjectionHook)};
    for(auto& s:kAcquire)sites[n++]={&s,reinterpret_cast<uintptr_t>(&AcquireHook)};
    for(auto& s:kSwitch)sites[n++]={&s,reinterpret_cast<uintptr_t>(&SwitchHook)};
    uint8_t patches[11][5]{};DWORD old[11]{};
    for(size_t j=0;j<n;++j)if(!MakePatch(*sites[j].site,reinterpret_cast<const uint8_t*>(sites[j].site->address),sites[j].dest,patches[j]))return false;
    size_t ready=0;
    for(;ready<n;++ready)if(!VirtualProtect(reinterpret_cast<void*>(sites[ready].site->address),5,PAGE_EXECUTE_READWRITE,&old[ready]))break;
    bool ok=ready==n;
    if(ok&&telemetry)InitTelemetry();
    if(ok)for(size_t j=0;j<n;++j){
        auto* p=reinterpret_cast<void*>(sites[j].site->address);
        std::memcpy(p,patches[j],5);FlushInstructionCache(GetCurrentProcess(),p,5);
    }
    while(ready){--ready;DWORD ignored;VirtualProtect(reinterpret_cast<void*>(sites[ready].site->address),5,old[ready],&ignored);}
    return ok;
#else
    return false;
#endif
}
}
