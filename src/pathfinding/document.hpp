#pragma once
#include "../gdr/json.hpp"

namespace geobot::pathfinding {
using PathJson = nlohmann::json;

// Re-saving a measured route must not silently convert it into a GDR.
// Any changes to the measured replay invalidate its measured trajectory.
inline PathJson withUpdatedReplay(PathJson const& original, PathJson replay) {
    auto root = original;
    const auto& old = original.at("macro");
    if (!replay.contains("inputs")) replay["inputs"] = PathJson::array();
    const bool unchanged =
        old.value("inputs", PathJson::array()) == replay["inputs"] &&
        old.value("level", PathJson::object()) == replay.value("level", PathJson::object()) &&
        old.value("framerate", 0.0) == replay.value("framerate", 0.0) &&
        old.value("seed", 0ULL) == replay.value("seed", 0ULL);
    replay.erase("frameFixes");
    root["macro"] = std::move(replay);
    if (!unchanged) {
        root["outcome"] = "edited_unmeasured";
        root["measurements"] = PathJson::array();
        root["inputEvents"] = PathJson::array();
        root["routeSamples"] = PathJson::array();
        root["startFrame"] = nullptr;
        root["lastFrame"] = nullptr;
        root["analysisValid"] = false;
    }
    return root;
}
}
