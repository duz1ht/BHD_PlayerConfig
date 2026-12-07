#include "camera_fov.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <limits>
#include <share.h>

#include "camera_fov_math.h"
#if defined(_MSC_VER)
#include <intrin.h>
#pragma intrinsic(_ReturnAddress)
#endif

#include "high_frequency_camera.h"
#include "high_frequency_viewmodel.h"
#include "camera_position.h"
#include "raw_input.h"
#include "mouse_scaling_fix.h"

namespace camera_fov {
namespace {
constexpr uintptr_t kBuildCameraRva = 0x000181A0;
constexpr uintptr_t kMainRendererReturnRva = 0x000B751F;
constexpr uintptr_t kCurrentFovRva = 0x007635A0;
constexpr uintptr_t kTargetFovRva = 0x007635A4;
// Camera mode lives at VA 0x007F2DD0 in the supported image (base 0x00400000).
constexpr uintptr_t kCameraModeRva = 0x003F2DD0;
constexpr uintptr_t kRenderWidthRva = 0x005F72C0;
constexpr uintptr_t kRenderHeightRva = 0x005F72C4;
constexpr uintptr_t kSimulationTickRva = 0x005F374C;
constexpr size_t kCameraFovOffset = 0x3C;
constexpr size_t kHookLength = 9;

const unsigned char kBuildCameraSignature[kHookLength] = {
    0x55,                         // push ebp
    0x8B, 0xEC,                   // mov ebp,esp
    0x81, 0xEC, 0x40, 0x02, 0x00, 0x00, // sub esp,0x240
};

using BuildCameraFn = void(__cdecl *)(void *, void *);

BuildCameraFn g_originalBuildCamera = nullptr;
uintptr_t g_moduleBase = 0;
bool g_installed = false;
bool g_fovEnabled = false;
bool g_cameraTelemetry = false;
const char* g_rotationMode = "original";
const char* g_positionMode = "original";
LONG g_cachedWidth = -1;
LONG g_cachedHeight = -1;
int32_t g_cachedFirstPersonFov = kVanillaFovQ16;

void GetRenderSize(LONG* width, LONG* height) {
    *width = *reinterpret_cast<const volatile LONG*>(g_moduleBase + kRenderWidthRva);
    *height = *reinterpret_cast<const volatile LONG*>(g_moduleBase + kRenderHeightRva);
}

int32_t GetCorrectedFov() {
    LONG width = 0;
    LONG height = 0;
    GetRenderSize(&width, &height);
    if (width == g_cachedWidth && height == g_cachedHeight) {
        return g_cachedFirstPersonFov;
    }
    g_cachedWidth = width;
    g_cachedHeight = height;
    g_cachedFirstPersonFov = CorrectHorizontalFovQ16(width, height);
    return g_cachedFirstPersonFov;
}

bool WriteRelativeJump(unsigned char *output, const void *target) {
    const intptr_t displacement =
        reinterpret_cast<intptr_t>(target) - reinterpret_cast<intptr_t>(output + 5);
    if (displacement < std::numeric_limits<int32_t>::min() ||
        displacement > std::numeric_limits<int32_t>::max()) {
        return false;
    }

    output[0] = 0xE9;
    const int32_t relative = static_cast<int32_t>(displacement);
    memcpy(output + 1, &relative, sizeof(relative));
    return true;
}

FILE* OpenCameraTelemetry() {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return nullptr;
    auto* slash = wcsrchr(path, L'\\');
    if (!slash) return nullptr;
    slash[1] = 0;
    if (wcslen(path) + 90 >= MAX_PATH) return nullptr;
    wcscat_s(path, MAX_PATH, L"CameraTelemetry");
    if (!CreateDirectoryW(path, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return nullptr;
    SYSTEMTIME time{};
    GetLocalTime(&time);
    const size_t end = wcslen(path);
    swprintf_s(path + end, MAX_PATH - end, L"\\camera_%04u%02u%02u_%02u%02u%02u_%lu.csv",
               unsigned(time.wYear), unsigned(time.wMonth), unsigned(time.wDay),
               unsigned(time.wHour), unsigned(time.wMinute), unsigned(time.wSecond), GetCurrentProcessId());
    auto* file = _wfsopen(path, L"wb", _SH_DENYWR);
    if (file) {
        std::setvbuf(file, nullptr, _IOFBF, 65536);
        std::fputs("sample,time_ms,sim_tick,camera_mode,rotation_mode,rotation_path,position_mode,position_applied,"
                   "native_x,native_y,native_z,native_yaw,native_pitch,native_roll,"
                   "visual_x,visual_y,visual_z,visual_yaw,visual_pitch,visual_roll\n", file);
        std::fflush(file);
    }
    return file;
}

void LogCamera(const void* nativeCamera, const void* presentationCamera, int cameraMode,
               const high_frequency_camera::Adjustments& adjustments) {
    using Clock = std::chrono::steady_clock;
    static FILE* file = OpenCameraTelemetry();
    if (!file) return;
    const auto now = Clock::now();
    static const auto start = now;
    static auto lastFlush = now;
    static uint32_t sample = 0;
    int32_t native[6], visual[6];
    std::memcpy(native, static_cast<const unsigned char*>(nativeCamera) + sizeof(int32_t), sizeof(native));
    std::memcpy(visual, static_cast<const unsigned char*>(presentationCamera) + sizeof(int32_t), sizeof(visual));
    const auto tick = *reinterpret_cast<const volatile uint32_t*>(g_moduleBase + kSimulationTickRva);
    const double timeMs = std::chrono::duration<double, std::milli>(now - start).count();
    std::fprintf(file, "%u,%.3f,%u,%d,%s,%s,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                 ++sample, timeMs, tick, cameraMode, g_rotationMode, adjustments.rotationPath,
                 g_positionMode, int(adjustments.positionApplied), native[0], native[1], native[2],
                 native[3], native[4], native[5], visual[0], visual[1], visual[2], visual[3], visual[4], visual[5]);
    if (now - lastFlush >= std::chrono::seconds(1)) {
        std::fflush(file);
        lastFlush = now;
    }
}

void __cdecl HookBuildCamera(void *destinationCamera, void *sourceCamera) {
#if defined(_MSC_VER)
    const uintptr_t caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
#else
    const uintptr_t caller =
        reinterpret_cast<uintptr_t>(__builtin_return_address(0));
#endif
    alignas(16) unsigned char privateCamera[0x40] = {};
    const bool mainRendererCamera = caller == g_moduleBase + kMainRendererReturnRva;
    void* effectiveCamera = sourceCamera;
    high_frequency_camera::Adjustments adjustments;
    if (mainRendererCamera) {
        high_frequency_viewmodel::ObserveNativeScopeState();
    }
    if (mainRendererCamera && sourceCamera != nullptr) {
        std::memcpy(privateCamera, sourceCamera, sizeof(privateCamera));
        effectiveCamera = privateCamera;
        high_frequency_camera::Apply(effectiveCamera, g_cameraTelemetry ? &adjustments : nullptr);
    }
    int32_t* cameraFov = effectiveCamera == nullptr ? nullptr : reinterpret_cast<int32_t*>(
        static_cast<unsigned char*>(effectiveCamera) + kCameraFovOffset);
    const auto *currentFov =
        reinterpret_cast<const volatile int32_t *>(g_moduleBase + kCurrentFovRva);
    const auto *targetFov =
        reinterpret_cast<const volatile int32_t *>(g_moduleBase + kTargetFovRva);
    const auto *cameraMode =
        reinterpret_cast<const volatile int32_t *>(g_moduleBase + kCameraModeRva);

    const bool overrideFov = g_fovEnabled &&
        caller == g_moduleBase + kMainRendererReturnRva && cameraFov != nullptr &&
        *cameraMode == 0 &&
        *currentFov == kVanillaFovQ16 && *targetFov == kVanillaFovQ16 &&
        *cameraFov == kVanillaFovQ16;
    if (overrideFov) *cameraFov = GetCorrectedFov();
    if (g_cameraTelemetry && mainRendererCamera && sourceCamera) {
        LogCamera(sourceCamera, effectiveCamera, *cameraMode, adjustments);
    }
    g_originalBuildCamera(destinationCamera, effectiveCamera);

}

bool InstallHook(unsigned char *hook) {
    auto *trampoline = static_cast<unsigned char *>(VirtualAlloc(
        nullptr, kHookLength + 5, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (trampoline == nullptr) {
        return false;
    }

    memcpy(trampoline, hook, kHookLength);
    if (!WriteRelativeJump(trampoline + kHookLength, hook + kHookLength)) {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }

    DWORD oldProtect = 0;
    if (!VirtualProtect(hook, kHookLength, PAGE_EXECUTE_READWRITE, &oldProtect)) {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }

    g_originalBuildCamera = reinterpret_cast<BuildCameraFn>(trampoline);
    const bool jumpWritten = WriteRelativeJump(hook, reinterpret_cast<const void *>(&HookBuildCamera));
    if (jumpWritten) {
        memset(hook + 5, 0x90, kHookLength - 5);
        FlushInstructionCache(GetCurrentProcess(), hook, kHookLength);
    }
    DWORD ignored = 0;
    VirtualProtect(hook, kHookLength, oldProtect, &ignored);

    if (!jumpWritten) {
        g_originalBuildCamera = nullptr;
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }
    return true;
}
} // namespace

bool Install(bool enabled, bool highFrequencyCameraEnabled, bool independentRotation,
             camera_position::Mode cameraPositionMode, bool cameraTelemetry) {
    g_fovEnabled = enabled;
    g_cameraTelemetry = cameraTelemetry;
    g_rotationMode = independentRotation ? "independent" :
        highFrequencyCameraEnabled ? "high_frequency" : "original";
    g_positionMode = cameraPositionMode == camera_position::Mode::Interpolation ? "interpolation" :
        cameraPositionMode == camera_position::Mode::Extrapolation ? "extrapolation" : "original";
    high_frequency_camera::SetEnabled(false);
    if (!enabled && !highFrequencyCameraEnabled && !independentRotation && !cameraTelemetry &&
        cameraPositionMode == camera_position::Mode::Disabled) {
        return false;
    }
    static_assert(sizeof(void *) == 4, "UseCorrectAspectFOV requires a 32-bit build");
    if (!g_installed) {
        g_moduleBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        auto *hook = reinterpret_cast<unsigned char *>(g_moduleBase + kBuildCameraRva);
        if (memcmp(hook, kBuildCameraSignature, sizeof(kBuildCameraSignature)) != 0 ||
            !InstallHook(hook)) {
            return false;
        }
        g_installed = true;
    }

    high_frequency_camera::SetEnabled(highFrequencyCameraEnabled);
    if (independentRotation && !high_frequency_camera::InstallIndependent()) {
        high_frequency_camera::SetEnabled(true);
    }
    camera_position::Install(cameraPositionMode);
    return true;
}

} // namespace camera_fov
