#pragma once

#include <windows.h>

#include <cstdint>

namespace raw_input {

bool Install(bool enabled);
bool AttachWindow(HWND window);
void HandleRawInput(HRAWINPUT input);
void HandleFocusLost();
bool HandleFocusGained();
void HandleDestroy();
bool GetProjectedNativeMovement(LONG* x, LONG* y);
void EnableGameplayBlockCheck();
bool GameplayMovementBlocked();
void EnableIndependentMovement();
bool ConsumeIndependentMovement(POINT& movement, uint32_t& epoch);
void ClearNativeSmoothing();
void EnableMenuMovement();
bool TryConsumeMenuMovement(LONG* x, LONG* y, uint32_t* epoch);
bool TryGetSimulationSerial(uint32_t& serial);

}  // namespace raw_input
