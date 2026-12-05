#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace friendly_tags_crosshair_fade {
inline int AimAlpha(int alpha, double dx, double dy, int height) {
    if (height <= 0) return alpha;
    const double distance = std::hypot(dx,dy)*1080.0/height;
    const int nearAlpha=std::min(alpha,77);
    if (distance<=32.0) return nearAlpha;
    if (distance>=96.0) return alpha;
    return int(std::lround(nearAlpha+(alpha-nearAlpha)*(distance-32.0)/64.0));
}
inline uint32_t FadeColor(uint32_t color,double dx,double dy,int height) {
    return (color&0x00FFFFFFu)|(uint32_t(AimAlpha(int(color>>24),dx,dy,height))<<24);
}
bool Install(bool enabled);
}
