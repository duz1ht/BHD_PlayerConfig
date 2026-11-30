#pragma once
#include <cstdint>

namespace audio_volume_fix {
bool Install(bool enabled);

// The native engine uses Q16 distance attenuation, an 8-bit gain and
// per-sample limits. Keep the original reference gain for each call path.
struct LayerVolume { uint32_t volume; uint32_t auxiliary; };
inline uint32_t Attenuate(uint32_t base, uint32_t limit, uint32_t fraction) {
    const uint32_t squared = fraction * fraction;
    const uint32_t result = static_cast<uint32_t>((uint64_t(squared) * base) >> 32);
    return result < limit ? result : limit;
}
inline LayerVolume Compute(uint32_t base, uint32_t limit,
                           uint16_t primaryRange, uint16_t secondaryRange,
                           uint32_t distance, uint32_t gain, uint32_t referenceGain) {
    if (!primaryRange) return {gain, 0};
    const uint32_t primary = uint32_t(primaryRange) << 16;
    if (distance >= primary) return {0, 0};
    uint32_t value = ((referenceGain + 1) * base) >> 8;
    const uint32_t secondary = uint32_t(secondaryRange) << 16;
    if (secondary && distance < secondary) {
        // Match the native secondary-range branch, including its zero-distance case.
        if (distance == 0) value = 0;
        else {
            const uint32_t fraction = uint32_t((uint64_t(secondary - distance) << 16) / secondary) ^ 0xffffu;
            value = Attenuate(value, limit, fraction);
        }
    }
    const uint32_t fraction = uint32_t((uint64_t(distance) << 16) / primary) ^ 0xffffu;
    const uint32_t reference = Attenuate(value, limit, fraction);
    // A category control is a gain on the already composed reference sound.
    const uint32_t volume = uint32_t(uint64_t(reference) * gain / referenceGain);
    if (!volume) return {0, 0};
    const uint32_t aux = (fraction * limit) >> 15;
    return {volume, (aux < limit ? aux : limit) & 0xffu};
}
}
