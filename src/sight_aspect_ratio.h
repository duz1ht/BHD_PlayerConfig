#pragma once
#include <algorithm>
#include <array>
namespace sight_aspect_ratio {
using Rect=std::array<float,4>;
constexpr bool IsFourThree(int w,int h){return w>0&&h>0&&1LL*w*3==1LL*h*4;}
constexpr float Scale(int w,int h){return w>0&&h>0?std::min(w/1024.f,h/768.f):0.f;}
constexpr Rect Correct(const Rect& logical,int w,int h){
    const float scale=Scale(w,h);
    return {w*.5f+(logical[0]-512.f)*scale,h*.5f+(logical[1]-384.f)*scale,
            w*.5f+(logical[2]-512.f)*scale,h*.5f+(logical[3]-384.f)*scale};
}
constexpr Rect Custom(float x,float y,float half,int w,int h,bool correct){
    const float sx=correct?Scale(w,h):w/1024.f;
    const float sy=correct?Scale(w,h):h/768.f;
    return {x-half*sx,y-half*sy,x+half*sx,y+half*sy};
}
// Native telescopic ring uses radius based on viewport height and an
// extra horizontal multiplier. Preserve the outside masking geometry.
constexpr float RingX(float ratio){return ratio>1.f?1.f/ratio:1.f;}
constexpr float RingY(float ratio){return ratio>0.f&&ratio<1.f?ratio:1.f;}
constexpr int TickWidth(int w,int h){return std::min(w,int((4LL*h+1)/3));}
}
