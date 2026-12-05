#pragma once
#include <windows.h>
namespace name_editor {
HWND Create(HWND parent, HFONT font, void (*changed)());
void Activate();
bool Pending();
bool Save();
const wchar_t* Status();
}
