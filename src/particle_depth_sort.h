#pragma once
#include <cstdint>
#include <cstring>
#include <utility>
#include <xmmintrin.h>

namespace particle_depth_sort {
struct Record {
    float depth;
    uint32_t group;
};
static_assert(sizeof(Record)==8);

// A native fallback handles NaNs, infinities and denormals (including
// differing x87/MXCSR exception and denormal modes).
inline bool CanSpecialize(const Record* data,int count) {
    for(int i=0;i<count;++i) {
        uint32_t bits;
        std::memcpy(&bits,&data[i].depth,4);
        const uint32_t mag=bits & 0x7fffffffU;
        if(mag>=0x7f800000U || (mag!=0 && mag<0x00800000U)) return false;
    }
    return true;
}
inline bool Less(float a,float b) {
    return _mm_comilt_ss(_mm_set_ss(a),_mm_set_ss(b))!=0;
}
inline void Swap(Record* data,uint16_t* indices,int a,int b) {
    Record tmp=data[a]; data[a]=data[b]; data[b]=tmp;
    uint16_t index=indices[a]; indices[a]=indices[b]; indices[b]=index;
}
// Native alternating-pivot partition: strict comparisons, same swaps,
// same left-first traversal and right tail iteration. Equal keys are
// deliberately swapped exactly as in FUN_004c7760.
inline void SortRange(Record* data,uint16_t* indices,int lo,int hi) {
    while(lo<hi) {
        int left=lo,right=hi,pivot=lo;
        while(left<right) {
            pivot=left;
            while(Less(data[left].depth,data[right].depth)) {
                --right;
                if(right<=left) break;
            }
            if(right<=left) break;
            Swap(data,indices,left,right);
            ++left;
            pivot=right;
            if(right<=left) break;
            while(Less(data[left].depth,data[right].depth)) {
                ++left;
                if(right<=left) break;
            }
            if(right<=left) break;
            Swap(data,indices,left,right);
            --right;
            pivot=left;
        }
        if(lo<pivot-1) SortRange(data,indices,lo,pivot-1);
        lo=pivot+1;
    }
}
inline void Sort(Record* data,uint16_t* indices,int count) {
    if(count>1) SortRange(data,indices,0,count-1);
}
bool Install(bool enabled);
}
