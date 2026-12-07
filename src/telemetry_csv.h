#pragma once

#include <windows.h>
#include <share.h>

#include <chrono>
#include <cstdio>
#include <cwchar>

namespace telemetry_csv {

enum class Sharing { SecureDefault, DenyWrite };

inline FILE* Open(const wchar_t* directory, const wchar_t* prefix, Sharing sharing) {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return nullptr;
    auto* slash = std::wcsrchr(path, L'\\');
    if (!slash) return nullptr;
    slash[1] = 0;

    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t filename[MAX_PATH]{};
    const int filenameLength = swprintf_s(
        filename, MAX_PATH, L"\\%ls_%04u%02u%02u_%02u%02u%02u_%lu.csv", prefix,
        unsigned(time.wYear), unsigned(time.wMonth), unsigned(time.wDay),
        unsigned(time.wHour), unsigned(time.wMinute), unsigned(time.wSecond), GetCurrentProcessId());
    if (filenameLength < 0 || std::wcslen(path) + std::wcslen(directory) + filenameLength >= MAX_PATH) {
        return nullptr;
    }

    wcscat_s(path, MAX_PATH, directory);
    if (!CreateDirectoryW(path, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return nullptr;
    wcscat_s(path, MAX_PATH, filename);

    FILE* file = nullptr;
    if (sharing == Sharing::DenyWrite) {
        file = _wfsopen(path, L"wb", _SH_DENYWR);
    } else if (_wfopen_s(&file, path, L"wb") != 0) {
        return nullptr;
    }
    if (file) std::setvbuf(file, nullptr, _IOFBF, 65536);
    return file;
}

inline void FlushIfDue(FILE* file, std::chrono::steady_clock::time_point now,
                       std::chrono::steady_clock::time_point& lastFlush) {
    if (now - lastFlush >= std::chrono::seconds(1)) {
        std::fflush(file);
        lastFlush = now;
    }
}

}  // namespace telemetry_csv
