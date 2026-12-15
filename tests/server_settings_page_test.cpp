#include <windows.h>
#include <commctrl.h>
#include <cstdio>
#include <cwchar>
#include "server_settings_page.h"
#include "bandwidth_policy_config.h"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr,"Line %d: %s\n",__LINE__,#c); return 1; } } while(false)

namespace {
int changes=0;
void Changed(){ ++changes; }
}

int main() {
    using namespace bandwidth_policy_config;
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_TAB_CLASSES | ICC_BAR_CLASSES};
    CHECK(InitCommonControlsEx(&controls));
    HWND parent=CreateWindowExW(0,L"STATIC",L"",WS_OVERLAPPEDWINDOW,0,0,1100,720,
        nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    CHECK(parent);
    const auto font=static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    HWND page=server_settings_page::Create(parent,font,font,Changed);
    CHECK(page);
    MoveWindow(page,0,0,1050,600,TRUE);
    wchar_t dir[MAX_PATH]{},path[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH,dir)>0 && GetTempFileNameW(dir,L"bsp",0,path)!=0);
    struct Cleanup { HWND window; const wchar_t* path; ~Cleanup(){DestroyWindow(window); DeleteFileW(path);} } cleanup{parent,path};
    CHECK(WritePrivateProfileStringW(L"PatchGroups",L"RemotePlayerInterpolation",L"0",path));
    server_settings_page::Load(path);
    CHECK(!server_settings_page::Pending());
    CHECK(ToSettings(Defaults()).Original());
    Values desired{};
    for(std::size_t i=0;i<Fields.size();++i) {
        const auto& f=Fields[i];
        const HWND combo=GetDlgItem(page,5000+static_cast<int>(i));
        CHECK(combo);
        CHECK(SendMessageW(combo,CB_GETCOUNT,0,0)==f.count);
        const int original=Selection(f,f.defaultValue);
        CHECK(SendMessageW(combo,CB_GETCURSEL,0,0)==original);
        wchar_t label[128]{};
        CHECK(SendMessageW(combo,CB_GETLBTEXT,original,reinterpret_cast<LPARAM>(label))!=CB_ERR);
        CHECK(std::wcsstr(label,L"Original (")!=nullptr);
        for(int j=0;j<f.count;++j) {
            CHECK(SendMessageW(combo,CB_GETLBTEXT,j,reinterpret_cast<LPARAM>(label))!=CB_ERR);
            CHECK(std::wcscmp(label,f.options[j].label)==0);
            CHECK(Selection(f,f.options[j].value)==j);
            CHECK(WriteField(path,f,f.options[j].value));
            CHECK(ReadField(path,f)==f.options[j].value);
        }
        CHECK(!WriteField(path,f,-1));
        CHECK(WriteField(path,f,f.defaultValue));
        const int selection=f.count-1;
        desired[i]=f.options[selection].value;
        SendMessageW(combo,CB_SETCURSEL,selection,0);
        SendMessageW(page,WM_COMMAND,MAKEWPARAM(5000+i,CBN_SELCHANGE),reinterpret_cast<LPARAM>(combo));
    }
    CHECK(changes==9);
    CHECK(server_settings_page::Pending());
    CHECK(ReadValues(path)==Defaults());
    CHECK(server_settings_page::Save(path));
    CHECK(!server_settings_page::Pending() && ReadValues(path)==desired);
    CHECK(GetPrivateProfileIntW(L"PatchGroups",L"RemotePlayerInterpolation",1,path)==0);
    server_settings_page::Load(path);
    CHECK(!server_settings_page::Pending());
    server_settings_page::Reset();
    CHECK(changes==10 && server_settings_page::Pending());
    CHECK(ReadValues(path)==desired);
    CHECK(!server_settings_page::Save(L"?:\\invalid\\bhd_player_config.ini"));
    CHECK(server_settings_page::Pending());
    CHECK(server_settings_page::Save(path));
    CHECK(ReadValues(path)==Defaults() && !server_settings_page::Pending());
    server_settings_page::Reset();
    CHECK(!server_settings_page::Pending());

    MoveWindow(page,0,0,520,300,TRUE);
    const HWND first=GetDlgItem(page,5000),last=GetDlgItem(page,5008);
    RECT before{},after{},client{};
    GetClientRect(page,&client);
    GetWindowRect(last,&before);
    MapWindowPoints(nullptr,page,reinterpret_cast<POINT*>(&before),2);
    CHECK(before.top>=client.bottom);
    SendMessageW(page,WM_COMMAND,MAKEWPARAM(5008,CBN_SETFOCUS),reinterpret_cast<LPARAM>(last));
    GetWindowRect(last,&after);
    MapWindowPoints(nullptr,page,reinterpret_cast<POINT*>(&after),2);
    CHECK(after.top>=0 && after.bottom<=client.bottom);
    SendMessageW(page,WM_COMMAND,MAKEWPARAM(5000,CBN_SETFOCUS),reinterpret_cast<LPARAM>(first));
    GetWindowRect(first,&after);
    MapWindowPoints(nullptr,page,reinterpret_cast<POINT*>(&after),2);
    CHECK(after.top>=0 && after.bottom<=client.bottom);
    CHECK(!server_settings_page::Pending());
    return 0;
}

