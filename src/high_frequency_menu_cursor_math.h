#pragma once
#include <algorithm>
#include <cstdint>
namespace high_frequency_menu_cursor {
inline int ClampAxis(int64_t value, int extent) {
    if (extent <= 0) return 0;
    return static_cast<int>(std::clamp<int64_t>(value, 0, extent - 1));
}
inline int MoveAxis(int position, int delta, int extent) {
    return ClampAxis(int64_t(position) + delta, extent);
}
inline int ProjectAxis(int position, int hotspot, float scale) {
    return static_cast<int>((double(position) - hotspot) * double(scale));
}
}
