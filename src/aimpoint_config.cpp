#include "aimpoint.h"
#include <cwchar>
namespace aimpoint {
namespace {
constexpr wchar_t Section[]=L"Aimpoint";
void Key(wchar_t (&out)[32],int slot,const wchar_t* field){swprintf_s(out,32,L"Slot%d%s",slot+1,field);}
}
Config Load(const wchar_t* path){
    Config c;
    c.count=std::clamp(int(GetPrivateProfileIntW(Section,L"Slots",3,path)),1,3);
    for(int i=0;i<3;++i){
        wchar_t key[32]{};
        Key(key,i,L"Shape");c.slots[i].shape=Shape(std::clamp(int(GetPrivateProfileIntW(Section,key,0,path)),0,int(Shape::Triangle)));
        Key(key,i,L"Color");c.slots[i].rgb=GetPrivateProfileIntW(Section,key,0xff0000,path)&0xffffff;
        // Old configurations used the shape color for the halo.
        Key(key,i,L"GlowColor");c.slots[i].glowRgb=GetPrivateProfileIntW(Section,key,c.slots[i].rgb,path)&0xffffff;
        // Previous versions stored whole logical pixels in Size.
        Key(key,i,L"Size");
        const int legacySizeSteps=std::clamp(int(GetPrivateProfileIntW(Section,key,6,path)),1,24)*SizeStepsPerPixel;
        Key(key,i,L"SizeTenthsPx");
        c.slots[i].sizeSteps=std::clamp(int(GetPrivateProfileIntW(Section,key,legacySizeSteps,path)),MinSizeSteps,MaxSizeSteps);
        // Migrate the old single Glow value as intensity if the new key is absent.
        Key(key,i,L"Glow");
        const int legacy=GetPrivateProfileIntW(Section,key,c.slots[i].shape==Shape::Original?50:0,path);
        Key(key,i,L"GlowIntensity");c.slots[i].glowIntensity=std::clamp(int(GetPrivateProfileIntW(Section,key,legacy,path)),0,100);
        // GlowSizePx is a distance; legacy GlowSize was a percentage.
        Key(key,i,L"GlowSize");
        const int legacySize=std::clamp(int(GetPrivateProfileIntW(Section,key,50,path)),0,100);
        const int migratedSize=(legacySize*DefaultGlowSize(i)+25)/50;
        Key(key,i,L"GlowSizePx");c.slots[i].glowSize=std::clamp(int(GetPrivateProfileIntW(Section,key,migratedSize,path)),0,MaxGlowSize);
    }
    return c;
}
bool Save(const wchar_t* path,const Config& c){
    auto put=[&](const wchar_t* key,unsigned value){wchar_t text[32];swprintf_s(text,32,L"%u",value);return WritePrivateProfileStringW(Section,key,text,path)!=FALSE;};
    bool ok=put(L"Slots",c.count);
    for(int i=0;i<3;++i){
        wchar_t key[32]{};
        Key(key,i,L"Shape");ok=put(key,unsigned(c.slots[i].shape))&&ok;
        Key(key,i,L"Color");ok=put(key,c.slots[i].rgb)&&ok;
        Key(key,i,L"GlowColor");ok=put(key,c.slots[i].glowRgb)&&ok;
        Key(key,i,L"SizeTenthsPx");ok=put(key,c.slots[i].sizeSteps)&&ok;
        Key(key,i,L"GlowIntensity");ok=put(key,c.slots[i].glowIntensity)&&ok;
        Key(key,i,L"GlowSizePx");ok=put(key,c.slots[i].glowSize)&&ok;
    }
    WritePrivateProfileStringW(nullptr,nullptr,nullptr,path);
    return ok;
}
}
