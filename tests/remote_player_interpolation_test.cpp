#include "../src/remote_player_interpolation.cpp"

#include <cstdio>

int main() {
    using namespace remote_player_interpolation;
    using std::chrono::milliseconds;

    const Identity player{1, 2, 3, 4, 5};
    const Identity respawn{1, 2, 3, 4, 6};
    const Position start{0, 0, 0};
    const Position end{65536, 131072, -65536};
    const Clock::time_point first{milliseconds(1000)};
    const auto second = first + milliseconds(40);

    alignas(uintptr_t) std::array<unsigned char, kActorSize> actorBytes{}, definitionBytes{};
    const auto writeField = [](auto& bytes, size_t offset, auto value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
    };
    const auto actorAddress = reinterpret_cast<uintptr_t>(actorBytes.data());
    const auto definition = reinterpret_cast<uintptr_t>(definitionBytes.data());
    writeField(actorBytes, 0x20, uint32_t{1});
    writeField(actorBytes, 0xE2, int16_t{100});
    writeField(definitionBytes, 0x13C, kPlayerPacket);
    if (ExclusionReason(actorAddress, definition, true, 0)) return 1;
    writeField(actorBytes, kSupportObjectOffset, uintptr_t{1});
    if (ExclusionReason(actorAddress, definition, true, 0)) {
        std::fprintf(stderr, "Standing on an object must remain eligible for interpolation.\n");
        return 1;
    }
    writeField(actorBytes, kMountOffset, uintptr_t{2});
    const char* mounted = ExclusionReason(actorAddress, definition, true, 0);
    if (!mounted || std::strcmp(mounted, "mounted")) return 1;

    // Shadow scope follows the native call, not the coordinate value.
    // Nested calls restore the previous actor and a legitimate origin is not filtered.
    if (IsShadowPass(player.actor)) return 1;
    {
        ShadowPassScope outer(player.actor);
        if (!IsShadowPass(player.actor) || IsShadowPass(respawn.actor + 1)) return 1;
        {
            ShadowPassScope inner(player.actor + 1);
            if (IsShadowPass(player.actor) || !IsShadowPass(player.actor + 1)) return 1;
        }
        if (!IsShadowPass(player.actor)) return 1;
    }
    if (IsShadowPass(player.actor)) return 1;

    SimulationHistory history{};
    auto at = [first](int ms) { return first+milliseconds(ms); };
    auto pos = [](double x) { return Position{static_cast<int32_t>(x*65536),0,0}; };
    auto closeEnough = [](double a, double b) { return std::abs(a-b)<0.00005; };
    if (std::strcmp(history.Observe(player,start,100,at(0)),"identity_reset")) return 1;
    if (!closeEnough(history.SampleForRender(player,start,100,at(8)).x,0)) return 1;
    // No network packets at all: normal native ticks drive continuous movement.
    for (int i=1;i<=20;++i) {
        const int t=i*16;
        auto live=pos(i*0.125);
        if (std::strcmp(history.Observe(player,live,100+i,at(t)),"simulation_tick")) return 1;
        for (int dt=0;dt<=16;dt+=4) {
            const auto visual=history.SampleForRender(player,live,100+i,at(t+dt));
            if (!closeEnough(visual.x,(i-1)*0.125+0.125*dt/16)) return 1;
        }
    }
    // Ordinary packet corrections between ticks are not new simulation samples.
    if (!closeEnough(history.SampleForRender(player,pos(2.6),120,at(328)).x,2.4375)) return 1;
    if (history.count!=kHistorySize || history.serial!=120) return 1;
    // Stationary samples, skipped tick, teleport, respawn, stale state.
    history.Observe(player,pos(2.5),121,at(336));
    if (!closeEnough(history.SampleForRender(player,pos(2.5),121,at(344)).x,2.5)) return 1;
    if (std::strcmp(history.Observe(player,pos(3),123,at(368)),"tick_gap_reset") || history.count!=1) return 1;
    if (std::strcmp(history.Observe(player,pos(10),124,at(384)),"distance_reset") || history.count!=1) return 1;
    if (!closeEnough(history.SampleForRender(respawn,start,124,at(388)).x,0) || history.count!=0) return 1;
    history.Observe(respawn,start,125,at(400));
    history.Observe(respawn,pos(.125),126,at(416));
    if (!closeEnough(history.SampleForRender(respawn,pos(.125),126,at(520)).x,.125) || history.count!=0) return 1;
    history.Observe(respawn,start,127,at(528));
    history.Observe(respawn,pos(.125),128,at(544));
    if (!closeEnough(history.SampleForRender(respawn,pos(10),128,at(548)).x,10) || history.count!=0) return 1;

    // A 26 ms interval leaves ten milliseconds beyond the latest sample.
    // Keep moving through the gap and reconcile smoothly if the player stopped.
    SimulationHistory late{};
    late.Observe(player, start, 200, at(0));
    late.Observe(player, pos(.125), 201, at(16));
    late.Observe(player, pos(.25), 202, at(32));
    const auto predicted = late.SampleForRender(player, pos(.25), 202, at(58));
    if (!closeEnough(predicted.x, .328125) || !closeEnough(late.extrapolationMs, 10) ||
        std::strcmp(late.mode, "simulation_extrapolate")) return 1;
    auto held = late;
    if (!closeEnough(held.SampleForRender(player, pos(.25), 202, at(68)).x, predicted.x) ||
        !closeEnough(held.extrapolationMs, 10) || std::strcmp(held.mode, "simulation_hold")) return 1;
    late.Observe(player, pos(.25), 203, at(58));
    if (!closeEnough(late.SampleForRender(player, pos(.25), 203, at(58)).x, predicted.x)) return 1;
    if (!closeEnough(late.SampleForRender(player, pos(.25), 203, at(66)).x, .2890625)) return 1;
    const double pastStop = late.SampleForRender(player, pos(.25), 203, at(76)).x;
    if (!closeEnough(pastStop, .25) || late.extrapolationMs <= 0) return 1;

    // A reversal uses the latest segment during extrapolation.
    SimulationHistory reversed{};
    reversed.Observe(player, start, 200, at(0));
    reversed.Observe(player, pos(.125), 201, at(16));
    reversed.Observe(player, pos(.0625), 202, at(32));
    if (!closeEnough(reversed.SampleForRender(player, pos(.0625), 202, at(52)).x, .046875)) return 1;

    // The clock is continuous at tick arrival and advances through catch-up ticks.
    SimulationHistory catchup{};
    catchup.Observe(player, start, UINT32_MAX - 1, at(0));
    catchup.Observe(player, pos(.125), UINT32_MAX, at(26));
    const double beforeCatchup = catchup.SimulationTimeAt(at(26));
    if (std::strcmp(catchup.Observe(player, pos(.25), 0, at(26)), "simulation_tick") ||
        !closeEnough(catchup.SimulationTimeAt(at(26)), beforeCatchup) ||
        catchup.SimulationTimeAt(at(27)) <= beforeCatchup) return 1;

    // A correction smaller than the old threshold nearly cancels a native
    // movement step. Spread it across four samples while keeping the base motion.
    SimulationHistory corrected{};
    corrected.Observe(player, start, 200, at(0));
    corrected.Observe(player, pos(.125), 201, at(16));
    corrected.correction.Record({-.125, 0, 0});
    corrected.Observe(player, pos(.125), 202, at(32));
    if (!closeEnough(corrected.Back(0).Corrected().x, .21875) ||
        !closeEnough(corrected.SampleForRender(player, pos(.125), 202, at(40)).x, .171875)) return 1;
    corrected.correction.Record({.125, 0, 0});
    corrected.Observe(player, pos(.375), 203, at(48));
    if (!closeEnough(corrected.Back(0).correction.x, -.03125) ||
        !closeEnough(corrected.Back(0).Corrected().x, .34375)) return 1;
    for (int i = 0; i < 3; ++i) {
        corrected.Observe(player, pos(.5 + i * .125), 204 + i, at(64 + i * 16));
        if (!closeEnough(corrected.Back(0).correction.x, i < 2 ? -.03125 : 0)) return 1;
    }
    corrected.correction.Record({1, 0, 0});
    corrected.Observe(respawn, pos(5), 207, at(112));
    if (corrected.count != 1 || corrected.correction.pending.Length() != 0 ||
        corrected.Back(0).correction.Length() != 0) return 1;

    CorrectionSmoothing capped{};
    capped.Record({3, 0, 0});
    if (!closeEnough(capped.BeginTick().Length(), 1.5) || std::strcmp(capped.mode, "limited")) return 1;
    capped.Record({-2, 0, 0});
    if (!closeEnough(capped.BeginTick().Length(), 0)) return 1;


    // A genuine origin is valid. Matrix translation is render-only and maps axes.
    float bone[16]{};
    bone[0]=1;
    Translate(bone,ToVisualOffset(WorldPosition{1,2,3},start));
    if (bone[0]!=1 || bone[12]!=-2 || bone[13]!=3 || bone[14]!=1) return 1;

    // The actor moves while a limb rotates. The pose blend should use the
    // current actor frame and move the attachment with the blended limb.
    constexpr int bones = kAttachmentBone + 1;
    std::array<float, bones * kMatrixSize> palette{};
    auto* hand = palette.data() + kAttachmentBone * kMatrixSize;
    const Matrix identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    Matrix handPose = identity;
    handPose[12] = 1.0f;
    std::copy(handPose.begin(), handPose.end(), hand);
    PoseHistory pose{};
    const auto matches = [](PoseSample sample, float alpha, const char* reason) {
        return sample.alpha == alpha && std::strcmp(sample.reason, reason) == 0;
    };
    if (!matches(pose.Observe(player, 1, bones, start, 100, first, identity.data(), palette.data()),
                 1.0f, "identity_reset")) {
        std::fprintf(stderr, "The first pose must render without blending.\n");
        return 1;
    }

    Matrix actor = identity;
    actor[14] = 1.0f;
    const Position moved{65536, 0, 0};
    handPose = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, 3, 0, 1, 1};
    std::copy(handPose.begin(), handPose.end(), hand);
    Matrix attachment = handPose;
    attachment[13] = 1.0f;
    const auto update = first + milliseconds(16);
    const auto begin = pose.Observe(player, 1, bones, moved, 101, update, actor.data(), palette.data());
    const auto middle = pose.Observe(player, 1, bones, moved, 101, update + milliseconds(8),
                                    actor.data(), palette.data());
    pose.Apply(middle.alpha, actor.data(), palette.data(), attachment.data(), nullptr);
    const float cosine = std::sqrt(0.5f);
    const auto approximatelyEqual = [](float a, float b) { return std::abs(a - b) < 0.0001f; };
    if (!matches(begin, 0.0f, "new_update") || !matches(middle, 0.5f, "same_update") ||
        !approximatelyEqual(hand[0], cosine) || !approximatelyEqual(hand[1], cosine) ||
        hand[12] != 2.0f || hand[14] != 1.0f ||
        !approximatelyEqual(attachment[12], 2.0f + cosine) || !approximatelyEqual(attachment[13], cosine) ||
        attachment[14] != 1.0f || palette[0] != 0.0f) {
        std::fprintf(stderr, "The pose must preserve actor movement and keep the attachment on its limb.\n");
        return 1;
    }

    std::copy(handPose.begin(), handPose.end(), hand);
    const auto sampleAt = [&](Identity key, uintptr_t rig, Position live, uint32_t serial, int elapsedMs) {
        return pose.Observe(key, rig, bones, live, serial, update + milliseconds(elapsedMs),
                            actor.data(), palette.data());
    };
    if (!matches(sampleAt(player, 1, moved, 101, 16), 1.0f, "same_update") ||
        !matches(sampleAt(player, 1, moved, 103, 32), 1.0f, "update_gap_reset") ||
        !matches(sampleAt(respawn, 1, moved, 104, 48), 1.0f, "identity_reset") ||
        !matches(sampleAt(respawn, 2, moved, 105, 64), 1.0f, "rig_reset") ||
        !matches(sampleAt(respawn, 2, moved, 106, 165), 1.0f, "draw_gap_reset") ||
        !matches(sampleAt(respawn, 2, pos(10), 107, 181), 1.0f, "distance_reset")) {
        std::fprintf(stderr, "The pose must stop blending at the update boundary or on a discontinuity.\n");
        return 1;
    }
    return 0;
}
