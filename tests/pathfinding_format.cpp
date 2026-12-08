#include "../src/pathfinding/document.hpp"
#include <cassert>
using namespace geobot::pathfinding;
int main() {
    PathJson actions = PathJson::array({{{"frame", 10}, {"btn", 1}, {"2p", true}, {"down", true}}});
    PathJson replay = {{"inputs", actions}, {"framerate", 240}, {"level", {{"id", 1}}}, {"seed", 0}};
    PathJson doc = {{"format", "geobot-path"}, {"schemaVersion", 1}, {"macro", replay},
        {"measurements", PathJson::array({{{"height", 30.0}}})},
        {"routeSamples", PathJson::array({{{"frame", 10}, {"y", 20}}})},
        {"inputEvents", actions}, {"outcome", "completed"}};
    auto renamed = replay;
    renamed["author"] = "New author";
    renamed["frameFixes"] = PathJson::array();
    auto saved = withUpdatedReplay(doc, renamed);
    assert(saved["format"] == "geobot-path");
    assert(saved["measurements"] == doc["measurements"]);
    assert(saved["routeSamples"] == doc["routeSamples"]);
    assert(saved["outcome"] == "completed");
    assert(!saved["macro"].contains("frameFixes"));
    renamed["inputs"][0]["frame"] = 11;
    auto edited = withUpdatedReplay(doc, renamed);
    assert(edited["outcome"] == "edited_unmeasured");
    assert(edited["analysisValid"] == false);
    assert(edited["measurements"].empty());
    assert(edited["routeSamples"].empty());
    assert(edited["inputEvents"].empty());
    assert(edited["macro"]["inputs"][0]["frame"] == 11);
    assert(doc["measurements"].size() == 1);
}
