#pragma once

#include <windows.h>

namespace editor_preview {

// Requires GDI+ to be running. The caller owns the returned bitmap.
HBITMAP LoadBackground();

}  // namespace editor_preview
