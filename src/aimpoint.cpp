#include "aimpoint.h"
#include "sight_aspect_ratio.h"
#include <cstring>
namespace aimpoint {
namespace {
template<class T> T& At(uintptr_t address){return *reinterpret_cast<T*>(address);}
template<class T> T Fn(uintptr_t address){return reinterpret_cast<T>(address);}
using DrawFn=void(__cdecl*)();
using ActionFn=uint32_t(__cdecl*)(int,int,uint32_t,int,int);
using BindFn=uint32_t(__cdecl*)(uintptr_t,uint32_t);
using QuadFn=uint32_t(__cdecl*)(const float*,const float*);
using TextureFn=uintptr_t(__cdecl*)(const char*,const void*,int,int,int,uint32_t);
using LookupFn=uintptr_t(__cdecl*)(const char*);
DrawFn originalDraw=nullptr;
ActionFn originalAction=nullptr;
Config config{};
int carSlot=1;
bool drawingCar=false,customQuad=false,correctAspect=false;
int logicalCount=0;
sight_aspect_ratio::Rect logicalRect{};
struct Vertex {float x,y,z,rhw;uint32_t diffuse,specular;float uv[4];};
static_assert(sizeof(Vertex)==40);
using VerticesFn=uint32_t(__cdecl*)(int,const Vertex*,uint32_t);
using ScopeMarksFn=void(__cdecl*)(int,int,int,float);
using ConvertFn=void(__cdecl*)(int*,int*,int*);
// Capturing the unrounded coordinates avoids unequal integer rounding on
// the two axes, particularly for the tiny native Aimpoint.
void __cdecl ConvertSight(int* screen,int* x,int* y){
    if(x&&y&&logicalCount<2){
        logicalRect[logicalCount*2]=float(*x);
        logicalRect[logicalCount*2+1]=float(*y);
        ++logicalCount;
    }
    Fn<ConvertFn>(0x52ced0)(screen,x,y);
}
float ScopeRatio(int cx,int cy){return cy>0?float(cx)/cy*0.75f:1.f;}
uint32_t __cdecl ScopeRing(int type,const Vertex* vertices,uint32_t n){
    auto draw=Fn<VerticesFn>(0x5aa0d0);
    if(!correctAspect||!vertices||n!=130)return draw(type,vertices,n);
    const int cx=(At<int>(0x9f72c8)+At<int>(0x9f72d0))/2;
    const int cy=(At<int>(0x9f72cc)+At<int>(0x9f72d4))/2;
    const float ratio=ScopeRatio(cx,cy);
    if(ratio<=0.f||ratio==1.f)return draw(type,vertices,n);
    std::array<Vertex,130> corrected{};
    std::memcpy(corrected.data(),vertices,sizeof(corrected));
    // Even vertices define the inner opening. Odd vertices define the
    // opaque outer mask and must stay in place to cover the screen.
    for(size_t i=0;i<n;i+=2){
        corrected[i].x=cx+(vertices[i].x-cx)*sight_aspect_ratio::RingX(ratio);
        corrected[i].y=cy+(vertices[i].y-cy)*sight_aspect_ratio::RingY(ratio);
    }
    return draw(type,corrected.data(),n);
}
void __cdecl ScopeMarks(int radius,int cx,int cy,float ratio){
    auto draw=Fn<ScopeMarksFn>(0x52bf50);
    if(!correctAspect||ratio<=0.f||ratio==1.f){draw(radius,cx,cy,ratio);return;}
    // The original mark generator derives line thickness and tick spacing
    // from the screen width. Limit that width only during this 2D pass.
    int& width=At<int>(0x9f72c0);
    const int saved=width;
    width=sight_aspect_ratio::TickWidth(saved,At<int>(0x9f72c4));
    draw(int(radius*sight_aspect_ratio::RingY(ratio)+0.5f),cx,cy,1.f);
    width=saved;
}
uintptr_t WeaponDef(){
    auto player=At<uintptr_t>(0x96c290);
    if(!player)return 0;
    auto weapon=At<uintptr_t>(player+0xdc);
    return weapon?At<uintptr_t>(weapon+0x38):0;
}
bool IsCar(uintptr_t def){
    if(!def)return false;
    const char* name=reinterpret_cast<const char*>(def+0x1e3);
    return _stricmp(name,"WPN_CAR15")==0||_stricmp(name,"WPN_CAR15AUTO")==0||
        _stricmp(name,"WPN_CAR15M203")==0||_stricmp(name,"WPN_CAR15M203AUTO")==0||
        _stricmp(name,"WPN_CAR15M203HE")==0;
}
int Selected(){return ClampSlot(At<int>(0x96c6e4),config.count);}
bool IsDot(uintptr_t material){
    auto def=WeaponDef();
    if(!drawingCar||!IsCar(def)||!material)return false;
    const int n=std::clamp(At<int>(def+0x17c),0,4);
    for(int i=0;i<n;++i){
        auto entry=def+0xec+i*0x24;
        if(At<uintptr_t>(entry+4)==material&&At<int>(entry+0x1c)==1&&
            At<int>(entry+8)==496&&At<int>(entry+0xc)==368&&
            At<int>(entry+0x10)==527&&At<int>(entry+0x14)==399)return true;
    }
    return false;
}
void __cdecl Draw(){
    const bool prior=drawingCar;
    drawingCar=IsCar(WeaponDef());customQuad=false;
    int& native=At<int>(0x96c6e4);
    int saved=native;
    if(drawingCar&&config.count<3)native=ClampSlot(carSlot,config.count);
    originalDraw();
    if(drawingCar&&config.count<3)native=saved;
    drawingCar=prior;customQuad=false;
}
uint32_t __cdecl Action(int action,int p2,uint32_t p3,int p4,int p5){
    if(action!=0xd7||config.count==3||!IsCar(WeaponDef()))return originalAction(action,p2,p3,p4,p5);
    // Execute the real action against the CAR15-only selection, preserving
    // the shared native brightness for other weapons.
    int& native=At<int>(0x96c6e4);
    const int saved=native;
    native=ClampSlot(carSlot,config.count);
    const auto result=originalAction(action,p2,p3,p4,p5);
    carSlot=native>=config.count?0:ClampSlot(native,config.count);
    native=saved;
    return result;
}
uint32_t __cdecl Bind(uintptr_t material,uint32_t flags){
    auto bind=Fn<BindFn>(0x5a9ca0);customQuad=false;logicalCount=0;
    if(!IsDot(material))return bind(material,flags);
    const int slot=Selected();const auto& s=config.slots[slot];
    if(s.Native(slot))return bind(material,flags);
    constexpr const char* names[]={"bhd_qol_aim_1","bhd_qol_aim_2","bhd_qol_aim_3"};
    auto texture=Fn<LookupFn>(0x5ab370)(names[slot]);
    if(!texture&&At<uintptr_t>(0xe9e564)){
        const auto pixels=Generate(s,slot);
        texture=Fn<TextureFn>(0x5a9940)(names[slot],pixels.data(),TextureSize,TextureSize,0,0x100001);
    }
    if(!texture||!At<uintptr_t>(texture+8)||(At<uint8_t>(material+8)&1))return bind(material,flags);
    auto& nativeTexture=At<uintptr_t>(material+0xc);
    const auto saved=nativeTexture;
    nativeTexture=texture;
    const auto result=bind(material,flags);
    nativeTexture=saved;
    customQuad=result==0;
    return result;
}
uint32_t __cdecl Quad(const float* uv,const float* rect){
    auto draw=Fn<QuadFn>(0x5aa550);
    const bool custom=customQuad;customQuad=false;
    const int corners=logicalCount;logicalCount=0;
    if(!rect)return draw(uv,rect);
    const int w=At<int>(0x9f72c0),h=At<int>(0x9f72c4);
    if(w<=0||h<=0)return draw(uv,rect);
    const bool fix=correctAspect&&!sight_aspect_ratio::IsFourThree(w,h);
    if(!custom&&!fix)return draw(uv,rect);
    sight_aspect_ratio::Rect corrected{rect[0],rect[1],rect[2],rect[3]};
    if(fix){
        if(corners==2)corrected=sight_aspect_ratio::Correct(logicalRect,w,h);
        else {
            const float sx=sight_aspect_ratio::Scale(w,h)/(w/1024.f);
            const float sy=sight_aspect_ratio::Scale(w,h)/(h/768.f);
            for(int i:{0,2})corrected[i]=w*.5f+(rect[i]-w*.5f)*sx;
            for(int i:{1,3})corrected[i]=h*.5f+(rect[i]-h*.5f)*sy;
        }
    }
    if(custom){
        const int slot=Selected();
        const auto& s=config.slots[slot];
        const float x=(corrected[0]+corrected[2])*0.5f,y=(corrected[1]+corrected[3])*0.5f;
        corrected=sight_aspect_ratio::Custom(x,y,HalfExtent(s,slot),w,h,correctAspect);
    }
    return draw(uv,corrected.data());
}
struct Hook{uintptr_t address;size_t size;uint8_t bytes[6];uintptr_t replacement;void** trampoline;};
void Jump(uint8_t* out,uintptr_t at,uintptr_t target,uint8_t opcode){
    out[0]=opcode;const uint32_t d=uint32_t(target-at-5);std::memcpy(out+1,&d,4);
}
bool Write(uintptr_t address,const uint8_t* bytes,size_t size){
    auto p=reinterpret_cast<void*>(address);DWORD old;
    if(!VirtualProtect(p,size,PAGE_EXECUTE_READWRITE,&old))return false;
    std::memcpy(p,bytes,size);FlushInstructionCache(GetCurrentProcess(),p,size);
    DWORD ignored;VirtualProtect(p,size,old,&ignored);return true;
}
}
bool Install(const Config& c,bool correctSightAspect){
    if(c.Native()&&!correctSightAspect)return true;
    if(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))!=0x400000)return false;
    config=c;correctAspect=correctSightAspect;carSlot=ClampSlot(1,c.count);
    Hook hooks[]={
        {0x488e20,6,{0x55,0x8b,0xec,0x83,0xec,0x38},uintptr_t(&Draw),reinterpret_cast<void**>(&originalDraw)},
        {0x489cc0,6,{0x55,0x8b,0xec,0x83,0xec,0x78},uintptr_t(&Action),reinterpret_cast<void**>(&originalAction)},
        {0x488e7d,5,{0xe8,0x1e,0x0e,0x12,0x00},uintptr_t(&Bind),nullptr},
        {0x48909a,5,{0xe8,0xb1,0x14,0x12,0x00},uintptr_t(&Quad),nullptr},
        {0x488eff,5,{0xe8,0xcc,0x3f,0x0a,0x00},uintptr_t(&ConvertSight),nullptr},
        {0x488f3f,5,{0xe8,0x8c,0x3f,0x0a,0x00},uintptr_t(&ConvertSight),nullptr},
        {0x488ffd,5,{0xe8,0xce,0x3e,0x0a,0x00},uintptr_t(&ConvertSight),nullptr},
        {0x48903f,5,{0xe8,0x8c,0x3e,0x0a,0x00},uintptr_t(&ConvertSight),nullptr},
        {0x489069,5,{0xe8,0x62,0x3e,0x0a,0x00},uintptr_t(&ConvertSight),nullptr},
        {0x52c5f7,5,{0xe8,0xd4,0xda,0x07,0x00},uintptr_t(&ScopeRing),nullptr},
        {0x52c60c,5,{0xe8,0x3f,0xf9,0xff,0xff},uintptr_t(&ScopeMarks),nullptr}
    };
    const size_t hookCount=correctAspect?sizeof(hooks)/sizeof(hooks[0]):4;
    for(size_t i=0;i<hookCount;++i){auto& h=hooks[i];if(std::memcmp(reinterpret_cast<void*>(h.address),h.bytes,h.size))return false;}
    auto cleanup=[&](){for(auto& h:hooks)if(h.trampoline&&*h.trampoline){VirtualFree(*h.trampoline,0,MEM_RELEASE);*h.trampoline=nullptr;}};
    for(auto& h:hooks)if(h.trampoline){
        auto p=static_cast<uint8_t*>(VirtualAlloc(nullptr,h.size+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
        if(!p){cleanup();return false;}
        std::memcpy(p,h.bytes,h.size);
        Jump(p+h.size,uintptr_t(p)+h.size,h.address+h.size,0xe9);
        FlushInstructionCache(GetCurrentProcess(),p,h.size+5);*h.trampoline=p;
    }
    size_t n=0;
    for(size_t i=0;i<hookCount;++i){auto& h=hooks[i];
        uint8_t patch[6]={0x90,0x90,0x90,0x90,0x90,0x90};
        Jump(patch,h.address,h.replacement,h.trampoline?0xe9:0xe8);
        if(!Write(h.address,patch,h.size)){
            bool restored=true;while(n){auto& prev=hooks[--n];restored=Write(prev.address,prev.bytes,prev.size)&&restored;}
            if(restored)cleanup();return false;
        }
        ++n;
    }
    return true;
}
}
