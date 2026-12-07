#include <windows.h>
#include <commctrl.h>
#include <shlwapi.h>

#include <algorithm>
#include <array>

#include "player_config_resource.h"
#include "crosshair_editor.h"
#include "aimpoint_editor.h"
#include "name_editor.h"
#include "hud_aspect_ratio.h"

namespace {
constexpr wchar_t kWindowClass[] = L"BhdPlayerConfigWindow";
constexpr wchar_t kSettingsPageClass[] = L"BhdSettingsPage";
constexpr wchar_t kIniName[] = L"bhd_player_config.ini";
constexpr wchar_t kSection[] = L"PatchGroups";
constexpr int kTabId = 100;
constexpr int kApplyId = 101;
constexpr int kLoadCrosshairId = 102;
constexpr int kDefaultsId = 103;
constexpr int kHudAspectId = 104;
constexpr int kFirstSettingId = 1000;
constexpr int kFirstRecommendationId = 3000;
constexpr int kFirstTelemetryLabelId = 4000;
constexpr size_t kCameraRotationSetting = 9;
constexpr wchar_t kIndependentRotationKey[] = L"IndependentCameraRotation";

struct Setting {
    const wchar_t* key;
    const wchar_t* title;
    const wchar_t* description;
    bool defaultValue;
    bool recommended;
    bool telemetry = false;
};

constexpr std::array<Setting, 36> kSettings{{
    {L"BorderlessFullscreen", L"Borderless fullscreen", L"Runs the game in a borderless window covering the monitor.", true, false},
    {L"ForceDesktopResolution", L"Force desktop resolution", L"Uses the monitor resolution while borderless mode is enabled.", true, false},
    {L"UseCorrectAspectFOV", L"Correct aspect-ratio FOV", L"Corrects first-person FOV for widescreen render resolutions.", true, true},
    {L"AdaptiveScreenCenter", L"Adaptive screen center", L"Uses the game window center for the original mouse input routine.", true, true},
    {L"RawMouseInput", L"Raw mouse input", L"Uses Windows Raw Input for relative mouse movement.", true, true},
    {L"MouseScalingFix", L"Mouse scaling fix", L"Corrects fixed-point rounding, especially while scoped.", true, true},
    {L"MousescaleFix", L"Mousescale fix", L"Makes queries safe and preserves command changes across mission loads.", true, true},
    {L"ScaleCursorClipToResolution", L"Scale cursor confinement", L"Uses the current resolution for cursor confinement bounds.", true, true},
    {L"RestoreCursorClip", L"Restore cursor confinement", L"Restores confinement after focus, display or window changes.", true, true},
    {L"HighFrequencyCamera", L"Camera rotation", L"High-frequency modes require Raw Mouse Input. Independent rotation is experimental.", false, false},
    {L"HighFrequencyCameraPosition", L"Camera position interpolation", L"Smooths first-person camera movement. Adds up to 4 ms (fast) or 16 ms (slow) of visual delay.", false, false},
    {L"HighFrequencyCameraPositionExtrapolation", L"Camera position extrapolation", L"Predicts first-person movement between updates. Takes precedence over interpolation.", true, false},
    {L"HighFrequencyViewmodel", L"High-frequency viewmodel", L"Makes first-person hands and weapons follow the smooth camera.", true, false},
    {L"CameraTelemetry", L"Camera telemetry", L"Records native and rendered camera position and rotation to CSV. Restart the game.", false, false, true},
    {L"RemotePlayerInterpolation", L"Remote player interpolation", L"Smooths remote on-foot movement and network corrections with a nominal 16 ms visual delay.", true, false},
    {L"RemotePlayerAnimationInterpolation", L"Remote player animation interpolation", L"Smooths the poses of remote players on foot between game updates.", true, false},
    {L"RemotePlayerInterpolationTelemetry", L"Remote player interpolation telemetry", L"Records remote movement, animation and network corrections to CSV. Restart the game.", false, false, true},
    {L"AudioVolumeFix", L"Audio volume fix", L"Preserves the balance of layered sound effects, dialogue and rotor sounds when reducing volume.", true, true},
    {L"SmoothAnimationBlendInterruptions", L"Smooth animation blend interruptions", L"Starts interrupted movement blends from the current pose and displacement.", true, true},
    {L"AdaptiveBlendDuration", L"Adaptive blend duration", L"Shortens interrupted blends based on the existing target weight. Requires smooth blend interruptions.", true, true},
    {L"PreserveNativeMovementTaps", L"Preserve native movement taps", L"Preserves original movement for isolated and consecutive taps from idle.", true, true},
    {L"PixelPerfectCrosshair", L"Pixel-perfect crosshair", L"Draws the crosshair at its native texture size.", true, false},
    {L"SightAspectRatioCorrection", L"Sight aspect ratio correction", L"Preserves the proportions of weapon sights, Aimpoints, glow and scope reticles.", true, false},
    {L"RadarPSPLabels", L"Radar PSP labels", L"Displays Tactical Map letters on visible PSP icons in the radar.", true, false},
    {L"RadarPSPLabelsExtended", L"Extended radar PSP labels", L"Draws PSP letters above the compass ring, with off-radar bearings at 70% opacity. Requires Radar PSP labels.", true, false},
    {L"RadarViewportFix", L"Radar viewport fix", L"Removes the radar viewport border with driver FXAA while retaining original circular clipping.", true, false},
    {L"FriendlyTagsCrosshairFade", L"Friendly tags crosshair fade", L"Reduces friendly tag opacity near the crosshair while preserving native distance fading.", true, false},
    {L"AllowHighResolutionFonts", L"Allow high-resolution fonts", L"Loads compatible FNT0 atlases from 256 through 4096 pixels.", true, true},
    {L"ParticleVertexWriteOnlyFix", L"Particle vertex buffer write-only fix", L"Calculates particle quad positions in CPU memory before writing to the graphics buffer.", true, true},
    {L"ParticleDepthSortOptimization", L"Particle depth sort optimization", L"Speeds up transparent particle sorting while retaining native ordering.", true, false},
    {L"ParticleBatchingOptimization", L"Particle batching optimization", L"Groups consecutive particles with identical rendering materials without reordering them.", true, false},
    {L"ParticleBatchingTelemetry", L"Particle batching telemetry", L"Collects diagnostic counters for particle batching. Disable for clean benchmarks.", false, false, true},
    {L"ParticleBufferUploadOptimization", L"Particle buffer upload optimization", L"Uploads particle geometry in larger batches while preserving native draw order.", true, false},
    {L"ParticleBufferUploadTelemetry", L"Particle buffer upload telemetry", L"Collects diagnostic counters for particle buffer uploads. Disable for clean benchmarks.", false, false, true},
    {L"UnlockMenusFPS", L"Unlock menus FPS", L"Removes the native menu frame cap; multiplayer host FPS remains capped.", true, false},
    {L"HighFrequencyMenuCursor", L"High-frequency menu cursor", L"Updates the menu cursor every rendered frame using Raw Input when available.", true, false},
}};

struct SettingCategory {
    const wchar_t* title;
    size_t firstSetting;
    size_t settingCount;
};

constexpr std::array<SettingCategory, 10> kCategories{{
    {L"Display", 0, 4},
    {L"Mouse && Cursor", 4, 5},
    {L"Camera && Viewmodel", 9, 5},
    {L"Multiplayer", 14, 3},
    {L"Audio", 17, 1},
    {L"Movement", 18, 3},
    {L"HUD", 21, 6},
    {L"Fonts", 27, 1},
    {L"Graphics && Performance", 28, 6},
    {L"Menus", 34, 2},
}};

constexpr int kCategoryTopPadding = 26;
constexpr int kSettingRowHeight = 54;
constexpr int kCategoryBottomPadding = 10;
constexpr int kCategoryGap = 12;

HWND gTab = nullptr;
HWND gSettingsPage = nullptr;
HWND gSettingsScrollbar = nullptr;
HWND gCrosshairPage = nullptr;
HWND gAimpointPage = nullptr;
HWND gHudPage = nullptr;
HWND gNamePage = nullptr;
HWND gHudAspect = nullptr;
int gAppliedHudAspect = int(hud_aspect_ratio::DefaultMode);
HWND gStatus = nullptr;
HFONT gFont = nullptr;
HFONT gBoldFont = nullptr;
wchar_t gIniPath[MAX_PATH] = {};
std::array<HWND, kSettings.size()> gSettingCheckboxes{};
std::array<HWND, kSettings.size()> gSettingDescriptions{};
std::array<HWND, kSettings.size()> gRecommendationLabels{};
std::array<HWND, kSettings.size()> gTelemetryLabels{};
std::array<int, kSettings.size()> gSettingTitleWidths{};
std::array<bool, kSettings.size()> gAppliedSettings{};
enum CameraRotation { OriginalRotation, HighFrequencyRotation, IndependentRotation };
int gAppliedCameraRotation = IndependentRotation;
bool gCameraRotationConflict = false;
int gSettingsScrollPosition = 0;
int gWheelRemainder = 0;

void ApplyFont(HWND control) {
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(gFont), TRUE);
}

HWND MakeControl(HWND parent, const wchar_t* className, const wchar_t* text, DWORD style,
                 int x, int y, int width, int height, int id = 0) {
    HWND control = CreateWindowExW(0, className, text, WS_CHILD | WS_VISIBLE | style,
                                   x, y, width, height, parent,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   GetModuleHandleW(nullptr), nullptr);
    ApplyFont(control);
    return control;
}

void BuildIniPath() {
    const DWORD length = GetModuleFileNameW(nullptr, gIniPath, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        lstrcpynW(gIniPath, L".\\bhd_player_config.ini", MAX_PATH);
        return;
    }
    PathRemoveFileSpecW(gIniPath);
    PathAppendW(gIniPath, kIniName);
}

void SetStatus(const wchar_t* text) {
    SetWindowTextW(gStatus, text);
}

bool SettingEnabled(size_t index) {
    return IsDlgButtonChecked(gSettingsPage, kFirstSettingId + static_cast<int>(index)) == BST_CHECKED;
}

int SelectedCameraRotation() {
    return static_cast<int>(SendMessageW(gSettingCheckboxes[kCameraRotationSetting], CB_GETCURSEL, 0, 0));
}

bool HasPendingSettings() {
    if (gCameraRotationConflict || SelectedCameraRotation() != gAppliedCameraRotation) return true;
    for (size_t index = 0; index < kSettings.size(); ++index) {
        if (index == kCameraRotationSetting) continue;
        if (SettingEnabled(index) != gAppliedSettings[index]) return true;
    }
    return false;
}

int HudAspectMode() {
    const int index=static_cast<int>(SendMessageW(gHudAspect, CB_GETCURSEL, 0, 0));
    return index>=0 && index<=5 ? int(hud_aspect_ratio::SelectionToMode(index)) : -1;
}

void UpdateApplyButton() {
    const int selected = TabCtrl_GetCurSel(gTab);
    EnableWindow(GetDlgItem(GetParent(gTab), kApplyId),
                 selected == 1 || (selected == 0 && HasPendingSettings()) ||
                 (selected == 2 && aimpoint_editor::Pending()) ||
                 (selected == 3 && HudAspectMode() != gAppliedHudAspect) || (selected == 4 && name_editor::Pending()));
}

void NameChanged() { UpdateApplyButton(); SetStatus(name_editor::Status()); }
void AimpointChanged() {
    UpdateApplyButton();
    SetStatus(aimpoint_editor::Pending() ? L"Changes pending. Click Apply." : L"No pending changes.");
}

void LoadSettings(bool defaultsOnly) {
    for (size_t index = 0; index < kSettings.size(); ++index) {
        const auto& setting = kSettings[index];
        const bool enabled = defaultsOnly
            ? setting.defaultValue
            : GetPrivateProfileIntW(kSection, setting.key, setting.defaultValue ? 1 : 0, gIniPath) != 0;
        if (index == kCameraRotationSetting) {
            // Preserve explicit legacy selections; use Independent when neither key exists.
            const bool hasLegacyRotation = GetPrivateProfileIntW(kSection, setting.key, 2, gIniPath) != 2;
            const bool independent = defaultsOnly ||
                GetPrivateProfileIntW(kSection, kIndependentRotationKey,
                                      hasLegacyRotation ? 0 : 1, gIniPath) != 0;
            const int rotation = independent ? IndependentRotation :
                (enabled ? HighFrequencyRotation : OriginalRotation);
            if (!defaultsOnly) {
                gAppliedCameraRotation = rotation;
                gCameraRotationConflict = enabled && independent;
            }
            SendMessageW(gSettingCheckboxes[index], CB_SETCURSEL, rotation, 0);
            continue;
        }
        if (!defaultsOnly) gAppliedSettings[index] = enabled;
        CheckDlgButton(gSettingsPage, kFirstSettingId + static_cast<int>(index),
                       enabled ? BST_CHECKED : BST_UNCHECKED);
    }
    UpdateApplyButton();
    SetStatus(defaultsOnly
        ? (HasPendingSettings() ? L"Default values loaded. Click Apply." : L"Default values already applied.")
        : L"Settings loaded from bhd_player_config.ini.");
}

void SaveSettings(HWND owner) {
    if (!HasPendingSettings()) return;
    bool saved = true;
    for (size_t index = 0; index < kSettings.size(); ++index) {
        if (index == kCameraRotationSetting) {
            const int rotation = SelectedCameraRotation();
            if (rotation == gAppliedCameraRotation && !gCameraRotationConflict) continue;
            const bool independent = rotation == IndependentRotation;
            // Write the inactive key first so switching modes cannot enable both.
            const auto* firstKey = independent ? kSettings[index].key : kIndependentRotationKey;
            const auto* secondKey = independent ? kIndependentRotationKey : kSettings[index].key;
            if (WritePrivateProfileStringW(kSection, firstKey, L"0", gIniPath) &&
                WritePrivateProfileStringW(kSection, secondKey,
                    rotation == OriginalRotation ? L"0" : L"1", gIniPath)) {
                gAppliedCameraRotation = rotation;
                gCameraRotationConflict = false;
            } else {
                gCameraRotationConflict = true;
                saved = false;
            }
            continue;
        }
        const bool enabled = SettingEnabled(index);
        if (enabled == gAppliedSettings[index]) continue;
        if (WritePrivateProfileStringW(kSection, kSettings[index].key,
                                       enabled ? L"1" : L"0", gIniPath)) {
            gAppliedSettings[index] = enabled;
        } else {
            saved = false;
        }
    }
    UpdateApplyButton();
    if (saved) {
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, gIniPath);
        SetStatus(L"Applied. Restart the game to use the new settings.");
    } else {
        SetStatus(L"Could not save the configuration file.");
        MessageBoxW(owner,
                    L"BHD Player Config could not write bhd_player_config.ini.\n\n"
                    L"Check that this folder is writable, then try again.",
                    L"Save failed", MB_OK | MB_ICONERROR);
    }
}

void LoadHudAspect() {
    const auto mode=hud_aspect_ratio::ResolveMode(
        static_cast<int>(GetPrivateProfileIntW(kSection, L"HUDAspectMode", -1, gIniPath)),
        static_cast<int>(GetPrivateProfileIntW(kSection, L"PreserveHUDAspectRatio", -1, gIniPath)));
    gAppliedHudAspect=int(mode);
    SendMessageW(gHudAspect, CB_SETCURSEL, hud_aspect_ratio::ModeToSelection(mode), 0);
}

void SaveHudAspect(HWND owner) {
    const int selected = HudAspectMode();
    if (selected<0 || selected>5 || selected == gAppliedHudAspect) return;
    const wchar_t value[]={wchar_t(L'0'+selected),L'\0'};
    if (WritePrivateProfileStringW(kSection, L"HUDAspectMode", value, gIniPath)) {
        gAppliedHudAspect = selected;
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, gIniPath);
        SetStatus(L"Applied. Restart the game to use the new settings.");
    } else {
        SetStatus(L"Could not save the configuration file.");
        MessageBoxW(owner, L"Could not write bhd_player_config.ini.", L"Save failed", MB_OK | MB_ICONERROR);
    }
    UpdateApplyButton();
}

LRESULT CALLBACK HudPageProc(HWND page, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_COMMAND && LOWORD(wp) == kHudAspectId && HIWORD(wp) == CBN_SELCHANGE) {
        UpdateApplyButton();
        SetStatus(HudAspectMode() != gAppliedHudAspect ? L"Changes pending. Click Apply." : L"No pending changes.");
        return 0;
    }
    return DefSubclassProc(page,msg,wp,lp);
}

void ShowSelectedTab() {
    const int selected = TabCtrl_GetCurSel(gTab);
    HWND window = GetParent(gTab);
    ShowWindow(gSettingsPage, selected == 0 ? SW_SHOW : SW_HIDE);
    ShowWindow(gCrosshairPage, selected == 1 ? SW_SHOW : SW_HIDE);
    ShowWindow(gAimpointPage, selected == 2 ? SW_SHOW : SW_HIDE);
    ShowWindow(gHudPage, selected == 3 ? SW_SHOW : SW_HIDE);
    ShowWindow(gNamePage, selected == 4 ? SW_SHOW : SW_HIDE);
    // Keep the active sibling page above the tab background.
    HWND activePage = selected == 0 ? gSettingsPage :
                      selected == 1 ? gCrosshairPage : selected == 2 ? gAimpointPage : selected == 3 ? gHudPage : gNamePage;
    SetWindowPos(activePage, HWND_TOP, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(gStatus, selected != 1 ? SW_SHOW : SW_HIDE);
    if (selected == 2) AimpointChanged();
    if (selected == 4) { name_editor::Activate(); NameChanged(); }
    if (selected == 3) SetStatus(HudAspectMode() != gAppliedHudAspect ? L"Changes pending. Click Apply." : L"No pending changes.");
    ShowWindow(GetDlgItem(window, kDefaultsId), selected == 0 ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(window, kApplyId), SW_SHOW);
    ShowWindow(GetDlgItem(window, kLoadCrosshairId), selected == 1 ? SW_SHOW : SW_HIDE);
    SetWindowTextW(GetDlgItem(window, kApplyId),
                   selected == 1 ? L"Apply Crosshair" : L"Apply");
    UpdateApplyButton();
}

void Layout(HWND window) {
    RECT client{};
    GetClientRect(window, &client);
    const int margin = 16;
    const int buttonWidth = 92;
    const int buttonHeight = 30;
    const int bottomY = client.bottom - margin - buttonHeight;
    MoveWindow(gTab, margin, margin, client.right - margin * 2, bottomY - margin * 2, TRUE);

    RECT pageRect{};
    GetClientRect(gTab, &pageRect);
    TabCtrl_AdjustRect(gTab, FALSE, &pageRect);
    MapWindowPoints(gTab, window, reinterpret_cast<POINT*>(&pageRect), 2);
    MoveWindow(gSettingsPage, pageRect.left, pageRect.top,
               pageRect.right - pageRect.left, pageRect.bottom - pageRect.top, TRUE);
    MoveWindow(gCrosshairPage, pageRect.left, pageRect.top,
               pageRect.right - pageRect.left, pageRect.bottom - pageRect.top, TRUE);
    MoveWindow(gAimpointPage, pageRect.left, pageRect.top,
               pageRect.right - pageRect.left, pageRect.bottom - pageRect.top, TRUE);
    MoveWindow(gHudPage, pageRect.left, pageRect.top,
               pageRect.right - pageRect.left, pageRect.bottom - pageRect.top, TRUE);

    MoveWindow(gNamePage, pageRect.left, pageRect.top, pageRect.right-pageRect.left, pageRect.bottom-pageRect.top, TRUE);
    const bool crosshair = TabCtrl_GetCurSel(gTab) == 1;
    const int saveWidth = crosshair ? 120 : buttonWidth;
    const int reloadWidth = crosshair ? 170 : buttonWidth;
    MoveWindow(GetDlgItem(window, kApplyId), client.right - margin - saveWidth, bottomY,
               saveWidth, buttonHeight, TRUE);
    MoveWindow(GetDlgItem(window, kLoadCrosshairId), client.right - margin * 2 - saveWidth - reloadWidth,
               bottomY, reloadWidth, buttonHeight, TRUE);
    MoveWindow(GetDlgItem(window, kDefaultsId), client.right - margin * 2 - buttonWidth * 2,
               bottomY, buttonWidth, buttonHeight, TRUE);
    MoveWindow(gStatus, margin, bottomY + 6,
               client.right - margin * 4 - buttonWidth * 2, 22, TRUE);
}

int SettingsContentHeight() {
    int height = kCategoryGap;
    for (const auto& category : kCategories) {
        height += kCategoryTopPadding
            + static_cast<int>(category.settingCount) * kSettingRowHeight
            + kCategoryBottomPadding + kCategoryGap;
    }
    return height;
}

void LayoutSettingsControls() {
    if (!gSettingsPage || !gSettingsScrollbar) return;

    RECT client{};
    GetClientRect(gSettingsPage, &client);
    const int scrollbarWidth = GetSystemMetrics(SM_CXVSCROLL);
    const int contentWidth = std::max(0, static_cast<int>(client.right - client.left) - scrollbarWidth);
    const int contentHeight = std::max(0, static_cast<int>(client.bottom - client.top));
    RECT bar{};
    GetWindowRect(gSettingsScrollbar, &bar);
    MapWindowPoints(nullptr, gSettingsPage, reinterpret_cast<POINT*>(&bar), 2);
    if (bar.left != contentWidth || bar.top != 0 ||
        bar.right - bar.left != scrollbarWidth || bar.bottom - bar.top != contentHeight) {
        SetWindowPos(gSettingsScrollbar, HWND_TOP, contentWidth, 0,
                     scrollbarWidth, contentHeight, SWP_NOACTIVATE);
    }
    // Move all content controls as one batch. Do not paint intermediate
    // positions while the scrollbar's native tracking loop is running.
    HDWP layout = BeginDeferWindowPos(static_cast<int>(kSettings.size() * 3));
    auto move = [&layout](HWND control, int x, int y, int width, int height) {
        if (layout) {
            layout = DeferWindowPos(layout, control, nullptr, x, y, width, height,
                SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        } else {
            SetWindowPos(control, nullptr, x, y, width, height,
                         SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        }
    };
    int categoryY = kCategoryGap - gSettingsScrollPosition;

    for (size_t categoryIndex = 0; categoryIndex < kCategories.size(); ++categoryIndex) {
        const auto& category = kCategories[categoryIndex];
        const int categoryHeight = kCategoryTopPadding
            + static_cast<int>(category.settingCount) * kSettingRowHeight
            + kCategoryBottomPadding;

        for (size_t item = 0; item < category.settingCount; ++item) {
            const size_t settingIndex = category.firstSetting + item;
            const int settingY = categoryY + kCategoryTopPadding
                + static_cast<int>(item) * kSettingRowHeight;
            const int checkboxWidth = std::min(
                gSettingTitleWidths[settingIndex] + 22,
                contentWidth > 48 ? contentWidth - 48 : 0);
            if (settingIndex == kCameraRotationSetting) {
                const int left = 24 + gSettingTitleWidths[settingIndex] + 12;
                move(gRecommendationLabels[settingIndex], 24, settingY + 3,
                     gSettingTitleWidths[settingIndex] + 4, 19);
                move(gSettingCheckboxes[settingIndex], left, settingY,
                     std::clamp(contentWidth - left - 20, 0, 300), 150);
            } else if (kSettings[settingIndex].telemetry) {
                move(gSettingCheckboxes[settingIndex], 24, settingY, 20, 21);
                move(gTelemetryLabels[settingIndex], 46, settingY + 2,
                     std::min(gSettingTitleWidths[settingIndex] + 6,
                              std::max(0, contentWidth - 66)), 19);
            } else {
                move(gSettingCheckboxes[settingIndex], 24, settingY, checkboxWidth, 21);
            }
            if (settingIndex != kCameraRotationSetting && gRecommendationLabels[settingIndex]) {
                const int recommendationX = 24 + checkboxWidth + 5;
                move(gRecommendationLabels[settingIndex], recommendationX, settingY + 2,
                     contentWidth > recommendationX + 8
                         ? contentWidth - recommendationX - 8 : 0, 19);
            }
            move(gSettingDescriptions[settingIndex], 46, settingY + 22,
                 contentWidth > 70 ? contentWidth - 70 : 0, 28);
        }
        categoryY += categoryHeight + kCategoryGap;
    }
    if (layout) EndDeferWindowPos(layout);

    // WM_PAINT may be deferred while the system scrollbar owns the mouse.
    // Force the page and visible children to paint now, not on button-up.
    // Exclude the scrollbar itself so native thumb tracking is undisturbed.
    RECT contentRect{0, 0, contentWidth, contentHeight};
    RedrawWindow(gSettingsPage, &contentRect, nullptr,
                 RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

void SetSettingsScrollPosition(int requestedPosition) {
    if (!gSettingsPage || !gSettingsScrollbar) return;
    RECT client{};
    GetClientRect(gSettingsPage, &client);
    const int clientHeight = static_cast<int>(client.bottom - client.top);
    const int maximum = std::max(0, SettingsContentHeight() - clientHeight);
    gSettingsScrollPosition = std::max(0, std::min(requestedPosition, maximum));

    SCROLLINFO info{sizeof(info)};
    info.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    info.nMin = 0;
    info.nMax = SettingsContentHeight() - 1;
    info.nPage = static_cast<UINT>(std::max(0, clientHeight));
    info.nPos = gSettingsScrollPosition;
    SetScrollInfo(gSettingsScrollbar, SB_CTL, &info, TRUE);
    LayoutSettingsControls();
}

// Paint category frames directly on the page, behind all child controls.
 // Native group-box siblings overlap their contents and may retain old
 // pixels while the content is moved during scrollbar tracking.
void PaintSettingsBackground(HWND page) {
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(page, &paint);
    RECT client{};
    GetClientRect(page, &client);
    const int width = std::max(0, static_cast<int>(client.right) - GetSystemMetrics(SM_CXVSCROLL));
    RECT area{0, 0, width, client.bottom};
    FillRect(dc, &area, GetSysColorBrush(COLOR_BTNFACE));
    const HGDIOBJ oldFont = SelectObject(dc, gFont);
    SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
    SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
    SetBkMode(dc, OPAQUE);
    int y = kCategoryGap - gSettingsScrollPosition;
    for (const auto& category : kCategories) {
        const int height = kCategoryTopPadding + static_cast<int>(category.settingCount) *
            kSettingRowHeight + kCategoryBottomPadding;
        if (y + height > 0 && y < client.bottom && width > 16) {
            RECT frame{8, y + 7, width - 8, y + height};
            DrawEdge(dc, &frame, EDGE_ETCHED, BF_RECT);
            SIZE size{};
            GetTextExtentPoint32W(dc, category.title, lstrlenW(category.title), &size);
            RECT label{16, y, 22 + size.cx, y + size.cy};
            ExtTextOutW(dc, 19, y, ETO_OPAQUE, &label, category.title,
                        lstrlenW(category.title), nullptr);
        }
        y += height + kCategoryGap;
    }
    SelectObject(dc, oldFont);
    EndPaint(page, &paint);
}

LRESULT CALLBACK SettingsPageProc(HWND page, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_ERASEBKGND:
            // WM_PAINT clears the complete invalid background itself.
            return 1;
        case WM_PAINT:
            PaintSettingsBackground(page);
            return 0;
        case WM_SIZE:
            SetSettingsScrollPosition(gSettingsScrollPosition);
            return 0;
        case WM_VSCROLL: {
            if (reinterpret_cast<HWND>(lParam) != gSettingsScrollbar) break;
            int position = gSettingsScrollPosition;
            RECT client{};
            GetClientRect(page, &client);
            const int clientHeight = static_cast<int>(client.bottom - client.top);
            switch (LOWORD(wParam)) {
                case SB_LINEUP: position -= 32; break;
                case SB_LINEDOWN: position += 32; break;
                case SB_PAGEUP: position -= std::max(32, clientHeight - 32); break;
                case SB_PAGEDOWN: position += std::max(32, clientHeight - 32); break;
                case SB_THUMBPOSITION:
                    position = HIWORD(wParam); break;
                case SB_THUMBTRACK: {
                    SCROLLINFO info{sizeof(info)};
                    info.fMask = SIF_TRACKPOS;
                    if (!GetScrollInfo(gSettingsScrollbar, SB_CTL, &info)) return 0;
                    position = info.nTrackPos;
                    break;
                }
                case SB_TOP: position = 0; break;
                case SB_BOTTOM: position = SettingsContentHeight(); break;
                default: return 0;
            }
            SetSettingsScrollPosition(position);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            gWheelRemainder += GET_WHEEL_DELTA_WPARAM(wParam);
            const int steps = gWheelRemainder / WHEEL_DELTA;
            gWheelRemainder %= WHEEL_DELTA;
            if (steps) SetSettingsScrollPosition(gSettingsScrollPosition - steps * 96);
            return 0;
        }
        case WM_COMMAND:
            if (HIWORD(wParam) == STN_CLICKED &&
                LOWORD(wParam) >= kFirstTelemetryLabelId &&
                LOWORD(wParam) < kFirstTelemetryLabelId + static_cast<int>(kSettings.size())) {
                const size_t index = LOWORD(wParam) - kFirstTelemetryLabelId;
                if (kSettings[index].telemetry) {
                    SetFocus(gSettingCheckboxes[index]);
                    SendMessageW(gSettingCheckboxes[index], BM_CLICK, 0, 0);
                    return 0;
                }
            }
            if ((HIWORD(wParam) == BN_CLICKED ||
                 (HIWORD(wParam) == CBN_SELCHANGE &&
                  LOWORD(wParam) == kFirstSettingId + kCameraRotationSetting)) &&
                LOWORD(wParam) >= kFirstSettingId &&
                LOWORD(wParam) < kFirstSettingId + static_cast<int>(kSettings.size())) {
                UpdateApplyButton();
                SetStatus(HasPendingSettings() ? L"Changes pending. Click Apply."
                                               : L"No pending changes.");
                return 0;
            }
            break;
        case WM_CTLCOLORSTATIC: {
            const int controlId = GetDlgCtrlID(reinterpret_cast<HWND>(lParam));
            if (controlId >= kFirstTelemetryLabelId &&
                controlId < kFirstTelemetryLabelId + static_cast<int>(kSettings.size())) {
                HDC dc = reinterpret_cast<HDC>(wParam);
                SetTextColor(dc, RGB(190, 88, 0));
                SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
            }
            if (controlId >= kFirstRecommendationId &&
                controlId < kFirstRecommendationId + static_cast<int>(kSettings.size())) {
                HDC deviceContext = reinterpret_cast<HDC>(wParam);
                const size_t settingIndex = static_cast<size_t>(controlId - kFirstRecommendationId);
                SetTextColor(deviceContext,
                             kSettings[settingIndex].recommended
                                 ? RGB(0, 128, 0)
                                 : RGB(180, 0, 0));
                SetBkColor(deviceContext, GetSysColor(COLOR_BTNFACE));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
            }
            break;
        }
    }
    return DefWindowProcW(page, message, wParam, lParam);
}

void CreateSettingsControls(HWND page) {
    gSettingsScrollbar = MakeControl(page, L"SCROLLBAR", L"", SBS_VERT, 0, 0, 0, 0);
    for (size_t index = 0; index < kSettings.size(); ++index) {
        if (index == kCameraRotationSetting) {
            gRecommendationLabels[index] = MakeControl(
                page, L"STATIC", kSettings[index].title, SS_LEFT, 0, 0, 0, 0);
        }
        const bool cameraRotation = index == kCameraRotationSetting;
        gSettingCheckboxes[index] = MakeControl(
            page, cameraRotation ? L"COMBOBOX" : L"BUTTON", cameraRotation ? L"" : kSettings[index].title,
            (cameraRotation ? CBS_DROPDOWNLIST : BS_AUTOCHECKBOX) | WS_TABSTOP | WS_CLIPSIBLINGS,
            0, 0, 0, 0,
            kFirstSettingId + static_cast<int>(index));
        SendMessageW(gSettingCheckboxes[index], WM_SETFONT,
                     reinterpret_cast<WPARAM>(gBoldFont), TRUE);
        gSettingDescriptions[index] = MakeControl(
            page, L"STATIC", kSettings[index].description, SS_LEFT | WS_CLIPSIBLINGS,
            0, 0, 0, 0);
        if (cameraRotation) {
            for (const auto* option : {L"Original", L"High frequency", L"Independent (experimental)"}) {
                SendMessageW(gSettingCheckboxes[index], CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(option));
            }
        } else if (kSettings[index].telemetry) {
            // Keep the native checkbox and its accessible name; show its
            // caption in an adjacent clickable static so themed buttons
            // cannot override the diagnostic text color.
            gTelemetryLabels[index] = MakeControl(page, L"STATIC", kSettings[index].title,
                SS_LEFT | SS_NOTIFY | SS_NOPREFIX | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                kFirstTelemetryLabelId + static_cast<int>(index));
            SendMessageW(gTelemetryLabels[index], WM_SETFONT,
                         reinterpret_cast<WPARAM>(gBoldFont), TRUE);
        } else {
            gRecommendationLabels[index] = MakeControl(
                page, L"STATIC",
                kSettings[index].recommended ? L"(recommended)" : L"(experimental)",
                SS_LEFT | SS_NOPREFIX | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                kFirstRecommendationId + static_cast<int>(index));
        }

        HDC deviceContext = GetDC(page);
        const auto previousFont = SelectObject(deviceContext, gBoldFont);
        SIZE titleSize{};
        GetTextExtentPoint32W(deviceContext, kSettings[index].title,
                              lstrlenW(kSettings[index].title), &titleSize);
        SelectObject(deviceContext, previousFont);
        ReleaseDC(page, deviceContext);
        gSettingTitleWidths[index] = titleSize.cx;
    }
    LayoutSettingsControls();
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_CREATE: {
            gFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
            LOGFONTW boldFontDescription{};
            GetObjectW(gFont, sizeof(boldFontDescription), &boldFontDescription);
            boldFontDescription.lfWeight = FW_BOLD;
            gBoldFont = CreateFontIndirectW(&boldFontDescription);
            if (!gBoldFont) gBoldFont = gFont;
            gTab = MakeControl(window, WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS,
                               0, 0, 0, 0, kTabId);
            constexpr std::array tabs{L"Settings", L"Crosshair", L"Aimpoint", L"HUD", L"Name Editor"};
            for (size_t index = 0; index < tabs.size(); ++index) {
                TCITEMW item{};
                item.mask = TCIF_TEXT;
                item.pszText = const_cast<wchar_t*>(tabs[index]);
                TabCtrl_InsertItem(gTab, static_cast<int>(index), &item);
            }
            gSettingsPage = MakeControl(window, kSettingsPageClass, L"", WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                        0, 0, 0, 0, 0);
            gCrosshairPage = crosshair_editor::Create(window, gFont, gBoldFont);
            gAimpointPage = aimpoint_editor::Create(window, gFont, gBoldFont, AimpointChanged);
            gHudPage = MakeControl(window, L"STATIC", L"", WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 0, 0);
            SetWindowSubclass(gHudPage, HudPageProc, 1, 0);
            MakeControl(gHudPage, L"STATIC", L"HUD aspect ratio", SS_LEFT, 18, 18, 300, 22);
            gHudAspect = MakeControl(gHudPage, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 18, 44, 330, 205, kHudAspectId);
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Adaptive Aspect Ratio"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Original Game (4:3 Stretched)"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"4:3 Non-Stretched"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Widescreen 16:9"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Ultrawide 21:9"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Super Ultrawide 32:9"));
            MakeControl(gHudPage, L"STATIC", L"Adaptive matches the current game resolution. Fixed modes use the selected aspect ratio. In-game windows stay centered.", SS_LEFT, 18, 80, 450, 44);
            gNamePage = name_editor::Create(window, gFont, NameChanged);
            CreateSettingsControls(gSettingsPage);
            gStatus = MakeControl(window, L"STATIC", L"", SS_LEFT, 0, 0, 0, 0);
            MakeControl(window, L"BUTTON", L"Defaults", BS_PUSHBUTTON | WS_TABSTOP, 0, 0, 0, 0, kDefaultsId);
            MakeControl(window, L"BUTTON", L"Load Current Crosshair", BS_PUSHBUTTON | WS_TABSTOP, 0, 0, 0, 0, kLoadCrosshairId);
            MakeControl(window, L"BUTTON", L"Apply", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 0, 0, 0, kApplyId);
            BuildIniPath();
            aimpoint_editor::Load(gIniPath);
            LoadHudAspect();
            LoadSettings(false);
            ShowSelectedTab();
            return 0;
        }
        case WM_SIZE:
            Layout(window);
            return 0;
        case WM_NOTIFY:
            if (reinterpret_cast<NMHDR*>(lParam)->idFrom == kTabId &&
                reinterpret_cast<NMHDR*>(lParam)->code == TCN_SELCHANGE) {
                ShowSelectedTab();
                Layout(window);
                return 0;
            }
            break;
        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case kApplyId:
                    if (TabCtrl_GetCurSel(gTab) == 1) crosshair_editor::SaveCrosshair();
                    else if (TabCtrl_GetCurSel(gTab) == 0) SaveSettings(window);
                    else if (TabCtrl_GetCurSel(gTab) == 2) {
                        if (aimpoint_editor::Save(gIniPath)) SetStatus(L"Applied. Restart the game to use the new settings.");
                        else SetStatus(L"Could not save the aimpoint settings.");
                        UpdateApplyButton();
                    }
                    else if (TabCtrl_GetCurSel(gTab) == 3) SaveHudAspect(window);
                    else if (TabCtrl_GetCurSel(gTab) == 4) { name_editor::Save(); NameChanged(); }
                    return 0;
                case kLoadCrosshairId:
                    if (TabCtrl_GetCurSel(gTab) == 1) crosshair_editor::LoadCurrentCrosshair();
                    return 0;
                case kDefaultsId: LoadSettings(true); return 0;
            }
            break;
        case WM_MOUSEWHEEL:
            if (TabCtrl_GetCurSel(gTab) == 0) {
                SendMessageW(gSettingsPage, message, wParam, lParam);
                return 0;
            }
            break;
        case WM_DESTROY:
            aimpoint_editor::Destroy();
            crosshair_editor::Destroy();
            if (gBoldFont && gBoldFont != gFont) DeleteObject(gBoldFont);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int showCommand) {
    INITCOMMONCONTROLSEX commonControls{sizeof(commonControls), ICC_TAB_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&commonControls);

    WNDCLASSEXW windowClass{sizeof(windowClass)};
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = static_cast<HICON>(LoadImageW(
        instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = kWindowClass;
    windowClass.hIconSm = static_cast<HICON>(LoadImageW(
        instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    if (!RegisterClassExW(&windowClass)) return 1;

    WNDCLASSEXW settingsPageClass{sizeof(settingsPageClass)};
    settingsPageClass.lpfnWndProc = SettingsPageProc;
    settingsPageClass.hInstance = instance;
    settingsPageClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    settingsPageClass.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    settingsPageClass.lpszClassName = kSettingsPageClass;
    if (!RegisterClassExW(&settingsPageClass)) return 1;

    HWND window = CreateWindowExW(0, kWindowClass, L"BHD Player Config",
                                  WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX,
                                  CW_USEDEFAULT, CW_USEDEFAULT, 1100, 720,
                                  nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    ShowWindow(window, showCommand);
    UpdateWindow(window);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    return static_cast<int>(message.wParam);
}
