#include "camera_position_math.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

namespace {
void Check(bool valid) { if (!valid) { std::fputs("Camera position regression\n", stderr); std::abort(); } }
}
int main() {
    using namespace camera_position;
    Identity key = {0x1234, 0x1000, 1, 2, 3, 0, 4, 5};
    PositionHistory history;
    Position offset, camera;
    history.Observe(key, {100, 200, 300}, 10, Cadence::Fast, 0);
    Check(!history.GetOffset(key, {100, 200, 300}, 10, 2, &offset));
    history.Observe(key, {300, 400, 100}, 11, Cadence::Fast, 4);
    Check(history.GetOffset(key, {300, 400, 100}, 11, 6, &offset));
    Check(offset == Position{-100, -100, 100});
    Check(ApplyOffset({1300, 2400, 3100}, offset, &camera));
    Check(camera == Position{1200, 2300, 3200}); // preserve native eye/head offset
    Check(history.GetOffset(key, {300, 400, 100}, 11, 4, &offset));
    Check(offset == Position{-200, -200, 200});
    PositionHistory projected;
    projected.Observe(key, {100, 200, 300}, 10, Cadence::Fast, 0, true);
    projected.Observe(key, {300, 400, 100}, 11, Cadence::Fast, 4, true);
    Check(projected.GetOffset(key, {300, 400, 100}, 11, 4, &offset));
    Check(offset == Position{});
    Check(projected.GetOffset(key, {300, 400, 100}, 11, 6, &offset));
    Check(offset == Position{100, 100, -100});

    // A duplicate capture updates current, never shifts previous twice.
    history.Observe(key, {500, 600, 100}, 11, Cadence::Fast, 4);
    Check(history.GetOffset(key, {500, 600, 100}, 11, 6, &offset));
    Check(offset == Position{-200, -200, 100});
    const uint32_t epoch = history.Epoch();
    Check(!history.GetOffset(key, {501, 600, 100}, 11, 6, &offset));
    Check(history.Epoch() != epoch); // unobserved motion invalidates weapon history too

    history.Observe(key, {1000, 0, 0}, 20, Cadence::Slow, 0);
    history.Observe(key, {2000, 0, 0}, 21, Cadence::Slow, 16);
    Check(history.GetOffset(key, {2000, 0, 0}, 21, 22, &offset));
    Check(offset == Position{-625, 0, 0});
    projected.Reset();
    projected.Observe(key, {1000, 0, 0}, 20, Cadence::Slow, 0, true);
    projected.Observe(key, {2000, 0, 0}, 21, Cadence::Slow, 16, true);
    Check(projected.GetOffset(key, {2000, 0, 0}, 21, 22, &offset));
    Check(offset == Position{375, 0, 0});
    Identity other = key;
    other.logicalId++;
    Check(!history.GetOffset(other, {2000, 0, 0}, 21, 22, &offset));

    // New target, mount/definition/pool/callback, cadence, skipped or rewound
    // producer steps must never interpolate across unrelated states.
    const auto freshPair = [&] {
        history.Reset();
        history.Observe(key, {0, 0, 0}, 1, Cadence::Fast, 0);
        history.Observe(key, {100, 0, 0}, 2, Cadence::Fast, 4);
    };
    for (int field = 0; field < 8; ++field) {
        freshPair(); other = key;
        switch (field) {
        case 0: ++other.actor; break; case 1: ++other.pool; break;
        case 2: ++other.definitionIndex; break; case 3: ++other.definition; break;
        case 4: ++other.logicalId; break; case 5: ++other.mount; break;
        case 6: ++other.fastCallback; break; case 7: ++other.slowCallback; break;
        }
        history.Observe(other, {200, 0, 0}, 3, Cadence::Fast, 8);
        Check(!history.GetOffset(other, {200, 0, 0}, 3, 10, &offset));
    }
    for (uint32_t step : {1u, 4u, 100u}) {
        freshPair(); history.Observe(key, {200, 0, 0}, step, Cadence::Fast, 8);
        Check(!history.GetOffset(key, {200, 0, 0}, step, 10, &offset));
    }
    freshPair(); history.Observe(key, {200, 0, 0}, 3, Cadence::Slow, 8);
    Check(!history.GetOffset(key, {200, 0, 0}, 3, 10, &offset));
    freshPair(); history.Observe(key, {0x400065, 0, 0}, 3, Cadence::Fast, 8);
    Check(!history.GetOffset(key, {0x400065, 0, 0}, 3, 10, &offset));
    freshPair(); Check(!history.GetOffset(key, {100, 0, 0}, 3, 10, &offset));
    freshPair(); Check(!history.GetOffset(key, {100, 0, 0}, 2, 255, &offset));
    history.Reset();
    history.Observe(key, {0, 0, 0}, 0xFFFFFFFFu, Cadence::Fast, 0);
    history.Observe(key, {100, 0, 0}, 0, Cadence::Fast, 4);
    Check(history.GetOffset(key, {100, 0, 0}, 0, 6, &offset));
    Check(offset.x == -50); // natural counter wrap is continuous

    // A regular walk must keep advancing through a long tick and the shorter
    // catch-up tick. Both modes share the continuous presentation clock.
    for (bool extrapolate : {false, true}) {
        PositionHistory late;
        constexpr int arrivals[] = {0, 16, 32, 58, 64, 80, 96, 112, 128, 144};
        size_t next = 0;
        int32_t previousVisual = 0;
        for (int ms = 0; ms < 150; ++ms) {
            if (next < std::size(arrivals) && ms == arrivals[next]) {
                late.Observe(key, {int32_t(next * 4096), 0, 0},
                             uint32_t(next), Cadence::Slow, ms, extrapolate);
                ++next;
            }
            if (next < 2) continue;
            const Position native{int32_t((next - 1) * 4096), 0, 0};
            Check(late.GetOffset(key, native, uint32_t(next - 1), ms, &offset));
            const int32_t visual = native.x + offset.x;
            if (ms > 16) Check(visual - previousVisual >= 250 && visual - previousVisual <= 262);
            previousVisual = visual;
        }
    }

    camera = {7, 8, 9};
    Check(!ApplyOffset({std::numeric_limits<int32_t>::max(), 0, 0}, {1, 2, 3}, &camera));
    Check(camera == Position{7, 8, 9}); // no partial writes on overflow
    Check(!ApplyOffset({0, std::numeric_limits<int32_t>::min(), 0}, {0, -1, 0}, &camera));
    Check(ApplyOffset({-100, 0, 0}, {-50, 0, 0}, &camera) && camera.x == -150);
    return 0;
}
