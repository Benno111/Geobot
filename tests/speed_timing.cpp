#include "../src/hacks/speed_timing.hpp"
#include <cassert>
#include <limits>
#include <initializer_list>

int main() {
    using namespace geobot::timing;
    assert(!nativeSpeedActive(1.f));
    assert(nativeSpeedActive(0.1f));
    assert(nativeSpeedActive(0.5f));
    assert(nativeSpeedActive(1.5f));
    assert(nativeSpeedActive(2.f));
    assert(nativeSpeedActive(std::numeric_limits<float>::quiet_NaN()));
    assert(nativeDeltaRatio(240.f) == 1.0);
    assert(nativeDeltaRatio(120.f) == 0.5);
    assert(nativeDeltaRatio(480.f) == 2.0);
    assert(nativeDeltaRatio(0.f) == 1.0);
    assert(nativeDeltaRatio(-1.f) == 1.0);
    assert(nativeDeltaRatio(std::numeric_limits<float>::infinity()) == 1.0);

    // Native quantization must be invoked once on scaled units; the
    // resulting elapsed time and remainder are converted back together.
    for (float tps : {120.f, 240.f, 480.f}) {
        const double ratio = nativeDeltaRatio(tps);
        for (double speed : {0.25, 0.5, 1.0, 2.0}) {
            const double dt = 1.0 / 60.0;
            double remainder = 0.0001;
            const double total = dt * ratio * speed + remainder * ratio;
            const double nativeResult = std::round(total * 240.0) / 240.0;
            const double result = nativeResult / ratio;
            const double remaining = (total - nativeResult) / ratio;
            assert(std::abs(result + remaining - (dt * speed + remainder)) < 1e-12);
            assert(std::abs(result * tps - std::round(result * tps)) < 1e-9);
        }
    }
}
