#pragma once
#include <windows.h>
namespace aimpoint_editor {
HWND Create(HWND parent,HFONT font,HFONT boldFont,void(*changed)());
void Load(const wchar_t* iniPath);
bool Save(const wchar_t* iniPath);
bool Pending();
void Destroy();
}
