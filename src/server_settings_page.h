#pragma once
#include <windows.h>

namespace server_settings_page {
HWND Create(HWND parent, HFONT font, HFONT boldFont, void(*changed)());
void Load(const wchar_t* path);
void Reset();
bool Pending();
bool Save(const wchar_t* path);
}
