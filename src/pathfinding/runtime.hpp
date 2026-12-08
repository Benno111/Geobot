#pragma once
class PlayLayer;
namespace geobot::pathfinding {
void step(PlayLayer*);
void finish(PlayLayer*, char const* outcome);
void resetAttempt();
}
