#include "raw_input.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "game_window.h"
#include "raw_input_math.h"
#include "raw_input_packets.h"

namespace raw_input {
namespace {
constexpr uintptr_t kPollMouseInput = 0x005678F0;
constexpr uintptr_t kGameWindow = 0x00F654FC;
constexpr uintptr_t kRelativeX = 0x00F655EC;
constexpr uintptr_t kRelativeY = 0x00F655F0;
constexpr uintptr_t kMouseSubsteps = 0x00A02248;
constexpr uintptr_t kPreviousXTerm = 0x009F3750;
constexpr uintptr_t kPreviousYTerm = 0x009FB280;
constexpr uintptr_t kNativeGameplayBlocked = 0x00425830;
constexpr wchar_t kInputWindowClass[] = L"BHD_QoL_RawInputSink";

// Copy whole instructions: sub esp,24h; push esi; mov esi,[006112BCh].
// A six-byte trampoline would split the final instruction's address operand.
constexpr unsigned char kExpectedPollBytes[] = {
    0x83, 0xEC, 0x24, 0x56, 0x8B, 0x35, 0xBC, 0x12, 0x61, 0x00};
constexpr size_t kDetourSize = sizeof(kExpectedPollBytes);
using PollMouseInputFn = void(__cdecl*)();

// Menu and gameplay use separate totals. Independent rotation keeps its own
// gameplay total so render and simulation can consume it on either cadence.
constexpr uintptr_t kMenuInitialized = 0x00A3470C;
volatile LONG g_menuEnabled = 0;
SRWLOCK g_routeLock = SRWLOCK_INIT;
// Totals are published, sampled, and cleared as X/Y pairs under g_routeLock.
POINT g_gameMovement = {};
POINT g_menuMovement = {};
POINT g_independentMovement = {};
bool g_independentMovementEnabled = false;
bool g_checkGameplayBlock = false;
bool g_gameplayBlocked = false;
bool g_menuRoute = false;
uint32_t g_menuEpoch = 0;
uint32_t g_independentEpoch = 0;

bool MenuMovementEnabled() {
    return InterlockedCompareExchange(&g_menuEnabled, 0, 0) != 0;
}
// Called with g_routeLock held. Discard deltas on transitions instead of
// transferring them between the menu cursor and the gameplay camera.
void SyncRouteLocked() {
    const bool menu = *reinterpret_cast<const volatile int*>(kMenuInitialized) != 0;
    if (menu == g_menuRoute) return;
    g_menuRoute = menu;
    g_menuMovement = {};
    ++g_menuEpoch;
    ++g_independentEpoch;
    g_gameMovement = {};
    g_independentMovement = {};
}
enum BackendState : LONG { kInactive = 0, kRecoveryPending = 1, kActive = 2 };
volatile LONG g_backendState = kInactive;
volatile LONG g_registered = 0;
volatile LONG g_initializing = 0;
volatile LONG g_activatedOnce = 0;
volatile LONG g_pollSerial = 0;
volatile LONG g_dropNextMovement = 0;
alignas(8) volatile LONG64 g_lastPollCounter = 0;
alignas(8) volatile LONG64 g_pollIntervalCounter = 0;
LONGLONG g_performanceFrequency = 0;
bool g_enabled = false;
HWND g_window = nullptr;
HWND g_inputWindow = nullptr;
HANDLE g_inputReadyEvent = nullptr;
volatile LONG g_inputThreadStarted = 0;
PollMouseInputFn g_legacyPoll = nullptr;
constexpr size_t kRawInputBufferSize = 64 * 1024;
constexpr unsigned int kMaximumDrainBatches = 4;
size_t g_bufferedHeaderSize = sizeof(RAWINPUTHEADER);
size_t g_bufferedAlignment = sizeof(void*);
alignas(8) unsigned char g_rawInputBuffer[kRawInputBufferSize] = {};

void ProcessRawInput(HRAWINPUT handle);
void DrainRawInputQueue();

LRESULT CALLBACK InputWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INPUT) {
        ProcessRawInput(reinterpret_cast<HRAWINPUT>(lParam));
        DrainRawInputQueue();
        return DefWindowProcW(window, message, wParam, lParam);
    }
    if (message == WM_CLOSE) {
        DestroyWindow(window);
        return 0;
    }
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

DWORD WINAPI InputThreadProc(void*) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass = {};
    windowClass.lpfnWndProc = InputWindowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kInputWindowClass;
    if (RegisterClassW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        if (g_inputReadyEvent != nullptr) SetEvent(g_inputReadyEvent);
        return 1;
    }

    g_inputWindow = CreateWindowExW(0, kInputWindowClass, L"", 0, 0, 0, 0, 0,
                                    HWND_MESSAGE, nullptr, instance, nullptr);
    if (g_inputReadyEvent != nullptr) SetEvent(g_inputReadyEvent);
    if (g_inputWindow == nullptr) return 2;

    MSG message = {};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    g_inputWindow = nullptr;
    return 0;
}

bool EnsureInputThread() {
    if (g_inputWindow != nullptr) return true;
    if (InterlockedCompareExchange(&g_inputThreadStarted, 1, 0) == 0) {
        g_inputReadyEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (g_inputReadyEvent == nullptr) return false;
        HANDLE thread = CreateThread(nullptr, 0, InputThreadProc, nullptr, 0, nullptr);
        if (thread == nullptr) {
            CloseHandle(g_inputReadyEvent);
            g_inputReadyEvent = nullptr;
            return false;
        }
        CloseHandle(thread);
    }
    if (g_inputReadyEvent == nullptr ||
        WaitForSingleObject(g_inputReadyEvent, 3000) != WAIT_OBJECT_0) {
        return false;
    }
    return g_inputWindow != nullptr;
}

bool WindowHasInputFocus() {
    const HWND focus = GetFocus();
    return focus == g_window ||
           (focus != nullptr && GetAncestor(focus, GA_ROOT) == g_window);
}

void ClearInputState() {
    AcquireSRWLockExclusive(&g_routeLock);
    g_gameMovement = {};
    g_independentMovement = {};
    g_menuMovement = {};
    ++g_menuEpoch;
    ++g_independentEpoch;
    ReleaseSRWLockExclusive(&g_routeLock);
}

void ProcessRawMouse(const RAWMOUSE& mouse) {
    if (InterlockedCompareExchange(&g_backendState, kInactive, kInactive) != kActive ||
        GetForegroundWindow() != g_window) {
        return;
    }
    // Buttons, wheel and cursor coordinates remain on the game's native message
    // path. The input thread only publishes relative movement, never game memory
    // writes or synthetic WM_*BUTTON/WM_MOUSEWHEEL messages.
    if ((mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0 &&
        (mouse.lLastX != 0 || mouse.lLastY != 0) &&
        InterlockedExchange(&g_dropNextMovement, 0) == 0) {
        AcquireSRWLockExclusive(&g_routeLock);
        if (MenuMovementEnabled()) SyncRouteLocked();
        if (InterlockedCompareExchange(&g_backendState, kInactive, kInactive) == kActive &&
            GetForegroundWindow() == g_window) {
            if (g_menuRoute || !g_gameplayBlocked) {
                POINT& total = g_menuRoute ? g_menuMovement : g_gameMovement;
                total.x = static_cast<LONG>(uint32_t(total.x) + uint32_t(mouse.lLastX));
                total.y = static_cast<LONG>(uint32_t(total.y) + uint32_t(mouse.lLastY));
            }
            if (g_independentMovementEnabled && !g_menuRoute &&
                !g_gameplayBlocked &&
                !*reinterpret_cast<const volatile int*>(kMenuInitialized)) {
                g_independentMovement.x = static_cast<LONG>(
                    uint32_t(g_independentMovement.x) + uint32_t(mouse.lLastX));
                g_independentMovement.y = static_cast<LONG>(
                    uint32_t(g_independentMovement.y) + uint32_t(mouse.lLastY));
            }
        }
        ReleaseSRWLockExclusive(&g_routeLock);
    }
}

void ProcessRawInput(HRAWINPUT handle) {
    UINT size = 0;
    if (GetRawInputData(handle, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) != 0 ||
        size == 0) {
        return;
    }

    alignas(8) unsigned char stackBuffer[sizeof(RAWINPUT) + 64] = {};
    unsigned char* buffer = stackBuffer;
    if (size > sizeof(stackBuffer)) {
        buffer = static_cast<unsigned char*>(HeapAlloc(GetProcessHeap(), 0, size));
        if (buffer == nullptr) return;
    }

    const UINT read = GetRawInputData(handle, RID_INPUT, buffer, &size, sizeof(RAWINPUTHEADER));
    if (read != static_cast<UINT>(-1) && read == size) {
        VisitRawInputPackets(buffer, read, 1, sizeof(RAWINPUTHEADER),
                             sizeof(void*), ProcessRawMouse);
    }

    if (buffer != stackBuffer) HeapFree(GetProcessHeap(), 0, buffer);
}

void DrainRawInputQueue() {
    // Leave remaining WM_INPUT messages in the queue so control messages and
    // shutdown get a turn even when a high polling-rate mouse keeps producing.
    for (unsigned int batch = 0; batch < kMaximumDrainBatches; ++batch) {
        UINT bufferSize = static_cast<UINT>(sizeof(g_rawInputBuffer));
        const UINT count = GetRawInputBuffer(
            reinterpret_cast<PRAWINPUT>(g_rawInputBuffer), &bufferSize,
            sizeof(RAWINPUTHEADER));
        if (count == 0) return;
        if (count == static_cast<UINT>(-1)) {
            return;
        }

        if (!VisitRawInputPackets(g_rawInputBuffer, sizeof(g_rawInputBuffer), count,
                                  g_bufferedHeaderSize, g_bufferedAlignment,
                                  ProcessRawMouse)) return;
    }
}

void SuspendInput() {
    if (InterlockedExchange(&g_backendState, kInactive) == kInactive) return;
    ClearInputState();
}

bool RegisterForWindow(HWND window);

bool ResumeInput() {
    if (g_window == nullptr || !IsWindow(g_window) ||
        !IsWindowVisible(g_window) || IsIconic(g_window) ||
        GetForegroundWindow() != g_window || !WindowHasInputFocus()) {
        InterlockedExchange(&g_backendState, kRecoveryPending);
        return false;
    }
    if (InterlockedCompareExchange(&g_registered, 0, 0) == 0 &&
        !RegisterForWindow(g_window)) {
        InterlockedExchange(&g_backendState, kRecoveryPending);
        return false;
    }
    if (InterlockedCompareExchange(&g_backendState, kInactive, kInactive) == kActive) {
        return true;
    }
    ClearInputState();
    InterlockedExchange(&g_dropNextMovement, 1);
    InterlockedExchange(&g_backendState, kActive);
    InterlockedExchange(&g_activatedOnce, 1);
    return true;
}

bool RegisterForWindow(HWND window) {
    if (!g_enabled) return true;
    if (g_window == window && InterlockedCompareExchange(&g_registered, 0, 0)) return true;
    if (window == nullptr || !IsWindow(window)) return false;
    if (!EnsureInputThread()) {
        return false;
    }
    g_window = window;
    // Foreground-only registration; keep native button/wheel messages and allow
    // clicks to activate other applications normally.
    RAWINPUTDEVICE device = {0x01, 0x02, 0, g_inputWindow};
    if (!RegisterRawInputDevices(&device, 1, sizeof(device))) return false;
    InterlockedExchange(&g_registered, 1);
    InterlockedExchange(&g_backendState, kRecoveryPending);
    return true;
}

void UnregisterRawInput() {
    if (InterlockedExchange(&g_registered, 0) == 0) return;
    RAWINPUTDEVICE device = {0x01, 0x02, RIDEV_REMOVE, nullptr};
    RegisterRawInputDevices(&device, 1, sizeof(device));
}

void EnsureInitialized() {
    if (g_window != nullptr || InterlockedCompareExchange(&g_initializing, 1, 0) != 0) return;
    const HWND window = *reinterpret_cast<HWND*>(kGameWindow);
    if (!game_window::EnsureInstalled(window)) InterlockedExchange(&g_initializing, 0);
}

extern "C" void __cdecl RawPollMouseInput() {
    InterlockedIncrement(&g_pollSerial);
    EnsureInitialized();
    GameplayMovementBlocked();
    if (InterlockedCompareExchange(&g_backendState, kInactive, kInactive) != kActive) {
        if (g_window == nullptr ||
            InterlockedCompareExchange(&g_activatedOnce, 0, 0) == 0) {
            g_legacyPoll();
        } else {
            *reinterpret_cast<volatile LONG*>(kRelativeX) = 0;
            *reinterpret_cast<volatile LONG*>(kRelativeY) = 0;
        }
        return;
    }

    LARGE_INTEGER pollNow = {};
    if (QueryPerformanceCounter(&pollNow)) {
        const LONG64 previousPoll = InterlockedExchange64(
            &g_lastPollCounter, pollNow.QuadPart);
        const LONG64 measuredInterval = pollNow.QuadPart - previousPoll;
        if (previousPoll > 0 && measuredInterval > 0 &&
            (g_performanceFrequency <= 0 ||
             (measuredInterval >= g_performanceFrequency / 250 &&
              measuredInterval <= g_performanceFrequency / 25))) {
            InterlockedExchange64(&g_pollIntervalCounter, measuredInterval);
        }
    }
    AcquireSRWLockExclusive(&g_routeLock);
    if (MenuMovementEnabled()) SyncRouteLocked();
    const POINT movement = g_gameMovement;
    g_gameMovement = {};
    ReleaseSRWLockExclusive(&g_routeLock);
    *reinterpret_cast<volatile LONG*>(kRelativeX) = movement.x;
    *reinterpret_cast<volatile LONG*>(kRelativeY) = movement.y;
}

bool WriteDetour() {
    auto* target = reinterpret_cast<unsigned char*>(kPollMouseInput);
    if (std::memcmp(target, kExpectedPollBytes, kDetourSize) != 0) {
        return false;
    }

    auto* trampoline = static_cast<unsigned char*>(VirtualAlloc(
        nullptr, kDetourSize + 5, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (trampoline == nullptr) {
        return false;
    }
    std::memcpy(trampoline, target, kDetourSize);
    trampoline[kDetourSize] = 0xE9;
    *reinterpret_cast<int32_t*>(trampoline + kDetourSize + 1) =
        static_cast<int32_t>((kPollMouseInput + kDetourSize) -
                             reinterpret_cast<uintptr_t>(trampoline + kDetourSize + 5));
    FlushInstructionCache(GetCurrentProcess(), trampoline, kDetourSize + 5);
    g_legacyPoll = reinterpret_cast<PollMouseInputFn>(trampoline);

    unsigned char detour[kDetourSize];
    std::memset(detour, 0x90, sizeof(detour));
    detour[0] = 0xE9;
    *reinterpret_cast<int32_t*>(detour + 1) = static_cast<int32_t>(
        reinterpret_cast<uintptr_t>(&RawPollMouseInput) - (kPollMouseInput + 5));
    DWORD oldProtect = 0;
    if (!VirtualProtect(target, sizeof(detour), PAGE_EXECUTE_READWRITE, &oldProtect)) {
        g_legacyPoll = nullptr;
        VirtualFree(trampoline, 0, MEM_RELEASE);
        return false;
    }
    std::memcpy(target, detour, sizeof(detour));
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(detour));
    DWORD ignored = 0;
    VirtualProtect(target, sizeof(detour), oldProtect, &ignored);
    return true;
}
}  // namespace

bool Install(bool enabled) {
    if (!enabled) {
        return true;
    }
    BOOL wow64 = FALSE;
    if (!IsWow64Process(GetCurrentProcess(), &wow64)) return false;
    g_bufferedHeaderSize = BufferedHeaderSize(wow64 != FALSE);
    g_bufferedAlignment = wow64 ? 8 : sizeof(void*);
    g_enabled = true;
    LARGE_INTEGER frequency = {};
    if (QueryPerformanceFrequency(&frequency)) {
        g_performanceFrequency = frequency.QuadPart;
        InterlockedExchange64(&g_pollIntervalCounter,
                              (frequency.QuadPart * 16) / 1000);
    }
    if (!EnsureInputThread()) {
        g_enabled = false;
        return false;
    }
    if (!WriteDetour()) {
        g_enabled = false;
        return false;
    }
    return true;
}

bool AttachWindow(HWND window) { return RegisterForWindow(window); }
void HandleRawInput(HRAWINPUT input) { ProcessRawInput(input); }
void HandleFocusLost() {
    if (!g_enabled) return;
    SuspendInput();
    UnregisterRawInput();
}
bool HandleFocusGained() {
    return !g_enabled || ResumeInput();
}
void HandleDestroy() {
    if (!g_enabled) return;
    SuspendInput();
    UnregisterRawInput();
    g_window = nullptr;
    if (g_inputWindow != nullptr) PostMessageW(g_inputWindow, WM_CLOSE, 0, 0);
}
void EnableMenuMovement() {
    InterlockedExchange(&g_menuEnabled, 1);
}
bool TryConsumeMenuMovement(LONG* x, LONG* y, uint32_t* epoch) {
    if (!x || !y || !epoch || !MenuMovementEnabled() || !g_enabled) return false;
    AcquireSRWLockExclusive(&g_routeLock);
    SyncRouteLocked();
    const bool active = g_menuRoute &&
        InterlockedCompareExchange(&g_backendState, kInactive, kInactive) == kActive &&
        GetForegroundWindow() == g_window;
    if (active) {
        *x = g_menuMovement.x; *y = g_menuMovement.y; *epoch = g_menuEpoch;
        g_menuMovement = {};
    }
    ReleaseSRWLockExclusive(&g_routeLock);
    return active;
}
void EnableGameplayBlockCheck() {
    g_checkGameplayBlock = true;
}

bool GameplayMovementBlocked() {
    if (!g_checkGameplayBlock) return false;
    // The native command dispatcher uses this predicate for both the host's
    // countdown and the client's waiting state.
    const bool blocked = reinterpret_cast<int(__cdecl*)()>(kNativeGameplayBlocked)() != 0;
    AcquireSRWLockExclusive(&g_routeLock);
    const bool discard = blocked || g_gameplayBlocked;
    if (discard) {
        g_gameMovement = {};
        g_independentMovement = {};
    }
    if (blocked && !g_gameplayBlocked) ++g_independentEpoch;
    g_gameplayBlocked = blocked;
    ReleaseSRWLockExclusive(&g_routeLock);
    if (discard) ClearNativeSmoothing();
    return blocked;
}

void EnableIndependentMovement() {
    AcquireSRWLockExclusive(&g_routeLock);
    g_independentMovementEnabled = true;
    ReleaseSRWLockExclusive(&g_routeLock);
}

bool ConsumeIndependentMovement(POINT& movement, uint32_t& epoch) {
    AcquireSRWLockExclusive(&g_routeLock);
    if (MenuMovementEnabled()) SyncRouteLocked();
    const bool active = g_independentMovementEnabled && !g_menuRoute &&
        !*reinterpret_cast<const volatile int*>(kMenuInitialized) &&
        InterlockedCompareExchange(&g_backendState, kInactive, kInactive) == kActive &&
        GetForegroundWindow() == g_window;
    movement = g_independentMovement;
    g_independentMovement = {};
    epoch = g_independentEpoch;
    ReleaseSRWLockExclusive(&g_routeLock);
    return active;
}

void ClearNativeSmoothing() {
    // On return to native input, do not replay a substep or smoothing tail
    // from movement the independent direction has already applied.
    constexpr uintptr_t terms[] = {
        kPreviousXTerm, kPreviousYTerm,
        0x009F528C, 0x009FB290,  // Current X/Y substep.
        0x009FB14C, 0x009F5294,  // Remaining X/Y movement on the final substep.
    };
    for (const auto address : terms) *reinterpret_cast<volatile LONG*>(address) = 0;
}

bool GetProjectedNativeMovement(LONG* x, LONG* y) {
    if (x == nullptr || y == nullptr || !g_enabled ||
        InterlockedCompareExchange(&g_backendState, kInactive, kInactive) != kActive) {
        return false;
    }
    int divisor = *reinterpret_cast<const volatile int*>(kMouseSubsteps);
    if (divisor <= 0) divisor = 1;
    AcquireSRWLockShared(&g_routeLock);
    const POINT pending = g_gameMovement;
    ReleaseSRWLockShared(&g_routeLock);
    uint32_t phase = 0x10000U;
    const LONG64 lastPoll = InterlockedCompareExchange64(&g_lastPollCounter, 0, 0);
    LONG64 interval = InterlockedCompareExchange64(&g_pollIntervalCounter, 0, 0);
    LARGE_INTEGER now = {};
    if (lastPoll > 0 && interval > 0 && QueryPerformanceCounter(&now)) {
        LONG64 elapsed = now.QuadPart - lastPoll;
        if (elapsed < 0) elapsed = 0;
        if (elapsed < interval) {
            phase = static_cast<uint32_t>((elapsed * 0x10000) / interval);
        }
    }
    *x = ProjectPresentationAxis(
        pending.x, *reinterpret_cast<const volatile LONG*>(kPreviousXTerm), divisor, phase);
    *y = ProjectPresentationAxis(
        pending.y, *reinterpret_cast<const volatile LONG*>(kPreviousYTerm), divisor, phase);
    return true;
}
bool TryGetSimulationSerial(uint32_t& serial) {
    if (InterlockedCompareExchange(&g_backendState, kInactive, kInactive) != kActive) return false;
    serial = static_cast<uint32_t>(InterlockedCompareExchange(&g_pollSerial, 0, 0));
    return true;
}

}  // namespace raw_input
