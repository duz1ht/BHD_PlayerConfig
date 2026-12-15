#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "bhd_patches.h"
#include "code_patch.h"
#include "patch_settings.h"

#include "borderless_fullscreen.h"
#include "borderless_gamma.h"
#include "cursor_clip.h"
#include "game_window.h"
#include "raw_input.h"
#include "high_frequency_menu_cursor.h"
#include "mouse_scaling_fix.h"
#include "mousescale_fix.h"
#include "camera_fov.h"
#include "camera_position.h"
#include "high_frequency_viewmodel.h"
#include "remote_player_interpolation.h"
#include "animation_blend_fix.h"
#include "audio_volume_fix.h"
#include "particle_vertex_write_fix.h"
#include "particle_depth_sort.h"
#include "particle_batching.h"
#include "particle_buffer_upload.h"
#include "allow_high_resolution_fonts.h"
#include "hud_aspect_ratio.h"
#include "model_detail.h"
#include "bandwidth_saving_policy.h"
#include "aimpoint.h"
#include "pixel_perfect_crosshair.h"
#include "radar_viewport_fix.h"
#include "radar_psp_labels.h"
#include "friendly_tags_crosshair_fade.h"

namespace {
constexpr uintptr_t kImageBase = 0x400000;
constexpr uintptr_t kLegacyCursorRecenter = 0x00567958;
constexpr uintptr_t kLegacyCursorEpilogue = 0x005679BA;
constexpr uintptr_t kGameWindow = 0x00F654FC;
constexpr uintptr_t kLegacyMouseX = 0x00F655E0;
constexpr uintptr_t kLegacyMouseY = 0x00F655E4;
constexpr uintptr_t kRelativeMouseX = 0x00F655EC;
constexpr uintptr_t kRelativeMouseY = 0x00F655F0;
constexpr uintptr_t kPatchAddressInitializeInGameSystemsClipCursor = 0x4623D2;
constexpr uintptr_t kPatchAddressClipCursorToViewPort = 0x4628D3;
constexpr uintptr_t kInitialClipCursorCodeCave = 0x5E4912;
constexpr uintptr_t kClipCursorCodeCave = 0x5E492B;

volatile LONG g_initialized = 0;
struct ByteSpan {
    const unsigned char* bytes;
    size_t size;
};

struct Patch {
    uintptr_t virtualAddress;
    ByteSpan expected;
    ByteSpan replacement;
    bool allowZeroFilledExpected;
};

#define BYTE_SPAN(name) ByteSpan{name, sizeof(name)}

// PollMouseInput tail after draining mouse messages, through its original return.
const unsigned char kLegacyCursorExpected[] = {
    0x8B, 0x15, 0xFC, 0x54, 0xF6, 0x00,             // mov edx,[gameWindow]
    0x8D, 0x4C, 0x24, 0x04,                         // lea ecx,[esp+4]
    0x51, 0x52,                                     // push ecx; push edx
    0xFF, 0x15, 0x20, 0x13, 0x61, 0x00,             // call [ClientToScreen]
    0x8B, 0x44, 0x24, 0x08, 0x8B, 0x4C, 0x24, 0x04, // Load screen origin.
    0x05, 0xF0, 0x00, 0x00, 0x00, 0x50,             // Push origin.y + 240.
    0x81, 0xC1, 0x40, 0x01, 0x00, 0x00, 0x51,       // Push origin.x + 320.
    0xFF, 0x15, 0xD8, 0x12, 0x61, 0x00,             // call [SetCursorPos]
    0x8B, 0x15, 0xE0, 0x55, 0xF6, 0x00,             // mov edx,[mouseX]
    0xA1, 0xE4, 0x55, 0xF6, 0x00,                   // mov eax,[mouseY]
    0x81, 0xC2, 0xC0, 0xFE, 0xFF, 0xFF,             // add edx,-320
    0x05, 0x10, 0xFF, 0xFF, 0xFF,                   // add eax,-240
    0x89, 0x15, 0xEC, 0x55, 0xF6, 0x00,             // mov [relativeX],edx
    0xA3, 0xF0, 0x55, 0xF6, 0x00,                   // mov [relativeY],eax
    0xC7, 0x05, 0xE0, 0x55, 0xF6, 0x00, 0x40, 0x01, 0x00, 0x00,
    0xC7, 0x05, 0xE4, 0x55, 0xF6, 0x00, 0xF0, 0x00, 0x00, 0x00,
    0x5E, 0x83, 0xC4, 0x24, 0xC3,                   // pop esi; add esp,24h; ret
};

const unsigned char kInitialClipCursorCodeCaveBytes[] = {
    0x8B, 0x05, 0xC0,
    0x72, 0x9F, 0x00, 0x48, 0x89, 0x45, 0xF8, 0x8B, 0x05, 0xC4, 0x72, 0x9F,
    0x00, 0x48, 0x89, 0x45, 0xFC, 0xE9, 0xAC, 0xDA, 0xE7, 0xFF,
};

const unsigned char kClipCursorCodeCaveBytes[] = {
    0x8B, 0x05, 0xC0, 0x72, 0x9F, 0x00, 0x48, 0x89, 0x45, 0xF8, 0x8B, 0x05,
    0xC4, 0x72, 0x9F, 0x00, 0x48, 0x89, 0x45, 0xFC, 0xE9, 0x9D, 0xDF, 0xE7,
    0xFF,
};

const unsigned char kInitialClipCursorExpected[] = {0xC7, 0x45, 0xF8, 0x7F, 0x02, 0x00, 0x00};
const unsigned char kInitialClipCursorReplacement[] = {0xE9, 0x3B, 0x25, 0x18, 0x00, 0x90, 0x90};
const unsigned char kClipCursorExpected[] = {0xC7, 0x45, 0xF8, 0x7F, 0x02, 0x00, 0x00};
const unsigned char kClipCursorReplacement[] = {0xE9, 0x53, 0x20, 0x18, 0x00, 0x90, 0x90};

const Patch kInitialClipCursorCodeCavePatch = {
    kInitialClipCursorCodeCave,
    {nullptr, sizeof(kInitialClipCursorCodeCaveBytes)},
    BYTE_SPAN(kInitialClipCursorCodeCaveBytes),
    true,
};

const Patch kClipCursorCodeCavePatch = {
    kClipCursorCodeCave,
    {nullptr, sizeof(kClipCursorCodeCaveBytes)},
    BYTE_SPAN(kClipCursorCodeCaveBytes),
    true,
};

// Native scheduler: bypass the limiter only while menus are initialized.
// Leave the original multiplayer-host branch and its limiter intact.
// Validate the entire native condition before modifying the menu branch.
constexpr unsigned char kFpsConditionExpected[] = {
    0xA1, 0x0C, 0x47, 0xA3, 0x00, 0x85, 0xC0, 0x75, 0x16,
    0xA1, 0x90, 0x21, 0x9F, 0x00, 0x85, 0xC0, 0x74, 0x09,
    0xA1, 0x88, 0x21, 0x9F, 0x00, 0x85, 0xC0, 0x75, 0x04,
    0x33, 0xC0, 0xEB, 0x05, 0xB8, 0x01, 0x00, 0x00, 0x00,
};
constexpr uintptr_t kFpsConditionAddress = 0x004BEE39;
constexpr size_t kMenuBranchOffset = 0x004BEE41 - kFpsConditionAddress;
static_assert(sizeof(kFpsConditionExpected) == 0x004BEE5D - kFpsConditionAddress);
static_assert(kFpsConditionExpected[kMenuBranchOffset] == 0x16);

const Patch kClipCursorPatches[] = {
    {kPatchAddressInitializeInGameSystemsClipCursor, BYTE_SPAN(kInitialClipCursorExpected),
     BYTE_SPAN(kInitialClipCursorReplacement), false},
    {kPatchAddressClipCursorToViewPort, BYTE_SPAN(kClipCursorExpected),
     BYTE_SPAN(kClipCursorReplacement), false},
};

bool BytesEqual(const unsigned char* current, ByteSpan expected) {
    if (expected.bytes == nullptr) {
        return false;
    }
    for (size_t i = 0; i < expected.size; ++i) {
        if (current[i] != expected.bytes[i]) {
            return false;
        }
    }
    return true;
}

bool BytesAreZeroFilled(const unsigned char* current, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        if (current[i] != 0x00) {
            return false;
        }
    }
    return true;
}

bool ApplyPatch(const Patch& patch) {
    auto* address = reinterpret_cast<unsigned char*>(patch.virtualAddress);
    if (BytesEqual(address, patch.replacement)) {
        return true;
    }

    const bool expectedMatches = BytesEqual(address, patch.expected);
    const bool zeroFilledMatches = patch.allowZeroFilledExpected && BytesAreZeroFilled(address, patch.expected.size);
    if (!expectedMatches && !zeroFilledMatches) {
        return false;
    }

    return code_patch::Write(patch.virtualAddress, patch.replacement.bytes, patch.replacement.size);
}

void __cdecl RecenterLegacyCursor() {
    static HWND previousWindow = nullptr;
    static POINT previousCenter = {};

    const HWND window = *reinterpret_cast<HWND*>(kGameWindow);
    auto& mouseX = *reinterpret_cast<LONG*>(kLegacyMouseX);
    auto& mouseY = *reinterpret_cast<LONG*>(kLegacyMouseY);
    auto& relativeX = *reinterpret_cast<LONG*>(kRelativeMouseX);
    auto& relativeY = *reinterpret_cast<LONG*>(kRelativeMouseY);
    const LONG polledX = mouseX;
    const LONG polledY = mouseY;
    relativeX = 0;
    relativeY = 0;

    RECT client = {};
    if (!GetClientRect(window, &client) || IsRectEmpty(&client)) {
        previousWindow = nullptr;
        return;
    }
    const POINT center = {(client.left + client.right) / 2,
                          (client.top + client.bottom) / 2};
    POINT screen = center;
    if (!ClientToScreen(window, &screen) || !SetCursorPos(screen.x, screen.y)) {
        previousWindow = nullptr;
        return;
    }

    // The first poll at a new center may still contain coordinates from the old one.
    if (window == previousWindow && center.x == previousCenter.x && center.y == previousCenter.y) {
        relativeX = polledX - center.x;
        relativeY = polledY - center.y;
    }
    mouseX = center.x;
    mouseY = center.y;
    previousWindow = window;
    previousCenter = center;
}

void InstallAdaptiveScreenCenter() {
    // Replace the first two whole instructions with a call and a jump to the
    // original epilogue. The Raw Input hook is at the separate function entry.
    unsigned char replacement[] = {0xE8, 0, 0, 0, 0, 0xE9, 0, 0, 0, 0};
    const uint32_t callOffset = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(&RecenterLegacyCursor) - (kLegacyCursorRecenter + 5));
    const uint32_t jumpOffset = static_cast<uint32_t>(
        kLegacyCursorEpilogue - (kLegacyCursorRecenter + sizeof(replacement)));
    std::memcpy(replacement + 1, &callOffset, sizeof(callOffset));
    std::memcpy(replacement + 6, &jumpOffset, sizeof(jumpOffset));
    ApplyPatch({kLegacyCursorRecenter, BYTE_SPAN(kLegacyCursorExpected), BYTE_SPAN(replacement), false});
}

template <size_t Count>
bool ApplyPatchGroup(const Patch (&patches)[Count]) {
    bool appliedAll = true;
    for (const auto& patch : patches) {
        appliedAll = ApplyPatch(patch) && appliedAll;
    }
    return appliedAll;
}

void ApplyBhdPatches() {
    using patch_settings::CameraRotation;
    using patch_settings::Toggle;

    wchar_t iniPath[MAX_PATH]{};
    patch_settings::BuildIniPath(iniPath);
    std::array<bool, patch_settings::Toggles.size()> toggles{};
    for (std::size_t i = 0; i < toggles.size(); ++i) {
        toggles[i] = patch_settings::ReadToggle(iniPath, static_cast<Toggle>(i));
    }
    const auto enabled = [&toggles](Toggle toggle) {
        return toggles[static_cast<std::size_t>(toggle)];
    };
    const auto rotation = patch_settings::ReadCameraRotation(iniPath).mode;
    const auto hudAspectMode = patch_settings::ReadHudAspectMode(iniPath);
    const uintptr_t imageBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (imageBase != kImageBase) {
        return;
    }
    if (enabled(Toggle::UnlockMenusFPS)) {
        unsigned char replacement[sizeof(kFpsConditionExpected)];
        std::memcpy(replacement, kFpsConditionExpected, sizeof(replacement));
        // JNE to XOR EAX,EAX, even when host flags remain set in a menu.
        replacement[kMenuBranchOffset] = 0x12;
        const Patch patch = {
            kFpsConditionAddress, BYTE_SPAN(kFpsConditionExpected), BYTE_SPAN(replacement), false,
        };
        ApplyPatch(patch);
    }
    const bool hudAspectInstalled = hud_aspect_ratio::Install(hudAspectMode);
    model_detail::Install(patch_settings::ReadModelDetail(iniPath));
    bandwidth_saving_policy::Install(bandwidth_saving_policy::Read(iniPath));
    aimpoint::Install(aimpoint::Load(iniPath), enabled(Toggle::SightAspectRatioCorrection));
    pixel_perfect_crosshair::Install(enabled(Toggle::PixelPerfectCrosshair));
    radar_psp_labels::Install(enabled(Toggle::RadarPSPLabels), enabled(Toggle::RadarPSPLabelsExtended));
    radar_viewport_fix::Install(enabled(Toggle::RadarViewportFix), hudAspectInstalled);
    friendly_tags_crosshair_fade::Install(enabled(Toggle::FriendlyTagsCrosshairFade));
    audio_volume_fix::Install(enabled(Toggle::AudioVolumeFix));
    particle_vertex_write_fix::Install(enabled(Toggle::ParticleVertexWriteOnlyFix));
    particle_depth_sort::Install(enabled(Toggle::ParticleDepthSortOptimization));
    particle_batching::Install(enabled(Toggle::ParticleBatchingOptimization), enabled(Toggle::ParticleBatchingTelemetry));
    particle_buffer_upload::Install(enabled(Toggle::ParticleBufferUploadOptimization), enabled(Toggle::ParticleBufferUploadTelemetry));
    animation_blend_fix::Install(enabled(Toggle::SmoothAnimationBlendInterruptions),
                                 enabled(Toggle::AdaptiveBlendDuration), enabled(Toggle::PreserveNativeMovementTaps));
    const bool mouseScalingFix = enabled(Toggle::MouseScalingFix);
    mouse_scaling_fix::Install(mouseScalingFix);
    remote_player_interpolation::Install(enabled(Toggle::RemotePlayerInterpolation),
                                         enabled(Toggle::RemotePlayerAnimationInterpolation),
                                         enabled(Toggle::RemotePlayerInterpolationTelemetry));
    mousescale_fix::Install(enabled(Toggle::MousescaleFix));
    allow_high_resolution_fonts::Install(enabled(Toggle::AllowHighResolutionFonts));
    const bool borderless = enabled(Toggle::BorderlessFullscreen);
    const bool borderlessInitialized =
        borderless_fullscreen::Initialize(borderless, enabled(Toggle::ForceDesktopResolution));
    const bool gammaInitialized = borderless_gamma::Initialize(
        borderless && borderlessInitialized);

    if (enabled(Toggle::AdaptiveScreenCenter)) {
        InstallAdaptiveScreenCenter();
    }
    if (enabled(Toggle::ScaleCursorClipToResolution)) {
        if (ApplyPatch(kInitialClipCursorCodeCavePatch) && ApplyPatch(kClipCursorCodeCavePatch)) {
            ApplyPatchGroup(kClipCursorPatches);
        }
    }
    const bool restoreCursorClip = enabled(Toggle::RestoreCursorClip);
    if (restoreCursorClip) {
        cursor_clip::InstallGameHook();
    }
    const bool rawInstalled = enabled(Toggle::RawMouseInput) && raw_input::Install(true);
    const bool independentRotation = rawInstalled && rotation == CameraRotation::Independent;
    const bool cameraRotation = rawInstalled && rotation == CameraRotation::HighFrequency;
    auto positionMode = camera_position::Mode::Disabled;
    if (enabled(Toggle::HighFrequencyCameraPositionExtrapolation)) {
        positionMode = camera_position::Mode::Extrapolation;
    } else if (enabled(Toggle::HighFrequencyCameraPosition)) {
        positionMode = camera_position::Mode::Interpolation;
    }
    const bool cameraInstalled = camera_fov::Install(
        enabled(Toggle::UseCorrectAspectFOV), cameraRotation, independentRotation,
        positionMode, enabled(Toggle::CameraTelemetry));
    high_frequency_viewmodel::Install(enabled(Toggle::HighFrequencyViewmodel) && cameraInstalled &&
                                      (cameraRotation || independentRotation || camera_position::IsEnabled()));
    game_window::Configure(
        {rawInstalled, restoreCursorClip,
         borderless && borderlessInitialized,
         borderless && gammaInitialized,
         mouseScalingFix});
    high_frequency_menu_cursor::Install(enabled(Toggle::HighFrequencyMenuCursor), rawInstalled);
}

}  // namespace

namespace bhd_patches {
void InitializeForWinmmCall(uintptr_t returnAddress) {
    // These are the two timer calls in the supported executable's startup path.
    // Calls from DLL initialization, timer callbacks and unrelated executables
    // must only forward to WinMM, without installing patches or starting threads.
    if (returnAddress != 0x00569F7A && returnAddress != 0x00569FC5) return;
    const auto* image = reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
    if (reinterpret_cast<uintptr_t>(image) != kImageBase) return;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
        dos->e_lfanew > 0x1000) return;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(image + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        nt->OptionalHeader.SizeOfImage < 0x00B65600) return;
    const uintptr_t importAddress = returnAddress == 0x00569F7A ? 0x00611374 : 0x00611370;
    const auto* call = reinterpret_cast<const unsigned char*>(returnAddress - 6);
    if (call[0] != 0xFF || call[1] != 0x15 ||
        *reinterpret_cast<const uint32_t*>(call + 2) != importAddress) return;
    if (InterlockedCompareExchange(&g_initialized, 1, 0) != 0) return;
    ApplyBhdPatches();
    InterlockedExchange(&g_initialized, 2);
}
}  // namespace bhd_patches
