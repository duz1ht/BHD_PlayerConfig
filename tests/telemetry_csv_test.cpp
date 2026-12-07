#include "telemetry_csv.h"

#include <io.h>

#include <regex>
#include <string>

#define CHECK(condition) \
    do { if (!(condition)) { std::fprintf(stderr, "Check failed at line %d: %s\n", \
                                           __LINE__, #condition); return false; } } while (false)

namespace {
constexpr wchar_t kDirectory[] = L"TelemetryCsvTest";

bool CanOpen(const wchar_t* path, DWORD access) {
    const auto handle = CreateFileW(path, access, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    CloseHandle(handle);
    return true;
}

bool CheckCapture(const wchar_t* prefix, telemetry_csv::Sharing sharing) {
    using namespace std::chrono;
    FILE* file = telemetry_csv::Open(kDirectory, prefix, sharing);
    CHECK(file);
    const auto handle = reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(file)));
    wchar_t path[MAX_PATH + 8]{};
    const DWORD length = GetFinalPathNameByHandleW(handle, path, _countof(path), FILE_NAME_NORMALIZED);
    CHECK(length > 0 && length < _countof(path));
    const std::wstring expected = std::wstring(L"\\\\") + kDirectory + L"\\\\" + prefix +
        L"_[0-9]{8}_[0-9]{6}_" + std::to_wstring(GetCurrentProcessId()) + L"\\.csv$";
    CHECK(std::regex_search(path, std::wregex(expected)));

    const auto readable = CanOpen(path, GENERIC_READ);
    const auto writable = CanOpen(path, GENERIC_WRITE);
    CHECK(!writable);
    if (sharing == telemetry_csv::Sharing::DenyWrite) CHECK(readable);

    CHECK(std::fputs("sample\n1\n", file) >= 0);
    const auto start = steady_clock::time_point{};
    auto lastFlush = start;
    telemetry_csv::FlushIfDue(file, start + milliseconds(999), lastFlush);
    LARGE_INTEGER size{};
    CHECK(lastFlush == start && GetFileSizeEx(handle, &size) && size.QuadPart == 0);
    telemetry_csv::FlushIfDue(file, start + seconds(1), lastFlush);
    CHECK(lastFlush == start + seconds(1) && GetFileSizeEx(handle, &size) && size.QuadPart == 9);
    CHECK(std::fclose(file) == 0);

    if (sharing == telemetry_csv::Sharing::SecureDefault) {
        CHECK(_wfopen_s(&file, path, L"wb") == 0 && file);
        CHECK(readable == CanOpen(path, GENERIC_READ) && writable == CanOpen(path, GENERIC_WRITE));
        CHECK(std::fclose(file) == 0);
    }
    CHECK(DeleteFileW(path));
    *std::wcsrchr(path, L'\\') = 0;
    RemoveDirectoryW(path);
    return true;
}
}  // namespace

int main() {
    using telemetry_csv::Sharing;
    return CheckCapture(L"camera", Sharing::DenyWrite) &&
           CheckCapture(L"remote", Sharing::SecureDefault) ? 0 : 1;
}
