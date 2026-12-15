#pragma once
#include <cstdint>

namespace bandwidth_saving_policy {

enum class BudgetPath : int { Player, Trajectory, World };

struct BudgetSettings {
    int player = 10;
    int world = 8;
    int trajectory = 12;
    constexpr bool Original() const { return player == 10 && world == 8 && trajectory == 12; }
    constexpr int Limit(BudgetPath path) const {
        return path == BudgetPath::Player ? player : path == BudgetPath::Trajectory ? trajectory : world;
    }
};

constexpr int NativeBudget(BudgetPath path) {
    return BudgetSettings{}.Limit(path);
}
constexpr int PlayerBudget(int v) {
    return v == 10 || v == 15 || v == 20 || v == 30 || v == 40 || v == 50 ? v : 10;
}
constexpr int WorldBudget(int v) {
    return v == 8 || v == 12 || v == 16 || v == 24 || v == 32 ? v : 8;
}
constexpr int TrajectoryBudget(int v) {
    return v == 12 || v == 18 || v == 24 || v == 36 || v == 48 || v == 64 ? v : 12;
}
constexpr BudgetSettings NormalizeBudgets(BudgetSettings b) {
    return {PlayerBudget(b.player), WorldBudget(b.world), TrajectoryBudget(b.trajectory)};
}

inline constexpr int kQueueNodes = 1024;
inline constexpr int kMaxPayload = 640;
inline constexpr int kPacketMessageBytes = 8184;
inline constexpr int kPackingAllowance = 10;
inline constexpr int kNormalTrafficReserve = 1024;
inline constexpr int kNormalNodeReserve = 64;

struct QueueLoad {
    int freeNodes = 0;
    int unsentBytes = 0; // conservative native packing charge: payload + 10
    bool valid = false;
};

// Reserve the original traffic of the paths executed later in the native
// player -> trajectory -> world sequence, even if their configured cap is higher.
constexpr int LaterWorld(BudgetPath path) { return path == BudgetPath::World ? 0 : 8; }
constexpr int LaterEvents(BudgetPath path) { return path == BudgetPath::Player ? 12 : 0; }
constexpr int ReservedBytes(BudgetPath path) {
    return kNormalTrafficReserve + LaterWorld(path)*(kMaxPayload+kPackingAllowance)
        + LaterEvents(path)*(28+kPackingAllowance);
}
constexpr int ReservedNodes(BudgetPath path) {
    return kNormalNodeReserve + LaterWorld(path) + LaterEvents(path);
}
constexpr bool ExtraFits(BudgetPath path, QueueLoad q, int payload) {
    return q.valid && payload > 0 && payload <= kMaxPayload
        && q.freeNodes > ReservedNodes(path) && q.freeNodes <= kQueueNodes
        && q.unsentBytes >= 0
        && q.unsentBytes <= kPacketMessageBytes - ReservedBytes(path) - payload - kPackingAllowance;
}

// Inspect the exact 32-bit native queue layout. Returns invalid for malformed
// counts, pointers, links or payload sizes. Only used before extra records.
QueueLoad InspectBudgetQueue(const std::uint8_t* queue);

struct BudgetCounters {
    std::uint32_t admitted[3]{};
    std::uint32_t rejected[3]{};
};
// Diagnostic snapshot for controlled server tests; not a delivery counter.
BudgetCounters ReadBudgetCounters();

} // namespace bandwidth_saving_policy
