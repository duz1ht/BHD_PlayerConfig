#pragma once

namespace high_frequency_viewmodel {

bool Install(bool enabled);
// Observe scope visibility even on frames where the engine does not draw the weapon.
void ObserveNativeScopeState();

}  // namespace high_frequency_viewmodel
