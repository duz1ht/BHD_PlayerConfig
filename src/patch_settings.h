#pragma once

#include <windows.h>
#include <shlwapi.h>

#include <array>
#include <cstddef>

#include "hud_aspect_ratio.h"
#include "model_detail.h"

namespace patch_settings {

inline constexpr wchar_t Section[] = L"PatchGroups";
inline constexpr wchar_t FileName[] = L"bhd_player_config.ini";

inline void BuildIniPath(wchar_t (&path)[MAX_PATH]) {
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        lstrcpynW(path, L".\\bhd_player_config.ini", MAX_PATH);
        return;
    }
    PathRemoveFileSpecW(path);
    PathAppendW(path, FileName);
}

// Keep the enum and its INI descriptors in the same order.
#define BHD_PATCH_TOGGLES(X) \
    X(BorderlessFullscreen, true) \
    X(ForceDesktopResolution, true) \
    X(UseCorrectAspectFOV, true) \
    X(AdaptiveScreenCenter, true) \
    X(RawMouseInput, true) \
    X(MouseScalingFix, true) \
    X(MousescaleFix, true) \
    X(ScaleCursorClipToResolution, true) \
    X(RestoreCursorClip, true) \
    X(HighFrequencyCameraPosition, false) \
    X(HighFrequencyCameraPositionExtrapolation, true) \
    X(HighFrequencyViewmodel, true) \
    X(CameraTelemetry, false) \
    X(RemotePlayerInterpolation, true) \
    X(RemotePlayerAnimationInterpolation, true) \
    X(RemotePlayerInterpolationTelemetry, false) \
    X(AudioVolumeFix, true) \
    X(SmoothAnimationBlendInterruptions, true) \
    X(AdaptiveBlendDuration, true) \
    X(PreserveNativeMovementTaps, true) \
    X(PixelPerfectCrosshair, true) \
    X(SightAspectRatioCorrection, true) \
    X(RadarPSPLabels, true) \
    X(RadarPSPLabelsExtended, true) \
    X(RadarViewportFix, true) \
    X(FriendlyTagsCrosshairFade, true) \
    X(AllowHighResolutionFonts, true) \
    X(ParticleVertexWriteOnlyFix, true) \
    X(ParticleDepthSortOptimization, true) \
    X(ParticleBatchingOptimization, true) \
    X(ParticleBatchingTelemetry, false) \
    X(ParticleBufferUploadOptimization, true) \
    X(ParticleBufferUploadTelemetry, false) \
    X(UnlockMenusFPS, true) \
    X(HighFrequencyMenuCursor, true)

enum class Toggle {
#define BHD_TOGGLE_ID(name, defaultValue) name,
    BHD_PATCH_TOGGLES(BHD_TOGGLE_ID)
#undef BHD_TOGGLE_ID
    Count,
};

struct BooleanSetting {
    const wchar_t* key;
    bool defaultValue;
};

inline constexpr std::array<BooleanSetting, static_cast<std::size_t>(Toggle::Count)> Toggles{{
#define BHD_TOGGLE_DESCRIPTOR(name, defaultValue) {L"" #name, defaultValue},
    BHD_PATCH_TOGGLES(BHD_TOGGLE_DESCRIPTOR)
#undef BHD_TOGGLE_DESCRIPTOR
}};
#undef BHD_PATCH_TOGGLES

constexpr const BooleanSetting& Describe(Toggle toggle) {
    return Toggles[static_cast<std::size_t>(toggle)];
}

inline bool ReadToggle(const wchar_t* path, Toggle toggle) {
    const auto& setting = Describe(toggle);
    return GetPrivateProfileIntW(Section, setting.key, setting.defaultValue, path) != 0;
}

inline bool WriteBool(const wchar_t* path, const wchar_t* key, bool enabled) {
    return WritePrivateProfileStringW(Section, key, enabled ? L"1" : L"0", path) != 0;
}

inline bool WriteToggle(const wchar_t* path, Toggle toggle, bool enabled) {
    return WriteBool(path, Describe(toggle).key, enabled);
}

enum class CameraRotation { Original, HighFrequency, Independent };
inline constexpr CameraRotation DefaultCameraRotation = CameraRotation::Independent;

struct CameraRotationSetting {
    CameraRotation mode = DefaultCameraRotation;
    bool conflictingKeys = false;
};

inline constexpr wchar_t HighFrequencyCameraKey[] = L"HighFrequencyCamera";
inline constexpr wchar_t IndependentCameraRotationKey[] = L"IndependentCameraRotation";

inline CameraRotationSetting ReadCameraRotation(const wchar_t* path) {
    const bool highFrequency = GetPrivateProfileIntW(Section, HighFrequencyCameraKey, 0, path) != 0;
    // An explicit legacy key keeps the old selection when the new key is absent.
    const bool hasLegacy = GetPrivateProfileIntW(Section, HighFrequencyCameraKey, 2, path) != 2;
    const bool independent = GetPrivateProfileIntW(
        Section, IndependentCameraRotationKey,
        !hasLegacy && DefaultCameraRotation == CameraRotation::Independent, path) != 0;
    const auto mode = independent ? CameraRotation::Independent :
        highFrequency ? CameraRotation::HighFrequency : CameraRotation::Original;
    return {mode, highFrequency && independent};
}

inline bool WriteCameraRotation(const wchar_t* path, CameraRotation mode) {
    const bool independent = mode == CameraRotation::Independent;
    const auto* inactiveKey = independent ? HighFrequencyCameraKey : IndependentCameraRotationKey;
    const auto* activeKey = independent ? IndependentCameraRotationKey : HighFrequencyCameraKey;
    // Clear the inactive key first to avoid enabling both modes on a partial write.
    return WriteBool(path, inactiveKey, false) && WriteBool(path, activeKey, mode != CameraRotation::Original);
}

inline constexpr wchar_t HudAspectModeKey[] = L"HUDAspectMode";
inline constexpr wchar_t LegacyHudAspectKey[] = L"PreserveHUDAspectRatio";

inline hud_aspect_ratio::Mode ReadHudAspectMode(const wchar_t* path) {
    return hud_aspect_ratio::ResolveMode(
        static_cast<int>(GetPrivateProfileIntW(Section, HudAspectModeKey, -1, path)),
        static_cast<int>(GetPrivateProfileIntW(Section, LegacyHudAspectKey, -1, path)));
}

inline bool WriteHudAspectMode(const wchar_t* path, hud_aspect_ratio::Mode mode) {
    const wchar_t value[]{static_cast<wchar_t>(L'0' + static_cast<int>(mode)), L'\0'};
    return WritePrivateProfileStringW(Section, HudAspectModeKey, value, path) != 0;
}

inline constexpr wchar_t ModelDetailKey[] = L"ModelDetailMultiplier";

inline model_detail::Profile ReadModelDetail(const wchar_t* path) {
    return model_detail::ParseProfile(
        static_cast<int>(GetPrivateProfileIntW(Section, ModelDetailKey, 1, path)));
}

inline bool WriteModelDetail(const wchar_t* path, model_detail::Profile profile) {
    const wchar_t value[]{static_cast<wchar_t>(L'0' + static_cast<int>(profile)), L'\0'};
    return WritePrivateProfileStringW(Section, ModelDetailKey, value, path) != 0;
}

}  // namespace patch_settings
