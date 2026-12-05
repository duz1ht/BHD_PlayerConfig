#include "aimpoint_editor.h"
#include "aimpoint.h"
#include "player_config_resource.h"
#include <commctrl.h>
#include <commdlg.h>
#include <objidl.h>
#include <gdiplus.h>
#include <vector>
#include <cstring>
#include <cwchar>
namespace aimpoint_editor {
namespace {
constexpr wchar_t PreviewClass[]=L"BhdAimpointPreview";
enum { Count=600,Slot=601,Shape=602,Color=603,Size=604,Reset=605,GlowIntensity=606,GlowSize=607,GlowColor=608 };
HWND page=nullptr,preview=nullptr,count=nullptr,slot=nullptr,shape=nullptr,color=nullptr,size=nullptr,reset=nullptr,sizeLabel=nullptr,glowIntensity=nullptr,glowIntensityLabel=nullptr,glowSize=nullptr,glowSizeLabel=nullptr,shapeColorLabel=nullptr,glowColor=nullptr,glowColorLabel=nullptr,glowHint=nullptr;
HFONT font=nullptr;
void(*changed)()=nullptr;
aimpoint::Config current{},applied{};
int selected=0;
HBITMAP background=nullptr;
ULONG_PTR gdiplus=0;
COLORREF customColors[16]{},customGlowColors[16]{};
struct Image {
    int w=0,h=0;std::vector<uint32_t> pixels;
    uint32_t At(int x,int y) const {return pixels[std::clamp(y,0,h-1)*w+std::clamp(x,0,w-1)];}
};
Image body,glass,dot;
const uint8_t* Resource(int id,DWORD& n){
    HMODULE mod=GetModuleHandleW(nullptr);
    HRSRC r=FindResourceW(mod,MAKEINTRESOURCEW(id),RT_RCDATA);
    n=r?SizeofResource(mod,r):0;
    return r?static_cast<const uint8_t*>(LockResource(LoadResource(mod,r))):nullptr;
}
Image Tga(int id){
    DWORD n=0;auto p=Resource(id,n);Image im;
    if(!p||n<18||p[1]!=0||p[2]!=2)return im;
    const int w=p[12]+256*p[13],h=p[14]+256*p[15],bpp=p[16]/8;
    const size_t start=18+p[0];
    if(w<1||h<1||(bpp!=3&&bpp!=4)||start+size_t(w)*h*bpp>n)return im;
    im.w=w;im.h=h;im.pixels.resize(size_t(w)*h);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const int sy=(p[17]&32)?y:h-1-y,sx=(p[17]&16)?w-1-x:x;
        auto q=p+start+(sy*w+sx)*bpp;
        im.pixels[y*w+x]=uint32_t(q[0])|(uint32_t(q[1])<<8)|(uint32_t(q[2])<<16)|(uint32_t(bpp==4?q[3]:255)<<24);
    }
    return im;
}
void LoadBackground(){
    DWORD n=0;auto p=Resource(IDR_CROSSHAIR_PREVIEW,n);
    if(!p||!n)return;
    HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,n);
    if(!mem)return;
    auto d=GlobalLock(mem);
    if(!d){GlobalFree(mem);return;}
    std::memcpy(d,p,n);GlobalUnlock(mem);
    IStream* stream=nullptr;
    if(CreateStreamOnHGlobal(mem,TRUE,&stream)!=S_OK){GlobalFree(mem);return;}
    {Gdiplus::Bitmap image(stream);
     if(image.GetLastStatus()==Gdiplus::Ok)image.GetHBITMAP(Gdiplus::Color(255,0,0,0),&background);}
    stream->Release();
}
HWND Control(const wchar_t* cls,const wchar_t* text,DWORD style,int x,int y,int w,int h,int id=0){
    HWND hwnd=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,page,
        reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(hwnd,WM_SETFONT,WPARAM(font),TRUE);return hwnd;
}
void Add(HWND combo,const wchar_t* text){SendMessageW(combo,CB_ADDSTRING,0,LPARAM(text));}
void Sync(){
    SendMessageW(count,CB_SETCURSEL,current.count-1,0);
    SendMessageW(slot,CB_RESETCONTENT,0,0);
    for(int i=0;i<current.count;++i){wchar_t label[16];swprintf_s(label,16,L"Slot %d",i+1);Add(slot,label);}
    selected=aimpoint::ClampSlot(selected,current.count);
    SendMessageW(slot,CB_SETCURSEL,selected,0);
    const auto& s=current.slots[selected];
    SendMessageW(shape,CB_SETCURSEL,int(s.shape),0);
    SendMessageW(size,TBM_SETPOS,TRUE,s.sizeSteps);
    wchar_t caption[32],colorText[32],glowColorText[32];
    swprintf_s(caption,32,L"Size: %d.%d px",s.sizeSteps/10,s.sizeSteps%10);
    swprintf_s(colorText,32,L"#%06X",unsigned(s.rgb));
    swprintf_s(glowColorText,32,L"#%06X",unsigned(s.glowRgb));
    SetWindowTextW(sizeLabel,caption);SetWindowTextW(color,colorText);
    SetWindowTextW(glowColor,glowColorText);
    SendMessageW(glowIntensity,TBM_SETPOS,TRUE,s.glowIntensity);
    SendMessageW(glowSize,TBM_SETPOS,TRUE,s.glowSize);
    wchar_t intensityText[40],spreadText[40];
    swprintf_s(intensityText,40,L"Glow Intensity: %d%%",s.glowIntensity);
    swprintf_s(spreadText,40,L"Glow Size: %d px",s.glowSize);
    SetWindowTextW(glowIntensityLabel,intensityText);SetWindowTextW(glowSizeLabel,spreadText);
    const bool editable=!s.Native(selected);
    for(HWND control:{size,sizeLabel,color,shapeColorLabel,glowColor,glowColorLabel,
                      glowIntensity,glowIntensityLabel,glowSize,glowSizeLabel,glowHint,reset}){
        EnableWindow(control,editable);
        InvalidateRect(control,nullptr,TRUE);
    }
    InvalidateRect(preview,nullptr,FALSE);
}
void Changed(){Sync();if(changed)changed();}
uint32_t Composite(uint32_t dst,uint32_t src,int mode){
    unsigned a=src>>24,out=0xff000000;
    for(int shift=0;shift<24;shift+=8){
        unsigned d=(dst>>shift)&255,s=(src>>shift)&255;
        unsigned value=mode==2?std::min(255u,d+s):
          mode==1?(d*(255-a)+((d*s+64)/128)*a+127)/255:
          (d*(255-a)+s*a+127)/255;
        out|=std::min(value,255u)<<shift;
    }
    return out;
}
// Native visual coordinates use a 1024x768 canvas. Scale all optic layers
// uniformly in the preview and preserve the original optical center.
void Layer(uint32_t* pixels,int w,int h,const Image& im,float l,float t,float r,float b,int mode){
    if(im.pixels.empty()||r<=l||b<=t)return;
    int left=std::max(0,int(std::floor(l))),right=std::min(w,int(std::ceil(r)));
    int top=std::max(0,int(std::floor(t))),bottom=std::min(h,int(std::ceil(b)));
    for(int y=top;y<bottom;++y)for(int x=left;x<right;++x){
        float u=(x+.5f-l)/(r-l)*im.w-.5f,v=(y+.5f-t)/(b-t)*im.h-.5f;
        if(u<-.5f||v<-.5f||u>=im.w-.5f||v>=im.h-.5f)continue;
        int ix=int(std::floor(u)),iy=int(std::floor(v));float fx=u-ix,fy=v-iy;
        uint32_t c[4]={im.At(ix,iy),im.At(ix+1,iy),im.At(ix,iy+1),im.At(ix+1,iy+1)},src=0;
        for(int shift=0;shift<32;shift+=8){
            float p0=((c[0]>>shift)&255)*(1-fx)+((c[1]>>shift)&255)*fx;
            float p1=((c[2]>>shift)&255)*(1-fx)+((c[3]>>shift)&255)*fx;
            src|=uint32_t(p0*(1-fy)+p1*fy+.5f)<<shift;
        }
        auto& dst=pixels[y*w+x];dst=Composite(dst,src,mode);
    }
}
void Paint(HWND hwnd){
    PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT rc{};GetClientRect(hwnd,&rc);
    const int w=rc.right,h=rc.bottom;
    if(w>0&&h>0){
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;
        info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        info.bmiHeader.biCompression=BI_RGB;
        void* bits=nullptr;HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        if(bmp&&bits){
            HDC dst=CreateCompatibleDC(dc);auto old=SelectObject(dst,bmp);
            if(background){
                BITMAP bm{};GetObjectW(background,sizeof(bm),&bm);
                HDC src=CreateCompatibleDC(dc);auto prev=SelectObject(src,background);
                SetStretchBltMode(dst,HALFTONE);
                StretchBlt(dst,0,0,w,h,src,0,0,bm.bmWidth,bm.bmHeight,SRCCOPY);
                SelectObject(src,prev);DeleteDC(src);
            }else FillRect(dst,&rc,GetSysColorBrush(COLOR_3DDKSHADOW));
            GdiFlush();
            auto p=static_cast<uint32_t*>(bits);const float scale=float(h)/768.f;
            const float ox=(w-1024*scale)*.5f;
            auto layer=[&](const Image& im,float l,float t,float r,float b,int mode){
                Layer(p,w,h,im,ox+l*scale,t*scale,ox+r*scale,b*scale,mode);
            };
            layer(body,112,0,889,768,0);
            layer(glass,112,0,896,774,1);
            const auto& s=current.slots[selected];
            const float x=511,y=383;
            if(s.Native(selected)){
                float half=aimpoint::NativeExtent(selected)*.5f;
                layer(dot,x-half,y-half,x+half,y+half,2);
            }else{
                auto generated=aimpoint::Generate(s,selected);
                Image im{aimpoint::TextureSize,aimpoint::TextureSize,std::move(generated)};
                const float half=aimpoint::HalfExtent(s,selected);
                layer(im,x-half,y-half,x+half,y+half,2);
            }
            BitBlt(dc,0,0,w,h,dst,0,0,SRCCOPY);
            SelectObject(dst,old);DeleteDC(dst);DeleteObject(bmp);
        }else if(bmp)DeleteObject(bmp);
    }
    EndPaint(hwnd,&ps);
}
LRESULT CALLBACK PreviewProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_PAINT){Paint(hwnd);return 0;}
    if(msg==WM_ERASEBKGND)return 1;
    return DefWindowProcW(hwnd,msg,wp,lp);
}
void Layout(){
    RECT rc{};GetClientRect(page,&rc);
    const int w=std::min(std::max(1,int(rc.right)-28),std::max(1,int(rc.bottom)-165)*16/9);
    MoveWindow(preview,(rc.right-w)/2,152,w,std::max(1,w*9/16),TRUE);
}
LRESULT CALLBACK PageProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    switch(msg){
    case WM_SIZE:Layout();return 0;
    case WM_CTLCOLORSTATIC:
        SetBkColor(HDC(wp),GetSysColor(COLOR_BTNFACE));
        SetTextColor(HDC(wp),GetSysColor(IsWindowEnabled(HWND(lp))?COLOR_BTNTEXT:COLOR_GRAYTEXT));
        return LRESULT(GetSysColorBrush(COLOR_BTNFACE));
    case WM_HSCROLL:
        if(current.slots[selected].Native(selected))break;
        if(HWND(lp)==size){current.slots[selected].sizeSteps=int(SendMessageW(size,TBM_GETPOS,0,0));Changed();return 0;}
        if(HWND(lp)==glowIntensity){current.slots[selected].glowIntensity=int(SendMessageW(glowIntensity,TBM_GETPOS,0,0));Changed();return 0;}
        if(HWND(lp)==glowSize){current.slots[selected].glowSize=int(SendMessageW(glowSize,TBM_GETPOS,0,0));Changed();return 0;}
        break;
    case WM_COMMAND:
        if(HIWORD(wp)==CBN_SELCHANGE){
            if(LOWORD(wp)==Count)current.count=std::clamp(int(SendMessageW(count,CB_GETCURSEL,0,0))+1,1,3);
            else if(LOWORD(wp)==Slot)selected=aimpoint::ClampSlot(int(SendMessageW(slot,CB_GETCURSEL,0,0)),current.count);
            else if(LOWORD(wp)==Shape)current.slots[selected].shape=aimpoint::Shape(std::clamp(int(SendMessageW(shape,CB_GETCURSEL,0,0)),0,int(aimpoint::Shape::Triangle)));
            else break;
            Changed();return 0;
        }
        if(HIWORD(wp)==BN_CLICKED){
            if(current.slots[selected].Native(selected))break;
            if(LOWORD(wp)==Reset){current.slots[selected]=aimpoint::DefaultSlot(selected);Changed();return 0;}
            if(LOWORD(wp)==Color||LOWORD(wp)==GlowColor){
                const bool editGlow=LOWORD(wp)==GlowColor;
                auto& rgb=editGlow?current.slots[selected].glowRgb:current.slots[selected].rgb;
                CHOOSECOLORW cc{sizeof(cc)};cc.hwndOwner=hwnd;
                cc.rgbResult=RGB((rgb>>16)&255,(rgb>>8)&255,rgb&255);
                cc.lpCustColors=editGlow?customGlowColors:customColors;cc.Flags=CC_FULLOPEN|CC_RGBINIT;
                if(ChooseColorW(&cc)){rgb=(uint32_t(GetRValue(cc.rgbResult))<<16)|(uint32_t(GetGValue(cc.rgbResult))<<8)|GetBValue(cc.rgbResult);Changed();}
                return 0;
            }
        }
        break;
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}
}
HWND Create(HWND parent,HFONT f,HFONT,void(*callback)()){
    font=f;changed=callback;
    Gdiplus::GdiplusStartupInput input;Gdiplus::GdiplusStartup(&gdiplus,&input,nullptr);
    WNDCLASSEXW cls{sizeof(cls)};cls.lpfnWndProc=PreviewProc;cls.hInstance=GetModuleHandleW(nullptr);
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.lpszClassName=PreviewClass;RegisterClassExW(&cls);
    page=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_CLIPSIBLINGS|WS_CLIPCHILDREN,0,0,0,0,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
    Control(L"STATIC",L"Available slots:",SS_LEFT,14,15,100,20);
    count=Control(WC_COMBOBOXW,L"",CBS_DROPDOWNLIST|WS_TABSTOP,116,10,70,140,Count);
    for(auto v:{L"1",L"2",L"3"})Add(count,v);
    Control(L"STATIC",L"Edit slot:",SS_LEFT,208,15,60,20);
    slot=Control(WC_COMBOBOXW,L"",CBS_DROPDOWNLIST|WS_TABSTOP,271,10,110,140,Slot);
    Control(L"STATIC",L"Shape:",SS_LEFT,14,52,50,20);
    shape=Control(WC_COMBOBOXW,L"",CBS_DROPDOWNLIST|WS_TABSTOP,64,47,124,220,Shape);
    for(auto v:{L"Original",L"Dot",L"Circle",L"Cross",L"Diamond",L"Square",L"Triangle"})Add(shape,v);
    shapeColorLabel=Control(L"STATIC",L"Shape Color:",SS_LEFT,208,52,85,20);
    color=Control(L"BUTTON",L"",BS_PUSHBUTTON|WS_TABSTOP,295,45,96,26,Color);
    sizeLabel=Control(L"STATIC",L"Size:",SS_LEFT,410,52,96,20);
    size=Control(TRACKBAR_CLASSW,L"",TBS_AUTOTICKS|WS_TABSTOP,508,43,300,32,Size);
    SendMessageW(size,TBM_SETRANGE,TRUE,MAKELONG(aimpoint::MinSizeSteps,aimpoint::MaxSizeSteps));
    SendMessageW(size,TBM_SETTICFREQ,20,0);
    SendMessageW(size,TBM_SETLINESIZE,0,1);
    SendMessageW(size,TBM_SETPAGESIZE,0,10);
    reset=Control(L"BUTTON",L"Reset slot",BS_PUSHBUTTON|WS_TABSTOP,821,45,100,26,Reset);
    glowColorLabel=Control(L"STATIC",L"Glow Color:",SS_LEFT,14,91,85,20);
    glowColor=Control(L"BUTTON",L"",BS_PUSHBUTTON|WS_TABSTOP,101,84,96,26,GlowColor);
    glowIntensityLabel=Control(L"STATIC",L"Glow Intensity:",SS_LEFT,208,91,136,20);
    glowIntensity=Control(TRACKBAR_CLASSW,L"",TBS_AUTOTICKS|WS_TABSTOP,346,82,170,32,GlowIntensity);
    glowSizeLabel=Control(L"STATIC",L"Glow Size:",SS_LEFT,530,91,115,20);
    glowSize=Control(TRACKBAR_CLASSW,L"",TBS_AUTOTICKS|WS_TABSTOP,647,82,170,32,GlowSize);
    SendMessageW(glowIntensity,TBM_SETRANGE,TRUE,MAKELONG(0,100));
    SendMessageW(glowIntensity,TBM_SETTICFREQ,10,0);
    SendMessageW(glowSize,TBM_SETRANGE,TRUE,MAKELONG(0,aimpoint::MaxGlowSize));
    SendMessageW(glowSize,TBM_SETTICFREQ,8,0);
    glowHint=Control(L"STATIC",L"Halo reach in logical pixels",SS_LEFT,14,120,230,20);
    Control(L"STATIC",L"CAR15 / CAR15-M203. Use the in-game Aimpoint Brightness binding to cycle slots.",SS_LEFT,400,15,520,20);
    preview=Control(PreviewClass,L"",WS_BORDER,0,0,1,1);
    body=Tga(IDR_AIMPOINT_BODY);glass=Tga(IDR_AIMPOINT_GLASS);dot=Tga(IDR_AIMPOINT_DOT);LoadBackground();
    SetWindowSubclass(page,PageProc,1,0);
    Sync();return page;
}
void Load(const wchar_t* path){current=applied=aimpoint::Load(path);selected=aimpoint::ClampSlot(1,current.count);Sync();}
bool Save(const wchar_t* path){if(!aimpoint::Save(path,current))return false;applied=current;return true;}
bool Pending(){return !(current==applied);}
void Destroy(){if(background)DeleteObject(background);background=nullptr;if(gdiplus)Gdiplus::GdiplusShutdown(gdiplus);gdiplus=0;}
}
