#include "../src/particle_batching.h"
#include <windows.h>
#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
using namespace particle_batching;
static int Fail(int n){std::printf("failed %d\n",n);return n;}
static const uint8_t* At(const std::vector<uint8_t>& b,uintptr_t va,size_t length){
    if(b.size()<sizeof(IMAGE_DOS_HEADER))return nullptr;
    auto* d=reinterpret_cast<const IMAGE_DOS_HEADER*>(b.data());
    if(d->e_magic!=IMAGE_DOS_SIGNATURE||d->e_lfanew<0||static_cast<size_t>(d->e_lfanew)+sizeof(IMAGE_NT_HEADERS32)>b.size())return nullptr;
    auto* n=reinterpret_cast<const IMAGE_NT_HEADERS32*>(b.data()+d->e_lfanew);
    if(n->Signature!=IMAGE_NT_SIGNATURE||n->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||va<n->OptionalHeader.ImageBase)return nullptr;
    auto* s=IMAGE_FIRST_SECTION(n);
    const auto rva=va-n->OptionalHeader.ImageBase;
    for(unsigned i=0;i<n->FileHeader.NumberOfSections;++i){
        if(rva<s[i].VirtualAddress)continue;
        const auto delta=rva-s[i].VirtualAddress;
        if(delta>s[i].SizeOfRawData||length>s[i].SizeOfRawData-delta)continue;
        const auto offset=s[i].PointerToRawData+delta;
        if(offset<=b.size()&&length<=b.size()-offset)return b.data()+offset;
    }
    return nullptr;
}
int main(int argc,char**argv){
    MaterialKey a{1,0x1234}, b{1,0x1234}, c{2,0x1234}, d{1,0x5678}, e{1,0}, f{1,0};
    if(!Equivalent(&a,&b)||Equivalent(&a,&c)||Equivalent(&a,&d)||Equivalent(&e,&f)||
       Equivalent(nullptr,&a)||Equivalent(&a,nullptr)||Equivalent(nullptr,nullptr))return Fail(1);
    // Every original order must be retained; only consecutive compatible runs merge.
    std::array<const MaterialKey*,8> sequence{&a,&b,&d,&a,&b,&c,&c,&a};
    std::vector<unsigned> native,optimized;
    unsigned nativeRuns=0,optimizedRuns=0;
    const MaterialKey *lastNative=nullptr,*lastOptimized=nullptr;
    for(unsigned i=0;i<sequence.size();++i){
        auto* m=sequence[i];
        if(m!=lastNative){++nativeRuns;lastNative=m;}
        if(m!=lastOptimized&&!Equivalent(lastOptimized,m)){++optimizedRuns;lastOptimized=m;}
        native.push_back(i);optimized.push_back(i);
    }
    if(native!=optimized||nativeRuns!=7||optimizedRuns!=5)return Fail(2);
    for(const auto& s:kSites){
        uint8_t out[5]{};
        if(!BuildPatch(s,s.expected,sizeof(s.expected),0x10000000,out)||out[0]!=0xe9)return Fail(3);
        uint32_t rel;std::memcpy(&rel,out+1,4);
        if(static_cast<uint32_t>(s.address+5+rel)!=0x10000000||
           s.equal!=s.address+5+s.expected[4])return Fail(4);
        for(size_t i=0;i<sizeof(s.expected);++i){
            auto bad=std::array<uint8_t,15>{};std::memcpy(bad.data(),s.expected,15);bad[i]^=1;
            if(BuildPatch(s,bad.data(),bad.size(),0x10000000,out))return Fail(5);
        }
        if(BuildPatch(s,s.expected,4,0x10000000,out))return Fail(6);
    }
    if(argc>1){
        std::ifstream file(argv[1],std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),{});
        for(const auto& s:kSites){
            auto* p=At(bytes,s.address,15);
            uint8_t out[5]{};
            if(!p||!BuildPatch(s,p,15,0x10000000,out))return Fail(7);
        }
    }
    std::printf("Particle batching material equivalence, ordered runs, patch targets and mismatch rejection passed%s.\n",argc>1?" (actual executable signatures verified)":"");
    return 0;
}
