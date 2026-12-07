#include "aimpoint.h"
using namespace aimpoint;
uint32_t Sample(const Pixels& p,const Slot& s,int slot,float x,float y=0){
    float half=HalfExtent(s,slot);
    if(std::abs(x)>=half||std::abs(y)>=half)return 0xff000000u;
    int ix=std::clamp(int((x/half+1)*TextureSize*.5f),0,TextureSize-1);
    int iy=std::clamp(int((y/half+1)*TextureSize*.5f),0,TextureSize-1);
    return p[iy*TextureSize+ix];
}
int main(){
    static_assert(NativeSlotCount==3&&ClampSlot(-1)==0&&ClampSlot(2)==2&&ClampSlot(3)==2);
    static_assert(NativeExtent(0)==14&&NativeExtent(1)==22&&NativeExtent(2)==30);
    Config c;if(!c.Native())return 1;
    Slot s{Shape::Dot,0x00ff00,60,0,3};auto p=Generate(s,1);
    if((Sample(p,s,1,0)&0xffffff)!=0x00ff00||(p[0]&0xffffff))return 3;
    s.shape=Shape::Circle;p=Generate(s,1);
    if((Sample(p,s,1,0)&0xffffff)!=0||(Sample(p,s,1,2.5f)&0xffffff)==0)return 4;
    Slot original=DefaultSlot(1);if(!original.Native(1))return 7;
    original.rgb=0x00ff00;original.glowRgb=0x0000ff;
    original.glowIntensity=100;original.glowSize=64;original.sizeSteps=240;
    if(!original.Native(1)||HalfExtent(original,1)!=NativeHalf(1))return 8;
    Config nativeConfig;nativeConfig.slots[1]=original;
    if(!nativeConfig.Native())return 9;
    Slot twoColors{Shape::Dot,0xff0000,80,100,32,0x00ff00};
    auto colorPixels=Generate(twoColors,1);
    if(Sample(colorPixels,twoColors,1,0)!=0xffff0000u)return 10;
    auto haloColor=Sample(colorPixels,twoColors,1,12);
    if((haloColor&0x00ff00ff)!=0||(haloColor&0x0000ff00)==0)return 17;
    twoColors.glowRgb=0x0000ff;
    auto bluePixels=Generate(twoColors,1);
    if(Sample(bluePixels,twoColors,1,0)!=0xffff0000u||
       (Sample(bluePixels,twoColors,1,12)&0x000000ff)==0||
       (Sample(bluePixels,twoColors,1,12)&0x00ffff00)!=0)return 18;
    Slot triangle{Shape::Triangle,0xffffff,120,0,0};
    auto tp=Generate(triangle,1);
    if(Sample(tp,triangle,1,0,-4)!=0xffffffffu||
       Sample(tp,triangle,1,4,-4)!=0xff000000u||
       Sample(tp,triangle,1,4,4)!=0xffffffffu||
       Sample(tp,triangle,1,0,-7)!=0xff000000u)return 19;
    Slot clean{Shape::Dot,0x00ff00,80,0,64,0x00ff00};auto cleanPixels=Generate(clean,1);
    Slot narrow{Shape::Dot,0x00ff00,80,75,3,0x00ff00},wide=narrow;wide.glowSize=64;
    const auto np=Generate(narrow,1),wp=Generate(wide,1);
    if(Sample(np,narrow,1,0)!=Sample(wp,wide,1,0))return 11;
    if(Sample(np,narrow,1,25)!=0xff000000u||Sample(wp,wide,1,25)==0xff000000u)return 12;
    if(Sample(wp,wide,1,69)!=0xff000000u||Sample(cleanPixels,clean,1,0)!=Sample(wp,wide,1,0))return 13;
    if(HalfExtent(wide,1)<70||HalfExtent(wide,1)<=HalfExtent(narrow,1))return 14;
    Slot fine{Shape::Dot,0xffffff,20,0,0},finer=fine;
    finer.sizeSteps=21;
    if(std::abs(CoreHalf(finer,1)-CoreHalf(fine,1)-0.05f)>0.00001f)return 20;
    if(Generate(fine,1)==Generate(finer,1))return 21;
    Slot smallest{Shape::Triangle,0xffffff,MinSizeSteps,0,0};
    if(std::abs(CoreHalf(smallest,1)-0.25f)>0.00001f)return 22;
    wchar_t dir[MAX_PATH]{},path[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,dir)||!GetTempFileNameW(dir,L"aim",0,path))return 5;
    c.slots[0]=original;c.slots[1]={Shape::Triangle,0x123456,123,73,60,0x654321};
    WritePrivateProfileStringW(L"Aimpoint",L"Slot1Glow",L"67",path);
    WritePrivateProfileStringW(L"Aimpoint",L"Slot1GlowSize",L"100",path);
    WritePrivateProfileStringW(L"Aimpoint",L"Slot1Color",L"1193046",path);
    WritePrivateProfileStringW(L"Aimpoint",L"Slot1Size",L"7",path);
    WritePrivateProfileStringW(L"Aimpoint",L"Slots",L"1",path);
    WritePrivateProfileStringW(L"Aimpoint",L"Slot3Shape",L"6",path);
    const auto migrated=Load(path);
    const bool ok=migrated.slots[0].sizeSteps==70&&migrated.slots[0].glowIntensity==67&&migrated.slots[0].glowSize==4&&migrated.slots[0].glowRgb==0x123456&&
        migrated.slots[2].shape==Shape::Triangle&&Save(path,c)&&Load(path)==c;
    DeleteFileW(path);return ok?0:6;
}
