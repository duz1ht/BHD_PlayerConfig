#pragma once
#include <windows.h>

namespace high_frequency_menu_cursor {
bool Install(bool enabled, bool rawAvailable);
// Called on the game window thread before native mouse message dispatch.
LPARAM RewriteMousePosition(HWND window, UINT message, LPARAM position);
void Reset();
}
