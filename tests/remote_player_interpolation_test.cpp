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
    if (history.count!=2 || history.serial!=120) return 1;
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

    // A 1.25-unit packet correction and ordinary 0.125-unit/tick movement.
    // The normal movement is not delayed by the residual correction.
    SimulationHistory corrected{};
    corrected.Observe(player,pos(0),200,at(0));
    corrected.Observe(player,pos(.125),201,at(16));
    corrected.correction.Record({1.25,0,0});
    corrected.Observe(player,pos(1.5),202,at(32));
    if (!closeEnough(corrected.correction.duration,100) ||
        !closeEnough(corrected.correction.applied,1.25) ||
        !closeEnough(corrected.SampleForRender(player,pos(1.5),202,at(32)).x,.125) ||
        !closeEnough(corrected.SampleForRender(player,pos(1.5),202,at(40)).x,.2875)) return 1;
    corrected.Observe(player,pos(1.625),203,at(48));
    if (!closeEnough(corrected.SampleForRender(player,pos(1.625),203,at(48)).x,.45) ||
        !closeEnough(corrected.SampleForRender(player,pos(1.625),203,at(56)).x,.6125)) return 1;
    // Overlapping corrections transfer only the bounded amount. They do not
    // double-count the existing residual or introduce a jump at alpha zero.
    const double beforeOverlap=corrected.SampleForRender(player,pos(1.625),203,at(64)).x;
    corrected.correction.Record({1.25,0,0});
    corrected.Observe(player,pos(3),204,at(64));
    if (!closeEnough(corrected.correction.Residual(at(64)).Length(),1.5) ||
        !closeEnough(corrected.SampleForRender(player,pos(3),204,at(64)).x,beforeOverlap) ||
        std::strcmp(corrected.correction.mode,"limited")) return 1;
    // A later opposite correction can cancel a previous residual.
    CorrectionSmoothing opposite{};
    opposite.Record({1,0,0}); opposite.BeginTick(at(0));
    opposite.Record({-.8,0,0}); opposite.BeginTick(at(16));
    if (!closeEnough(opposite.Residual(at(16)).Length(),0)) return 1;
    // Small corrections are unchanged, and residual expires without extrapolation.
    CorrectionSmoothing small{};
    small.Record({.1,0,0});
    if (!closeEnough(small.BeginTick(at(0)).Length(),0)) return 1;
    small.Record({.75,0,0}); small.BeginTick(at(16));
    if (!closeEnough(small.Residual(at(76)).Length(),0)) return 1;
    // Gaps and identity changes discard any residual and pending correction.
    corrected.correction.Record({1,0,0});
    corrected.Observe(respawn,pos(5),205,at(80));
    if (corrected.count!=1 || corrected.correction.pending.Length()!=0 ||
        corrected.correction.Residual(at(80)).Length()!=0) return 1;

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
    if (pose.Observe(player, 1, bones, start, 100, first, identity.data(), palette.data()) != 1.0f) {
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
    const float begin = pose.Observe(player, 1, bones, moved, 101, update, actor.data(), palette.data());
    const float middle = pose.Observe(player, 1, bones, moved, 101, update + milliseconds(8),
                                      actor.data(), palette.data());
    pose.Apply(middle, actor.data(), palette.data(), attachment.data(), nullptr);
    const float cosine = std::sqrt(0.5f);
    const auto approximatelyEqual = [](float a, float b) { return std::abs(a - b) < 0.0001f; };
    if (begin != 0.0f || middle != 0.5f || !approximatelyEqual(hand[0], cosine) || !approximatelyEqual(hand[1], cosine) ||
        hand[12] != 2.0f || hand[14] != 1.0f ||
        !approximatelyEqual(attachment[12], 2.0f + cosine) || !approximatelyEqual(attachment[13], cosine) ||
        attachment[14] != 1.0f || palette[0] != 0.0f) {
        std::fprintf(stderr, "The pose must preserve actor movement and keep the attachment on its limb.\n");
        return 1;
    }

    std::copy(handPose.begin(), handPose.end(), hand);
    if (pose.Observe(player, 1, bones, moved, 101, update + milliseconds(16),
                     actor.data(), palette.data()) != 1.0f ||
        pose.Observe(player, 1, bones, moved, 103, update + milliseconds(32),
                     actor.data(), palette.data()) != 1.0f ||
        pose.Observe(respawn, 1, bones, moved, 104, update + milliseconds(48),
                     actor.data(), palette.data()) != 1.0f) {
        std::fprintf(stderr, "The pose must stop blending at the update boundary or on a discontinuity.\n");
        return 1;
    }
    return 0;
}
