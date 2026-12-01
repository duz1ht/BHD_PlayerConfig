#include "../src/radar_viewport_fix.h"
#include <cmath>
using namespace radar_viewport_fix;
static bool Near(float a,float b){return std::fabs(a-b)<0.0001f;}
int main(){
    const Bounds b{10,20,110,120};
    Vertex a{0,70,0.2f,1,0xff000000,0,{0,0,0,0}};
    Vertex z{120,70,0.8f,1,0xffffffff,0,{1,1,1,1}},p{},q{};
    if (!ClipLine(a,z,b,p,q)||!Near(p.x,10)||!Near(q.x,110)||!Near(p.z,0.25f)||!Near(q.z,0.75f)||!Near(p.uv[0],1.f/12)||!Near(q.uv[0],11.f/12)) return 1;
    if (p.color!=0xff151515||q.color!=0xffeaeaea) return 2;
    a.x=z.x=5;if(ClipLine(a,z,b,p,q))return 3;
    a={50,0,0,1,0,0,{}};z={50,140,1,1,0,0,{}};
    if(!ClipLine(a,z,b,p,q)||!Near(p.y,20)||!Near(q.y,120))return 4;
    a={25,35,0.2f,1,0x12345678,0,{}};z={65,85,0.8f,1,0x12345678,0,{}};
    if(!Inside(a,b)||!Inside(z,b)||!ClipLine(a,z,b,p,q)||!Near(p.x,a.x)||!Near(q.y,z.y)||p.color!=a.color)return 5;
    a.x=110;if(Inside(a,b))return 6;
    a={0,0,0,1,0,0,{}};z={5,5,0,1,0,0,{}};if(ClipLine(a,z,b,p,q))return 7;
    Vertex cross[12]{},expanded[18]{};
    for(int i=0;i<12;++i){cross[i].x=float(i);cross[i].color=0xff000000u+uint32_t(i);}
    const uint16_t idx[18]={0,1,2,1,3,2,4,5,6,5,7,6,8,9,10,9,11,10};
    if(!ExpandTriangles(cross,12,idx,18,expanded,18))return 8;
    for(int i=0;i<18;++i)if(expanded[i].x!=cross[idx[i]].x||expanded[i].color!=cross[idx[i]].color)return 9;
    uint16_t invalid[3]={0,1,12};
    if(ExpandTriangles(cross,12,invalid,3,expanded,18)||ExpandTriangles(cross,12,idx,18,expanded,17))return 10;
    return 0;
}
