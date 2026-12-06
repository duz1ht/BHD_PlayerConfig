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
double TimeMs(Clock::time_point t) { return Milliseconds(t.time_since_epoch()).count(); }

// All correction values are render-space world units, never native actor writes.
// Limit residual divergence independently of normal one-tick interpolation.
constexpr double kCorrectionThreshold = 0.20;
constexpr double kMaxCorrectionOffset = 1.50;
constexpr double kCorrectionSpeed = 12.5; // world units / second
constexpr double kMinCorrectionMs = 32.0;
constexpr double kMaxCorrectionMs = 120.0;

struct CorrectionSmoothing {
    WorldPosition pending{}, initial{};
    Clock::time_point started{};
    double duration = 0;
    double applied = 0;
    const char* mode = "idle";

    WorldPosition Residual(Clock::time_point now) const {
        if (duration <= 0 || now < started) return {};
        const double fraction = std::clamp(Milliseconds(now-started).count()/duration,0.0,1.0);
        return initial*(1-fraction);
    }
    void Record(WorldPosition delta) {
        pending = pending+delta;
    }
    // Shift the beginning of the native interpolation segment by precisely
    // the amount transferred to the residual. At alpha=0 this cancels out,
    // so overlapping corrections cannot double-count or pop the model.
    WorldPosition BeginTick(Clock::time_point now) {
        const auto delta = pending;
        pending = {};
        applied = 0;
        if (delta.Length() < kCorrectionThreshold) {
            mode = Residual(now).Length() > 0.00001 ? "decaying" : "idle";
            return {};
        }
        const auto old = Residual(now);
        auto next = old-delta;
        const double magnitude = next.Length();
        if (magnitude > kMaxCorrectionOffset)
            next = next*(kMaxCorrectionOffset/magnitude);
        const auto transferred = old-next;
        initial = next;
        started = now;
        duration = std::clamp(next.Length()*1000/kCorrectionSpeed,kMinCorrectionMs,kMaxCorrectionMs);
        applied = transferred.Length();
        mode = magnitude > kMaxCorrectionOffset ? "limited" : "smoothed";
        return transferred;
    }
};

struct SimulationHistory {
    Identity identity{};
    Position previous{}, current{};
    uint32_t serial = 0;
    size_t count = 0;
    Clock::time_point completed{};
    WorldPosition visual{}, segmentStart{};
    CorrectionSmoothing correction{};
    double alpha = 1;
    const char* mode = "empty";

    const char* Observe(Identity key, Position position, uint32_t step, Clock::time_point now) {
        if (count && identity == key && step == serial && position == current)
            return "same_tick";
        const bool same = count && identity == key;
        const bool consecutive = same && step - serial == 1;
        const bool distanceOK = same && WithinBlendDistance(current, position);
        const bool timingOK = same && now >= completed && now-completed <= kMaxPoseGap;
        const char* reason = !same ? "identity_reset" : !consecutive ? "tick_gap_reset" :
            !distanceOK ? "distance_reset" : !timingOK ? "time_gap_reset" : "simulation_tick";
        const bool blend = consecutive && distanceOK && timingOK;
        previous = blend ? current : position;
        if (!blend) correction = {};
        segmentStart = World(previous) + (blend ? correction.BeginTick(now) : WorldPosition{});
        current = position;
        serial = step;
        identity = key;
        completed = now;
        count = blend ? 2 : 1;
        alpha = blend ? 0 : 1;
        mode = reason;
        return reason;
    }

    WorldPosition SampleForRender(Identity key, Position live, uint32_t step, Clock::time_point now) {
        const auto native = World(live);
        alpha = 1;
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
        if (step != serial || now < completed || now-completed > kMaxPoseGap) {
            *this = {};
            mode = "stale_simulation_state";
            return native;
        }
        if (count < 2) {
            mode = "warmup";
            return native;
        }
        alpha = std::clamp(Milliseconds(now-completed)/kGameUpdateTime, 0.0, 1.0);
        visual = segmentStart+(World(current)-segmentStart)*alpha+correction.Residual(now);
        // Retain native fallback for extreme divergence or discontinuity.
        if ((visual-native).Length() > 4.0) {
            *this = {};
            mode = "offset_safety_reset";
            return native;
        }
        mode = "simulation_interpolate";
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
                   "draw_gap_ms,visual_speed,offset_applied,pose_alpha,pose_reason,simulation_count,simulation_serial,simulation_phase,simulation_age_ms,visual_offset,simulation_mode,packet_dx,packet_dy,packet_dz,packet_correction,pending_correction,correction_offset,correction_duration_ms,correction_transferred,correction_mode\n", g_log);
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
    std::fprintf(g_log, "%.3f,%zu,%u,%u,%s,%s,%d,%u,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.3f,%.3f,%.3f,%.3f,%.3f,%.5f,%d,%.5f,%s,%zu,%.3f,%.3f,%.3f,%.5f,%s,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.3f,%.5f,%s\n",
        Milliseconds(now - g_logStart).count(), slot, key.networkId, key.life, event, reason, record,
        Read<uint32_t>(kGameUpdateSerial), x,y,z,vx,vy,vz,remaining,16.0,age,
        gap,jitter,drawGap,speed,applied ? 1 : 0,poseAlpha,poseReason,
        history.count,double(history.serial),history.alpha,age,
        std::sqrt((vx-x)*(vx-x)+(vy-y)*(vy-y)+(vz-z)*(vz-z)),history.mode,
        packetDelta.x,packetDelta.y,packetDelta.z,packetDelta.Length(),
        history.correction.pending.Length(),history.correction.Residual(now).Length(),
        history.correction.duration,history.correction.applied,history.correction.mode);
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

const char* ExclusionReason(uintptr_t actor) {
    if (Read<int>(kNetworkReady) == 0) return "network_not_ready";
    if (actor == Read<uintptr_t>(kLocalPlayer)) return "local_player";
    if ((Read<uint32_t>(actor + 0x20) & 5) != 1) return "actor_flags";
    if (Read<int16_t>(actor + 0xE2) <= 0) return "dead";
    if (Read<uintptr_t>(actor + 0x130) != 0 || Read<uintptr_t>(actor + 0x13C) != 0) return "attached";
    return "not_player_definition";
}
bool IdentifyRemotePlayer(uintptr_t actor, Identity& identity) {
    const auto definition = Read<uintptr_t>(actor + 0x24);
    const auto flags = Read<uint32_t>(actor + 0x20);
    if (Read<int>(kNetworkReady) == 0 || actor == Read<uintptr_t>(kLocalPlayer) ||
        (flags & 5) != 1 || Read<int16_t>(actor + 0xE2) <= 0 ||
        Read<uintptr_t>(actor + 0x130) != 0 || Read<uintptr_t>(actor + 0x13C) != 0 ||
        definition == 0 ||
        Read<uintptr_t>(definition + 0x13C) != kPlayerPacket) return false;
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
            history = {};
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
        else if (history.count >= 2 && history.identity == afterKey)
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
                Log(slot, "excluded", ExclusionReason(actor),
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
