#pragma once
#include <cstdint>
#include "bandwidth_update_budgets.h"
#include "bandwidth_client_priority.h"

namespace bandwidth_saving_policy {

struct SpatialSettings {
    int distance = 100;
    int angle = 100;
    int occlusionX4 = 12;
    int teamX4 = 6;
    int trajectory = 100;
    BudgetSettings budgets{};
    int clientPriorityBudget = kNativeClientPriorityBudget;

    constexpr bool PlayerOriginal() const {
        return distance == 100 && angle == 100 && occlusionX4 == 12 && teamX4 == 6;
    }
    constexpr bool Original() const { return PlayerOriginal() && trajectory == 100 && budgets.Original()
            && clientPriorityBudget == kNativeClientPriorityBudget; }
};

constexpr int Strength(int value) {
    return value == 0 || value == 25 || value == 50 || value == 75 || value == 100 ? value : 100;
}
constexpr int Occlusion(int value) {
    return value == 4 || value == 6 || value == 8 || value == 10 || value == 12 ? value : 12;
}
constexpr int Team(int value) { return value == 4 || value == 5 || value == 6 ? value : 6; }

constexpr SpatialSettings Normalize(SpatialSettings s) {
    return {Strength(s.distance), Strength(s.angle), Occlusion(s.occlusionX4),
            Team(s.teamX4), Strength(s.trajectory), NormalizeBudgets(s.budgets),
            ClientPriorityBudget(s.clientPriorityBudget)};
}

constexpr bool Active(bool server, bool multiplayer) { return server && multiplayer; }

// Native distance is already converted from fixed-point world coordinates.
constexpr int NativeDistanceWeight(int distance) {
    return distance < 0 || distance >= 1000 ? 0 : 100 - distance / 10;
}

// All factors use quarter units so the proposed 25% steps remain exact.
constexpr int DistanceX4(int distance, int strength) {
    return 400 - (strength / 25) * (100 - NativeDistanceWeight(distance));
}
constexpr int AngleX4(int nativeWeight, int strength) {
    return 4 + (strength / 25) * (nativeWeight - 1);
}
constexpr int NativePlayerScore(int distance, int angle, bool visible, bool differentTeam) {
    int score = NativeDistanceWeight(distance) * angle * (visible ? 3 : 1);
    return differentTeam ? score * 3 / 2 : score;
}

// Multiplication by 64 reserves low bits for rotating tie order; it cannot
// overtake a larger ordinary score or native forced-priority sentinel.
constexpr int PlayerScore(SpatialSettings s, int distance, int angle, bool visible,
                          bool differentTeam, int candidate, int cursor, int count) {
    if (s.PlayerOriginal()) return NativePlayerScore(distance, angle, visible, differentTeam);
    const int weight = DistanceX4(distance, s.distance) * AngleX4(angle, s.angle)
        * (visible ? s.occlusionX4 : 4) * (differentTeam ? s.teamX4 : 4);
    if (weight <= 0) return 0;
    const int tie = count > 0 && count <= 51 && candidate >= 0 && candidate < count
        && cursor >= 0 && cursor < count ? count - ((candidate - cursor + count) % count) : 0;
    return weight * 64 + tie;
}

constexpr int TrajectoryScore(int nativeScore, int strength) {
    if (nativeScore < 0 || strength == 100) return nativeScore;
    return 1024 - (strength / 25) * (1024 - nativeScore) / 4;
}

// Implemented in the DLL. All defaults leave native code untouched.
SpatialSettings Read(const wchar_t* iniPath);
bool Install(SpatialSettings settings);

} // namespace bandwidth_saving_policy
