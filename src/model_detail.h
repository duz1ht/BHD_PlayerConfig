#pragma once

#include <cstdint>
#include <limits>

namespace model_detail {

enum class Profile : int { Original = 1, Extended = 2, VeryExtended = 3, Maximum = 4 };

constexpr Profile ParseProfile(int value) {
    return value >= static_cast<int>(Profile::Original) && value <= static_cast<int>(Profile::Maximum)
        ? static_cast<Profile>(value) : Profile::Original;
}

constexpr int ScaleMetric(int metric, int nativeLevel, Profile profile) {
    if (profile == Profile::Original || metric <= 0) return metric;
    // Divide out the current Object Detail factor so profiles are relative to High.
    const int nativePercent = nativeLevel >= 0 && nativeLevel <= 2 ? 34 + 33 * nativeLevel : 100;
    const auto scaled = std::int64_t(metric) * static_cast<int>(profile) * 100 / nativePercent;
    constexpr auto limit = (std::numeric_limits<int>::max)();
    return scaled > limit ? limit : static_cast<int>(scaled);
}

bool Install(Profile profile);

}  // namespace model_detail
