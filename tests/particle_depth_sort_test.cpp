#include "../src/particle_depth_sort.h"
#include <windows.h>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <vector>
#include <chrono>
using namespace particle_depth_sort;
using Cmp=int(__cdecl*)(const void*,const void*,const void*);
using Native=int(__cdecl*)(void*,void*,int,int,int,Cmp,void*);
static int __cdecl Compare(const void* a,const void* b,const void*) {
    const float x=static_cast<const Record*>(a)->depth,y=static_cast<const Record*>(b)->depth;
    return x>y?1:x<y?-1:0;
}
static void Reference(std::vector<Record>& a,std::vector<uint16_t>& b,int low,int high) {
    if(low>=high)return;
    int i=low,j=high,p=i;
    while(i<j){
        p=i;
        while(Compare(&a[i],&a[j],nullptr)<0){if(--j<=i)break;}
        if(j<=i)break;
        std::swap(a[i],a[j]);std::swap(b[i],b[j]);++i;p=j;
        if(j<=i)break;
        while(Compare(&a[j],&a[i],nullptr)>0){if(++i>=j)break;}
        if(j<=i)break;
        std::swap(a[i],a[j]);std::swap(b[i],b[j]);--j;p=i;
    }
    Reference(a,b,low,p-1);Reference(a,b,p+1,high);
}
static const uint8_t* At(const std::vector<uint8_t>& b,uint32_t va) {
    const auto* d=reinterpret_cast<const IMAGE_DOS_HEADER*>(b.data());
    const auto* n=reinterpret_cast<const IMAGE_NT_HEADERS32*>(b.data()+d->e_lfanew);
    auto* s=IMAGE_FIRST_SECTION(n);
    uint32_t rva=va-n->OptionalHeader.ImageBase;
    for(unsigned i=0;i<n->FileHeader.NumberOfSections;++i)
        if(rva>=s[i].VirtualAddress && rva-s[i].VirtualAddress<s[i].SizeOfRawData)
            return b.data()+s[i].PointerToRawData+rva-s[i].VirtualAddress;
    return nullptr;
}
int main(int argc,char**argv) {
    Native native=nullptr;Cmp cmp=nullptr;void* code=nullptr;
    if(argc>1){
        std::ifstream f(argv[1],std::ios::binary);
        std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)),{});
        if(bytes.size()<0x160000)return 2;
        auto* p=static_cast<uint8_t*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
        if(!p)return 3;
        auto* partition=At(bytes,0x004c7760);auto* comparator=At(bytes,0x00550dd0);
        if(!partition||!comparator||partition[0]!=0x55||comparator[0]!=0x55)return 4;
        std::memcpy(p,partition,0x300);std::memcpy(p+0x400,comparator,0x30);
        FlushInstructionCache(GetCurrentProcess(),p,4096);
        code=p;native=reinterpret_cast<Native>(p+0x290);cmp=reinterpret_cast<Cmp>(p+0x400);
    }
    std::mt19937 rng(9327);unsigned cases=0;
    double nativeMs=0,fastMs=0;
    for(int mode=0;mode<7;++mode)for(int trial=0;trial<180;++trial){
        int n=trial<80?trial:trial==179?7037:static_cast<int>(rng()%1200);
        if((mode==1||mode==2)&&n>1500)n=1500;
        std::vector<Record>a(n);std::vector<uint16_t>b(n);
        for(int i=0;i<n;++i){
            float v=static_cast<float>(static_cast<int>(rng()%20001)-10000)*0.125f;
            if(mode==1)v=static_cast<float>(i);
            if(mode==2)v=static_cast<float>(n-i);
            if(mode==3)v=static_cast<float>(rng()%5);
            if(mode==4)v=1.0f;
            if(mode==5)v=i%2?-0.0f:0.0f;
            if(mode==6)v=1.0f+static_cast<float>(rng()%16)*0.00000011920928955078125f;
            a[i]={v,rng()};b[i]=static_cast<uint16_t>(i);
        }
        auto ref=a;auto ri=b;
        if(native){auto t=std::chrono::steady_clock::now();if(native(ref.data(),ri.data(),n,8,2,cmp,nullptr)!=1)return 5;nativeMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();}
        else Reference(ref,ri,0,n-1);
        auto t=std::chrono::steady_clock::now();
        if(!CanSpecialize(a.data(),n))return 6;
        Sort(a.data(),b.data(),n);
        fastMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
        if(a.size()!=ref.size()||(!a.empty()&&std::memcmp(a.data(),ref.data(),a.size()*sizeof(Record)))||b!=ri||
           !std::is_sorted(a.begin(),a.end(),[](auto&x,auto&y){return x.depth<y.depth;})){
            std::printf("Mismatch mode %d trial %d n %d\n",mode,trial,n);return 7;
        }
        ++cases;
    }
    for(uint32_t bits:{0x7f800000U,0xff800000U,0x7fc00001U,0x7f800001U,1U,0x80000001U}){
        Record r{};std::memcpy(&r.depth,&bits,4);
        if(CanSpecialize(&r,1))return 8;
    }
    if(code)VirtualFree(code,0,MEM_RELEASE);
    std::printf("%u differential cases passed (%s). Native %.3f ms; specialized including scan %.3f ms\n",cases,native?"actual native x86 code":"reference",nativeMs,fastMs);
    return 0;
}
