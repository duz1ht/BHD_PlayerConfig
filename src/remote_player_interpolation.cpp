#include "remote_player_interpolation.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cwchar>

#include "camera_position_math.h"
#include "high_frequency_viewmodel_math.h"

namespace remote_player_interpolation {
namespace {
using camera_position::Position;
using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::duration<double, std::milli>;

constexpr uintptr_t kActorPool = 0x00715900;
constexpr uintptr_t kLocalPlayer = 0x0096C290;
constexpr uintptr_t kNetworkReady = 0x009F2194;
constexpr uintptr_t kPlayerPacket = 0x00482E10;
constexpr uintptr_t kBuildPlayerPalette = 0x00484150;
constexpr uintptr_t kBuildActorMatrix = 0x0055DB60;
constexpr uintptr_t kRenderShadow = 0x00535570;
constexpr size_t kMountOffset = 0x130;
constexpr size_t kSupportObjectOffset = 0x13C;

// The shadow renderer temporarily zeros actor XYZ and matrix translation.
// Mark the native call explicitly rather than treating world origin as invalid.
thread_local uintptr_t g_shadowActor = 0;
struct ShadowPassScope {
    uintptr_t previous;
    explicit ShadowPassScope(uintptr_t actor) : previous(g_shadowActor) { g_shadowActor = actor; }
    ~ShadowPassScope() { g_shadowActor = previous; }
};
bool IsShadowPass(uintptr_t actor) { return actor != 0 && actor == g_shadowActor; }

void __cdecl RenderShadow(unsigned int shadowId, uintptr_t actor, uintptr_t model) {
    ShadowPassScope scope(actor);
    reinterpret_cast<void(__cdecl*)(unsigned int, uintptr_t, uintptr_t)>(kRenderShadow)(shadowId, actor, model);
}
constexpr uintptr_t kGameUpdateSerial = 0x009F374C;
constexpr uintptr_t kActiveActorCount = 0x00683F10;
constexpr uintptr_t kFinishActorEvents = 0x00444890;
constexpr size_t kActorSize = 0x29C;
constexpr size_t kPlayerSlots = 256;
constexpr int kMaxBones = 64;
constexpr int kAttachmentBone = 16;
constexpr int kSecondaryBone = 15;
constexpr float kFixedToWorld = 1.0f / 65536;
constexpr int64_t kMaxStep = 4 * 65536;
constexpr Milliseconds kGameUpdateTime{16};
constexpr Milliseconds kMaxPoseGap{100};

template <typename T>
T Read(uintptr_t address) {
    return *reinterpret_cast<const T*>(address);
}

struct Identity {
    uintptr_t actor, definition, playerState;
    uint32_t networkId, life;

    bool operator==(const Identity& other) const {
        return actor == other.actor && definition == other.definition &&
               playerState == other.playerState && networkId == other.networkId &&
               life == other.life;
    }
};

bool WithinBlendDistance(Position a, Position b) {
    const int64_t x = int64_t(b.x) - a.x;
    const int64_t y = int64_t(b.y) - a.y;
    const int64_t z = int64_t(b.z) - a.z;
    const auto withinRange = [](int64_t axis) { return axis >= -kMaxStep && axis <= kMaxStep; };
    return withinRange(x) && withinRange(y) && withinRange(z) &&
           x * x + y * y + z * z <= kMaxStep * kMaxStep;
}

// Render-only interpolation of completed native simulation states.
struct WorldPosition {
    double x = 0, y = 0, z = 0;
    WorldPosition operator+(WorldPosition b) const { return {x+b.x,y+b.y,z+b.z}; }
    WorldPosition operator-(WorldPosition b) const { return {x-b.x,y-b.y,z-b.z}; }
    WorldPosition operator*(double k) const { return {x*k,y*k,z*k}; }
    double Length() const { return std::sqrt(x*x+y*y+z*z); }
};
WorldPosition World(Position p) {
    return {p.x * double(kFixedToWorld), p.y * double(kFixedToWorld), p.z * double(kFixedToWorld)};
}
// Timing is expressed in nominal simulation milliseconds. Small changes to the
// playback rate track clock drift without re-anchoring on every completed tick.
constexpr double kPresentationDelayMs = 16.0;
constexpr double kMaxExtrapolationMs = 10.0;
constexpr double kMaxExtrapolationSpeed = 0.020; // world units per ms
constexpr double kMaxCorrectionOffset = 1.50;
constexpr double kMaxReconciliationOffset = 0.25;
constexpr size_t kHistorySize = 8;
constexpr size_t kCorrectionTicks = 4;
constexpr double kTickMs = kGameUpdateTime.count();

WorldPosition LimitLength(WorldPosition value, double limit) {
    const double length = value.Length();
    return length > limit ? value * (limit / length) : value;
}

struct CorrectionSmoothing {
    WorldPosition pending{};
    std::array<WorldPosition, kCorrectionTicks - 1> offsets{};
    double applied = 0;
    const char* mode = "idle";

    void Record(WorldPosition delta) { pending = pending + delta; }

    WorldPosition BeginTick() {
        const auto first = offsets.front();
        const bool hasCorrection = pending.Length() > 0;
        bool limited = false;
        for (size_t i = 0; i < offsets.size(); ++i) {
            const auto carried = i + 1 < offsets.size() ? offsets[i + 1] : WorldPosition{};
            // Apply one quarter at this tick and another quarter on each
            // subsequent tick. Overlapping corrections add as vectors.
            const double weight = 1.0 - double(i + 1) / kCorrectionTicks;
            const auto combined = carried - pending * weight;
            const auto bounded = LimitLength(combined, kMaxCorrectionOffset);
            if (i == 0) applied = (bounded - carried).Length();
            limited |= combined.Length() > kMaxCorrectionOffset;
            offsets[i] = bounded;
        }
        pending = {};
        mode = hasCorrection ? (limited ? "limited" : "smoothed")
                             : first.Length() > 0 ? "decaying" : "idle";
        return offsets.front();
    }
};

struct SimulationHistory {
    struct Sample {
        WorldPosition position{};
        WorldPosition correction{};
        WorldPosition Corrected() const { return position + correction; }
    };
    struct RenderSample {
        WorldPosition position{};
        WorldPosition correction{};
        double phase = 1;
        double extrapolationMs = 0;
    };

    Identity identity{};
    Position current{};
    uint32_t serial = 0;
    size_t count = 0, latest = 0;
    std::array<Sample, kHistorySize> samples{};
    Clock::time_point completed{};
    double tickTime = 0, clockTime = 0, clockRate = 1, phaseError = 0;
    CorrectionSmoothing correction{};
    WorldPosition reconciliation{};
    Clock::time_point reconciliationStarted{};
    WorldPosition visual{};
    double alpha = 1, playbackLagMs = 0, extrapolationMs = 0;
    double correctionOffset = 0, reconciliationOffset = 0;
    const char* mode = "empty";

    const Sample& Back(size_t steps) const {
        return samples[(latest + samples.size() - steps) % samples.size()];
    }

    double SimulationTimeAt(Clock::time_point now) const {
        return clockTime + Milliseconds(now - completed).count() * clockRate;
    }

    WorldPosition ReconciliationAt(Clock::time_point now) const {
        const double fraction = std::clamp(Milliseconds(now - reconciliationStarted).count() / kTickMs, 0.0, 1.0);
        return reconciliation * (1.0 - fraction);
    }

    RenderSample Evaluate(double target) const {
        const auto& newest = Back(0);
        const double behind = tickTime - target;
        if (behind < 0) {
            const auto lastStep = newest.Corrected() - Back(1).Corrected();
            auto delta = lastStep;
            if (count >= 3) {
                const auto priorStep = Back(1).Corrected() - Back(2).Corrected();
                const double dot = lastStep.x * priorStep.x + lastStep.y * priorStep.y + lastStep.z * priorStep.z;
                // A reversal or a stationary latest segment should not inherit
                // momentum that existed before it.
                if (dot > 0)
                    delta = (lastStep + priorStep) * 0.5;
            }
            const double extra = std::min(-behind, kMaxExtrapolationMs);
            const auto velocity = LimitLength(delta * (1.0 / kTickMs), kMaxExtrapolationSpeed);
            return {newest.Corrected() + velocity * extra, newest.correction, 1, extra};
        }

        const double stepsBack = std::min(behind / kTickMs, double(count - 1));
        const size_t newer = static_cast<size_t>(stepsBack);
        const size_t older = std::min(newer + 1, count - 1);
        const double fraction = stepsBack - double(newer);
        const auto& a = Back(newer);
        const auto& b = Back(older);
        return {a.Corrected() + (b.Corrected() - a.Corrected()) * fraction,
                a.correction + (b.correction - a.correction) * fraction, 1.0 - fraction, 0};
    }

    const char* Observe(Identity key, Position position, uint32_t step, Clock::time_point now) {
        if (count && identity == key && step == serial && position == current)
            return "same_tick";
        const bool same = count && identity == key;
        const bool consecutive = same && step - serial == 1;
        const bool distanceOK = same && WithinBlendDistance(current, position);
        const bool timingOK = same && now >= completed && now - completed <= kMaxPoseGap;
        const char* reason = !same ? "identity_reset" : !consecutive ? "tick_gap_reset" :
            !distanceOK ? "distance_reset" : !timingOK ? "time_gap_reset" : "simulation_tick";

        if (consecutive && distanceOK && timingOK) {
            const double nextClockTime = SimulationTimeAt(now);
            const double target = nextClockTime - kPresentationDelayMs;
            const bool replacePrediction = count >= 2 && target > tickTime;
            const auto oldVisual = replacePrediction ? Evaluate(target).position : WorldPosition{};
            tickTime += kTickMs;
            clockTime = nextClockTime;
            const double error = std::clamp(tickTime - clockTime, -32.0, 32.0);
            phaseError += (error - phaseError) * 0.05;
            clockRate = 1.0 + std::clamp(phaseError / 250.0, -0.02, 0.02);

            latest = (latest + 1) % samples.size();
            samples[latest] = {World(position), correction.BeginTick()};
            count = std::min(count + 1, samples.size());
            if (replacePrediction) {
                reconciliation = LimitLength(ReconciliationAt(now) + oldVisual - Evaluate(target).position,
                                             kMaxReconciliationOffset);
                reconciliationStarted = now;
            }
        } else {
            *this = {};
            count = 1;
            samples[0] = {World(position), {}};
        }
        current = position;
        serial = step;
        identity = key;
        completed = now;
        correctionOffset = Back(0).correction.Length();
        mode = reason;
        return reason;
    }

    WorldPosition SampleForRender(Identity key, Position live, uint32_t step, Clock::time_point now) {
        const auto native = World(live);
        alpha = 1;
        extrapolationMs = playbackLagMs = reconciliationOffset = 0;
        visual = native;
        if (!count || !(identity == key)) {
            *this = {};
            mode = "no_simulation_state";
            return native;
        }
        if (!WithinBlendDistance(current, live)) {
            *this = {};
            mode = "native_discontinuity";
            return native;
        }
        if (step != serial || now < completed || now - completed > kMaxPoseGap) {
            *this = {};
            mode = "stale_simulation_state";
            return native;
        }
        if (count < 2) {
            mode = "warmup";
            return native;
        }

        const double target = SimulationTimeAt(now) - kPresentationDelayMs;
        const auto sample = Evaluate(target);
        const auto residual = ReconciliationAt(now);
        visual = sample.position + residual;
        if ((visual - native).Length() > 4.0) {
            *this = {};
            mode = "offset_safety_reset";
            return native;
        }
        alpha = sample.phase;
        playbackLagMs = tickTime - target;
        extrapolationMs = sample.extrapolationMs;
        correctionOffset = sample.correction.Length();
        reconciliationOffset = residual.Length();
        mode = playbackLagMs < -kMaxExtrapolationMs ? "simulation_hold" :
            extrapolationMs > 0 ? "simulation_extrapolate" : "simulation_interpolate";
        return visual;
    }
};

struct PacketContext {
    const void* buffer;
    int size;
    const void* end;
    const void* cursor;
    uintptr_t actor;
    int mode;
    int record;
};
static_assert(sizeof(void*) == 4 && offsetof(PacketContext, actor) == 0x10);
using ReadPacketFn = int(__cdecl*)(PacketContext*);
using BuildPaletteFn = void(__cdecl*)(float*, uintptr_t, float*, float*, void*);
using BuildActorMatrixFn = void(__cdecl*)(float*, const int32_t*);

constexpr int kMatrixSize = high_frequency_viewmodel::kMatrixValueCount;
using Matrix = std::array<float, kMatrixSize>;

bool IsRigidMatrix(const float* matrix) {
    const auto dot = [matrix](int a, int b) {
        return matrix[a] * matrix[b] + matrix[a + 1] * matrix[b + 1] + matrix[a + 2] * matrix[b + 2];
    };
    const float determinant =
        matrix[0] * (matrix[5] * matrix[10] - matrix[6] * matrix[9]) -
        matrix[4] * (matrix[1] * matrix[10] - matrix[2] * matrix[9]) +
        matrix[8] * (matrix[1] * matrix[6] - matrix[2] * matrix[5]);
    constexpr float tolerance = 0.02f;
    return std::abs(determinant - 1.0f) < tolerance &&
           std::abs(dot(0, 0) - 1.0f) < tolerance && std::abs(dot(4, 4) - 1.0f) < tolerance &&
           std::abs(dot(8, 8) - 1.0f) < tolerance && std::abs(dot(0, 4)) < tolerance &&
           std::abs(dot(0, 8)) < tolerance && std::abs(dot(4, 8)) < tolerance &&
           std::isfinite(matrix[12]) && std::isfinite(matrix[13]) && std::isfinite(matrix[14]);
}

struct BonePose {
    Matrix local{};
    bool valid = false;
};

struct PoseHistory {
    Identity identity{};
    uintptr_t skeleton = 0;
    int boneCount = 0;
    uint32_t update = 0;
    Position position{};
    Clock::time_point sampleTime{}, lastDraw{};
    bool blending = false;
    std::array<BonePose, kMaxBones> previous{}, current{};

    // Capture native poses once per game update in the actor's coordinate frame.
    float Observe(Identity key, uintptr_t rig, int bones, Position live, uint32_t serial,
                  Clock::time_point now, const float* actorMatrix, const float* palette) {
        const bool continuous = identity == key && skeleton == rig && boneCount == bones &&
            now - lastDraw <= kMaxPoseGap && WithinBlendDistance(position, live);
        lastDraw = now;
        if (!continuous || serial != update) {
            blending = continuous && serial - update == 1;
            if (blending) std::copy_n(current.begin(), bones, previous.begin());
            Matrix inverse{};
            high_frequency_viewmodel::InvertRigidTransform(actorMatrix, inverse.data());
            for (int bone = 0; bone < bones; ++bone) {
                const auto* native = palette + bone * kMatrixSize;
                auto& pose = current[bone];
                pose.valid = IsRigidMatrix(native);
                if (pose.valid) high_frequency_viewmodel::MultiplyMatrix(inverse.data(), native, pose.local.data());
            }
            identity = key;
            skeleton = rig;
            boneCount = bones;
            position = live;
            update = serial;
            sampleTime = now;
        }
        return blending ? static_cast<float>(std::clamp(Milliseconds(now - sampleTime) /
                                                         kGameUpdateTime, 0.0, 1.0)) : 1.0f;
    }

    void Apply(float alpha, const float* actorMatrix, float* palette,
               float* attachment, float* secondary) const {
        for (int bone = 0; bone < boneCount; ++bone) {
            auto* native = palette + bone * kMatrixSize;
            // The renderer can hide a bone with a singular matrix.
            if (!previous[bone].valid || !current[bone].valid || !IsRigidMatrix(native)) continue;
            Matrix local{}, world{};
            high_frequency_viewmodel::InterpolateRigidTransform(previous[bone].local.data(),
                current[bone].local.data(), alpha, local.data());
            high_frequency_viewmodel::MultiplyMatrix(actorMatrix, local.data(), world.data());

            // The native builder places these sockets from bones 16 and 15.
            // Keep each socket's offset relative to its current bone.
            float* socket = bone == kAttachmentBone ? attachment :
                            bone == kSecondaryBone ? secondary : nullptr;
            if (socket != nullptr) {
                Matrix inverse{}, relative{};
                high_frequency_viewmodel::InvertRigidTransform(native, inverse.data());
                high_frequency_viewmodel::MultiplyMatrix(inverse.data(), socket, relative.data());
                high_frequency_viewmodel::MultiplyMatrix(world.data(), relative.data(), socket);
            }
            std::copy(world.begin(), world.end(), native);
        }
    }
};

SimulationHistory g_players[kPlayerSlots]{};
PoseHistory g_poses[kPlayerSlots]{};
bool g_positionEnabled = false;
bool g_animationEnabled = false;
bool g_telemetryEnabled = false;
struct TelemetryState {
    Identity packetKey{}, renderKey{};
    Clock::time_point packetTime{}, renderTime{};
    double previousGap = -1, x = 0, y = 0, z = 0;
};
TelemetryState g_telemetry[kPlayerSlots]{};
FILE* g_log = nullptr;
bool g_logAttempted = false;
Clock::time_point g_logStart{}, g_logFlush{};

void Log(size_t slot, const char* event, const char* reason, Identity key,
         Position native, const SimulationHistory& history, Clock::time_point now,
         float remaining = 0, int record = -1, bool applied = false,
         float poseAlpha = -1.0f, const char* poseReason = "not_sampled",
         WorldPosition packetDelta = {}) {
    if (!g_telemetryEnabled || slot >= kPlayerSlots) return;
    if (!g_logAttempted) {
        g_logAttempted = true;
        wchar_t path[MAX_PATH]{};
        const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (!n || n >= MAX_PATH) return;
        wchar_t* slash = wcsrchr(path, L'\\');
        if (!slash) return;
        slash[1] = 0;
        if (wcslen(path) + 100 >= MAX_PATH) return;
        wcscat_s(path, MAX_PATH, L"RemotePlayerTelemetry");
        CreateDirectoryW(path, nullptr);
        SYSTEMTIME st{};
        GetLocalTime(&st);
        const size_t len = wcslen(path);
        swprintf_s(path + len, MAX_PATH - len,
            L"\\remote_%04u%02u%02u_%02u%02u%02u_%lu.csv",
            unsigned(st.wYear), unsigned(st.wMonth), unsigned(st.wDay), unsigned(st.wHour),
            unsigned(st.wMinute), unsigned(st.wSecond), GetCurrentProcessId());
        if (_wfopen_s(&g_log, path, L"wb") != 0 || !g_log) return;
        setvbuf(g_log, nullptr, _IOFBF, 65536);
        g_logStart = g_logFlush = now;
        std::fputs("time_ms,slot,network_id,life,event,reason,record,update_serial,"
                   "native_x,native_y,native_z,visual_x,visual_y,visual_z,"
                   "remaining,blend_ms,sample_age_ms,packet_gap_ms,packet_jitter_ms,"
                   "draw_gap_ms,visual_speed,offset_applied,pose_alpha,pose_reason,simulation_count,simulation_serial,simulation_phase,simulation_age_ms,visual_offset,simulation_mode,packet_dx,packet_dy,packet_dz,packet_correction,pending_correction,correction_offset,correction_duration_ms,correction_transferred,correction_mode,playback_lag_ms,extrapolation_ms,reconciliation_offset,on_support_object\n", g_log);
    }
    if (!g_log) return;
    auto& state = g_telemetry[slot];
    double gap = -1, jitter = -1, drawGap = -1, speed = -1;
    const double scale = kFixedToWorld;
    const double x = native.x * scale, y = native.y * scale, z = native.z * scale;
    const double vx = applied ? history.visual.x : x;
    const double vy = applied ? history.visual.y : y;
    const double vz = applied ? history.visual.z : z;
    if (std::strcmp(event, "packet") == 0) {
        if (state.packetKey == key && state.packetTime != Clock::time_point{}) {
            gap = Milliseconds(now - state.packetTime).count();
            if (state.previousGap >= 0) jitter = std::abs(gap - state.previousGap);
        }
        state.packetKey = key;
        state.packetTime = now;
        state.previousGap = gap;
    } else if (std::strcmp(event, "render") == 0) {
        if (state.renderKey == key && state.renderTime != Clock::time_point{}) {
            drawGap = Milliseconds(now - state.renderTime).count();
            if (drawGap > 0) {
                const double dx = vx - state.x, dy = vy - state.y, dz = vz - state.z;
                speed = std::sqrt(dx*dx + dy*dy + dz*dz) * 1000 / drawGap;
            }
        }
        state.renderKey = key;
        state.renderTime = now;
        state.x = vx; state.y = vy; state.z = vz;
    } else if (std::strcmp(event, "shadow") != 0 && std::strcmp(event, "simulation") != 0) {
        state = {};
    }
    const double age = history.count ? Milliseconds(now - history.completed).count() : -1;
    const bool rendered = std::strcmp(event, "render") == 0;
    std::fprintf(g_log, "%.3f,%zu,%u,%u,%s,%s,%d,%u,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.3f,%.3f,%.3f,%.3f,%.3f,%.5f,%d,%.5f,%s,%zu,%.3f,%.3f,%.3f,%.5f,%s,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.3f,%.5f,%s,%.3f,%.3f,%.5f,%d\n",
        Milliseconds(now - g_logStart).count(), slot, key.networkId, key.life, event, reason, record,
        Read<uint32_t>(kGameUpdateSerial), x,y,z,vx,vy,vz,remaining,16.0,age,
        gap,jitter,drawGap,speed,applied ? 1 : 0,poseAlpha,poseReason,
        history.count,double(history.serial),history.alpha,age,
        std::sqrt((vx-x)*(vx-x)+(vy-y)*(vy-y)+(vz-z)*(vz-z)),history.mode,
        packetDelta.x,packetDelta.y,packetDelta.z,packetDelta.Length(),
        history.correction.pending.Length(),history.correctionOffset,
        kTickMs * kCorrectionTicks,history.correction.applied,history.correction.mode,
        rendered ? history.playbackLagMs : 0, rendered ? history.extrapolationMs : 0,
        rendered ? history.reconciliationOffset : 0,
        key.actor && Read<uintptr_t>(key.actor + kSupportObjectOffset) != 0 ? 1 : 0);
    if (now - g_logFlush >= std::chrono::seconds(1)) {
        std::fflush(g_log);
        g_logFlush = now;
    }
}

Position ReadPosition(uintptr_t actor) {
    return {Read<int32_t>(actor + 8), Read<int32_t>(actor + 0xC), Read<int32_t>(actor + 0x10)};
}

size_t FindSlot(uintptr_t actor) {
    const auto pool = Read<uintptr_t>(kActorPool);
    if (pool == 0 || actor < pool) return kPlayerSlots;
    const auto offset = actor - pool;
    if (offset % kActorSize != 0 || offset / kActorSize >= kPlayerSlots) return kPlayerSlots;
    return offset / kActorSize;
}

const char* ExclusionReason(uintptr_t actor, uintptr_t definition, bool networkReady, uintptr_t localPlayer) {
    if (!networkReady) return "network_not_ready";
    if (actor == localPlayer) return "local_player";
    if ((Read<uint32_t>(actor + 0x20) & 5) != 1) return "actor_flags";
    if (Read<int16_t>(actor + 0xE2) <= 0) return "dead";
    // The ground probe stores the support object independently of the mount.
    if (Read<uintptr_t>(actor + kMountOffset) != 0) return "mounted";
    if (!definition || Read<uintptr_t>(definition + 0x13C) != kPlayerPacket) return "not_player_definition";
    return nullptr;
}
bool IdentifyRemotePlayer(uintptr_t actor, Identity& identity) {
    const auto definition = Read<uintptr_t>(actor + 0x24);
    if (ExclusionReason(actor, definition, Read<int>(kNetworkReady) != 0,
                        Read<uintptr_t>(kLocalPlayer))) return false;
    identity = {actor, definition, Read<uintptr_t>(actor + 0x38),
                Read<uint32_t>(actor + 0x48), Read<uint32_t>(actor + 0x4C)};
    return true;
}

// Capture the entire eligible player pool after the native actor update and
// its subsequent event processing. Never sample or alter shadow coordinates.
void __cdecl FinishActorEvents() {
    reinterpret_cast<void(__cdecl*)()>(kFinishActorEvents)();
    if (!g_positionEnabled) return;
    const auto pool = Read<uintptr_t>(kActorPool);
    const auto serial = Read<uint32_t>(kGameUpdateSerial);
    const auto now = Clock::now();
    const size_t count = pool && Read<int>(kNetworkReady) != 0 ?
        static_cast<size_t>(std::clamp(Read<int>(kActiveActorCount), 0, int(kPlayerSlots))) : 0;
    for (size_t slot = 0; slot < kPlayerSlots; ++slot) {
        auto& history = g_players[slot];
        Identity key{};
        const uintptr_t actor = pool + slot*kActorSize;
        if (slot >= count || !Read<uint32_t>(actor) || !IdentifyRemotePlayer(actor,key)) {
            if (history.count) history = {};
            continue;
        }
        const auto position = ReadPosition(actor);
        const char* reason = history.Observe(key, position, serial, now);
        Log(slot,"simulation",reason,key,position,history,now);
    }
}

// Measure the native correction immediately before and after reception.
// Packets supply only correction vectors, never simulation samples or cadence.
int __cdecl ReceivePlayerPosition(PacketContext* packet) {
    const auto definition = Read<uintptr_t>(packet->actor + 0x24);
    const auto receive = Read<ReadPacketFn>(definition + 0x13C);
    if (packet->mode != 2 || (packet->record != 0xB && packet->record != 0xC) ||
        reinterpret_cast<uintptr_t>(receive) != kPlayerPacket) return receive(packet);
    const auto actor = packet->actor;
    const size_t slot = FindSlot(actor);
    if (slot == kPlayerSlots) return receive(packet);
    auto& history = g_players[slot];
    Identity beforeKey{}, afterKey{};
    const bool wasOnFoot = IdentifyRemotePlayer(actor, beforeKey);
    const auto before = ReadPosition(actor);
    const int result = receive(packet);
    if (result != 0 || !wasOnFoot || !IdentifyRemotePlayer(actor, afterKey) ||
        !(beforeKey == afterKey)) {
        if (wasOnFoot && g_telemetryEnabled)
            Log(slot,"packet_reset","eligibility_or_identity",beforeKey,before,history,Clock::now(),0,packet->record);
        if (result != 0 || !IdentifyRemotePlayer(actor, afterKey) || !(beforeKey == afterKey)) history = {};
    } else {
        const auto live = ReadPosition(actor);
        const bool reset = !WithinBlendDistance(before,live);
        const auto delta = World(live)-World(before);
        if (reset) history = {};
        else if (history.count && history.identity == afterKey)
            history.correction.Record(delta);
        Log(slot,"packet",reset ? "distance_reset" : live == before ? "duplicate" : "native_correction",
            afterKey,live,history,Clock::now(),0,packet->record,false,-1.0f,"not_sampled",delta);
    }
    return result;
}

struct VisualOffset { float x, y, z; };

VisualOffset ToVisualOffset(WorldPosition visual, Position native) {
    const auto offset = visual-World(native);
    // The native matrix builder maps game coordinates to (-Y, Z, X).
    return {static_cast<float>(-offset.y),static_cast<float>(offset.z),static_cast<float>(offset.x)};
}

void Translate(float* matrix, VisualOffset offset) {
    matrix[12] += offset.x;
    matrix[13] += offset.y;
    matrix[14] += offset.z;
}

void __cdecl BuildWorldPlayerPalette(float* palette, uintptr_t actor,
                                    float* attachment, float* secondary, void* extra) {
    reinterpret_cast<BuildPaletteFn>(kBuildPlayerPalette)(palette, actor, attachment, secondary, extra);
    const size_t slot = FindSlot(actor);
    if (slot == kPlayerSlots) return;
    auto& position = g_players[slot];
    auto& pose = g_poses[slot];

    // A shadow palette is in an intentionally different coordinate space.
    // Leave its native matrices intact, and never mutate either history.
    if (IsShadowPass(actor)) {
        if (g_telemetryEnabled) {
            Identity key{};
            if (IdentifyRemotePlayer(actor, key))
                Log(slot, "shadow", "native_shadow_pass", key, ReadPosition(actor),
                    position, Clock::now(), 0, -1, false, -1, "shadow_skipped");
        }
        return;
    }

    Identity identity{};
    if (!IdentifyRemotePlayer(actor, identity)) {
        if (g_telemetryEnabled && actor != Read<uintptr_t>(kLocalPlayer)) {
            const auto def = Read<uintptr_t>(actor + 0x24);
            if (def && Read<uintptr_t>(def + 0x13C) == kPlayerPacket)
                Log(slot, "excluded", ExclusionReason(actor, def, Read<int>(kNetworkReady) != 0,
                                                      Read<uintptr_t>(kLocalPlayer)),
                    {actor, def, Read<uintptr_t>(actor + 0x38), Read<uint32_t>(actor + 0x48),
                     Read<uint32_t>(actor + 0x4C)}, ReadPosition(actor), position, Clock::now());
        }
        position = {};
        pose.identity = {};
        return;
    }
    const auto live = ReadPosition(actor);
    const auto now = Clock::now();
    const auto visual = g_positionEnabled ? position.SampleForRender(identity, live, Read<uint32_t>(kGameUpdateSerial), now) : World(live);
    const bool applied = g_positionEnabled && (visual-World(live)).Length() > 0.00001;
    const char* reason = g_positionEnabled ? position.mode : "position_disabled";
    const float remaining = static_cast<float>(position.alpha);
    if (!g_animationEnabled && !applied) {
        Log(slot, "render", reason, identity, live, position, now, remaining);
        return;
    }

    const auto modelGroup = Read<uintptr_t>(actor + 0x28);
    const auto skeleton = modelGroup != 0 ? Read<uintptr_t>(modelGroup + 0x90) : 0;
    const int bones = skeleton != 0 ? Read<int>(skeleton + 0x10) : 0;
    // The caller's stack reserves 0x1000 bytes for the 64-byte matrices.
    if (bones < 1 || bones > kMaxBones) {
        Log(slot, "render", "invalid_bones", identity, live, position, now, remaining);
        pose.identity = {};
        return;
    }
    float poseAlpha = -1.0f;
    const char* poseReason = "disabled";
    if (g_animationEnabled) {
        Matrix actorMatrix{};
        reinterpret_cast<BuildActorMatrixFn>(kBuildActorMatrix)(
            actorMatrix.data(), reinterpret_cast<const int32_t*>(actor + 8));
        const auto serial = Read<uint32_t>(kGameUpdateSerial);
        if (g_telemetryEnabled) {
            if (!(pose.identity == identity)) poseReason = "identity_reset";
            else if (pose.skeleton != skeleton || pose.boneCount != bones) poseReason = "rig_reset";
            else if (now - pose.lastDraw > kMaxPoseGap) poseReason = "draw_gap_reset";
            else if (!WithinBlendDistance(pose.position, live)) poseReason = "distance_reset";
            else if (serial == pose.update) poseReason = "same_update";
            else if (serial - pose.update != 1) poseReason = "update_gap_reset";
            else poseReason = "new_update";
        }
        poseAlpha = pose.Observe(identity, skeleton, bones, live, serial, now, actorMatrix.data(), palette);
        if (poseAlpha < 1.0f) pose.Apply(poseAlpha, actorMatrix.data(), palette, attachment, secondary);
    }
    if (applied) {
        const auto offset = ToVisualOffset(visual, live);
        for (int bone = 0; bone < bones; ++bone) Translate(palette + bone * kMatrixSize, offset);
        Translate(attachment, offset);
        Translate(secondary, offset);
    }
    Log(slot, "render", reason, identity, live, position, now, remaining, -1,
        applied, poseAlpha, poseReason);
}

struct CallPatch {
    uintptr_t address;
    uintptr_t replacement;
    size_t size;
    unsigned char expected[6];
    DWORD protection = 0;
};
}  // namespace

bool Install(bool position, bool animation, bool telemetry) {
    if (!position && !animation) return true;
    CallPatch patches[] = {
        {0x0048DF08, reinterpret_cast<uintptr_t>(&BuildWorldPlayerPalette), 5,
         {0xE8, 0x43, 0x62, 0xFF, 0xFF}},
        {0x005358D5, reinterpret_cast<uintptr_t>(&RenderShadow), 5,
         {0xE8, 0x96, 0xFC, 0xFF, 0xFF}},
        {0x004B4B6F, reinterpret_cast<uintptr_t>(&FinishActorEvents), 5,
         {0xE8, 0x1C, 0xFD, 0xF8, 0xFF}},
        {0x00485E6C, reinterpret_cast<uintptr_t>(&ReceivePlayerPosition), 6,
         {0xFF, 0x90, 0x3C, 0x01, 0x00, 0x00}},
    };
    // Position mode captures completed simulation ticks; packet hook only detects discontinuities and logs diagnostics.
    const size_t count = position ? 4 : 2;
    for (size_t index = 0; index < count; ++index) {
        const auto& call = patches[index];
        if (std::memcmp(reinterpret_cast<const void*>(call.address), call.expected, call.size) != 0)
            return false;
    }
    bool ready = true;
    for (size_t index = 0; index < count; ++index) {
        auto& call = patches[index];
        if (!VirtualProtect(reinterpret_cast<void*>(call.address), call.size,
                            PAGE_EXECUTE_READWRITE, &call.protection)) {
            ready = false;
            break;
        }
    }
    if (ready) {
        g_positionEnabled = position;
        g_animationEnabled = animation;
        g_telemetryEnabled = telemetry;
    }
    for (size_t index = 0; index < count; ++index) {
        const auto& call = patches[index];
        auto* address = reinterpret_cast<unsigned char*>(call.address);
        if (ready) {
            unsigned char replacement[] = {0xE8, 0, 0, 0, 0, 0x90};
            const auto distance = static_cast<uint32_t>(call.replacement - (call.address + 5));
            std::memcpy(replacement + 1, &distance, sizeof(distance));
            std::memcpy(address, replacement, call.size);
            FlushInstructionCache(GetCurrentProcess(), address, call.size);
        }
        DWORD unused = 0;
        if (call.protection != 0) VirtualProtect(address, call.size, call.protection, &unused);
    }
    return ready;
}
}  // namespace remote_player_interpolation
