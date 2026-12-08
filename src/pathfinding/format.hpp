#pragma once
#include "../includes.hpp"
#include <stdexcept>

namespace geobot::pathfinding {
inline Macro importFile(std::vector<uint8_t> const& bytes) {
    auto root = nlohmann::json::parse(bytes, nullptr, false);
    if (!root.is_object() || root.value("format", std::string{}) != "geobot-path" ||
        root.value("schemaVersion", 0) != 1 || !root.contains("macro") ||
        !root["macro"].is_object() || !root["macro"].contains("inputs") ||
        !root["macro"]["inputs"].is_array() || !root.contains("measurements") ||
        !root["measurements"].is_array())
        throw std::runtime_error("Invalid GBPATH file");
    auto const& inputs = root["macro"]["inputs"];
    if (inputs.size() > 200000 || root["macro"].value("framerate", 0.f) != 240.f)
        throw std::runtime_error("Invalid GBPATH replay");
    int previous = -1;
    for (auto const& action : inputs) {
        if (!action.is_object() || !action.contains("frame") || !action["frame"].is_number_integer() ||
            !action.contains("btn") || !action["btn"].is_number_integer() ||
            !action.contains("2p") || !action["2p"].is_boolean() ||
            !action.contains("down") || !action["down"].is_boolean())
            throw std::runtime_error("Invalid GBPATH action");
        const int64_t frame = action["frame"].get<int64_t>(), button = action["btn"].get<int64_t>();
        if (frame < 0 || frame > 10000000 || frame < previous || button < 1 || button > 3)
            throw std::runtime_error("Invalid GBPATH frame/button");
        previous = static_cast<int>(frame);
    }
    // Pathfinding files contain native actions only, never position-fix data.
    root["macro"].erase("frameFixes");
    auto replay = root["macro"].dump();
    auto macro = Macro::importData(std::vector<uint8_t>(replay.begin(), replay.end()), true, true);
    macro.pathDocument = std::make_shared<nlohmann::json const>(std::move(root));
    return macro;
}
}
