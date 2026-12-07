#include "high_frequency_camera.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "high_frequency_camera_math.h"
#include "camera_position.h"
#include "mouse_scaling_fix.h"
#include "raw_input.h"

namespace high_frequency_camera {
namespace {
constexpr uintptr_t kLocalPlayer = 0x0096C290;
constexpr uintptr_t kCameraTarget = 0x007F2DD4;
constexpr size_t kMountOffset = 0x130;
constexpr uintptr_t kCameraMode = 0x007F2DD0;
constexpr uintptr_t kMouseEnabled = 0x009F20DC;
constexpr uintptr_t kInvertMouse = 0x009F20E0;
constexpr uintptr_t kMouseSensitivity = 0x009F20E4;
constexpr uintptr_t kSpecialCameraState = 0x0096C4B0;

constexpr uintptr_t kHasScopedView = 0x0052CE00;
constexpr uintptr_t kHasZoomScale = 0x00488D90;
constexpr uintptr_t kGetZoomScaleDivisor = 0x00488260;

constexpr size_t kCameraYawOffset = 0x10;
constexpr size_t kCameraPitchOffset = 0x14;
constexpr uintptr_t kTroopInput = 0x00489CC0;
constexpr uintptr_t kNativeMouseInput = 0x0045FDF0;
constexpr uintptr_t kMouseInputCall = 0x00461FFD;
constexpr uintptr_t kActorYaw = 0x14;
constexpr uintptr_t kActorPitch = 0x18;

using QueryFn = int(__cdecl*)();

bool g_enabled = false;
bool g_independent = false;
struct IndependentLook {
    uintptr_t player = 0;
    uint32_t epoch = 0;
    uint32_t actorIdentity = 0;
    uint32_t yaw = 0;
    int32_t pitch = 0;
    uint32_t observedYaw = 0;
    int32_t observedPitch = 0;
} g_look;
volatile LONG g_cameraPoseValid = 0;
int32_t g_simulationCameraPose[6] = {};
int32_t g_presentationCameraPose[6] = {};

template <typename T>
T Read(uintptr_t address) {
    return *reinterpret_cast<const volatile T*>(address);
}

int32_t CurrentViewScale() {
    int32_t scale = static_cast<int32_t>(
        static_cast<uint32_t>(Read<int32_t>(kMouseSensitivity)) << 11);
    const auto hasScopedView = reinterpret_cast<QueryFn>(kHasScopedView);
    const auto hasZoomScale = reinterpret_cast<QueryFn>(kHasZoomScale);
    const auto getZoomScaleDivisor = reinterpret_cast<QueryFn>(kGetZoomScaleDivisor);
    if (hasScopedView() != 0 && hasZoomScale() != 0 &&
        Read<unsigned char>(kSpecialCameraState) == 0) {
        const int divisor = getZoomScaleDivisor();
        if (divisor > 0) {
            scale /= divisor;
        }
    }
    return scale;
}

bool UsesStandardLookBindings() {
    // The native mouse handler picks axis actions from this active binding list.
    // Leave custom axis targets, duplicate bindings and modifier bindings native.
    const int count = Read<int>(0x00872358);
    if (Read<uint8_t>(0x00872398) != 0 || count < 2 || count > 256) return false;
    bool horizontal = false;
    bool vertical = false;
    for (int index = 0; index < count; ++index) {
        const unsigned slot = Read<unsigned>(0x008727F8 + index * 4);
        if (slot >= 512) return false;
        const uintptr_t binding = 0x00627BF0 + slot * 100;
        const unsigned axes = Read<unsigned>(binding + 4) & 0x300000;
        if (axes == 0) continue;
        if (Read<uint16_t>(binding + 22) || Read<uint16_t>(binding + 24) ||
            Read<uint8_t>(binding + 8) == 8 || Read<uint8_t>(binding + 8) == 12) return false;
        const auto action = Read<uint16_t>(binding);
        if (axes == 0x100000 && action == 166 && !horizontal) horizontal = true;
        else if (axes == 0x200000 && action == 164 && !vertical) vertical = true;
        else return false;
    }
    return horizontal && vertical;
}

bool UpdateIndependentLook() {
    if (raw_input::GameplayMovementBlocked()) {
        g_look = {};
        return false;
    }
    POINT movement{};
    uint32_t epoch = 0;
    const bool active = raw_input::ConsumeIndependentMovement(movement, epoch);
    const uintptr_t player = Read<uintptr_t>(kLocalPlayer);
    if (!active || !player || Read<uintptr_t>(kCameraTarget) != player ||
        Read<int>(kCameraMode) || !Read<int>(kMouseEnabled) ||
        Read<int>(0x00A3470C) || Read<int>(0x007C72BC) || Read<int>(0x008723A0) ||
        Read<int>(0x009F36BC) || !Read<int>(0x00F65504) || !Read<int>(0x00655D7C) ||
        Read<uint8_t>(kSpecialCameraState) || Read<uintptr_t>(player + kMountOffset)) {
        g_look = {};
        return false;
    }
    const uintptr_t definition = Read<uintptr_t>(player + 0x24);
    if (!definition || Read<uintptr_t>(definition + 0x148) != kTroopInput ||
        !UsesStandardLookBindings()) {
        g_look = {};
        return false;
    }

    const uint32_t actorIdentity = Read<uint32_t>(player + 0x4C);
    const uint32_t yaw = Read<uint32_t>(player + kActorYaw);
    const int32_t pitch = Read<int32_t>(player + kActorPitch);
    if (g_look.player != player || g_look.epoch != epoch || g_look.actorIdentity != actorIdentity) {
        g_look = {player, epoch, actorIdentity, yaw, pitch, yaw, pitch};
    }

    // Reconcile native changes (such as recoil) with the persistent look
    // direction. The native two-update filter has a total gain of eight.
    const int64_t scale = int64_t(CurrentViewScale()) * 8;
    g_look.yaw += yaw - g_look.observedYaw - uint32_t(movement.x * scale);
    const int64_t vertical = int64_t(movement.y) * (Read<int>(kInvertMouse) ? 1 : -1);
    const int64_t maximumPitch = (Read<uint8_t>(player + 0x100) & 0x20) ? 0x1C71C700 : 0x38E38E00;
    const int64_t nextPitch = int64_t(g_look.pitch) + pitch - g_look.observedPitch + vertical * scale;
    g_look.pitch = vertical != 0
        ? static_cast<int32_t>(std::clamp(nextPitch, -int64_t(0x38E38E00), maximumPitch))
        : static_cast<int32_t>(uint32_t(nextPitch));
    g_look.observedYaw = yaw;
    g_look.observedPitch = pitch;
    return true;
}

void __cdecl ApplyIndependentLookAtTick(int tick) {
    const auto original = reinterpret_cast<void(__cdecl*)(int)>(kNativeMouseInput);
    if (!g_independent || !UpdateIndependentLook()) {
        original(tick);
        return;
    }
    *reinterpret_cast<uint32_t*>(g_look.player + kActorYaw) = g_look.yaw;
    *reinterpret_cast<int32_t*>(g_look.player + kActorPitch) = g_look.pitch;
    g_look.observedYaw = g_look.yaw;
    g_look.observedPitch = g_look.pitch;

    // Preserve native mouse-button command processing, with the two movement
    // commands already accounted for by the shared direction.
    auto& nativeX = *reinterpret_cast<volatile LONG*>(0x00F655EC);
    auto& nativeY = *reinterpret_cast<volatile LONG*>(0x00F655F0);
    const LONG previousX = nativeX;
    const LONG previousY = nativeY;
    nativeX = nativeY = 0;
    original(tick);
    nativeX = previousX;
    nativeY = previousY;
    raw_input::ClearNativeSmoothing();
}

} // namespace

void SetEnabled(bool enabled) {
    g_enabled = enabled;
    if (enabled) raw_input::EnableGameplayBlockCheck();
    InterlockedExchange(&g_cameraPoseValid, 0);
    std::memset(g_simulationCameraPose, 0, sizeof(g_simulationCameraPose));
    std::memset(g_presentationCameraPose, 0, sizeof(g_presentationCameraPose));
}

bool InstallIndependent() {
    if (g_independent) return true;
    auto* call = reinterpret_cast<unsigned char*>(kMouseInputCall);
    const unsigned char expected[] = {0xE8, 0xEE, 0xDD, 0xFF, 0xFF};
    const unsigned char troopSignature[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x78};
    if (std::memcmp(call, expected, sizeof(expected)) != 0 ||
        std::memcmp(reinterpret_cast<const void*>(kTroopInput), troopSignature,
                    sizeof(troopSignature)) != 0) return false;
    const uint32_t relative = uint32_t(reinterpret_cast<uintptr_t>(&ApplyIndependentLookAtTick)) -
        uint32_t(kMouseInputCall + sizeof(expected));
    DWORD previousProtection = 0;
    if (!VirtualProtect(call, sizeof(expected), PAGE_EXECUTE_READWRITE, &previousProtection)) {
        return false;
    }
    std::memcpy(call + 1, &relative, sizeof(relative));
    FlushInstructionCache(GetCurrentProcess(), call, sizeof(expected));
    DWORD ignored = 0;
    VirtualProtect(call, sizeof(expected), previousProtection, &ignored);
    raw_input::EnableIndependentMovement();
    raw_input::EnableGameplayBlockCheck();
    g_enabled = false;
    g_independent = true;
    return true;
}

bool IsRotationEnabled() { return g_enabled || g_independent; }

bool Apply(void* sourceCamera, Adjustments* adjustments) {
    if (adjustments) *adjustments = {};
    InterlockedExchange(&g_cameraPoseValid, 0);
    if (!IsRotationEnabled() && !camera_position::IsEnabled()) return false;
    if (sourceCamera == nullptr) {
        return false;
    }
    if (Read<int32_t>(kCameraMode) != 0) {
        return false;
    }
    if (Read<int32_t>(kMouseEnabled) == 0) {
        return false;
    }

    const uintptr_t player = Read<uintptr_t>(kLocalPlayer);
    if (player == 0) {
        return false;
    }
    if (Read<uintptr_t>(kCameraTarget) != player) {
        return false;
    }

    auto* camera = static_cast<unsigned char*>(sourceCamera);
    for (int index = 0; index < 6; ++index) {
        g_simulationCameraPose[index] = reinterpret_cast<int32_t*>(camera)[index + 1];
        g_presentationCameraPose[index] = g_simulationCameraPose[index];
    }
    const bool positionChanged = camera_position::Apply(sourceCamera);
    if (adjustments) adjustments->positionApplied = positionChanged;
    auto* cameraYaw = reinterpret_cast<int32_t*>(camera + kCameraYawOffset);
    auto* cameraPitch = reinterpret_cast<int32_t*>(camera + kCameraPitchOffset);
    if (g_independent && UpdateIndependentLook()) {
        if (adjustments) adjustments->rotationPath = "independent";
        const uint32_t yawOffset = g_look.yaw - g_look.observedYaw;
        const uint32_t pitchOffset = uint32_t(g_look.pitch) - uint32_t(g_look.observedPitch);
        *cameraYaw = static_cast<int32_t>(uint32_t(*cameraYaw) + yawOffset);
        *cameraPitch = static_cast<int32_t>(uint32_t(*cameraPitch) + pitchOffset);
        std::memcpy(g_presentationCameraPose, camera + sizeof(int32_t),
                    sizeof(g_presentationCameraPose));
        InterlockedExchange(&g_cameraPoseValid, 1);
        return positionChanged || yawOffset != 0 || pitchOffset != 0;
    }

    LONG projectedX = 0;
    LONG projectedY = 0;
    if (!g_enabled || raw_input::GameplayMovementBlocked() ||
        !raw_input::GetProjectedNativeMovement(&projectedX, &projectedY) ||
        (projectedX == 0 && projectedY == 0)) {
        for (int index = 0; index < 6; ++index) {
            g_presentationCameraPose[index] = reinterpret_cast<int32_t*>(camera)[index + 1];
        }
        InterlockedExchange(&g_cameraPoseValid, 1);
        return positionChanged;
    }

    const int32_t scale = CurrentViewScale();
    if (adjustments) adjustments->rotationPath = "high_frequency";
    const int16_t yawCommand = static_cast<int16_t>(
        mouse_scaling_fix::PreviewScale(projectedX, scale, 0));
    const int32_t nativeY = Read<int32_t>(kInvertMouse) == 0 ? -projectedY : projectedY;
    const int16_t pitchCommand = static_cast<int16_t>(
        mouse_scaling_fix::PreviewScale(nativeY, scale, 1));

    const int32_t yawOffset = PendingYawOffset(yawCommand);
    const int32_t requestedPitchOffset = PendingPitchOffset(pitchCommand);

    *cameraYaw = static_cast<int32_t>(
        static_cast<uint32_t>(*cameraYaw) + static_cast<uint32_t>(yawOffset));
    const int32_t originalPitch = *cameraPitch;
    *cameraPitch = ClampPitch(static_cast<int64_t>(originalPitch) + requestedPitchOffset);
    for (int index = 0; index < 6; ++index) {
        g_presentationCameraPose[index] = reinterpret_cast<int32_t*>(camera)[index + 1];
    }
    const int32_t pitchOffset = *cameraPitch - originalPitch;

    InterlockedExchange(&g_cameraPoseValid, 1);
    return positionChanged || yawOffset != 0 || pitchOffset != 0;
}

bool GetPresentationCameraPose(int32_t simulationPose[6], int32_t presentationPose[6]) {
    if (simulationPose == nullptr || presentationPose == nullptr) return false;
    if (InterlockedCompareExchange(&g_cameraPoseValid, 0, 0) == 0) return false;
    std::memcpy(simulationPose, g_simulationCameraPose, sizeof(g_simulationCameraPose));
    std::memcpy(presentationPose, g_presentationCameraPose, sizeof(g_presentationCameraPose));
    return true;
}

} // namespace high_frequency_camera
