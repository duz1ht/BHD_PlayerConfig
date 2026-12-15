#pragma once
#include <array>
#include <cstdint>

namespace bandwidth_saving_policy {

inline constexpr int kNativeClientPriorityBudget = 2;
inline constexpr int kMaxClientHints = 51;
inline constexpr int kMaxPriorityPlayers = 51;
inline constexpr int kForcedPriority = 0x07FFFFFF;

constexpr int ClientPriorityBudget(int value) {
    return value >= 0 && value <= 4 ? value : kNativeClientPriorityBudget;
}

struct PriorityCandidate {
    // -1 means no valid entity ID in the native byte-ID namespace.
    int entityId = -1;
    bool eligible = false;
};

struct ClientPriorityPlan {
    int cursor = 0;
    int rotating = -1;
    int requested = 0;
    std::array<bool, kMaxPriorityPlayers> forced{};
};

// Used only for non-original settings. Reserve a rotating opportunity before
// applying client hints, and leave at least one ordinary selection slot.
// The original native loop repeatedly marks the same rotating player;
// one distinct rotating candidate preserves its effective opportunity.
constexpr ClientPriorityPlan PlanClientPriority(
    const std::array<PriorityCandidate, kMaxPriorityPlayers>& players,
    int count, int cursor, const std::uint8_t* hints, int hintCount,
    int configured, int playerBudget) {
    ClientPriorityPlan plan{};
    if (count <= 0 || count > kMaxPriorityPlayers) return plan;
    if (cursor < 0 || cursor >= count) cursor = count - 1;
    plan.cursor = (cursor + 1) % count;
    for (int i = 0; i < count; ++i) {
        const int candidate = (plan.cursor + i) % count;
        if (players[candidate].eligible) {
            plan.cursor = candidate;
            plan.rotating = candidate;
            plan.forced[candidate] = true;
            break;
        }
    }
    int limit = ClientPriorityBudget(configured);
    const int ordinaryReserve = plan.rotating >= 0 ? 2 : 1;
    if (limit > playerBudget - ordinaryReserve) limit = playerBudget - ordinaryReserve;
    if (limit <= 0 || !hints || hintCount <= 0) return plan;
    if (hintCount > kMaxClientHints) hintCount = kMaxClientHints;

    std::array<bool, 256> seen{};
    for (int i = 0; i < hintCount && plan.requested < limit; ++i) {
        const int id = hints[i];
        if (seen[id]) continue;
        seen[id] = true;
        if (plan.rotating >= 0 && players[plan.rotating].entityId == id) continue;
        for (int j = 0; j < count; ++j) {
            if (!players[j].eligible || players[j].entityId != id) continue;
            if (!plan.forced[j]) {
                plan.forced[j] = true;
                ++plan.requested;
            }
            break;
        }
    }
    return plan;
}

} // namespace bandwidth_saving_policy
