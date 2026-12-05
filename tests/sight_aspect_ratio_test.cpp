#include "sight_aspect_ratio.h"
#include <cmath>
using namespace sight_aspect_ratio;
bool Near(float a,float b){return std::abs(a-b)<0.001f;}
int main(){
    constexpr Rect logical{496,368,528,400};
    for(auto resolution:{std::array<int,2>{1024,768},{1920,1080},{3440,1440},{5120,1440},{1080,1920}}){
        const int w=resolution[0],h=resolution[1];
        const auto r=Correct(logical,w,h);
        if(!Near(r[2]-r[0],r[3]-r[1])||!Near((r[0]+r[2])/2,w*.5f)||!Near((r[1]+r[3])/2,h*.5f))return 1;
        const auto c=Custom(w*.5f,h*.5f,6.15f,w,h,true);
        if(!Near(c[2]-c[0],c[3]-c[1]))return 2;
    }
    const auto r=Correct({112,0,889,768},1920,1080);
    if(!Near(r[2]-r[0],777*1080.f/768)||!Near(r[3]-r[1],1080))return 3;
    auto off=Custom(960,540,6,1920,1080,false);
    if(!Near((off[2]-off[0])/(off[3]-off[1]),4.f/3.f))return 4;
    if(!Near(RingX(4.f/3.f),.75f)||!Near(RingY(4.f/3.f),1.f)||!Near(RingY(.75f),.75f))return 5;
    if(TickWidth(1920,1080)!=1440||TickWidth(1080,1920)!=1080)return 6;
    return 0;
}
