#pragma once

#include <cstdint>

namespace high_frequency_camera {

struct Adjustments {
    const char* rotationPath = "native";
    bool positionApplied = false;
};

bool Apply(void* sourceCamera, Adjustments* adjustments = nullptr);
void SetEnabled(bool enabled);
bool InstallIndependent();
bool IsRotationEnabled();
bool GetPresentationCameraPose(int32_t simulationPose[6], int32_t presentationPose[6]);

} // namespace high_frequency_camera
