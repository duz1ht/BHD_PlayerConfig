#include "server_settings_page.h"
#include "bandwidth_policy_config.h"
#include <commctrl.h>
#include <algorithm>
#include <array>

namespace server_settings_page {
namespace {
using namespace bandwidth_policy_config;
constexpr int kFirstChoiceId=5000;
constexpr int kMargin=18;
constexpr int kHeaderHeight=74;
constexpr int kGroupHeight=29;
struct Group { const wchar_t* name; int first; int count; };
constexpr Group kGroups[]{
    {L"Spatial & Contextual Prioritization",0,5},
    {L"Update Budgets",5,3},
    {L"Client-Requested Prioritization",8,1},
};
struct Row { HWND title{}, description{}, combo{}; };
std::array<Row,Fields.size()> rows{};
std::array<HWND,3> headings{};
HWND page{}, scrollbar{}, title{}, intro{};
HFONT font{}, bold{};
void (*onChanged)(){};
Values applied=Defaults();
int scroll=0, wheel=0;
bool layingOut=false;

HWND Control(const wchar_t* cls,const wchar_t* caption,DWORD style,int id=0,bool heavy=false) {
    HWND h=CreateWindowExW(0,cls,caption,WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|style,
        0,0,0,0,page,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(heavy?bold:font),FALSE);
    return h;
}
int Selected(std::size_t i) {
    const int index=static_cast<int>(SendMessageW(rows[i].combo,CB_GETCURSEL,0,0));
    return index>=0 && index<Fields[i].count ? Fields[i].options[index].value : Fields[i].defaultValue;
}
Values Selections() {
    Values v{};
    for(std::size_t i=0;i<rows.size();++i) v[i]=Selected(i);
    return v;
}
void SetSelections(const Values& v) {
    for(std::size_t i=0;i<rows.size();++i)
        SendMessageW(rows[i].combo,CB_SETCURSEL,Selection(Fields[i],v[i]),0);
}
struct Metrics {
    int width, height, barWidth, rowHeight, headerHeight, totalHeight;
    bool narrow;
};
Metrics Measure() {
    RECT r{}; GetClientRect(page,&r);
    const int barWidth=GetSystemMetrics(SM_CXVSCROLL);
    const int width=std::max(0,static_cast<int>(r.right)-barWidth);
    const bool narrow=width<760;
    const int rowHeight=narrow?96:51;
    const int headerHeight=narrow?104:kHeaderHeight;
    return {width,static_cast<int>(r.bottom),barWidth,rowHeight,headerHeight,
            headerHeight+3*kGroupHeight+static_cast<int>(rows.size())*rowHeight+12,narrow};
}
int RowTop(std::size_t i,const Metrics& m) {
    return m.headerHeight + (i<5?1:i<8?2:3)*kGroupHeight+static_cast<int>(i)*m.rowHeight;
}
void Layout(int requested) {
    if (!scrollbar || layingOut) return;
    layingOut=true;
    const auto m=Measure();
    scroll=std::clamp(requested,0,std::max(0,m.totalHeight-m.height));
    SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS|SIF_DISABLENOSCROLL};
    si.nMin=0; si.nMax=m.totalHeight-1; si.nPage=std::max(0,m.height); si.nPos=scroll;
    SetScrollInfo(scrollbar,SB_CTL,&si,TRUE);
    MoveWindow(scrollbar,m.width,0,m.barWidth,m.height,TRUE);
    const int available=std::max(0,m.width-2*kMargin);
    const int comboWidth=m.narrow?std::min(300,available):std::min(300,available/2);
    const int leftWidth=m.narrow?available:std::max(0,available-comboWidth-16);
    HDWP batch=BeginDeferWindowPos(static_cast<int>(rows.size()*3+5));
    auto move=[&](HWND h,int x,int y,int w,int height) {
        if(batch) batch=DeferWindowPos(batch,h,nullptr,x,y-scroll,w,height,SWP_NOACTIVATE|SWP_NOZORDER);
        else SetWindowPos(h,nullptr,x,y-scroll,w,height,SWP_NOACTIVATE|SWP_NOZORDER);
    };
    move(title,kMargin,13,available,20);
    move(intro,kMargin,36,available,m.headerHeight-38);
    int y=m.headerHeight;
    for(std::size_t g=0;g<headings.size();++g) {
        move(headings[g],kMargin,y,available,22);
        y+=kGroupHeight;
        for(int j=0;j<kGroups[g].count;++j) {
            auto& r=rows[kGroups[g].first+j];
            move(r.title,kMargin+8,y,std::max(0,leftWidth-8),20);
            move(r.description,kMargin+8,y+21,std::max(0,leftWidth-8),m.narrow?40:29);
            move(r.combo,m.narrow?kMargin+8:m.width-kMargin-comboWidth,
                 y+(m.narrow?63:1),comboWidth,175);
            y+=m.rowHeight;
        }
    }
    if(batch) EndDeferWindowPos(batch);
    RECT content{0,0,m.width,m.height};
    RedrawWindow(page,&content,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    layingOut=false;
}

LRESULT CALLBACK ComboProc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR) {
    if(msg==WM_MOUSEWHEEL && !SendMessageW(h,CB_GETDROPPEDSTATE,0,0)) {
        SendMessageW(page,msg,wp,lp);
        return 0;
    }
    if(msg==WM_NCDESTROY) RemoveWindowSubclass(h,ComboProc,id);
    return DefSubclassProc(h,msg,wp,lp);
}
LRESULT CALLBACK PageProc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR) {
    switch(msg) {
    case WM_SIZE: Layout(scroll); return 0;
    case WM_VSCROLL: {
        if(reinterpret_cast<HWND>(lp)!=scrollbar) break;
        const auto m=Measure(); int next=scroll;
        switch(LOWORD(wp)) {
        case SB_LINEUP: next-=32; break;
        case SB_LINEDOWN: next+=32; break;
        case SB_PAGEUP: next-=std::max(32,m.height-32); break;
        case SB_PAGEDOWN: next+=std::max(32,m.height-32); break;
        case SB_TOP: next=0; break;
        case SB_BOTTOM: next=m.totalHeight; break;
        case SB_THUMBPOSITION:
        case SB_THUMBTRACK: {
            SCROLLINFO si{sizeof(si),SIF_TRACKPOS};
            if(GetScrollInfo(scrollbar,SB_CTL,&si)) next=si.nTrackPos;
            break;
        }
        default: return 0;
        }
        Layout(next); return 0;
    }
    case WM_MOUSEWHEEL:
        wheel+=GET_WHEEL_DELTA_WPARAM(wp);
        if(wheel/WHEEL_DELTA) {
            const int steps=wheel/WHEEL_DELTA; wheel%=WHEEL_DELTA; Layout(scroll-steps*90);
        }
        return 0;
    case WM_COMMAND: {
        const int index=LOWORD(wp)-kFirstChoiceId;
        if(index<0 || index>=static_cast<int>(rows.size())) break;
        if(HIWORD(wp)==CBN_SELCHANGE) { if(onChanged) onChanged(); return 0; }
        if(HIWORD(wp)==CBN_SETFOCUS && !layingOut) {
            const auto m=Measure(); const int top=RowTop(index,m);
            if(top<scroll) Layout(top);
            else if(top+m.rowHeight>scroll+m.height) Layout(top+m.rowHeight-m.height);
        }
        break;
    }
    case WM_CTLCOLORSTATIC:
        SetBkColor(reinterpret_cast<HDC>(wp),GetSysColor(COLOR_BTNFACE));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
    case WM_NCDESTROY:
        RemoveWindowSubclass(h,PageProc,id);
        page=nullptr; scrollbar=nullptr;
        break;
    }
    return DefSubclassProc(h,msg,wp,lp);
}
} // namespace

HWND Create(HWND parent,HFONT regular,HFONT heavy,void(*changed)()) {
    font=regular; bold=heavy; onChanged=changed;
    page=CreateWindowExW(WS_EX_CONTROLPARENT,L"STATIC",L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN|WS_CLIPSIBLINGS,
        0,0,0,0,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!page) return nullptr;
    title=Control(L"STATIC",L"Bandwidth Saving Policy",SS_LEFT|SS_NOPREFIX,0,true);
    intro=Control(L"STATIC",L"Adjust legacy network priorities and update limits without changing the tick rate. Host only; restart after applying. Budget caps depend on available packet and queue space. Non-original settings are experimental.",SS_LEFT|SS_NOPREFIX);
    for(std::size_t g=0;g<headings.size();++g)
        headings[g]=Control(L"STATIC",kGroups[g].name,SS_LEFT|SS_NOPREFIX,0,true);
    for(std::size_t i=0;i<rows.size();++i) {
        auto& r=rows[i]; const auto& field=Fields[i];
        r.title=Control(L"STATIC",field.title,SS_LEFT|SS_NOPREFIX,0,true);
        r.description=Control(L"STATIC",field.description,SS_LEFT|SS_NOPREFIX);
        r.combo=Control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,kFirstChoiceId+static_cast<int>(i));
        for(int j=0;j<field.count;++j)
            SendMessageW(r.combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(field.options[j].label));
        SetWindowSubclass(r.combo,ComboProc,1,0);
    }
    scrollbar=Control(L"SCROLLBAR",L"",SBS_VERT);
    SetWindowPos(scrollbar,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    SetWindowSubclass(page,PageProc,1,0);
    SetSelections(applied);
    Layout(0);
    return page;
}
void Load(const wchar_t* path) { applied=ReadValues(path); SetSelections(applied); }
void Reset() { SetSelections(Defaults()); if(onChanged) onChanged(); }
bool Pending() { return Selections()!=applied; }
bool Save(const wchar_t* path) {
    const auto selected=Selections();
    bool ok=true;
    for(std::size_t i=0;i<Fields.size();++i) {
        if(selected[i]==applied[i]) continue;
        if(WriteField(path,Fields[i],selected[i])) applied[i]=selected[i];
        else ok=false;
    }
    WritePrivateProfileStringW(nullptr,nullptr,nullptr,path);
    return ok;
}
} // namespace server_settings_page
