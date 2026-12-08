#include "../includes.hpp"
#include "speed_timing.hpp"
#include <Geode/modify/GJBaseGameLayer.hpp>

namespace {
    // Leave part of a 60 Hz frame for rendering, audio, and the rest of the
    // scheduler. Spending the entire 16.67 ms interval in playback's catch-up
    // loop makes an otherwise 60 FPS frame miss v-sync and present at 30 FPS.
    constexpr auto kPlaybackStepBudget = std::chrono::duration<double, std::milli>(6.0);
    constexpr int kMaxCatchupStepsPerFrame = 12;
}

class $modify(GJBaseGameLayer) {

    void update(float dt) {
        auto& g = Global::get();

        // Run the multi-step physics loop only for explicit fixed-step modes.
        // Plain macro playback uses the game's normal update path so decorated
        // levels do not pay several full physics/object passes per rendered frame.
        bool shouldBypass = (g.tpsEnabled && Global::getTPS() != 240.f) ||
                            (g.lockDelta && g.state != state::none);

        // In 2.2091 the native Speed Changes control is folded into
        // applyTimeWarp/processCommands. Let one native update consume the
        // entire scheduler delta rather than applying the warp once for
        // each synthetic update or carrying old fixed-step debt.
        const bool nativeSpeed = geobot::timing::nativeSpeedActive(m_unk3380);
        if (nativeSpeed || !shouldBypass) {
            g.leftOver = 0.0;
            return GJBaseGameLayer::update(dt);
        }
        // Only apply the bypass for the active PlayLayer.  During editor
        // playtesting, both PlayLayer and LevelEditorLayer derive from
        // GJBaseGameLayer and may both receive update() calls.  Letting the
        // bypass run for the LevelEditorLayer would corrupt g.leftOver and
        // cause double-stepping, making the game run at twice the expected speed.
        PlayLayer* pl = PlayLayer::get();
        if (!pl || pl != typeinfo_cast<PlayLayer*>(this))
            return GJBaseGameLayer::update(dt);
        
        const double ratio = geobot::timing::nativeDeltaRatio(Global::getTPS());
        const double newDt = 1.0 / (240.0 * ratio);

        double realDt = static_cast<double>(dt) + g.leftOver;
        double maxFrameDt = newDt * static_cast<double>(kMaxCatchupStepsPerFrame);
        if (realDt > maxFrameDt)
            realDt = maxFrameDt;

        const auto deadline = std::chrono::steady_clock::now() + kPlaybackStepBudget;
        // Account for representation error at exact tick boundaries. Without
        // this, identical deltas can produce a different step count depending
        // on the platform's floating-point implementation.
        constexpr double tickBoundaryEpsilon = 1e-6;
        int mult = static_cast<int>(std::floor((realDt / newDt) + tickBoundaryEpsilon));
        if (mult > kMaxCatchupStepsPerFrame)
            mult = kMaxCatchupStepsPerFrame;

        for (int i = 0; i < mult; ++i) {
            GJBaseGameLayer::update(static_cast<float>(newDt));
            // Always complete at least one tick. Afterwards, yield before the
            // playback loop consumes the whole display frame. Unprocessed
            // ticks remain in leftOver, so inputs and frame fixes are applied
            // on their original simulation frames rather than being dropped.
            if (i + 1 < mult && std::chrono::steady_clock::now() >= deadline) {
                mult = i + 1;
                break;
            }
        }

        // Keep the fractional remainder for the next frame.  Using
        // realDt (not just dt) as the base ensures the leftOver stays
        // in [0, newDt) and never grows unboundedly.
        g.leftOver = realDt - newDt * static_cast<double>(mult);
        // Do not carry a tiny negative value created by the boundary epsilon.
        if (g.leftOver < 0.0 && g.leftOver > -(newDt * tickBoundaryEpsilon))
            g.leftOver = 0.0;
        
    }

    double getModifiedDelta(float dt) {
        auto& g = Global::get();
        bool shouldBypass = (g.tpsEnabled && Global::getTPS() != 240.f) ||
                            (g.lockDelta && g.state != state::none);
        if (!shouldBypass) return GJBaseGameLayer::getModifiedDelta(dt);
        PlayLayer* pl = PlayLayer::get();
        if (!pl || pl != typeinfo_cast<PlayLayer*>(this))
            return GJBaseGameLayer::getModifiedDelta(dt);

        // Keep the 2.2091 native delta implementation (resume countdown,
        // Speed Changes and time-warp handling). For custom TPS, convert
        // the delta and its fractional remainder into native 240-TPS units,
        // then convert both back. Do not apply a speed multiplier again.
        const double ratio = geobot::timing::nativeDeltaRatio(Global::getTPS());
        if (ratio == 1.0)
            return GJBaseGameLayer::getModifiedDelta(dt);

        m_extraDelta *= ratio;
        const double result = GJBaseGameLayer::getModifiedDelta(static_cast<float>(dt * ratio));
        m_extraDelta /= ratio;
        return result / ratio;
    }

};
