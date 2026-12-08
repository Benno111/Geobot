#include "../src/build_expiry.hpp"
#include <cassert>
int main() {
    constexpr std::time_t build = 1700000000;
    constexpr std::time_t limit = 30 * 24 * 60 * 60;
    assert(!geobot::developmentBuildExpired(false, build, build + limit));
    assert(!geobot::developmentBuildExpired(true, build, build + limit - 1));
    assert(geobot::developmentBuildExpired(true, build, build + limit));
    assert(geobot::developmentBuildExpired(true, build, build + limit + 1));
    assert(!geobot::developmentBuildExpired(true, -1, build + limit));
    assert(!geobot::developmentBuildExpired(true, build, -1));
    assert(!geobot::developmentBuildExpired(true, build, build - 1));
}
