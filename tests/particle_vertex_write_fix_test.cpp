#include "../src/particle_vertex_write_fix.cpp"
#include <array>
#include <cmath>
using namespace particle_vertex_write_fix;
namespace {
float* forbidden=nullptr;
bool redirected=false;
float* __stdcall FakeTransform(float* out,const float* local,const float* matrix) {
    redirected=out!=forbidden;
    for(int i=0;i<3;++i) out[i]=local[i]*matrix[i];
    return out;
}
}
int main() {
    constexpr uintptr_t target=0x10001000;
    static_assert(kPathCount==3);
    for(size_t i=0;i<kPathCount;++i) {
        const auto& path=kPaths[i];
        std::array<uint8_t,kMaxPatchSize> patch{};
        if(!BuildPatch(path,path.expected,path.size,target,patch.data())) return 1;
        for(auto offset:path.calls) {
            uint32_t rel=0;
            std::memcpy(&rel,patch.data()+offset+1,4);
            if(patch[offset]!=0xe8 || uint32_t(path.site+offset+5+rel)!=target) return 2;
        }
        const size_t t=path.translate-path.site;
        const size_t jump=t+path.reloadSize;
        const uint8_t expectedReload[][6]={{0x8b,0x45,0xdc},
            {0x8b,0x45,0xec,0x8b,0x55,0xdc},{0x8b,0x45,0xdc}};
        if(path.reloadSize!=(i==1?6:3) ||
           std::memcmp(patch.data()+t,expectedReload[i],path.reloadSize) ||
           patch[jump]!=0xe9) return 3;
        uint32_t rel=0;
        std::memcpy(&rel,patch.data()+jump+1,4);
        if(uint32_t(path.site+jump+5+rel)!=path.resume) return 4;
        for(size_t j=0;j<t;++j) {
            bool replaced=false;
            for(auto offset:path.calls) if(j>offset && j<offset+5) replaced=true;
            if(!replaced && patch[j]!=path.expected[j]) return 9;
        }
        for(size_t j=jump+5;j<path.size;++j) if(patch[j]!=0x90) return 10;
        for(size_t j=0;j<path.size;++j) {
            std::array<uint8_t,kMaxPatchSize> bad{};
            std::memcpy(bad.data(),path.expected,path.size); bad[j]^=1;
            const auto before=patch;
            if(BuildPatch(path,bad.data(),path.size,target,patch.data()) || patch!=before) return 5;
        }
        if(BuildPatch(path,path.expected,path.size-1,target,patch.data())) return 11;
    }
    const float center[]={123.25f,-50.75f,1000.0f};
    const float matrix[]={0.25f,-0.75f,1.5f};
    const float corners[][3]={{-2,-2,0},{2,-2,0},{2,2,0},{-2,2,0}};
    for(const auto& corner:corners) {
        float dst[]={-999,-999,-999,77,88,99,111};
        forbidden=dst;
        redirected=false;
        if(TransformAndStore(FakeTransform,dst,corner,matrix,center)!=dst || !redirected) return 6;
        for(int i=0;i<3;++i) if(dst[i]!=center[i]+corner[i]*matrix[i]) return 7;
        if(dst[3]!=77 || dst[4]!=88 || dst[5]!=99 || dst[6]!=111) return 8;
    }
    return 0;
}
