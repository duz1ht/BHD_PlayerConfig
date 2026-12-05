#pragma once
#include <cstdint>
namespace radar_viewport_fix {
bool Install(bool enabled,bool preserveAspect=false);
struct Bounds { float left, top, right, bottom; };
struct Vertex {
    float x,y,z,rhw;
    uint32_t color,specular;
    float uv[4];
};
static_assert(sizeof(Vertex)==40);
inline bool Inside(const Vertex& v,const Bounds& b) {
    return v.x>=b.left && v.x<b.right && v.y>=b.top && v.y<b.bottom;
}
// Expand the small indexed triangle list used by the native medic cross.
inline bool ExpandTriangles(const Vertex* vertices,int vertexCount,const uint16_t* indices,int indexCount,Vertex* out,int capacity) {
    if (!vertices||!indices||!out||vertexCount<=0||indexCount<=0||indexCount%3||indexCount>capacity) return false;
    for (int i=0;i<indexCount;++i) if (indices[i]>=vertexCount) return false;
    for (int i=0;i<indexCount;++i) out[i]=vertices[indices[i]];
    return true;
}
inline bool ClipEdge(float p,float q,float& lo,float& hi) {
    if (p==0) return q>=0;
    const float x=q/p;
    if (p<0) { if (x>hi) return false; if (x>lo) lo=x; }
    else { if (x<lo) return false; if (x<hi) hi=x; }
    return true;
}
inline uint32_t MixColor(uint32_t a,uint32_t b,float f) {
    if (a==b) return a;
    uint32_t result=0;
    for (unsigned shift=0;shift<32;shift+=8) {
        const int x=(a>>shift)&255, y=(b>>shift)&255;
        result |= (uint32_t(x+(y-x)*f+0.5f)&255u)<<shift;
    }
    return result;
}
inline Vertex Mix(const Vertex& a,const Vertex& b,float f) {
    Vertex v{a.x+(b.x-a.x)*f,a.y+(b.y-a.y)*f,a.z+(b.z-a.z)*f,
             a.rhw+(b.rhw-a.rhw)*f,MixColor(a.color,b.color,f),MixColor(a.specular,b.specular,f),{}};
    for (int i=0;i<4;++i) v.uv[i]=a.uv[i]+(b.uv[i]-a.uv[i])*f;
    return v;
}
inline bool ClipLine(const Vertex& a,const Vertex& z,const Bounds& b,Vertex& outA,Vertex& outB) {
    const float dx=z.x-a.x,dy=z.y-a.y;
    float lo=0,hi=1;
    if (!ClipEdge(-dx,a.x-b.left,lo,hi)||!ClipEdge(dx,b.right-a.x,lo,hi)||
        !ClipEdge(-dy,a.y-b.top,lo,hi)||!ClipEdge(dy,b.bottom-a.y,lo,hi)) return false;
    outA=Mix(a,z,lo);outB=Mix(a,z,hi);
    return true;
}
}
