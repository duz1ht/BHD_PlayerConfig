#include "hud_aspect_ratio.h"
#include <windows.h>
#include <array>
#include <cstring>
#include <memory>
#include <new>

namespace hud_aspect_ratio {
namespace {
using HudFn = uint32_t(__cdecl*)();
using FixedFn = void(__cdecl*)(uint32_t);
using VoidFn = void(__cdecl*)();
struct Vertex { float x,y,z,rhw; uint32_t diffuse,specular; float uv[4]; };
static_assert(sizeof(Vertex)==40);
using VerticesFn = uint32_t(__cdecl*)(int,const Vertex*,uint32_t);
using IndexedFn = uint32_t(__cdecl*)(int,const Vertex*,uint32_t,const uint16_t*,uint32_t);
using QuadFn = uint32_t(__cdecl*)(const float*,const float*);
using LineFn = uint32_t(__cdecl*)(const int32_t*,const int32_t*);
HudFn originalHud=nullptr;
FixedFn originalFixed=nullptr,originalCrosshair=nullptr;
VoidFn originalPrompts=nullptr,originalTags=nullptr,originalChat=nullptr;
using SummaryFn = void(__cdecl*)(const int32_t*);
SummaryFn originalSummary=nullptr,originalOverlays=nullptr;
VoidFn originalMap=nullptr,originalGuiTick=nullptr,originalGuiDraw=nullptr;
VoidFn originalRespawn=nullptr,originalMessages=nullptr,originalDebug=nullptr;
HudFn originalChatPrompt=nullptr;
using FrameFn=void(__cdecl*)(const int32_t*,int,int,int,int,const char*,uint32_t);
using MouseFn=void(__cdecl*)(int,uint32_t,uint32_t,int);
MouseFn originalMouse=nullptr;
thread_local unsigned gameMenuDepth=0,guiDepth=0;
thread_local Canvas guiCanvas{};
VerticesFn originalVertices=nullptr;
IndexedFn originalIndexed=nullptr;
QuadFn originalQuad=nullptr;
LineFn originalLine=nullptr;
uintptr_t base=0;
bool installed=false;
Mode mode=Mode::Original;
template<class T> T* At(uintptr_t rva) { return reinterpret_cast<T*>(base+rva); }

// The native screen descriptor contains width, height and integer clipping bounds.
// The renderer also has a separate floating-point clipping rectangle. Keep both
// in canvas-local space until the final XYZRHW submission.
struct LayoutState {
    std::array<int32_t,6> screen{};
    std::array<float,4> clip{};
    std::array<std::array<float,2>,4> fonts{};
    void Capture() {
        std::memcpy(screen.data(),At<int32_t>(0x5F72C0),sizeof(screen));
        std::memcpy(clip.data(),At<float>(0xACD608),sizeof(clip));
        for (unsigned i=0;i<fonts.size();++i)
            std::memcpy(fonts[i].data(),At<float>(0x55B9B4+i*12),sizeof(fonts[i]));
    }
    void Apply() const {
        std::memcpy(At<int32_t>(0x5F72C0),screen.data(),sizeof(screen));
        std::memcpy(At<float>(0xACD608),clip.data(),sizeof(clip));
        for (unsigned i=0;i<fonts.size();++i)
            std::memcpy(At<float>(0x55B9B4+i*12),fonts[i].data(),sizeof(fonts[i]));
    }
};
thread_local LayoutState native;
thread_local Canvas canvas{};
thread_local bool fixedActive=false;
thread_local unsigned hudDepth=0;
bool BeginFixed() {
    if (fixedActive) return false;
    native.Capture();
    const int w=native.screen[0],h=native.screen[1];
    canvas=Layout(w,h,mode);
    if (w<=0 || h<=0 || (w==canvas.width && h==canvas.height)) return false;
    LayoutState local=native;
    local.screen=LocalScreen(canvas);
    local.clip=LocalClip(canvas);
    // 004B57E0 initializes both scales from the actual width, not height.
    const float ratio=FontRatio(canvas,w);
    for (auto& font:local.fonts) { font[0]*=ratio; font[1]*=ratio; }
    local.Apply();
    fixedActive=true;
    return true;
}
void EndFixed() {
    if (!fixedActive) return;
    native.Apply();
    fixedActive=false;
}
struct FixedScope {
    bool owns=BeginFixed();
    ~FixedScope() { if (owns) EndFixed(); }
};
struct NativeScope {
    bool suspended=fixedActive;
    LayoutState local;
    Canvas savedCanvas{};
    NativeScope() {
        if (suspended) {
            local.Capture();
            savedCanvas=canvas;
            native.Apply();
            fixedActive=false;
        }
    }
    ~NativeScope() {
        if (suspended) {
            // Keep native changes made by the suspended routine, then resume local layout.
            native.Capture();
            canvas=savedCanvas;
            local.Apply();
            fixedActive=true;
        }
    }
};
uint32_t __cdecl DrawHud() {
    // The first part of 00501FC0 includes native 3D model previews and viewport
    // changes. Start the virtual layout only at its first 00503230 call.
    ++hudDepth;
    const auto result=originalHud();
    if (--hudDepth==0) EndFixed();
    return result;
}
void __cdecl DrawFixed(uint32_t player) {
    if (hudDepth) {
        BeginFixed();
        originalFixed(player);
    } else {
        FixedScope scope;
        originalFixed(player);
    }
}
void __cdecl DrawCrosshair(uint32_t player) { NativeScope scope; originalCrosshair(player); }
void __cdecl DrawWorldPrompts() { NativeScope scope; originalPrompts(); }
void __cdecl DrawWorldTags() { NativeScope scope; originalTags(); }
void __cdecl DrawChat() { FixedScope scope; originalChat(); }
// The compact player count/team score is drawn by the separate overlay
// pass, after the main gameplay HUD has restored its native dimensions.
// Also supports the compact block when called outside the overlay pass.
void __cdecl DrawPlayerSummary(const int32_t* size) {
    FixedScope scope;
    ScopedAnchor a(845);
    originalSummary(fixedActive ? At<int32_t>(0x5F72C0) : size);
}


// All native 2D overlay windows (G, K, help, objectives, emotes, etc.).
void __cdecl DrawOverlays(const int32_t* size) {
    FixedScope scope;
    originalOverlays(fixedActive ? At<int32_t>(0x5F72C0) : size);
}
void __cdecl DrawTacticalMap() { FixedScope scope; originalMap(); }
void __cdecl DrawRespawn() { FixedScope scope; originalRespawn(); }
void __cdecl DrawMessages() { FixedScope scope; ScopedAnchor a(32); originalMessages(); }
void __cdecl DrawDebug() { FixedScope scope; ScopedAnchor a(128); originalDebug(); }
uint32_t __cdecl DrawChatPrompt() { FixedScope scope; return originalChatPrompt(); }

// Map vertices and clipping bounds remain canvas-local. Translate only the
// physical D3D viewport origin, matching the final vertex translation.
struct Viewport { uint32_t x,y,width,height; float minZ,maxZ; };
static_assert(sizeof(Viewport)==24);
int __stdcall SetMapViewport(void* device,const Viewport* viewport) {
    using SetFn=int(__stdcall*)(void*,const Viewport*);
    auto set=reinterpret_cast<SetFn>((*reinterpret_cast<void***>(device))[40]);
    if (!fixedActive || !viewport) return set(device,viewport);
    auto v=*viewport; v.x+=canvas.left; v.y+=canvas.top;
    return set(device,&v);
}

// The in-game menu library has its own 800x600 logical coordinate space.
// Use its native forward/inverse conversions with the same fitted dimensions.
struct GuiScope {
    bool outer=false,entered=false;
    float sx=0,sy=0,ix=0,iy=0;
    int w=0,h=0;
    GuiScope() {
        if (!gameMenuDepth) return;
        entered=true;
        ++guiDepth;
        if (guiDepth!=1) return;
        outer=true;
        w=*At<int>(0xB663B8); h=*At<int>(0xB663A8);
        guiCanvas=Layout(w,h,mode);
        if (w<=0 || h<=0) { guiCanvas={}; return; }
        sx=*At<float>(0xB663AC); sy=*At<float>(0xB663B0);
        ix=*At<float>(0xB662F8); iy=*At<float>(0xB662FC);
        const float rx=float(guiCanvas.width)/w,ry=float(guiCanvas.height)/h;
        *At<float>(0xB663AC)=sx*rx; *At<float>(0xB663B0)=sy*ry;
        *At<float>(0xB662F8)=ix/rx; *At<float>(0xB662FC)=iy/ry;
        *At<int>(0xB663B8)=guiCanvas.width; *At<int>(0xB663A8)=guiCanvas.height;
        *At<int>(0xB655E0)-=guiCanvas.left; *At<int>(0xB655E4)-=guiCanvas.top;
    }
    ~GuiScope() {
        if (!entered) return;
        if (outer && guiCanvas.width>0 && guiCanvas.height>0) {
            *At<int>(0xB655E0)+=guiCanvas.left; *At<int>(0xB655E4)+=guiCanvas.top;
            *At<float>(0xB663AC)=sx; *At<float>(0xB663B0)=sy;
            *At<float>(0xB662F8)=ix; *At<float>(0xB662FC)=iy;
            *At<int>(0xB663B8)=w; *At<int>(0xB663A8)=h;
        }
        if (--guiDepth==0) guiCanvas={};
    }
};
void __cdecl UpdateGui() { GuiScope gui; originalGuiTick(); }
void __cdecl RenderGui() {
    if (!gameMenuDepth) { originalGuiDraw(); return; }
    GuiScope gui;
    FixedScope fixed;
    originalGuiDraw();
}
void __cdecl InGameMenu() {
    ++gameMenuDepth;
    reinterpret_cast<VoidFn>(base+0xDC160)();
    --gameMenuDepth;
}
void __cdecl DrawArmoryFrame(const int32_t* size,int l,int t,int r,int b,const char* title,uint32_t alpha) {
    FixedScope scope;
    reinterpret_cast<FrameFn>(base+0xB5930)(fixedActive?At<int32_t>(0x5F72C0):size,l,t,r,b,title,alpha);
}
void __cdecl DrawArmoryRoster() {
    FixedScope scope;
    ScopedAnchor a(24); // left-side roster only; keep the armory window centered
    reinterpret_cast<VoidFn>(base+0xB6E00)();
}
void __cdecl MouseEvent(int buttons,uint32_t pos,uint32_t message,int hasPosition) {
    if (!gameMenuDepth) { originalMouse(buttons,pos,message,hasPosition); return; }
    GuiScope gui;
    if (hasPosition && guiCanvas.width>0 && guiCanvas.height>0) {
        int x=int(int16_t(pos)),y=int(int16_t(pos>>16));
        x-=guiCanvas.left; y-=guiCanvas.top;
        pos=uint32_t(uint16_t(x)) | (uint32_t(uint16_t(y))<<16);
    }
    originalMouse(buttons,pos,message,hasPosition);
}

// Translate at the last engine draw submission, AFTER the game's own layout,
// size calculations, radar clipping and glyph construction. Keep its reusable
// buffers untouched; this also prevents applying the canvas offset twice.
template<class Draw> uint32_t Translate(const Vertex* v,uint32_t n,Draw draw) {
    if (!fixedActive || !v || !n) return draw(v);
    if (n>SIZE_MAX/sizeof(Vertex)) return uint32_t(-1);
    std::array<Vertex,64> stack;
    std::unique_ptr<Vertex[]> heap;
    Vertex* out=stack.data();
    if (n>stack.size()) {
        heap.reset(new(std::nothrow) Vertex[n]);
        if (!heap) return uint32_t(-1);
        out=heap.get();
    }
    std::memcpy(out,v,size_t(n)*sizeof(Vertex));
    for (uint32_t i=0;i<n;++i) { TranslatePoint(canvas,out[i].x,out[i].y); }
    return draw(out);
}
uint32_t __cdecl DrawVertices(int type,const Vertex* v,uint32_t n) {
    return Translate(v,n,[&](const Vertex* out){return originalVertices(type,out,n);});
}
uint32_t __cdecl DrawIndexed(int type,const Vertex* v,uint32_t n,const uint16_t* indices,uint32_t count) {
    return Translate(v,n,[&](const Vertex* out){return originalIndexed(type,out,n,indices,count);});
}
uint32_t __cdecl DrawQuad(const float* uv,const float* rect) {
    if (!fixedActive || !rect) return originalQuad(uv,rect);
    const float r[4]={rect[0]+canvas.left,rect[1]+canvas.top,rect[2]+canvas.left,rect[3]+canvas.top};
    return originalQuad(uv,r);
}
uint32_t __cdecl DrawLine(const int32_t* from,const int32_t* to) {
    if (!fixedActive || !from || !to) return originalLine(from,to);
    const int32_t a[2]={from[0]+canvas.left,from[1]+canvas.top};
    const int32_t b[2]={to[0]+canvas.left,to[1]+canvas.top};
    const uint32_t result=originalLine(a,b);
    // The native routine caches the endpoint for chained segments.
    auto* endpoint=At<int32_t>(0xA96828);
    endpoint[0]=to[0]; endpoint[1]=to[1];
    return result;
}

VoidFn origWeaponText=nullptr;
void __cdecl AnchorWeaponText() { ScopedAnchor a(*At<int>(0x7F699C)); origWeaponText(); }
VoidFn origAmmo=nullptr;
void __cdecl AnchorAmmo() { ScopedAnchor a(*At<int>(0x7F6AA0)); origAmmo(); }
VoidFn origInventory=nullptr;
void __cdecl AnchorInventory() { ScopedAnchor a(*At<int>(0x7F6CB4)); origInventory(); }
VoidFn origWeaponIcon=nullptr;
void __cdecl AnchorWeaponIcon() { ScopedAnchor a(*At<int>(0x7F6EA8)); origWeaponIcon(); }
VoidFn origReload=nullptr;
void __cdecl AnchorReload() { ScopedAnchor a(*At<int>(0x7F6CCC)); origReload(); }
VoidFn origTeam=nullptr;
void __cdecl AnchorTeam() { ScopedAnchor a(*At<int>(0x7F6B18)); origTeam(); }
VoidFn origCapture=nullptr;
void __cdecl AnchorCapture() { ScopedAnchor a(16); origCapture(); }
VoidFn origDistance=nullptr;
void __cdecl AnchorDistance() { origDistance(); }
VoidFn origTargetInfo=nullptr;
void __cdecl AnchorTargetInfo() { ScopedAnchor a(*At<int>(0x7F6A2C)); origTargetInfo(); }
VoidFn origMalfunction=nullptr;
void __cdecl AnchorMalfunction() { ScopedAnchor a(*At<int>(0x7F6AA8)); origMalfunction(); }
VoidFn origStatusBar=nullptr;
void __cdecl AnchorStatusBar() { ScopedAnchor a(*At<int>(0x7F6AB8)); origStatusBar(); }
VoidFn origRadarMarkers=nullptr;
void __cdecl AnchorRadarMarkers() { ScopedAnchor a(*At<int>(0x7F6978)); origRadarMarkers(); }
using RadarFn=void(__cdecl*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
RadarFn origRadar=nullptr;
void __cdecl AnchorRadar(uint32_t p0,uint32_t p1,uint32_t p2,uint32_t p3,uint32_t p4) { ScopedAnchor a(*At<int>(0x7F6978)); origRadar(p0,p1,p2,p3,p4); }
using RadarRingFn=void(__cdecl*)(uint32_t,uint32_t,uint32_t,uint32_t);
RadarRingFn origRadarRing=nullptr;
void __cdecl AnchorRadarRing(uint32_t p0,uint32_t p1,uint32_t p2,uint32_t p3) { ScopedAnchor a(*At<int>(0x7F6978)); origRadarRing(p0,p1,p2,p3); }
using CompassFn=void(__cdecl*)(uint32_t,uint32_t,uint32_t,uint32_t);
CompassFn origCompass=nullptr;
void __cdecl AnchorCompass(uint32_t p0,uint32_t p1,uint32_t p2,uint32_t p3) { ScopedAnchor a(*At<int>(0x7F6978)); origCompass(p0,p1,p2,p3); }
using GridFn=void(__cdecl*)(uint32_t,uint32_t,uint32_t);
GridFn origGrid=nullptr;
void __cdecl AnchorGrid(uint32_t p0,uint32_t p1,uint32_t p2) { ScopedAnchor a{static_cast<int>(p0)}; origGrid(p0,p1,p2); }

// Game type and mission title are right-aligned text drawn inline in the
// main HUD function, rather than by one of the anchored element routines.
void __cdecl DrawHudTitle(int font,int x,int y,const char* text,int color,uint32_t flags) {
    ScopedAnchor a(*At<int>(0x7F6A34)); // native HUDTITLEX
    reinterpret_cast<void(__cdecl*)(int,int,int,const char*,int,uint32_t)>(base+0xF6EB0)
        (font,x,y,text,color,flags);
}

// Fixed native text with independently configurable logical anchors.
template<uintptr_t X,uintptr_t Draw>
void __cdecl AnchoredText(int font,int x,int y,const char* text,int color,uint32_t flags) {
    ScopedAnchor a(*At<int>(X));
    reinterpret_cast<void(__cdecl*)(int,int,int,const char*,int,uint32_t)>(base+Draw)
        (font,x,y,text,color,flags);
}
// Cargo is drawn inline alongside the crosshair/weapon HUD, not by a
// separately anchored function. Forward all eight original 32-bit arguments.
void __cdecl DrawCargo(int x,int y,uint32_t p2,uint32_t p3,uint32_t p4,uint32_t p5,uint32_t p6,uint32_t p7) {
    ScopedAnchor a(x);
    reinterpret_cast<void(__cdecl*)(int,int,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t)>(base+0x102A60)
        (x,y,p2,p3,p4,p5,p6,p7);
}
VoidFn origPing=nullptr;
void __cdecl DrawPing() { ScopedAnchor a(*At<int>(0x7F6A3C)); origPing(); }

// The respawn screen contains both a right-side timer panel and a centered
// map. Anchor only the timer panel's frame and its text, never the whole pass.
void __cdecl DrawRespawnSideFrame(const int32_t* size,int l,int t,int r,int b,const char* title,uint32_t alpha) {
    ScopedAnchor a((l+r)/2);
    reinterpret_cast<FrameFn>(base+0xB5930)(size,l,t,r,b,title,alpha);
}
void __cdecl DrawRespawnSideText(const int32_t* size,int x,int y,uint32_t unused,const char* text,int font,uint32_t color,int align) {
    ScopedAnchor a(x);
    reinterpret_cast<void(__cdecl*)(const int32_t*,int,int,uint32_t,const char*,int,uint32_t,int)>(base+0x12DD90)
        (size,x,y,unused,text,font,color,align);
}
void __cdecl DrawCountdown(int font,int x,int y,const char* text,int color,uint32_t flags) {
    ScopedAnchor a(x);
    reinterpret_cast<void(__cdecl*)(int,int,int,const char*,int,uint32_t)>(base+0xF6C90)
        (font,x,y,text,color,flags);
}
void __cdecl DrawHillIndicator(const int32_t* size,int x,int y) {
    ScopedAnchor a(x+150); // original 300-unit panel, anchor its midpoint
    reinterpret_cast<void(__cdecl*)(const int32_t*,int,int)>(base+0x11DC70)(size,x,y);
}
void __cdecl DrawMissionObjectives(const int32_t* size,int x,int y) {
    ScopedAnchor a(x);
    reinterpret_cast<void(__cdecl*)(const int32_t*,int,int)>(base+0x11C8A0)(size,x,y);
}

struct Hook {
    uintptr_t rva;
    size_t len;
    uint8_t bytes[9];
    const void* replacement;
    void** original;
    uint8_t* trampoline = nullptr;
};
void Jump(uint8_t* out, uintptr_t from, uintptr_t to,uint8_t opcode=0xE9) {
    const uint32_t relative = uint32_t(to-from-5);
    out[0]=opcode;
    std::memcpy(out+1,&relative,4);
}
bool Write(uint8_t* dst,const uint8_t* src,size_t len) {
    DWORD prot;
    if (!VirtualProtect(dst,len,PAGE_EXECUTE_READWRITE,&prot)) return false;
    std::memcpy(dst,src,len);
    FlushInstructionCache(GetCurrentProcess(),dst,len);
    DWORD ignored;
    VirtualProtect(dst,len,prot,&ignored);
    return true;
}
}
Canvas ActiveCanvas() { return fixedActive?canvas:Canvas{}; }
Canvas ActiveGuiCanvas() { return guiDepth?guiCanvas:Canvas{}; }
ScopedAnchor::ScopedAnchor(int virtualX) {
    if (!fixedActive || mode==Mode::FourThree || mode==Mode::Original) return;
    previous_=canvas.left;
    active_=true;
    canvas.left=Layout(native.screen[0],native.screen[1],mode,AnchorFor(virtualX)).left;
}
ScopedAnchor::~ScopedAnchor() { if(active_) canvas.left=previous_; }
bool Install(Mode selected) {
    if (selected==Mode::Original) return false;
    mode=selected;
    if (installed) return true;
    static_assert(sizeof(void*)==4);
    base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (base != 0x00400000) return false;
    Hook hooks[] = {
        {0x101FC0,9,{0x55,0x8B,0xEC,0x81,0xEC,0x80,0x05,0,0},reinterpret_cast<const void*>(&DrawHud),reinterpret_cast<void**>(&originalHud)},
        {0x103230,6,{0x55,0x8B,0xEC,0x83,0xEC,0x44},reinterpret_cast<const void*>(&DrawFixed),reinterpret_cast<void**>(&originalFixed)},
        {0x103880,6,{0x55,0x8B,0xEC,0x83,0xEC,0x40},reinterpret_cast<const void*>(&DrawCrosshair),reinterpret_cast<void**>(&originalCrosshair)},
        {0x10B050,9,{0x55,0x8B,0xEC,0x81,0xEC,0x88,0,0,0},reinterpret_cast<const void*>(&DrawWorldPrompts),reinterpret_cast<void**>(&originalPrompts)},
        {0x10B970,9,{0x55,0x8B,0xEC,0x81,0xEC,0x84,0,0,0},reinterpret_cast<const void*>(&DrawWorldTags),reinterpret_cast<void**>(&originalTags)},
        {0x10ACE0,6,{0x55,0x8B,0xEC,0x83,0xEC,0x08},reinterpret_cast<const void*>(&DrawChat),reinterpret_cast<void**>(&originalChat)},
        {0x24490,9,{0x55,0x8B,0xEC,0x81,0xEC,0x4C,0x02,0,0},reinterpret_cast<const void*>(&DrawPlayerSummary),reinterpret_cast<void**>(&originalSummary)},
        {0x11CC20,9,{0x55,0x8B,0xEC,0x81,0xEC,0xCC,0x05,0,0},reinterpret_cast<const void*>(&DrawOverlays),reinterpret_cast<void**>(&originalOverlays)},
        {0x107D00,9,{0x55,0x8B,0xEC,0x81,0xEC,0x10,0x01,0,0},reinterpret_cast<const void*>(&DrawTacticalMap),reinterpret_cast<void**>(&originalMap)},
        {0x107EAE,6,{0xFF,0x90,0xA0,0,0,0},reinterpret_cast<const void*>(&SetMapViewport),nullptr},
        {0xB7A90,9,{0x55,0x8B,0xEC,0x81,0xEC,0x88,0x01,0,0},reinterpret_cast<const void*>(&DrawRespawn),reinterpret_cast<void**>(&originalRespawn)},
        {0x27010,9,{0x55,0x8B,0xEC,0x81,0xEC,0x00,0x02,0,0},reinterpret_cast<const void*>(&DrawMessages),reinterpret_cast<void**>(&originalMessages)},
        {0x32350,9,{0x55,0x8B,0xEC,0x81,0xEC,0x00,0x02,0,0},reinterpret_cast<const void*>(&DrawDebug),reinterpret_cast<void**>(&originalDebug)},
        {0xCDBC0,6,{0x55,0x8B,0xEC,0x83,0xEC,0x1C},reinterpret_cast<const void*>(&DrawChatPrompt),reinterpret_cast<void**>(&originalChatPrompt)},
        {0xB7A3F,5,{0xE8,0xEC,0xDE,0xFF,0xFF},reinterpret_cast<const void*>(&DrawArmoryFrame),nullptr},
        {0xB7A50,5,{0xE8,0xAB,0xF3,0xFF,0xFF},reinterpret_cast<const void*>(&DrawArmoryRoster),nullptr},
        {0xB7A55,5,{0xE8,0x06,0x47,0x02,0x00},reinterpret_cast<const void*>(&InGameMenu),nullptr},
        {0x16F960,6,{0x8B,0x0D,0x00,0x63,0xF6,0x00},reinterpret_cast<const void*>(&UpdateGui),reinterpret_cast<void**>(&originalGuiTick)},
        {0x16F9A0,6,{0xFF,0x05,0xB4,0x63,0xF6,0x00},reinterpret_cast<const void*>(&RenderGui),reinterpret_cast<void**>(&originalGuiDraw)},
        {0x167710,6,{0x8B,0x44,0x24,0x10,0x85,0xC0},reinterpret_cast<const void*>(&MouseEvent),reinterpret_cast<void**>(&originalMouse)},
        {0x103C80,6,{0x55,0x8B,0xEC,0x83,0xEC,0x20},reinterpret_cast<const void*>(&AnchorWeaponText),reinterpret_cast<void**>(&origWeaponText)},
        {0x10A350,6,{0x55,0x8B,0xEC,0x83,0xEC,0x14},reinterpret_cast<const void*>(&AnchorAmmo),reinterpret_cast<void**>(&origAmmo)},
        {0x10A600,6,{0x55,0x8B,0xEC,0x83,0xEC,0x10},reinterpret_cast<const void*>(&AnchorInventory),reinterpret_cast<void**>(&origInventory)},
        {0x10A8E0,6,{0x8B,0x0D,0xB4,0x69,0xBF,0x00},reinterpret_cast<const void*>(&AnchorWeaponIcon),reinterpret_cast<void**>(&origWeaponIcon)},
        {0x10A510,6,{0x55,0x8B,0xEC,0x83,0xEC,0x48},reinterpret_cast<const void*>(&AnchorReload),reinterpret_cast<void**>(&origReload)},
        {0x10AB20,6,{0x55,0x8B,0xEC,0x83,0xEC,0x08},reinterpret_cast<const void*>(&AnchorTeam),reinterpret_cast<void**>(&origTeam)},
        {0x10B5C0,9,{0x55,0x8B,0xEC,0x81,0xEC,0x90,0x00,0x00,0x00},reinterpret_cast<const void*>(&AnchorCapture),reinterpret_cast<void**>(&origCapture)},
        {0x101D60,6,{0x55,0x8B,0xEC,0x83,0xEC,0x28},reinterpret_cast<const void*>(&AnchorDistance),reinterpret_cast<void**>(&origDistance)},
        {0x103F10,9,{0x55,0x8B,0xEC,0x81,0xEC,0xA4,0x00,0x00,0x00},reinterpret_cast<const void*>(&AnchorTargetInfo),reinterpret_cast<void**>(&origTargetInfo)},
        {0x10A010,6,{0x55,0x8B,0xEC,0x83,0xEC,0x58},reinterpret_cast<const void*>(&AnchorMalfunction),reinterpret_cast<void**>(&origMalfunction)},
        {0x10A190,6,{0x55,0x8B,0xEC,0x83,0xEC,0x58},reinterpret_cast<const void*>(&AnchorStatusBar),reinterpret_cast<void**>(&origStatusBar)},
        {0x1035F0,9,{0x55,0x8B,0xEC,0x81,0xEC,0xE8,0x00,0x00,0x00},reinterpret_cast<const void*>(&AnchorRadarMarkers),reinterpret_cast<void**>(&origRadarMarkers)},
        {0x1093E0,9,{0x55,0x8B,0xEC,0x81,0xEC,0xA8,0x01,0x00,0x00},reinterpret_cast<const void*>(&AnchorRadar),reinterpret_cast<void**>(&origRadar)},
        {0x103400,9,{0x55,0x8B,0xEC,0x81,0xEC,0xC4,0x00,0x00,0x00},reinterpret_cast<const void*>(&AnchorRadarRing),reinterpret_cast<void**>(&origRadarRing)},
        {0x1091E0,6,{0x55,0x8B,0xEC,0x83,0xEC,0x28},reinterpret_cast<const void*>(&AnchorCompass),reinterpret_cast<void**>(&origCompass)},
        {0x1092D0,9,{0x55,0x8B,0xEC,0x81,0xEC,0x94,0x00,0x00,0x00},reinterpret_cast<const void*>(&AnchorGrid),reinterpret_cast<void**>(&origGrid)},
        {0x102472,5,{0xE8,0x39,0x4A,0xFF,0xFF},reinterpret_cast<const void*>(&DrawHudTitle),nullptr},
        {0x102507,5,{0xE8,0xA4,0x49,0xFF,0xFF},reinterpret_cast<const void*>(&DrawHudTitle),nullptr},
        {0x102783,5,{0xE8,0x28,0x47,0xFF,0xFF},reinterpret_cast<const void*>(&DrawHudTitle),nullptr},
        {0x102817,5,{0xE8,0x94,0x46,0xFF,0xFF},reinterpret_cast<const void*>(&DrawHudTitle),nullptr},
        {0x10AD9C,5,{0xE8,0xAF,0xBF,0xFE,0xFF},reinterpret_cast<const void*>(&AnchoredText<0x7F6A88,0xF6D50>),nullptr},
        {0x10AE27,5,{0xE8,0x24,0xBF,0xFE,0xFF},reinterpret_cast<const void*>(&AnchoredText<0x7F6A90,0xF6D50>),nullptr},
        {0x1033A0,5,{0xE8,0x2B,0x39,0xFF,0xFF},reinterpret_cast<const void*>(&AnchoredText<0x7F69D0,0xF6CD0>),nullptr},
        {0x1025D9,5,{0xE8,0xF2,0x46,0xFF,0xFF},reinterpret_cast<const void*>(&AnchoredText<0x7F6ED4,0xF6CD0>),nullptr},
        {0x101E68,5,{0xE8,0x63,0x4E,0xFF,0xFF},reinterpret_cast<const void*>(&AnchoredText<0x7F6EB8,0xF6CD0>),nullptr},
        {0x101F38,5,{0xE8,0x93,0x4D,0xFF,0xFF},reinterpret_cast<const void*>(&AnchoredText<0x7F6EC0,0xF6CD0>),nullptr},
        {0x101FB2,5,{0xE8,0x19,0x4D,0xFF,0xFF},reinterpret_cast<const void*>(&AnchoredText<0x7F6EC8,0xF6CD0>),nullptr},
        {0x1032BF,5,{0xE8,0x9C,0xF7,0xFF,0xFF},reinterpret_cast<const void*>(&DrawCargo),nullptr},
        {0xB7AC4,5,{0xE8,0x67,0xDE,0xFF,0xFF},reinterpret_cast<const void*>(&DrawRespawnSideFrame),nullptr},
        {0xB7B4B,5,{0xE8,0x40,0x62,0x07,0x00},reinterpret_cast<const void*>(&DrawRespawnSideText),nullptr},
        {0xB7B74,5,{0xE8,0x17,0x62,0x07,0x00},reinterpret_cast<const void*>(&DrawRespawnSideText),nullptr},
        {0xB7BF6,5,{0xE8,0x95,0x61,0x07,0x00},reinterpret_cast<const void*>(&DrawRespawnSideText),nullptr},
        {0xB7C1F,5,{0xE8,0x6C,0x61,0x07,0x00},reinterpret_cast<const void*>(&DrawRespawnSideText),nullptr},
        {0xB7CB5,5,{0xE8,0xD6,0x60,0x07,0x00},reinterpret_cast<const void*>(&DrawRespawnSideText),nullptr},
        {0xB7CDE,5,{0xE8,0xAD,0x60,0x07,0x00},reinterpret_cast<const void*>(&DrawRespawnSideText),nullptr},
        {0xB7D52,5,{0xE8,0x39,0x60,0x07,0x00},reinterpret_cast<const void*>(&DrawRespawnSideText),nullptr},
        {0xB7DE5,5,{0xE8,0xA6,0x5F,0x07,0x00},reinterpret_cast<const void*>(&DrawRespawnSideText),nullptr},
        {0x11CCC5,5,{0xE8,0xC6,0x9F,0xFD,0xFF},reinterpret_cast<const void*>(&DrawCountdown),nullptr},
        {0x11CC5A,5,{0xE8,0x11,0x10,0x00,0x00},reinterpret_cast<const void*>(&DrawHillIndicator),nullptr},
        {0x11CEAB,5,{0xE8,0xF0,0xF9,0xFF,0xFF},reinterpret_cast<const void*>(&DrawMissionObjectives),nullptr},
        {0x1040D0,9,{0x55,0x8B,0xEC,0x81,0xEC,0x08,0x06,0,0},reinterpret_cast<const void*>(&DrawPing),reinterpret_cast<void**>(&origPing)},
        {0x1AA0D0,8,{0x83,0xEC,0x08,0x53,0x8B,0x5C,0x24,0x18},reinterpret_cast<const void*>(&DrawVertices),reinterpret_cast<void**>(&originalVertices)},
        {0x1AA320,8,{0x83,0xEC,0x0C,0x53,0x8B,0x5C,0x24,0x1C},reinterpret_cast<const void*>(&DrawIndexed),reinterpret_cast<void**>(&originalIndexed)},
        {0x1AA550,5,{0xA0,0x90,0x48,0xE9,0x00},reinterpret_cast<const void*>(&DrawQuad),reinterpret_cast<void**>(&originalQuad)},
        {0x1A9ED0,8,{0x83,0xEC,0x08,0x56,0x8D,0x44,0x24,0x04},reinterpret_cast<const void*>(&DrawLine),reinterpret_cast<void**>(&originalLine)}
    };
    for (const auto& h:hooks)
        if (std::memcmp(reinterpret_cast<const void*>(base+h.rva),h.bytes,h.len)) return false;
    auto cleanup=[&] {
        for(auto& h:hooks) {
            if(h.trampoline) VirtualFree(h.trampoline,0,MEM_RELEASE);
            if(h.original) *h.original=nullptr;
        }
    };
    for(auto& h:hooks) {
        if(!h.original) continue;
        h.trampoline=static_cast<uint8_t*>(VirtualAlloc(nullptr,h.len+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
        if(!h.trampoline) { cleanup(); return false; }
        std::memcpy(h.trampoline,h.bytes,h.len);
        Jump(h.trampoline+h.len,reinterpret_cast<uintptr_t>(h.trampoline+h.len),base+h.rva+h.len);
        FlushInstructionCache(GetCurrentProcess(),h.trampoline,h.len+5);
        *h.original=h.trampoline;
    }
    size_t count=0;
    for(const auto& h:hooks) {
        uint8_t patch[9]; std::memset(patch,0x90,sizeof(patch));
        Jump(patch,base+h.rva,reinterpret_cast<uintptr_t>(h.replacement),h.original?0xE9:0xE8);
        if(!Write(reinterpret_cast<uint8_t*>(base+h.rva),patch,h.len)) {
            bool restored=true;
            while(count) { const auto& prev=hooks[--count]; restored &= Write(reinterpret_cast<uint8_t*>(base+prev.rva),prev.bytes,prev.len); }
            if(restored) cleanup();
            return false;
        }
        ++count;
    }
    installed=true;
    return true;
}
}
