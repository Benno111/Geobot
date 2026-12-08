#pragma once
#include <ctime>

namespace geobot {
inline constexpr std::time_t developmentBuildLifetime = 30 * 24 * 60 * 60;

inline bool developmentBuildExpired(bool enabled, std::time_t build, std::time_t now) {
    if (!enabled || build == static_cast<std::time_t>(-1) || now == static_cast<std::time_t>(-1))
        return false;
    return std::difftime(now, build) >= developmentBuildLifetime;
}
}
