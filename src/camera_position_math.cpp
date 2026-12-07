#include "camera_position_math.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace camera_position {
namespace {
bool Discontinuous(Position a, Position b) {
    constexpr int64_t limit = 0x400000;
    const int64_t delta[] = {int64_t(a.x) - b.x, int64_t(a.y) - b.y, int64_t(a.z) - b.z};
    for (int64_t d : delta) if (d > limit || d < -limit) return true;
    return false;
}
constexpr double kHistoryTimeoutMs = 250.0;
constexpr double kMaxPredictionDistance = 0x4000; // 0.25 world units
std::array<double, 3> Blend(Position from, Position to, double fraction) {
    return {from.x + (double(to.x) - from.x) * fraction,
            from.y + (double(to.y) - from.y) * fraction,
            from.z + (double(to.z) - from.z) * fraction};
}
bool Fits(int64_t value) {
    return value >= std::numeric_limits<int32_t>::min() &&
           value <= std::numeric_limits<int32_t>::max();
}
}  // namespace

bool operator==(Position a, Position b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
bool operator==(const Identity& a, const Identity& b) {
    return a.actor == b.actor && a.pool == b.pool && a.definitionIndex == b.definitionIndex &&
           a.definition == b.definition && a.logicalId == b.logicalId && a.mount == b.mount &&
           a.fastCallback == b.fastCallback && a.slowCallback == b.slowCallback;
}
bool ApplyOffset(Position camera, Position offset, Position* output) {
    const int64_t x = int64_t(camera.x) + offset.x;
    const int64_t y = int64_t(camera.y) + offset.y;
    const int64_t z = int64_t(camera.z) + offset.z;
    if (output == nullptr || !Fits(x) || !Fits(y) || !Fits(z)) return false;
    *output = {static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(z)};
    return true;
}
const Position& PositionHistory::Back(std::size_t steps) const {
    return samples_[(latest_ + samples_.size() - steps) % samples_.size()];
}

double PositionHistory::StepMs() const { return cadence_ == Cadence::Fast ? 4.0 : 16.0; }

double PositionHistory::TimeAt(double nowMs) const {
    return clockMs_ + (nowMs - observedMs_) * rate_;
}

double PositionHistory::TargetAt(double timelineMs) const {
    return timelineMs - (extrapolate_ ? 0.0 : StepMs());
}

PositionHistory::Coordinates PositionHistory::Evaluate(double target) const {
    const double behind = (tickMs_ - target) / StepMs();
    if (behind < 0) {
        const double limitMs = extrapolate_ && cadence_ == Cadence::Slow ? 28.0 : 12.0;
        const auto& latest = Back(0);
        const auto& previous = Back(1);
        const double distance = std::hypot(double(latest.x) - previous.x,
                                           double(latest.y) - previous.y,
                                           double(latest.z) - previous.z);
        double fraction = std::min(-behind, limitMs / StepMs());
        if (distance > 0) fraction = std::min(fraction, kMaxPredictionDistance / distance);
        return Blend(previous, latest, 1.0 + fraction);
    }

    const double stepsBack = std::min(behind, double(count_ - 1));
    const auto newer = static_cast<std::size_t>(stepsBack);
    return Blend(Back(newer), Back(std::min(newer + 1, count_ - 1)), stepsBack - double(newer));
}

PositionHistory::Coordinates PositionHistory::ReconciliationAt(double nowMs) const {
    auto residual = reconciliation_;
    const double weight = 1.0 - std::clamp((nowMs - reconciliationStartMs_) / StepMs(), 0.0, 1.0);
    for (double& value : residual) value *= weight;
    return residual;
}

void PositionHistory::Reset() {
    if (count_) ++epoch_;
    count_ = latest_ = 0;
    tickMs_ = clockMs_ = phaseError_ = 0;
    rate_ = 1;
    reconciliation_ = {};
}

void PositionHistory::Observe(const Identity& identity, Position position, uint32_t step,
                              Cadence cadence, double nowMs, bool extrapolate) {
    if (!count_ || !(identity == identity_) || cadence != cadence_ || extrapolate != extrapolate_ ||
        step - step_ > 1 || nowMs < observedMs_ || nowMs - observedMs_ > kHistoryTimeoutMs ||
        Discontinuous(position, Back(0))) {
        Reset();
        identity_ = identity;
        cadence_ = cadence;
        extrapolate_ = extrapolate;
        step_ = step;
        observedMs_ = nowMs;
        samples_[0] = position;
        count_ = 1;
        return;
    }

    if (step == step_) {
        samples_[latest_] = position;
        return;
    }

    const double clock = TimeAt(nowMs);
    const double target = TargetAt(clock);
    const bool replacePrediction = count_ >= 2 && target > tickMs_;
    const auto predicted = replacePrediction ? Evaluate(target) : Coordinates{};
    const auto residual = ReconciliationAt(nowMs);
    tickMs_ += StepMs();
    clockMs_ = clock;
    observedMs_ = nowMs;
    step_ = step;
    // Adjust the rate gradually to track the simulation. The timestamp itself
    // stays continuous when a delayed tick arrives or the engine catches up.
    const double error = std::clamp(tickMs_ - clockMs_, -32.0, 32.0);
    phaseError_ += (error - phaseError_) * 0.05;
    rate_ = 1.0 + std::clamp(phaseError_ / 250.0, -0.02, 0.02);
    latest_ = (latest_ + 1) % samples_.size();
    samples_[latest_] = position;
    count_ = std::min(count_ + 1, samples_.size());

    if (replacePrediction) {
        const auto updated = Evaluate(target);
        double distanceSquared = 0;
        for (std::size_t axis = 0; axis < reconciliation_.size(); ++axis) {
            reconciliation_[axis] = residual[axis] + predicted[axis] - updated[axis];
            distanceSquared += reconciliation_[axis] * reconciliation_[axis];
        }
        constexpr double maxCorrection = 0x4000; // 0.25 world units
        if (distanceSquared > maxCorrection * maxCorrection) {
            const double scale = maxCorrection / std::sqrt(distanceSquared);
            for (double& value : reconciliation_) value *= scale;
        }
        reconciliationStartMs_ = nowMs;
    }
}

bool PositionHistory::GetOffset(const Identity& identity, Position live, uint32_t step,
                                double nowMs, Position* output) {
    if (!count_ || output == nullptr) return false;
    if (!(identity == identity_) || !(live == Back(0)) || step != step_ ||
        nowMs < observedMs_ || nowMs - observedMs_ > kHistoryTimeoutMs) {
        Reset();
        return false;
    }
    if (count_ < 2) return false;

    const auto visual = Evaluate(TargetAt(TimeAt(nowMs)));
    const auto residual = ReconciliationAt(nowMs);
    const int64_t x = std::llround(visual[0] + residual[0] - live.x);
    const int64_t y = std::llround(visual[1] + residual[1] - live.y);
    const int64_t z = std::llround(visual[2] + residual[2] - live.z);
    if (!Fits(x) || !Fits(y) || !Fits(z)) {
        Reset();
        return false;
    }
    *output = {static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(z)};
    return true;
}

}  // namespace camera_position
