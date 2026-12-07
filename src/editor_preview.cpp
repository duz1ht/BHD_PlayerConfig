#include "editor_preview.h"

#include <objidl.h>
#include <gdiplus.h>

#include "player_config_resource.h"

namespace editor_preview {

HBITMAP LoadBackground() {
    const auto module = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_CROSSHAIR_PREVIEW), RT_RCDATA);
    if (!resource) return nullptr;
    const auto loaded = LoadResource(module, resource);
    const DWORD size = SizeofResource(module, resource);
    const void* source = loaded ? LockResource(loaded) : nullptr;
    if (!source || !size) return nullptr;

    const auto memory = GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory) return nullptr;
    void* destination = GlobalLock(memory);
    if (!destination) {
        GlobalFree(memory);
        return nullptr;
    }
    CopyMemory(destination, source, size);
    GlobalUnlock(memory);

    IStream* stream = nullptr;
    if (CreateStreamOnHGlobal(memory, TRUE, &stream) != S_OK) {
        GlobalFree(memory);
        return nullptr;
    }
    HBITMAP background = nullptr;
    {
        Gdiplus::Bitmap image(stream);
        if (image.GetLastStatus() == Gdiplus::Ok) {
            image.GetHBITMAP(Gdiplus::Color(255, 0, 0, 0), &background);
        }
    }
    stream->Release();
    return background;
}

}  // namespace editor_preview
