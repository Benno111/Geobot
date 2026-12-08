#pragma once
#include <cmath>

namespace geobot::timing {
    inline bool nativeSpeedActive(float multiplier) {
        return !std::isfinite(multiplier) || std::abs(multiplier - 1.f) > 1e-6f;
    }

    inline double nativeDeltaRatio(float tps) {
        return std::isfinite(tps) && tps > 0.f ? static_cast<double>(tps) / 240.0 : 1.0;
    }
}
