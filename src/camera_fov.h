#pragma once

#include "camera_position.h"

namespace camera_fov {

bool Install(bool enabled, bool highFrequencyCameraEnabled, bool independentRotation,
             camera_position::Mode cameraPositionMode, bool cameraTelemetry);

} // namespace camera_fov
