#pragma once
#include <filesystem>

namespace geobot::macroindex {
// Calls only enqueue background work; safe from gameplay callbacks.
void warm(std::filesystem::path folder);
void invalidate(std::filesystem::path folder);
}
