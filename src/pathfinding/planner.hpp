#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace geobot::pathfinding {
struct Rect { float left, bottom, right, top; bool hazard; };
struct State { float x, y, vx, vy; bool grounded; };
struct Model {
    float half = 13.f, gravity = 1450.f, jumpVelocity = 455.f;
    float floor = -std::numeric_limits<float>::infinity();
};
struct Decision { bool jump = false; int delay = -1, survived = 0, noJumpSurvived = 0; };
inline bool overlaps(float x, float y, float half, Rect const& r) {
    return x + half > r.left && x - half < r.right &&
           y + half > r.bottom && y - half < r.top;
}
// Approximate trajectories only: never write simulated state to the game.
inline int simulate(State s, Model const& m, std::vector<Rect> const& local, int delay) {
    constexpr float dt = 1.f / 120.f;
    const float minimumY = s.y - 180.f;
    for (int step = 0; step < 72; ++step) {
        if (step == delay) {
            if (!s.grounded) return step;
            s.vy = m.jumpVelocity;
            s.grounded = false;
        }
        const float oldBottom = s.y - m.half;
        s.x += s.vx * dt;
        s.vy -= m.gravity * dt;
        s.y += s.vy * dt;
        s.grounded = false;
        float landing = m.floor;
        for (auto const& r : local) {
            if (!r.hazard && s.x + m.half > r.left && s.x - m.half < r.right &&
                oldBottom >= r.top - 0.1f && s.y - m.half <= r.top)
                landing = std::max(landing, r.top);
        }
        if (s.vy <= 0.f && oldBottom >= landing - 0.1f && s.y - m.half <= landing) {
            s.y = landing + m.half;
            s.vy = 0.f;
            s.grounded = true;
        }
        if (s.y < minimumY) return step;
        for (auto const& r : local)
            if (overlaps(s.x, s.y, m.half - 0.05f, r)) return step;
    }
    return 72;
}
inline Decision choose(State s, Model const& m, std::vector<Rect> const& local) {
    Decision best;
    best.noJumpSurvived = best.survived = simulate(s, m, local, -1);
    if (!s.grounded || best.survived == 72) return best;
    for (int delay = 24; delay >= 0; --delay) {
        const int survived = simulate(s, m, local, delay);
        if (survived > best.survived) {
            best.survived = survived;
            best.delay = delay;
        }
    }
    best.jump = best.delay == 0;
    return best;
}
inline bool suspectedNoResponse(float peakDisplacement, float maxVelocityChange, int observedTicks) {
    return observedTicks >= 8 && peakDisplacement < 0.5f && maxVelocityChange < 5.f;
}
}
