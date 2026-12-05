#include "name_editor.h"
#include <commctrl.h>
#include <array>
#include <vector>
#include <string>
#include <filesystem>
#include <fstream>
#include <algorithm>

namespace name_editor {
namespace {
constexpr size_t slots=5, stride=0x655c, start=20, capacity=16, fileSize=16+slots*stride+8;
constexpr int firstEdit=660, firstChar=700;
HWND page{}, active{}, mapTitle{}, mapHint{};
std::array<HWND,224> characters{};
HFONT font{}, mapFont{};
void (*notify)(){};
std::array<HWND,slots> edits{};
std::array<std::wstring,slots> original{};
std::vector<unsigned char> snapshot;
std::filesystem::path path;
std::wstring status;
bool loading=false;
wchar_t Decode(unsigned char c) {
    wchar_t w{};
    MultiByteToWideChar(1252,0,reinterpret_cast<const char*>(&c),1,&w,1);
    return w;
}
bool Encode(const std::wstring& s,std::vector<unsigned char>& out) {
    out.clear();
    if(s.empty() || s.size()>=capacity) return false;
    for(wchar_t w:s) {
        bool found=false;
        for(int c=32;c<=255;++c) if(Decode(static_cast<unsigned char>(c))==w) {
            out.push_back(static_cast<unsigned char>(c)); found=true; break;
        }
        if(!found) return false;
    }
    return true;
}
std::wstring Text(HWND h) {
    wchar_t b[capacity+1]{};
    GetWindowTextW(h,b,static_cast<int>(capacity+1));
    return b;
}
std::vector<unsigned char> Read() {
    std::ifstream f(path,std::ios::binary);
    if(!f) return {};
    return {std::istreambuf_iterator<char>(f),std::istreambuf_iterator<char>()};
}
bool Valid(const std::vector<unsigned char>& b) {
    if(b.size()!=fileSize || std::string(b.begin(),b.begin()+8)!="FPBC0133") return false;
    for(size_t i=0;i<slots;++i) {
        const size_t n=start+i*stride;
        if(!std::equal(b.begin()+4,b.begin()+8,b.begin()+n-4) ||
           std::find(b.begin()+n,b.begin()+n+capacity,0)==b.begin()+n+capacity) return false;
    }
    return true;
}
HWND Control(HWND parent,const wchar_t* cls,const wchar_t* text,DWORD style,int x,int y,int w,int h,int id=0,DWORD ex=0) {
    auto c=CreateWindowExW(ex,cls,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    return c;
}
void Refresh() {
    loading=true;
    snapshot=Read();
    const bool ok=Valid(snapshot);
    if(!ok) snapshot.clear();
    for(size_t i=0;i<slots;++i) {
        original[i].clear();
        if(ok) for(size_t j=0;j<capacity && snapshot[start+i*stride+j];++j)
            original[i]+=Decode(snapshot[start+i*stride+j]);
        SetWindowTextW(edits[i],original[i].c_str());
        EnableWindow(edits[i],ok);
    }
    active=nullptr;
    for(auto button:characters) EnableWindow(button,FALSE);
    SetWindowTextW(mapHint,L"Select a player name, then click any character.");
    status=ok?L"Click a player name to edit. Close the game before applying.":
        L"dfvplr.sav missing or unsupported. Place the app beside the game's save file.";
    loading=false;
}
void LayoutMap() {
    RECT r{};
    GetClientRect(page,&r);
    const int width=static_cast<int>(r.right);
    const int left=std::clamp(width/3,205,410);
    const int cell=std::clamp((width-left-18)/18,18,32);
    for(size_t i=0;i<slots;++i)
        MoveWindow(edits[i],94,52+static_cast<int>(i)*36,std::max(90,left-114),26,TRUE);
    MoveWindow(mapTitle,left,18,std::max(100,width-left-12),22,TRUE);
    MoveWindow(mapHint,left,52+13*cell+8,std::max(100,width-left-12),36,TRUE);
    for(size_t i=0;i<characters.size();++i)
        MoveWindow(characters[i],left+static_cast<int>(i%18)*cell,52+static_cast<int>(i/18)*cell,cell-2,cell-2,TRUE);
}
void CreateMap() {
    mapTitle=Control(page,L"STATIC",L"Character Map",SS_LEFT,410,18,300,22);
    mapHint=Control(page,L"STATIC",L"Select a player name, then click any character.",SS_LEFT,410,476,560,36);
    // Render only the character cells in Arial, retaining the C2K byte mapping.
    // Its Times New Roman font is explicitly assigned only to the text boxes.
    HDC dc=GetDC(page);
    const int dpi=dc?GetDeviceCaps(dc,LOGPIXELSY):96;
    if(dc) ReleaseDC(page,dc);
    mapFont=CreateFontW(-MulDiv(10,dpi,72),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,ANSI_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,L"Arial");
    for(int c=32;c<=255;++c) {
        wchar_t label[8]{Decode(static_cast<unsigned char>(c)),0};
        if(c==38) { label[1]=L'&'; label[2]=0; }
        auto b=Control(page,L"BUTTON",label,BS_PUSHBUTTON|BS_FLAT,0,0,0,0,firstChar+c);
        characters[c-32]=b;
        if(mapFont) SendMessageW(b,WM_SETFONT,reinterpret_cast<WPARAM>(mapFont),TRUE);
    }
    LayoutMap();
}
LRESULT CALLBACK PageProc(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR) {
    if(m==WM_COMMAND) {
        const int id=LOWORD(w);
        if(id>=firstEdit && id<firstEdit+static_cast<int>(slots)) {
            if(HIWORD(w)==EN_SETFOCUS) {
                active=reinterpret_cast<HWND>(l);
                for(auto button:characters) EnableWindow(button,TRUE);
                auto hint=L"Inserting into Slot "+std::to_wstring(id-firstEdit+1)+L".";
                SetWindowTextW(mapHint,hint.c_str());
            }
            if(HIWORD(w)==EN_CHANGE && !loading) {
                status=Pending()?L"Changes pending. Click Apply.":L"No pending changes.";
                if(notify) notify();
            }
            return 0;
        }
        if(id>=firstChar+32 && id<=firstChar+255 && HIWORD(w)==BN_CLICKED) {
            if(active && IsWindow(active) && !snapshot.empty()) {
                DWORD from=0,to=0;
                SendMessageW(active,EM_GETSEL,reinterpret_cast<WPARAM>(&from),reinterpret_cast<LPARAM>(&to));
                SetFocus(active);
                SendMessageW(active,EM_SETSEL,from,to);
                wchar_t text[]{Decode(static_cast<unsigned char>(id-firstChar)),0};
                SendMessageW(active,EM_REPLACESEL,TRUE,reinterpret_cast<LPARAM>(text));
            }
            return 0;
        }
    }
    if(m==WM_SIZE && mapTitle) LayoutMap();
    if(m==WM_NCDESTROY && mapFont) { DeleteObject(mapFont); mapFont=nullptr; }
    return DefSubclassProc(h,m,w,l);
}
}
HWND Create(HWND parent,HFONT f,void (*changed)()) {
    font=f; notify=changed;
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr,exe,MAX_PATH);
    path=std::filesystem::path(exe).parent_path()/L"dfvplr.sav";
    page=Control(parent,L"STATIC",L"",WS_CLIPCHILDREN|WS_CLIPSIBLINGS,0,0,0,0);
    SetWindowSubclass(page,PageProc,1,0);
    Control(page,L"STATIC",L"Player Names",SS_LEFT,18,18,300,22);
    for(size_t i=0;i<slots;++i) {
        const auto y=52+static_cast<int>(i)*36;
        auto label=L"Slot "+std::to_wstring(i+1);
        Control(page,L"STATIC",label.c_str(),SS_LEFT,18,y+5,75,22);
        edits[i]=Control(page,L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL,94,y,300,26,firstEdit+static_cast<int>(i),WS_EX_CLIENTEDGE);
        SendMessageW(edits[i],EM_SETLIMITTEXT,capacity-1,0);
    }
    CreateMap();
    Refresh();
    return page;
}
void Activate() { if(!Pending()) Refresh(); }
bool Pending() {
    if(snapshot.empty()) return false;
    for(size_t i=0;i<slots;++i) if(Text(edits[i])!=original[i]) return true;
    return false;
}
const wchar_t* Status() { return status.c_str(); }
bool Save() {
    if(!Pending()) return true;
    auto b=snapshot;
    for(size_t i=0;i<slots;++i) {
        auto s=Text(edits[i]);
        if(s==original[i]) continue;
        std::vector<unsigned char> encoded;
        if(!Encode(s,encoded)) { status=L"Names must contain 1-15 characters from the Character Map."; return false; }
        auto pos=b.begin()+start+i*stride;
        std::fill(pos,pos+capacity,0);
        std::copy(encoded.begin(),encoded.end(),pos);
    }
    if(Read()!=snapshot) { status=L"Save changed on disk. Reopen the app after closing the game."; return false; }
    wchar_t temp[MAX_PATH]{};
    if(!GetTempFileNameW(path.parent_path().c_str(),L"BHD",0,temp)) { status=L"Could not create temporary save."; return false; }
    bool written=false;
    {
        std::ofstream f(std::filesystem::path(temp),std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
        f.close(); written=bool(f);
    }
    auto backup=path; backup+=L".bak";
    if(!written || Read()!=snapshot || !ReplaceFileW(path.c_str(),temp,backup.c_str(),0,nullptr,nullptr)) {
        DeleteFileW(temp); status=L"Could not save. Close the game and check file permissions."; return false;
    }
    snapshot=std::move(b);
    for(size_t i=0;i<slots;++i) original[i]=Text(edits[i]);
    status=L"Player names applied. Backup: dfvplr.sav.bak.";
    return true;
}
}
