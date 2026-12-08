#include "../src/pathfinding/planner.hpp"
#include <cassert>
using namespace geobot::pathfinding;
int main() {
    Model model; model.floor = 0.f;
    State start{0.f, model.half, 300.f, 0.f, true};
    auto empty = choose(start, model, {});
    assert(!empty.jump && empty.survived == 72);
    std::vector<Rect> spike{{25.f, 0.f, 38.f, 12.f, true}};
    auto jump = choose(start, model, spike);
    assert(jump.survived > jump.noJumpSurvived);
    bool immediate = false;
    for (float x = 0.f; x < 20.f; x += 0.5f) {
        auto s = start; s.x = x;
        immediate |= choose(s, model, spike).jump;
    }
    assert(immediate);
    auto air = start; air.grounded = false;
    assert(!choose(air, model, spike).jump);
    assert(suspectedNoResponse(0.1f, 0.f, 8));
    assert(!suspectedNoResponse(10.f, 100.f, 8));
    assert(!suspectedNoResponse(0.f, 0.f, 2));
}
