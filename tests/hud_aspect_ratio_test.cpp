#include "hud_aspect_ratio.h"
using namespace hud_aspect_ratio;
constexpr int NativeX(int width,int x) { return (width*x+384)/1024; }
constexpr int NativeY(int height,int y) { return (height*y+384)/768; }
constexpr bool Check(Canvas c) {
    auto bounds=LocalScreen(c);
    auto clip=LocalClip(c);
    if (bounds[0]!=c.width || bounds[1]!=c.height || bounds[2]!=0 || bounds[3]!=0 ||
        bounds[4]!=c.width-1 || bounds[5]!=c.height-1 || clip[2]!=c.width || clip[3]!=c.height)
        return false;
    // A position and a size follow native layout without ever adding the margin
    // to the size. The final translation must preserve the exact rectangle.
    int x=NativeX(c.width,80),y=NativeY(c.height,100);
    const int w=NativeX(c.width,200),h=NativeY(c.height,40);
    int right=x+w,bottom=y+h;
    const int localX=x,localY=y;
    TranslatePoint(c,x,y);
    TranslatePoint(c,right,bottom);
    return x==localX+c.left && y==localY+c.top && right-x==w && bottom-y==h;
}
int main() {
    static_assert(ParseMode(0)==Mode::Original && ParseMode(4)==Mode::SuperUltra && ParseMode(5)==Mode::Adaptive);
    static_assert(ParseMode(6)==Mode::Adaptive && ResolveMode(-1,-1)==Mode::Adaptive);
    static_assert(ResolveMode(-1,0)==Mode::Original && ResolveMode(-1,1)==Mode::FourThree);
    static_assert(ResolveMode(0,1)==Mode::Original && ResolveMode(5,0)==Mode::Adaptive);
    static_assert(ModeToSelection(Mode::Adaptive)==0 && ModeToSelection(Mode::Original)==1);
    static_assert(ModeToSelection(Mode::SuperUltra)==5 && SelectionToMode(0)==Mode::Adaptive);
    static_assert(SelectionToMode(1)==Mode::Original && SelectionToMode(5)==Mode::SuperUltra);
    constexpr auto adaptive=Target(3440,1440,Mode::Adaptive);
    static_assert(adaptive.width==3440 && adaptive.height==1440 && adaptive.left==0 && adaptive.top==0);
    static_assert(Layout(3440,1440,Mode::Adaptive,Anchor::Left).left==0);
    static_assert(Layout(3440,1440,Mode::Adaptive,Anchor::Center).left==760);
    static_assert(Layout(3440,1440,Mode::Adaptive,Anchor::Right).left==1520);
    static_assert(Layout(2560,1080,Mode::Adaptive,Anchor::Right).left==1120);
    static_assert(Layout(1920,1200,Mode::Adaptive,Anchor::Right).left==320);
    static_assert(Layout(1280,1024,Mode::Adaptive).top==32);
    static_assert(Layout(1024,768,Mode::Adaptive).width==1024);
    static_assert(Check(Layout(3440,1440,Mode::Adaptive,Anchor::Right)));
    constexpr auto wide=Target(3840,1080,Mode::Wide);
    static_assert(wide.width==1920 && wide.left==960 && wide.height==1080);
    constexpr auto ultra=Target(3840,1080,Mode::Ultra);
    static_assert(ultra.width==2520 && ultra.left==660);
    constexpr auto super=Target(3840,1080,Mode::SuperUltra);
    static_assert(super.width==3840 && super.left==0);
    static_assert(Layout(3840,1080,Mode::Wide,Anchor::Left).left==960);
    static_assert(Layout(3840,1080,Mode::Wide,Anchor::Center).left==1200);
    static_assert(Layout(3840,1080,Mode::Wide,Anchor::Right).left==1440);
    static_assert(Layout(3840,1080,Mode::Ultra,Anchor::Right).left==1740);
    static_assert(Layout(3840,1080,Mode::SuperUltra,Anchor::Right).left==2400);
    static_assert(Layout(1920,1080,Mode::Wide,Anchor::Left).width==1440);
    static_assert(Target(1920,1080,Mode::Ultra).height==823);
    static_assert(Target(1920,1080,Mode::SuperUltra).height==540);
    static_assert(AnchorFor(16)==Anchor::Left && AnchorFor(512)==Anchor::Center && AnchorFor(845)==Anchor::Right);
    // Actual stock hudpos.def positions, including independent text anchors.
    static_assert(AnchorFor(984)==Anchor::Right && AnchorFor(80)==Anchor::Left);
    static_assert(AnchorFor(464)==Anchor::Center && AnchorFor(467)==Anchor::Center);
    static_assert(AnchorFor(512)==Anchor::Center && AnchorFor(32)==Anchor::Left);
    static_assert(AnchorFor(0x398)==Anchor::Right && AnchorFor(0x26e+150)==Anchor::Right);
    static_assert(AnchorFor(8)==Anchor::Left && AnchorFor(24)==Anchor::Left);
    static_assert(Layout(1920,1080,Mode::Wide,AnchorFor(984)).left==480);
    static_assert(Layout(1920,1080,Mode::Wide,AnchorFor(80)).left==0);
    static_assert(Layout(1920,1080,Mode::Wide,AnchorFor(464)).left==240);
    static_assert(Layout(3440,1440,Mode::FourThree,Anchor::Left).left==
                  Layout(3440,1440,Mode::FourThree,Anchor::Right).left);
    constexpr auto a=Fit(1920,1080);
    static_assert(a.width==1440 && a.height==1080 && a.left==240 && a.top==0);
    static_assert(NativeX(a.width,100)==141 && NativeY(a.height,100)==141);
    static_assert(FontRatio(a,1920)==0.75f);
    static_assert(Check(a));
    // Native compact score anchors: x=845, first row y=375, then y=395.
    static_assert(NativeX(a.width,845)+a.left==1428);
    static_assert(NativeY(a.height,375)+a.top==527);
    static_assert(NativeY(a.height,395)+a.top==555);

    constexpr auto b=Fit(3440,1440);
    static_assert(b.width==1920 && b.left==760 && Check(b));
    constexpr auto c=Fit(1024,768);
    static_assert(c.width==1024 && c.height==768 && c.left==0 && c.top==0 && Check(c));
    constexpr auto d=Fit(1280,1024);
    static_assert(d.width==1280 && d.height==960 && d.top==32 && Check(d));
    static_assert(FontRatio(d,1280)==1.f);
    float x=12.5f,y=42.5f;
    TranslatePoint(a,x,y);
    if (x!=252.5f || y!=42.5f) return 1;
    LocalPoint(a,x,y);
    if (x!=12.5f || y!=42.5f) return 1;
    int mx=960,my=540;
    LocalPoint(a,mx,my);
    if (mx!=720 || my!=540) return 1;
    int outside=0,oy=0; LocalPoint(a,outside,oy);
    if (outside!=-240) return 1;
    mx=640;my=512;LocalPoint(d,mx,my);
    return mx==640 && my==480 ? 0:1;
}

