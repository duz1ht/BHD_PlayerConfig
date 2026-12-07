#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace code_patch {

// Callers validate the target and prepare the replacement bytes before writing.
// A false result means the target was left untouched.
inline bool Write(void* target, const void* bytes, std::size_t size) {
    DWORD previousProtection = 0;
    if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &previousProtection)) {
        return false;
    }

    std::memcpy(target, bytes, size);
    FlushInstructionCache(GetCurrentProcess(), target, size);
    DWORD ignored = 0;
    VirtualProtect(target, size, previousProtection, &ignored);
    return true;
}

inline bool Write(std::uintptr_t address, const void* bytes, std::size_t size) {
    return Write(reinterpret_cast<void*>(address), bytes, size);
}

}  // namespace code_patch
