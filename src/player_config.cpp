#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <array>
#include <optional>

#include "player_config_resource.h"
#include "crosshair_editor.h"
#include "aimpoint_editor.h"
#include "name_editor.h"
#include "patch_settings.h"
#include "server_settings_page.h"

namespace {
using patch_settings::CameraRotation;
using patch_settings::Toggle;
using model_detail::Profile;

constexpr wchar_t kWindowClass[] = L"BhdPlayerConfigWindow";
constexpr wchar_t kSettingsPageClass[] = L"BhdSettingsPage";
constexpr int kTabId = 100;
constexpr int kApplyId = 101;
constexpr int kLoadCrosshairId = 102;
constexpr int kDefaultsId = 103;
constexpr int kHudAspectId = 104;
constexpr int kFirstSettingId = 1000;
constexpr int kFirstRecommendationId = 3000;
constexpr int kFirstTelemetryLabelId = 4000;

enum class SettingChoice { None, CameraRotation, ModelDetail };

struct Setting {
    std::optional<Toggle> toggle;
    const wchar_t* title;
    const wchar_t* description;
    bool recommended;
    bool telemetry = false;
    SettingChoice choice = SettingChoice::None;
};

constexpr std::array<Setting, 37> kSettings{{
    {Toggle::BorderlessFullscreen, L"Borderless fullscreen", L"Runs the game in a borderless window covering the monitor.", false},
    {Toggle::ForceDesktopResolution, L"Force desktop resolution", L"Uses the monitor resolution while borderless mode is enabled.", false},
    {Toggle::UseCorrectAspectFOV, L"Correct aspect-ratio FOV", L"Corrects first-person FOV for widescreen render resolutions.", true},
    {Toggle::AdaptiveScreenCenter, L"Adaptive screen center", L"Uses the game window center for the original mouse input routine.", true},
    {Toggle::RawMouseInput, L"Raw mouse input", L"Uses Windows Raw Input for relative mouse movement.", true},
    {Toggle::MouseScalingFix, L"Mouse scaling fix", L"Corrects fixed-point rounding, especially while scoped.", true},
    {Toggle::MousescaleFix, L"Mousescale fix", L"Makes queries safe and preserves command changes across mission loads.", true},
    {Toggle::ScaleCursorClipToResolution, L"Scale cursor confinement", L"Uses the current resolution for cursor confinement bounds.", true},
    {Toggle::RestoreCursorClip, L"Restore cursor confinement", L"Restores confinement after focus, display or window changes.", true},
    {std::nullopt, L"Camera rotation", L"High-frequency modes require Raw Mouse Input. Independent rotation is experimental.", false, false, SettingChoice::CameraRotation},
    {Toggle::HighFrequencyCameraPosition, L"Camera position interpolation", L"Smooths first-person camera movement. Adds up to 4 ms (fast) or 16 ms (slow) of visual delay.", false},
    {Toggle::HighFrequencyCameraPositionExtrapolation, L"Camera position extrapolation", L"Predicts first-person movement between updates. Takes precedence over interpolation.", false},
    {Toggle::HighFrequencyViewmodel, L"High-frequency viewmodel", L"Makes first-person hands and weapons follow the smooth camera.", false},
    {Toggle::CameraTelemetry, L"Camera telemetry", L"Records native and rendered camera position and rotation to CSV. Restart the game.", false, true},
    {Toggle::RemotePlayerInterpolation, L"Remote player interpolation", L"Smooths remote on-foot movement and network corrections with a nominal 16 ms visual delay.", false},
    {Toggle::RemotePlayerAnimationInterpolation, L"Remote player animation interpolation", L"Smooths the poses of remote players on foot between game updates.", false},
    {Toggle::RemotePlayerInterpolationTelemetry, L"Remote player interpolation telemetry", L"Records remote movement, animation and network corrections to CSV. Restart the game.", false, true},
    {Toggle::AudioVolumeFix, L"Audio volume fix", L"Preserves the balance of layered sound effects, dialogue and rotor sounds when reducing volume.", true},
    {Toggle::SmoothAnimationBlendInterruptions, L"Smooth animation blend interruptions", L"Starts interrupted movement blends from the current pose and displacement.", true},
    {Toggle::AdaptiveBlendDuration, L"Adaptive blend duration", L"Shortens interrupted blends based on the existing target weight. Requires smooth blend interruptions.", true},
    {Toggle::PreserveNativeMovementTaps, L"Preserve native movement taps", L"Preserves original movement for isolated and consecutive taps from idle.", true},
    {Toggle::PixelPerfectCrosshair, L"Pixel-perfect crosshair", L"Draws the crosshair at its native texture size.", false},
    {Toggle::SightAspectRatioCorrection, L"Sight aspect ratio correction", L"Preserves the proportions of weapon sights, Aimpoints, glow and scope reticles.", false},
    {Toggle::RadarPSPLabels, L"Radar PSP labels", L"Displays Tactical Map letters on visible PSP icons in the radar.", false},
    {Toggle::RadarPSPLabelsExtended, L"Extended radar PSP labels", L"Draws PSP letters above the compass ring, with off-radar bearings at 70% opacity. Requires Radar PSP labels.", false},
    {Toggle::RadarViewportFix, L"Radar viewport fix", L"Removes the radar viewport border with driver FXAA while retaining original circular clipping.", false},
    {Toggle::FriendlyTagsCrosshairFade, L"Friendly tags crosshair fade", L"Reduces friendly tag opacity near the crosshair while preserving native distance fading.", false},
    {Toggle::AllowHighResolutionFonts, L"Allow high-resolution fonts", L"Loads compatible FNT0 atlases from 256 through 4096 pixels.", true},
    {std::nullopt, L"3DI model detail", L"Keeps detailed meshes visible farther away. Original follows the in-game Object Detail setting.", false, false, SettingChoice::ModelDetail},
    {Toggle::ParticleVertexWriteOnlyFix, L"Particle vertex buffer write-only fix", L"Calculates particle quad positions in CPU memory before writing to the graphics buffer.", true},
    {Toggle::ParticleDepthSortOptimization, L"Particle depth sort optimization", L"Speeds up transparent particle sorting while retaining native ordering.", false},
    {Toggle::ParticleBatchingOptimization, L"Particle batching optimization", L"Groups consecutive particles with identical rendering materials without reordering them.", false},
    {Toggle::ParticleBatchingTelemetry, L"Particle batching telemetry", L"Collects diagnostic counters for particle batching. Disable for clean benchmarks.", false, true},
    {Toggle::ParticleBufferUploadOptimization, L"Particle buffer upload optimization", L"Uploads particle geometry in larger batches while preserving native draw order.", false},
    {Toggle::ParticleBufferUploadTelemetry, L"Particle buffer upload telemetry", L"Collects diagnostic counters for particle buffer uploads. Disable for clean benchmarks.", false, true},
    {Toggle::UnlockMenusFPS, L"Unlock menus FPS", L"Removes the native menu frame cap; multiplayer host FPS remains capped.", false},
    {Toggle::HighFrequencyMenuCursor, L"High-frequency menu cursor", L"Updates the menu cursor every rendered frame using Raw Input when available.", false},
}};

constexpr size_t ChoiceIndex(SettingChoice choice) {
    for (size_t i = 0; i < kSettings.size(); ++i) {
        if (kSettings[i].choice == choice) return i;
    }
    return kSettings.size();
}
constexpr size_t kCameraRotationSetting = ChoiceIndex(SettingChoice::CameraRotation);
constexpr size_t kModelDetailSetting = ChoiceIndex(SettingChoice::ModelDetail);
static_assert(kCameraRotationSetting < kSettings.size() && kModelDetailSetting < kSettings.size());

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
    {L"Graphics && Performance", 28, 7},
    {L"Menus", 35, 2},
}};

constexpr int kCategoryTopPadding = 26;
constexpr int kSettingRowHeight = 54;
constexpr int kCategoryBottomPadding = 10;
constexpr int kCategoryGap = 12;

enum class Tab { Settings, Crosshair, Aimpoint, Hud, NameEditor, ServerSide, Count };

struct TabPage {
    const wchar_t* title;
    HWND window = nullptr;
};

std::array<TabPage, static_cast<size_t>(Tab::Count)> gPages{{
    {L"Settings"}, {L"Crosshair"}, {L"Aimpoint"}, {L"HUD"}, {L"Name Editor"}, {L"Server Side"},
}};
Tab gActiveTab = Tab::Settings;

HWND& Page(Tab tab) {
    return gPages[static_cast<size_t>(tab)].window;
}

struct SettingControls {
    HWND input = nullptr;
    HWND description = nullptr;
    HWND label = nullptr;
    int titleWidth = 0;
    bool applied = false;
};

HWND gTab = nullptr;
HWND gSettingsScrollbar = nullptr;
HWND gHudAspect = nullptr;
int gAppliedHudAspect = int(hud_aspect_ratio::DefaultMode);
HWND gStatus = nullptr;
HFONT gFont = nullptr;
HFONT gBoldFont = nullptr;
wchar_t gIniPath[MAX_PATH] = {};
std::array<SettingControls, kSettings.size()> gSettingControls{};
patch_settings::CameraRotationSetting gAppliedCameraRotation{};
Profile gAppliedModelDetail = Profile::Original;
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

void SetStatus(const wchar_t* text) {
    SetWindowTextW(gStatus, text);
}

bool SettingEnabled(size_t index) {
    return SendMessageW(gSettingControls[index].input, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

CameraRotation SelectedCameraRotation() {
    return static_cast<CameraRotation>(
        SendMessageW(gSettingControls[kCameraRotationSetting].input, CB_GETCURSEL, 0, 0));
}

Profile SelectedModelDetail() {
    const int index = static_cast<int>(SendMessageW(gSettingControls[kModelDetailSetting].input, CB_GETCURSEL, 0, 0));
    return model_detail::ParseProfile(index + static_cast<int>(Profile::Original));
}

bool HasPendingSettings() {
    if (gAppliedCameraRotation.conflictingKeys || SelectedCameraRotation() != gAppliedCameraRotation.mode) return true;
    if (SelectedModelDetail() != gAppliedModelDetail) return true;
    for (size_t index = 0; index < kSettings.size(); ++index) {
        if (!kSettings[index].toggle) continue;
        if (SettingEnabled(index) != gSettingControls[index].applied) return true;
    }
    return false;
}

int HudAspectMode() {
    const int index=static_cast<int>(SendMessageW(gHudAspect, CB_GETCURSEL, 0, 0));
    return index>=0 && index<=5 ? int(hud_aspect_ratio::SelectionToMode(index)) : -1;
}

void UpdateApplyButton() {
    bool enabled = false;
    switch (gActiveTab) {
        case Tab::Settings: enabled = HasPendingSettings(); break;
        case Tab::Crosshair: enabled = true; break;
        case Tab::Aimpoint: enabled = aimpoint_editor::Pending(); break;
        case Tab::Hud: enabled = HudAspectMode() != gAppliedHudAspect; break;
        case Tab::NameEditor: enabled = name_editor::Pending(); break;
        case Tab::ServerSide: enabled = server_settings_page::Pending(); break;
        case Tab::Count: break;
    }
    EnableWindow(GetDlgItem(GetParent(gTab), kApplyId), enabled);
}

void ServerSettingsChanged() {
    UpdateApplyButton();
    SetStatus(server_settings_page::Pending() ? L"Changes pending. Click Apply." : L"No pending changes.");
}

void NameChanged() { UpdateApplyButton(); SetStatus(name_editor::Status()); }
void AimpointChanged() {
    UpdateApplyButton();
    SetStatus(aimpoint_editor::Pending() ? L"Changes pending. Click Apply." : L"No pending changes.");
}

void LoadSettings(bool defaultsOnly) {
    const auto modelDetail = defaultsOnly ? Profile::Original : patch_settings::ReadModelDetail(gIniPath);
    if (!defaultsOnly) gAppliedModelDetail = modelDetail;
    SendMessageW(gSettingControls[kModelDetailSetting].input, CB_SETCURSEL,
                 static_cast<int>(modelDetail) - static_cast<int>(Profile::Original), 0);
    for (size_t index = 0; index < kSettings.size(); ++index) {
        if (index == kModelDetailSetting) continue;
        if (index == kCameraRotationSetting) {
            const auto rotation = defaultsOnly ? patch_settings::CameraRotationSetting{} :
                patch_settings::ReadCameraRotation(gIniPath);
            if (!defaultsOnly) gAppliedCameraRotation = rotation;
            SendMessageW(gSettingControls[index].input, CB_SETCURSEL, static_cast<int>(rotation.mode), 0);
            continue;
        }
        const auto toggle = *kSettings[index].toggle;
        const bool enabled = defaultsOnly ? patch_settings::Describe(toggle).defaultValue :
            patch_settings::ReadToggle(gIniPath, toggle);
        if (!defaultsOnly) gSettingControls[index].applied = enabled;
        SendMessageW(gSettingControls[index].input, BM_SETCHECK,
                     enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    UpdateApplyButton();
    SetStatus(defaultsOnly
        ? (HasPendingSettings() ? L"Default values loaded. Click Apply." : L"Default values already applied.")
        : L"Settings loaded from bhd_player_config.ini.");
}

void SaveSettings(HWND owner) {
    if (!HasPendingSettings()) return;
    bool saved = true;
    const auto modelDetail = SelectedModelDetail();
    if (modelDetail != gAppliedModelDetail) {
        if (patch_settings::WriteModelDetail(gIniPath, modelDetail)) {
            gAppliedModelDetail = modelDetail;
        } else {
            saved = false;
        }
    }
    for (size_t index = 0; index < kSettings.size(); ++index) {
        if (index == kModelDetailSetting) continue;
        if (index == kCameraRotationSetting) {
            const auto rotation = SelectedCameraRotation();
            if (rotation == gAppliedCameraRotation.mode && !gAppliedCameraRotation.conflictingKeys) continue;
            if (patch_settings::WriteCameraRotation(gIniPath, rotation)) {
                gAppliedCameraRotation = {rotation, false};
            } else {
                gAppliedCameraRotation.conflictingKeys = true;
                saved = false;
            }
            continue;
        }
        const bool enabled = SettingEnabled(index);
        if (enabled == gSettingControls[index].applied) continue;
        if (patch_settings::WriteToggle(gIniPath, *kSettings[index].toggle, enabled)) {
            gSettingControls[index].applied = enabled;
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
    const auto mode = patch_settings::ReadHudAspectMode(gIniPath);
    gAppliedHudAspect=int(mode);
    SendMessageW(gHudAspect, CB_SETCURSEL, hud_aspect_ratio::ModeToSelection(mode), 0);
}

void SaveHudAspect(HWND owner) {
    const int selected = HudAspectMode();
    if (selected<0 || selected>5 || selected == gAppliedHudAspect) return;
    if (patch_settings::WriteHudAspectMode(gIniPath, static_cast<hud_aspect_ratio::Mode>(selected))) {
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
    if (selected < 0 || selected >= static_cast<int>(Tab::Count)) return;
    gActiveTab = static_cast<Tab>(selected);
    const HWND activePage = Page(gActiveTab);
    for (const auto& page : gPages) {
        ShowWindow(page.window, page.window == activePage ? SW_SHOW : SW_HIDE);
    }
    // Keep the active sibling page above the tab background.
    SetWindowPos(activePage, HWND_TOP, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    if (gActiveTab == Tab::Aimpoint) {
        SetStatus(aimpoint_editor::Pending() ? L"Changes pending. Click Apply." : L"No pending changes.");
    } else if (gActiveTab == Tab::NameEditor) {
        name_editor::Activate();
        SetStatus(name_editor::Status());
    } else if (gActiveTab == Tab::Hud) {
        SetStatus(HudAspectMode() != gAppliedHudAspect ? L"Changes pending. Click Apply." : L"No pending changes.");
    } else if (gActiveTab == Tab::ServerSide) {
        ServerSettingsChanged();
    } else if (gActiveTab == Tab::Settings) {
        SetStatus(HasPendingSettings() ? L"Changes pending. Click Apply." : L"No pending changes.");
    }

    const HWND window = GetParent(gTab);
    const bool crosshair = gActiveTab == Tab::Crosshair;
    ShowWindow(gStatus, crosshair ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(window, kDefaultsId), (gActiveTab == Tab::Settings || gActiveTab == Tab::ServerSide) ? SW_SHOW : SW_HIDE);
    SetWindowTextW(GetDlgItem(window, kDefaultsId), gActiveTab == Tab::ServerSide ? L"Reset to Defaults" : L"Defaults");
    ShowWindow(GetDlgItem(window, kApplyId), SW_SHOW);
    ShowWindow(GetDlgItem(window, kLoadCrosshairId), crosshair ? SW_SHOW : SW_HIDE);
    SetWindowTextW(GetDlgItem(window, kApplyId), crosshair ? L"Apply Crosshair" : L"Apply");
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
    for (const auto& page : gPages) {
        MoveWindow(page.window, pageRect.left, pageRect.top,
                   pageRect.right - pageRect.left, pageRect.bottom - pageRect.top, TRUE);
    }
    const bool crosshair = gActiveTab == Tab::Crosshair;
    const int saveWidth = crosshair ? 120 : buttonWidth;
    const int reloadWidth = crosshair ? 170 : buttonWidth;
    const int defaultsWidth = gActiveTab == Tab::ServerSide ? 134 : buttonWidth;
    MoveWindow(GetDlgItem(window, kApplyId), client.right - margin - saveWidth, bottomY,
               saveWidth, buttonHeight, TRUE);
    MoveWindow(GetDlgItem(window, kLoadCrosshairId), client.right - margin * 2 - saveWidth - reloadWidth,
               bottomY, reloadWidth, buttonHeight, TRUE);
    MoveWindow(GetDlgItem(window, kDefaultsId), client.right - margin * 2 - saveWidth - defaultsWidth,
               bottomY, defaultsWidth, buttonHeight, TRUE);
    MoveWindow(gStatus, margin, bottomY + 6,
               std::max(0, static_cast<int>(client.right) - margin * 4 - saveWidth - defaultsWidth), 22, TRUE);
}

constexpr int CategoryHeight(const SettingCategory& category) {
    return kCategoryTopPadding + static_cast<int>(category.settingCount) * kSettingRowHeight +
           kCategoryBottomPadding;
}

constexpr int SettingsContentHeight() {
    int height = kCategoryGap;
    for (const auto& category : kCategories) {
        height += CategoryHeight(category) + kCategoryGap;
    }
    return height;
}

void LayoutSettingsControls() {
    const HWND page = Page(Tab::Settings);
    if (!page || !gSettingsScrollbar) return;

    RECT client{};
    GetClientRect(page, &client);
    const int scrollbarWidth = GetSystemMetrics(SM_CXVSCROLL);
    const int contentWidth = std::max(0, static_cast<int>(client.right - client.left) - scrollbarWidth);
    const int contentHeight = std::max(0, static_cast<int>(client.bottom - client.top));
    RECT bar{};
    GetWindowRect(gSettingsScrollbar, &bar);
    MapWindowPoints(nullptr, page, reinterpret_cast<POINT*>(&bar), 2);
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

    for (const auto& category : kCategories) {
        const int categoryHeight = CategoryHeight(category);

        for (size_t item = 0; item < category.settingCount; ++item) {
            const size_t settingIndex = category.firstSetting + item;
            const auto& controls = gSettingControls[settingIndex];
            const int settingY = categoryY + kCategoryTopPadding
                + static_cast<int>(item) * kSettingRowHeight;
            const int checkboxWidth = std::min(
                controls.titleWidth + 22,
                contentWidth > 48 ? contentWidth - 48 : 0);
            if (kSettings[settingIndex].choice != SettingChoice::None) {
                const int left = 24 + controls.titleWidth + 12;
                move(controls.label, 24, settingY + 3, controls.titleWidth + 4, 19);
                move(controls.input, left, settingY,
                     std::clamp(contentWidth - left - 20, 0, 300), 150);
            } else if (kSettings[settingIndex].telemetry) {
                move(controls.input, 24, settingY, 20, 21);
                move(controls.label, 46, settingY + 2,
                     std::min(controls.titleWidth + 6,
                              std::max(0, contentWidth - 66)), 19);
            } else {
                move(controls.input, 24, settingY, checkboxWidth, 21);
                const int recommendationX = 24 + checkboxWidth + 5;
                move(controls.label, recommendationX, settingY + 2,
                     contentWidth > recommendationX + 8
                         ? contentWidth - recommendationX - 8 : 0, 19);
            }
            move(controls.description, 46, settingY + 22,
                 contentWidth > 70 ? contentWidth - 70 : 0, 28);
        }
        categoryY += categoryHeight + kCategoryGap;
    }
    if (layout) EndDeferWindowPos(layout);

    // WM_PAINT may be deferred while the system scrollbar owns the mouse.
    // Force the page and visible children to paint now, not on button-up.
    // Exclude the scrollbar itself so native thumb tracking is undisturbed.
    RECT contentRect{0, 0, contentWidth, contentHeight};
    RedrawWindow(page, &contentRect, nullptr,
                 RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

void SetSettingsScrollPosition(int requestedPosition) {
    if (!Page(Tab::Settings) || !gSettingsScrollbar) return;
    RECT client{};
    GetClientRect(Page(Tab::Settings), &client);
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
        const int height = CategoryHeight(category);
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
                    SetFocus(gSettingControls[index].input);
                    SendMessageW(gSettingControls[index].input, BM_CLICK, 0, 0);
                    return 0;
                }
            }
            if ((HIWORD(wParam) == BN_CLICKED || HIWORD(wParam) == CBN_SELCHANGE) &&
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
        auto& controls = gSettingControls[index];
        const auto& setting = kSettings[index];
        const bool isChoice = setting.choice != SettingChoice::None;
        if (isChoice) {
            controls.label = MakeControl(
                page, L"STATIC", setting.title, SS_LEFT, 0, 0, 0, 0);
        }
        controls.input = MakeControl(
            page, isChoice ? L"COMBOBOX" : L"BUTTON", isChoice ? L"" : setting.title,
            (isChoice ? CBS_DROPDOWNLIST : BS_AUTOCHECKBOX) | WS_TABSTOP | WS_CLIPSIBLINGS,
            0, 0, 0, 0,
            kFirstSettingId + static_cast<int>(index));
        SendMessageW(controls.input, WM_SETFONT,
                     reinterpret_cast<WPARAM>(gBoldFont), TRUE);
        controls.description = MakeControl(
            page, L"STATIC", setting.description, SS_LEFT | WS_CLIPSIBLINGS,
            0, 0, 0, 0);
        if (setting.choice == SettingChoice::CameraRotation) {
            for (const auto* option : {L"Original", L"High frequency", L"Independent (experimental)"}) {
                SendMessageW(controls.input, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(option));
            }
        } else if (setting.choice == SettingChoice::ModelDetail) {
            for (const auto* option : {L"Original", L"Extended (2\u00D7)",
                                       L"Very Extended (3\u00D7)", L"Maximum (4\u00D7)"}) {
                SendMessageW(controls.input, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(option));
            }
        } else if (setting.telemetry) {
            // Keep the native checkbox and its accessible name; show its
            // caption in an adjacent clickable static so themed buttons
            // cannot override the diagnostic text color.
            controls.label = MakeControl(page, L"STATIC", setting.title,
                SS_LEFT | SS_NOTIFY | SS_NOPREFIX | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                kFirstTelemetryLabelId + static_cast<int>(index));
            SendMessageW(controls.label, WM_SETFONT,
                         reinterpret_cast<WPARAM>(gBoldFont), TRUE);
        } else {
            controls.label = MakeControl(
                page, L"STATIC",
                setting.recommended ? L"(recommended)" : L"(experimental)",
                SS_LEFT | SS_NOPREFIX | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                kFirstRecommendationId + static_cast<int>(index));
        }

        HDC deviceContext = GetDC(page);
        const auto previousFont = SelectObject(deviceContext, gBoldFont);
        SIZE titleSize{};
        GetTextExtentPoint32W(deviceContext, setting.title,
                              lstrlenW(setting.title), &titleSize);
        SelectObject(deviceContext, previousFont);
        ReleaseDC(page, deviceContext);
        controls.titleWidth = titleSize.cx;
    }
    LayoutSettingsControls();
}

void ApplyActiveTab(HWND window) {
    switch (gActiveTab) {
        case Tab::Settings:
            SaveSettings(window);
            break;
        case Tab::Crosshair:
            crosshair_editor::SaveCrosshair();
            break;
        case Tab::Aimpoint:
            SetStatus(aimpoint_editor::Save(gIniPath) ? L"Applied. Restart the game to use the new settings."
                                                     : L"Could not save the aimpoint settings.");
            UpdateApplyButton();
            break;
        case Tab::Hud:
            SaveHudAspect(window);
            break;
        case Tab::NameEditor:
            name_editor::Save();
            NameChanged();
            break;
        case Tab::ServerSide:
            if (!server_settings_page::Pending()) break;
            if (server_settings_page::Save(gIniPath)) {
                SetStatus(L"Applied. Restart the server to use the new settings.");
            } else {
                SetStatus(L"Could not save the configuration file.");
                MessageBoxW(window,L"Could not write bhd_player_config.ini. Check that the folder is writable.",
                            L"Save failed",MB_OK|MB_ICONERROR);
            }
            UpdateApplyButton();
            break;
        case Tab::Count:
            break;
    }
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
            for (size_t index = 0; index < gPages.size(); ++index) {
                TCITEMW item{};
                item.mask = TCIF_TEXT;
                item.pszText = const_cast<wchar_t*>(gPages[index].title);
                TabCtrl_InsertItem(gTab, static_cast<int>(index), &item);
            }
            Page(Tab::Settings) = MakeControl(window, kSettingsPageClass, L"", WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                                        0, 0, 0, 0, 0);
            Page(Tab::Crosshair) = crosshair_editor::Create(window, gFont, gBoldFont);
            Page(Tab::Aimpoint) = aimpoint_editor::Create(window, gFont, gBoldFont, AimpointChanged);
            const HWND hudPage = MakeControl(window, L"STATIC", L"", WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, 0, 0);
            Page(Tab::Hud) = hudPage;
            SetWindowSubclass(hudPage, HudPageProc, 1, 0);
            MakeControl(hudPage, L"STATIC", L"HUD aspect ratio", SS_LEFT, 18, 18, 300, 22);
            gHudAspect = MakeControl(hudPage, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 18, 44, 330, 205, kHudAspectId);
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Adaptive Aspect Ratio"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Original Game (4:3 Stretched)"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"4:3 Non-Stretched"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Widescreen 16:9"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Ultrawide 21:9"));
            SendMessageW(gHudAspect, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Super Ultrawide 32:9"));
            MakeControl(hudPage, L"STATIC", L"Adaptive matches the current game resolution. Fixed modes use the selected aspect ratio. In-game windows stay centered.", SS_LEFT, 18, 80, 450, 44);
            Page(Tab::NameEditor) = name_editor::Create(window, gFont, NameChanged);
            Page(Tab::ServerSide) = server_settings_page::Create(window,gFont,gBoldFont,ServerSettingsChanged);
            if (!Page(Tab::ServerSide)) return -1;
            CreateSettingsControls(Page(Tab::Settings));
            gStatus = MakeControl(window, L"STATIC", L"", SS_LEFT, 0, 0, 0, 0);
            MakeControl(window, L"BUTTON", L"Defaults", BS_PUSHBUTTON | WS_TABSTOP, 0, 0, 0, 0, kDefaultsId);
            MakeControl(window, L"BUTTON", L"Load Current Crosshair", BS_PUSHBUTTON | WS_TABSTOP, 0, 0, 0, 0, kLoadCrosshairId);
            MakeControl(window, L"BUTTON", L"Apply", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 0, 0, 0, kApplyId);
            patch_settings::BuildIniPath(gIniPath);
            aimpoint_editor::Load(gIniPath);
            LoadHudAspect();
            server_settings_page::Load(gIniPath);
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
                    ApplyActiveTab(window);
                    return 0;
                case kLoadCrosshairId:
                    if (gActiveTab == Tab::Crosshair) crosshair_editor::LoadCurrentCrosshair();
                    return 0;
                case kDefaultsId:
                    if (gActiveTab == Tab::ServerSide) server_settings_page::Reset();
                    else if (gActiveTab == Tab::Settings) LoadSettings(true);
                    return 0;
            }
            break;
        case WM_MOUSEWHEEL:
            if (gActiveTab == Tab::Settings || gActiveTab == Tab::ServerSide) {
                SendMessageW(Page(gActiveTab), message, wParam, lParam);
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
