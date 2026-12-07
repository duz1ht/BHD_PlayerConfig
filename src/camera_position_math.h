#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace camera_position {
struct Position { int32_t x = 0, y = 0, z = 0; };
bool operator==(Position a, Position b);
enum class Cadence { Fast, Slow };

struct Identity {
    uintptr_t actor = 0, pool = 0;
    uint32_t definitionIndex = 0, definition = 0, logicalId = 0, mount = 0;
    uint32_t fastCallback = 0, slowCallback = 0;
};
bool operator==(const Identity& a, const Identity& b);

bool ApplyOffset(Position camera, Position offset, Position* output);

class PositionHistory {
public:
    void Reset();
    void Observe(const Identity& identity, Position position, uint32_t step, Cadence cadence,
                 double nowMs, bool extrapolate = false);
    bool GetOffset(const Identity& identity, Position live, uint32_t step,
                   double nowMs, Position* output);
    uint32_t Epoch() const { return epoch_; }
    Cadence Producer() const { return cadence_; }
private:
    using Coordinates = std::array<double, 3>;
    double StepMs() const;
    double TimeAt(double nowMs) const;
    double TargetAt(double timelineMs) const;
    Coordinates Evaluate(double target) const;
    Coordinates ReconciliationAt(double nowMs) const;
    const Position& Back(std::size_t steps) const;
    Identity identity_ = {};
    std::array<Position, 8> samples_{};
    std::size_t count_ = 0, latest_ = 0;
    uint32_t step_ = 0, epoch_ = 0;
    Cadence cadence_ = Cadence::Fast;
    bool extrapolate_ = false;
    double tickMs_ = 0, clockMs_ = 0, observedMs_ = 0, rate_ = 1, phaseError_ = 0;
    double reconciliationStartMs_ = 0;
    Coordinates reconciliation_{};
};
}  // namespace camera_position
