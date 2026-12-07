#pragma once

#include <algorithm>

namespace interpolation_clock {

// Track drift by changing the rate while leaving the current clock time continuous.
inline double AdjustRate(double tickTimeMs, double clockTimeMs, double& filteredErrorMs) {
    const double errorMs = std::clamp(tickTimeMs - clockTimeMs, -32.0, 32.0);
    filteredErrorMs += (errorMs - filteredErrorMs) * 0.05;
    return 1.0 + std::clamp(filteredErrorMs / 250.0, -0.02, 0.02);
}

}  // namespace interpolation_clock
