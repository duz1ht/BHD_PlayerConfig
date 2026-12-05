#pragma once
#include <cstdint>
#include <array>

namespace hud_aspect_ratio {
struct Canvas {
    int width, height, left, top;
};
// Keep persisted values stable. Adaptive is first in the UI, not in the INI.
enum class Mode : int { Original=0, FourThree=1, Wide=2, Ultra=3, SuperUltra=4, Adaptive=5 };
constexpr Mode DefaultMode=Mode::Adaptive;
constexpr Mode ParseMode(int v) { return v>=0 && v<=5 ? static_cast<Mode>(v) : DefaultMode; }
constexpr Mode ResolveMode(int configured,int legacy) {
    return configured!=-1 ? ParseMode(configured) :
           legacy==-1 ? DefaultMode : legacy ? Mode::FourThree : Mode::Original;
}
constexpr int ModeToSelection(Mode m) { return m==Mode::Adaptive ? 0 : int(m)+1; }
constexpr Mode SelectionToMode(int index) {
    return index==0 ? Mode::Adaptive : ParseMode(index-1);
}
constexpr Canvas FitRatio(int w,int h,int numerator,int denominator) {
    if (w<=0 || h<=0) return {w,h,0,0};
    if (int64_t(w)*denominator>int64_t(h)*numerator) {
        const int cw=int((int64_t(h)*numerator+denominator/2)/denominator);
        return {cw,h,(w-cw)/2,0};
    }
    const int ch=int((int64_t(w)*denominator+numerator/2)/numerator);
    return {w,ch,0,(h-ch)/2};
}
constexpr Canvas Fit(int w,int h) { return FitRatio(w,h,4,3); }
constexpr Canvas Target(int w,int h,Mode mode) {
    switch(mode) {
        case Mode::Wide: return FitRatio(w,h,16,9);
        case Mode::Ultra: return FitRatio(w,h,21,9);
        case Mode::SuperUltra: return FitRatio(w,h,32,9);
        case Mode::FourThree: return Fit(w,h);
        case Mode::Adaptive: return {w,h,0,0};
        default: return {w,h,0,0};
    }
}
enum class Anchor { Left, Center, Right };
constexpr Anchor AnchorFor(int x) {
    return x<342 ? Anchor::Left : x>682 ? Anchor::Right : Anchor::Center;
}
// The native engine still computes element sizes in 1024x768. The
// additional logical width is distributed by whole-element anchors.
constexpr Canvas Layout(int w,int h,Mode mode,Anchor anchor=Anchor::Center) {
    const auto target=Target(w,h,mode);
    if (mode==Mode::Original) return target;
    auto c=Fit(target.width,target.height);
    c.top+=target.top;
    c.left=target.left+(anchor==Anchor::Left ? 0 :
        anchor==Anchor::Right ? target.width-c.width : (target.width-c.width)/2);
    return c;
}
// Native screen descriptor: size followed by inclusive clipping bounds.
constexpr std::array<int32_t,6> LocalScreen(Canvas c) {
    return {c.width,c.height,0,0,c.width-1,c.height-1};
}
constexpr std::array<float,4> LocalClip(Canvas c) {
    return {0,0,float(c.width),float(c.height)};
}
constexpr float FontRatio(Canvas c,int realWidth) {
    return realWidth>0 ? float(c.width)/float(realWidth) : 1.f;
}
template<class T> constexpr void TranslatePoint(Canvas c,T& x,T& y) {
    x+=T(c.left); y+=T(c.top);
}
// Nonzero only during fixed HUD layout. Used by the native radar viewport.
Canvas ActiveCanvas();
Canvas ActiveGuiCanvas();
template<class T> constexpr void LocalPoint(Canvas c,T& x,T& y) { x-=T(c.left); y-=T(c.top); }
// Scope an entire native element group, not each glyph or triangle.
class ScopedAnchor {
    int previous_=0;
    bool active_=false;
public:
    explicit ScopedAnchor(int virtualX);
    ~ScopedAnchor();
    ScopedAnchor(const ScopedAnchor&)=delete;
    ScopedAnchor& operator=(const ScopedAnchor&)=delete;
};
bool Install(Mode mode);
}
