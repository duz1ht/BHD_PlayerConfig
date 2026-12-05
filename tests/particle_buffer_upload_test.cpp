#define PARTICLE_BUFFER_UPLOAD_TEST 1
#include "../src/particle_buffer_upload.cpp"
#include <cstdio>
#include <vector>
#include <fstream>
#include <iterator>
using namespace particle_buffer_upload;
namespace {
std::vector<int> events;
int locks=0,unlocks=0;
struct Fake {uintptr_t* table;uint8_t* data;};
HRESULT __stdcall LockMock(void* self,UINT offset,UINT length,void** p,DWORD flags){
    if(flags!=0x2000||!length)return E_FAIL;
    ++locks;*p=static_cast<Fake*>(self)->data+offset;return S_OK;
}
HRESULT __stdcall UnlockMock(void*){++unlocks;return S_OK;}
HRESULT __stdcall IndicesMock(void*,void*,UINT){return S_OK;}
HRESULT __stdcall ShaderMock(void*,DWORD){return S_OK;}
HRESULT __stdcall StreamMock(void*,UINT,void*,UINT){return S_OK;}
HRESULT __stdcall StateMock(void*,DWORD,DWORD){return S_OK;}
HRESULT __stdcall DrawMock(void*,DWORD type,UINT first,UINT vertices,UINT index,UINT prim){
    if(type!=4||vertices!=4||index!=first/4*6||prim!=2)return E_FAIL;
    events.push_back(100+static_cast<int>(first/4));return S_OK;
}
void MaterialMock(void* p){events.push_back(static_cast<int>(reinterpret_cast<uintptr_t>(p)));}
const uint8_t* At(const std::vector<uint8_t>& b,uintptr_t va,size_t length){
    if(b.size()<sizeof(IMAGE_DOS_HEADER))return nullptr;
    auto* d=reinterpret_cast<const IMAGE_DOS_HEADER*>(b.data());
    if(d->e_magic!=IMAGE_DOS_SIGNATURE||d->e_lfanew<0||static_cast<size_t>(d->e_lfanew)+sizeof(IMAGE_NT_HEADERS32)>b.size())return nullptr;
    auto* n=reinterpret_cast<const IMAGE_NT_HEADERS32*>(b.data()+d->e_lfanew);
    if(n->Signature!=IMAGE_NT_SIGNATURE||n->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||va<n->OptionalHeader.ImageBase)return nullptr;
    auto* s=IMAGE_FIRST_SECTION(n);const auto rva=va-n->OptionalHeader.ImageBase;
    for(unsigned i=0;i<n->FileHeader.NumberOfSections;++i){
        if(rva<s[i].VirtualAddress)continue;
        const auto delta=rva-s[i].VirtualAddress;
        if(delta>s[i].SizeOfRawData||length>s[i].SizeOfRawData-delta)continue;
        const auto off=s[i].PointerToRawData+delta;
        if(off<=b.size()&&length<=b.size()-off)return b.data()+off;
    }
    return nullptr;
}
int Fail(int n){std::printf("FAIL %d\n",n);return n;}
}
int main(int argc,char**argv){
    Range r;if(!r.Empty()||!r.Add(5,2)||!r.Add(10,3)||r.begin!=5||r.end!=13||r.Add(9999,2)||r.Add(-1,2))return Fail(1);
    if(argc>1){
        std::ifstream f(argv[1],std::ios::binary);std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)),{});
        for(const auto& s:kProjection){auto* p=At(b,s.address,5);uint8_t out[5];if(!MakePatch(s,p,0x10000000,out))return Fail(2);}
        for(const auto& s:kAcquire){auto* p=At(b,s.address,5);uint8_t out[5];if(!MakePatch(s,p,0x10000000,out))return Fail(3);}
        for(const auto& s:kSwitch){auto* p=At(b,s.address,5);uint8_t out[5];if(!MakePatch(s,p,0x10000000,out))return Fail(4);}
        auto* p=At(b,kNativeProjection,sizeof(kProjectionPrefix));if(!p||memcmp(p,kProjectionPrefix,sizeof(kProjectionPrefix)))return Fail(5);
        p=At(b,kNativeAcquire,sizeof(kAcquirePrefix));if(!p||memcmp(p,kAcquirePrefix,sizeof(kAcquirePrefix)))return Fail(6);
        p=At(b,kNativeSwitch,sizeof(kSwitchPrefix));if(!p||memcmp(p,kSwitchPrefix,sizeof(kSwitchPrefix)))return Fail(7);
        p=At(b,0x550710,sizeof(kFlushPrefix));if(!p||memcmp(p,kFlushPrefix,sizeof(kFlushPrefix)))return Fail(8);
    }
    uintptr_t bt[16]{},dt[90]{};
    bt[0x2c/4]=reinterpret_cast<uintptr_t>(&LockMock);bt[0x30/4]=reinterpret_cast<uintptr_t>(&UnlockMock);
    dt[0x154/4]=reinterpret_cast<uintptr_t>(&IndicesMock);dt[0x130/4]=reinterpret_cast<uintptr_t>(&ShaderMock);
    dt[0x14c/4]=reinterpret_cast<uintptr_t>(&StreamMock);dt[0xc8/4]=reinterpret_cast<uintptr_t>(&StateMock);
    dt[0x11c/4]=reinterpret_cast<uintptr_t>(&DrawMock);
    static uint8_t gpuV[kCapacity*kVertexBytes]{},gpuI[kCapacity*kIndexBytes]{};
    Fake vb{bt,gpuV},ib{bt,gpuI},device{dt,nullptr};
    alignas(16) uint8_t m[0x280]{};
    Field<int>(m,0x7c)=kCapacity;g.manager=m;g.thread=GetCurrentThreadId();g.device=&device;g.vb=&vb;g.ib=&ib;
    g_testMaterial=&MaterialMock;
    void *v=nullptr,*i=nullptr;uint16_t base=0;
    for(int j=0;j<3;++j){
        AcquireHook(m,nullptr,3-j,&v,&i,&base);
        SwitchHook(m,nullptr,reinterpret_cast<void*>(j+1),3-j);
        AcquireHook(m,nullptr,3-j,&v,&i,&base);
        if(base!=j)return Fail(9);
        std::memset(v,0x30+j,kVertexBytes);std::memset(i,0x50+j,kIndexBytes);
        // Remaining suffix is removed by the next material switch. For
        // this mock, consume the suffix explicitly to model one quad/run.
        Field<int>(m,0x84)=1;
        Flush(m,false);
    }
    if(locks||unlocks)return Fail(10);
    Replay();
    if(locks!=2||unlocks!=2||events!=std::vector<int>{1,100,2,101,3,102})return Fail(11);
    for(int j=0;j<3;++j){
        for(int k=0;k<kVertexBytes;++k)if(gpuV[j*kVertexBytes+k]!=0x30+j)return Fail(12);
        for(int k=0;k<kIndexBytes;++k)if(gpuI[j*kIndexBytes+k]!=0x50+j)return Fail(13);
    }
    if(Field<int>(m,0x9c)!=3||g.used!=0||!g.range.Empty())return Fail(14);
    // End-of-ring flush must upload old geometry before recycling offset 0.
    events.clear();locks=unlocks=0;Field<int>(m,0x80)=9999;Field<int>(m,0x78)=10000;
    AcquireHook(m,nullptr,1,&v,&i,&base);
    // Native <= capacity condition resets on an exact-fit acquisition.
    if(base!=0)return Fail(15);
    std::memset(v,0x77,kVertexBytes);std::memset(i,0x33,kIndexBytes);Flush(m,false);Replay();
    if(locks!=2||unlocks!=2||gpuV[0]!=0x77||events!=std::vector<int>{100})return Fail(16);
    std::puts("Verified native callsites, ordered material/draw replay, staged vertex/index bytes, 3 draws with 1 lock/unlock per buffer, and ring reset.");
    return 0;
}
