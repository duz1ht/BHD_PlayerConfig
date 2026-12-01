#pragma once
#include <cstdint>
#include <cmath>
#include <initializer_list>

namespace radar_psp_labels {
bool Install(bool enabled, bool extended=false);

struct Bounds { float left, top, right, bottom; };
struct Point { float x, y; };
inline Point QuadCenter(const float* quad) {
    return {(quad[0]+quad[2]+quad[4]+quad[6])*0.25f,
            (quad[1]+quad[3]+quad[5]+quad[7])*0.25f};
}
// The native map uses a circular region within the inset map rectangle.
// Reject the whole label if any corner would extend beyond it.
inline bool Fits(const Bounds& b, const Bounds& glyph) {
    const float cx=(b.left+b.right)*0.5f, cy=(b.top+b.bottom)*0.5f;
    const float rx=(b.right-b.left)*0.5f, ry=(b.bottom-b.top)*0.5f;
    if (!(rx>0 && ry>0)) return false;
    const float radius=rx<ry?rx:ry;
    for (float x : {glyph.left,glyph.right}) {
        for (float y : {glyph.top,glyph.bottom}) {
            const float dx=x-cx,dy=y-cy;
            if (!(dx*dx+dy*dy<=radius*radius)) return false;
        }
    }
    return true;
}
// Keep distant indicators on the circumference, preserving their bearing.
inline Point LimitToCircle(const Bounds& b, Point p) {
    const float cx=(b.left+b.right)*0.5f, cy=(b.top+b.bottom)*0.5f;
    const float rx=(b.right-b.left)*0.5f, ry=(b.bottom-b.top)*0.5f;
    const float radius=rx<ry?rx:ry;
    if (!(radius>0)) return {cx,cy};
    const float dx=p.x-cx,dy=p.y-cy;
    const float distance=std::hypot(dx,dy);
    if (distance>radius) {
        const float scale=radius/distance;
        return {cx+dx*scale,cy+dy*scale};
    }
    return p;
}
inline uint32_t ExtendedColor(uint32_t color,bool fullyInside) {
    return (color&0x00ffffffu)|(fullyInside?0xff000000u:0xb3000000u);
}
inline uint32_t LabelColor(uint8_t team, uint8_t localTeam, unsigned phase, bool steady) {
    uint32_t color=team==1?0xff6060ffu:team==2?0xffff6060u:0xff60ff60u;
    if (team!=localTeam || steady) return color;
    phase&=63;
    if (phase>32) phase=63-phase;
    for (unsigned shift=0;shift<24;shift+=8) {
        const uint32_t c=(color>>shift)&255;
        color=(color&~(255u<<shift))|((c+((255-c)*phase>>5))<<shift);
    }
    return color;
}
}
