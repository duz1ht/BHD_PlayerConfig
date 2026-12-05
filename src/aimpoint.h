#pragma once
#include <array>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <windows.h>
#include "aimpoint_original_mask.h"

namespace aimpoint {
enum class Shape : int { Original, Dot, Circle, Cross, Diamond, Square, Triangle };
constexpr int MaxGlowSize=64;
constexpr int SizeStepsPerPixel=10;
constexpr int MinSizeSteps=5; // 0.5 logical pixels
constexpr int MaxSizeSteps=240;
constexpr int DefaultSizeSteps=60;
constexpr float SizePixels(int steps){return float(steps)/SizeStepsPerPixel;}
// The original slots have progressively larger stock reticles and halos.
constexpr int DefaultGlowSize(int slot){return 2+std::clamp(slot,0,2);}
struct Slot {
    Shape shape=Shape::Original;
    uint32_t rgb=0xff0000;
    int sizeSteps=DefaultSizeSteps; // diameter, tenths of a logical pixel
    int glowIntensity=50; // 0 none, 100 maximum; 50 retains stock intensity
    int glowSize=DefaultGlowSize(1); // halo reach in 1024x768 logical pixels
    uint32_t glowRgb=0xff0000;
    // Original always uses the actual stock texture; dormant custom fields
    // are retained for when the player switches back to a custom shape.
    constexpr bool Native(int) const {return shape==Shape::Original;}
    bool operator==(const Slot& o) const {return shape==o.shape&&rgb==o.rgb&&sizeSteps==o.sizeSteps&&glowIntensity==o.glowIntensity&&glowSize==o.glowSize&&glowRgb==o.glowRgb;}
};
inline Slot DefaultSlot(int index){Slot s;s.glowSize=DefaultGlowSize(index);return s;}
struct Config {
    int count=3;
    std::array<Slot,3> slots{DefaultSlot(0),DefaultSlot(1),DefaultSlot(2)};
    bool operator==(const Config& o) const {return count==o.count&&slots==o.slots;}
    bool Native() const {return count==3&&slots[0].Native(0)&&slots[1].Native(1)&&slots[2].Native(2);}
};
constexpr int ClampSlot(int slot,int count){return std::clamp(slot,0,std::clamp(count,1,3)-1);}
constexpr int NextSlot(int slot,int count){return (ClampSlot(slot,count)+1)%std::clamp(count,1,3);}
constexpr int NativeExtent(int slot){return 2*((ClampSlot(slot,3)+2)*31/8);}
constexpr int TextureSize=512;
using Pixels=std::vector<uint32_t>;
constexpr float NativeHalf(int slot){return NativeExtent(slot)*0.5f;}
constexpr float CoreHalf(const Slot& s,int slot){
    return s.shape==Shape::Original?NativeHalf(slot)*0.17f:SizePixels(s.sizeSteps)*0.5f;
}
// Expand the actual quad in logical pixels, not the reticle inside it.
// Extra padding accommodates bilinear filtering and the native mask.
constexpr float HalfExtent(const Slot& s,int slot){
    if(s.Native(slot))return NativeHalf(slot);
    const float base=SizePixels(s.sizeSteps)*0.5f+2.f;
    const float halo=(s.glowIntensity>0&&s.glowSize>0)?CoreHalf(s,slot)+s.glowSize+2.f:base;
    return std::max(base,halo);
}
inline float NativeIntensity(float x,float y){
    const int ix=int(std::floor(x)),iy=int(std::floor(y));
    const float fx=x-ix,fy=y-iy;
    const auto at=[](int x,int y){return x<0||x>=32||y<0||y>=32?0.f:OriginalMask[y*32+x]/255.f;};
    return (at(ix,iy)*(1-fx)+at(ix+1,iy)*fx)*(1-fy)+
           (at(ix,iy+1)*(1-fx)+at(ix+1,iy+1)*fx)*fy;
}
inline float Falloff(float distance,float reach){
    if(reach<=0.f||distance>=reach)return 0.f;
    const float t=std::clamp(distance/reach,0.f,1.f);
    // Smooth falloff with finite support: at Glow Size pixels the halo is zero.
    const float f=1.f-t;
    return f*f*(1.f+2.f*t);
}
inline Pixels Generate(const Slot& s,int slot) {
    Pixels out(size_t(TextureSize)*TextureSize,0xff000000u);
    const float intensity=std::clamp(s.glowIntensity,0,100)/100.f;
    const float reach=float(std::clamp(s.glowSize,0,MaxGlowSize));
    const float half=HalfExtent(s,slot), texel=2.f*half/TextureSize;
    const float radius=CoreHalf(s,slot), nativeHalf=NativeHalf(slot);
    for(int y=0;y<TextureSize;++y)for(int x=0;x<TextureSize;++x){
        const float px=(x+0.5f-TextureSize*.5f)*texel,py=(y+0.5f-TextureSize*.5f)*texel;
        const float ax=std::abs(px/radius),ay=std::abs(py/radius);
        const float d=std::sqrt(ax*ax+ay*ay);
        float core=0.f,halo=0.f;
        if(s.Native(slot)){
            // Defensive fallback only: native rendering and preview bypass
            // this generator and use the exact stock RGB texture.
            core=NativeIntensity(15.5f+px*16.f/nativeHalf,15.5f+py*16.f/nativeHalf);
        }else{
            float edge=0;
            const float yNorm=py/radius;
            switch(s.shape){
              case Shape::Dot: edge=1-d;break;
              case Shape::Circle: edge=std::min(1-d,d-0.69f);break;
              case Shape::Cross: edge=std::max(std::min(0.15f-ax,1-ay),std::min(1-ax,0.15f-ay));break;
              case Shape::Diamond: edge=(1-ax-ay)*0.70710678f;break;
              case Shape::Square: edge=1-std::max(ax,ay);break;
              // Upright, filled triangle; centered bounding box, same size
              // convention as the existing square and diamond.
              case Shape::Triangle: edge=std::min(1.f-yNorm,(1.f+yNorm-2.f*ax)*0.4472135955f);break;
              default: edge=-1;break;
            }
            core=std::clamp(edge*radius/texel+0.5f,0.f,1.f);
            float distance=std::max(0.f,-edge*radius);
            if(s.shape==Shape::Triangle&&edge<0.f){
                // Exact outside distance to the three finite edges avoids
                // extending the halo beyond the expanded quad at the corners.
                auto segment=[&](float x1,float y1,float x2,float y2){
                    const float dx=x2-x1,dy=y2-y1;
                    const float t=std::clamp(((px-x1)*dx+(py-y1)*dy)/(dx*dx+dy*dy),0.f,1.f);
                    return std::hypot(px-x1-t*dx,py-y1-t*dy);
                };
                distance=std::min({segment(0,-radius,-radius,radius),
                    segment(-radius,radius,radius,radius),segment(radius,radius,0,-radius)});
            }
            halo=(1.f-core)*intensity*0.65f*Falloff(distance,reach);
        }
        // Preserve the core color. Only the halo contribution uses Glow Color.
        const uint32_t coreRgb=s.Native(slot)?0xff0000:s.rgb;
        const auto c=[&](int shift){
            return uint32_t(std::clamp(((coreRgb>>shift)&255)*core+
                ((s.glowRgb>>shift)&255)*halo,0.f,255.f)+0.5f);
        };
        out[y*TextureSize+x]=0xff000000u|(c(16)<<16)|(c(8)<<8)|c(0);
    }
    return out;
}
Config Load(const wchar_t* path);
bool Save(const wchar_t* path,const Config& config);
bool Install(const Config& config,bool correctSightAspect);
}
