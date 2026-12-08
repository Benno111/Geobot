#include "ui/macro_index_service.hpp"
#include "includes.hpp"
#include "pathfinding/document.hpp"
#include "ui/record_layer.hpp"
#include "ui/game_ui.hpp"

#include <Geode/modify/PlayLayer.hpp>

namespace {
template <class Entries>
size_t firstEntryAtOrAfter(Entries const& entries, int frame) {
    return static_cast<size_t>(std::lower_bound(
        entries.begin(),
        entries.end(),
        frame,
        [](auto const& entry, int targetFrame) {
            return entry.frame < targetFrame;
        }
    ) - entries.begin());
}

template <class Entries>
void sortByFrameIfNeeded(Entries& entries) {
    if (std::is_sorted(entries.begin(), entries.end(), [](auto const& a, auto const& b) {
        return a.frame < b.frame;
    })) return;

    std::stable_sort(entries.begin(), entries.end(), [](auto const& a, auto const& b) {
        return a.frame < b.frame;
    });
}
}

void Macro::recordAction(int frame, int button, bool player2, bool hold) {
    PlayLayer* pl = PlayLayer::get();
    if (!pl) return;

    auto& g = Global::get();

    if (g.macro.inputs.empty()) {
        Macro::updateInfo(pl);
        g.macro.inputs.reserve(4096);
    }

    if (g.tpsEnabled) g.macro.framerate = g.tps;

    if (Macro::flipControls())
      player2 = !player2;

    g.macro.inputs.push_back(input(frame, button, player2, hold));
}

void Macro::recordFrameFix(int frame, PlayerObject* p1, PlayerObject* p2) {
    if (!p1 || !p2) return;

    auto& frameFixes = Global::get().macro.frameFixes;
    if (frameFixes.empty())
        frameFixes.reserve(4096);

    float p1Rotation = p1->getRotation();
    float p2Rotation = p2->getRotation();

    while (p1Rotation < 0 || p1Rotation > 360)
      p1Rotation += p1Rotation < 0 ? 360.f : -360.f;
    
    while (p2Rotation < 0 || p2Rotation > 360)
      p2Rotation += p2Rotation < 0 ? 360.f : -360.f;

    frameFixes.push_back({
      frame,
      { p1->getPosition(), p1Rotation },
      { p2->getPosition(), p2Rotation }
    });
}

bool Macro::flipControls() {
    PlayLayer* pl = PlayLayer::get();
    if (!pl) return GameManager::get()->getGameVariable("0010");

    return pl->m_levelSettings->m_platformerMode ? false : GameManager::get()->getGameVariable("0010");
}

void Macro::autoSave(GJGameLevel* level, std::int64_t number) {
    if (!level) level = PlayLayer::get() != nullptr ? PlayLayer::get()->m_level : nullptr;
    if (!level) return;

    std::string levelname = level->m_levelName;
    std::filesystem::path autoSavesPath = Global::getFolderSettingPath("autosaves_folder");
    std::filesystem::path path = autoSavesPath / fmt::format("autosave_{}_{}", levelname, number);

    if (!std::filesystem::exists(autoSavesPath)) return;

    std::string username = GJAccountManager::sharedState() != nullptr ? GJAccountManager::sharedState()->m_username : "";
    int result = Macro::save(username, fmt::format("AutoSave {} in level {}", number, levelname), path.string());

    if (result != 0)
        log::debug("Failed to autosave macro. ID: {}. Path: {}", result, path);
}

void Macro::tryAutosave(GJGameLevel* level, CheckpointObject* cp) {
    auto& g = Global::get();

    if (g.state != state::recording) return;
    if (!g.autosaveEnabled) return;
    if (!g.mod->getSavedValue<bool>("autosave_checkpoint_enabled")) return;
    if (!g.checkpoints.contains(cp)) return;
    if (g.checkpoints[cp].frame <= g.lastAutoSaveFrame) return;

    std::filesystem::path autoSavesPath = Global::getFolderSettingPath("autosaves_folder");

    if (!std::filesystem::exists(autoSavesPath))
        return log::debug("Failed to access auto saves path.");

    std::string levelname = level->m_levelName;
    std::filesystem::path path = autoSavesPath / fmt::format("autosave_{}_{}", levelname, g.currentSession);
    std::error_code ec;
    std::filesystem::remove(path.string() + ".gdr", ec); // Remove previous save
    if (ec) log::warn("Failed to remove previous autosave");

    autoSave(level, g.currentSession);
    g.lastAutoSaveFrame = g.checkpoints[cp].frame;

}

void Macro::updateInfo(PlayLayer* pl) {
    if (!pl) return;

    auto& g = Global::get();

    GJGameLevel* level = pl->m_level;
    if (level->m_lowDetailModeToggled != g.macro.ldm)
        g.macro.ldm = level->m_lowDetailModeToggled;

    int id = level->m_levelID.value();
    if (id != g.macro.levelInfo.id)
        g.macro.levelInfo.id = id;

    std::string name = level->m_levelName;
    if (name != g.macro.levelInfo.name)
        g.macro.levelInfo.name = name;

    std::string author = GJAccountManager::sharedState()->m_username;
    if (g.macro.author != author)
        g.macro.author = author;

    if (g.macro.author == "")
        g.macro.author = "N/A";

    g.macro.botInfo.name = "geobot";
    g.macro.botInfo.version = geobotVersion;
    g.macro.geobotMacro = true;
}

void Macro::updateTPS() {
    auto& g = Global::get();

    if (g.state != state::none && !g.macro.inputs.empty()) {
        g.previousTpsEnabled = g.tpsEnabled;
        g.previousTps = g.tps;

        g.tpsEnabled = g.macro.framerate != 240.f;
        if (g.tpsEnabled) g.tps = g.macro.framerate;

        g.mod->setSettingValue("macro_tps", static_cast<double>(g.tps));
        g.mod->setSettingValue("macro_tps_enabled", g.tpsEnabled);
        
    }
    else if (g.previousTps != 0.f) {
        g.tpsEnabled = g.previousTpsEnabled;
        g.tps = g.previousTps;
        g.previousTps = 0.f;
        g.mod->setSettingValue("macro_tps", static_cast<double>(g.tps));
        g.mod->setSettingValue("macro_tps_enabled", g.tpsEnabled);
    }

    if (g.layer) static_cast<RecordLayer*>(g.layer)->updateTPS();
}

int Macro::save(std::string author, std::string desc, std::string path, bool json) {
    auto& g = Global::get();

    if (g.macro.inputs.empty()) return 31;

    const bool isPath = static_cast<bool>(g.macro.pathDocument);
    std::string extension = isPath ? ".gbpath" : (json ? ".gdr.json" : ".gdr");

    int iterations = 0;

    while (std::filesystem::exists(path + extension)) {
        iterations++;

        if (iterations > 1) {
            int length = 3 + std::to_string(iterations - 1).length();
            path.erase(path.length() - length, length);
        }

        path += fmt::format(" ({})", std::to_string(iterations));
    }

    path += extension;

    log::debug("Saving macro to path: {}", path);

    g.macro.author = author;
    g.macro.description = desc;
    g.macro.duration = g.macro.inputs.back().frame / g.macro.framerate;

#ifdef GEODE_IS_WINDOWS
    std::wstring widePath = Utils::widen(path);

    if (widePath == L"Widen Error")
        return 30;

    std::ofstream f(widePath, std::ios::binary);

    if (!f)
        f.open(path, std::ios::binary);
#else
    std::ofstream f(path, std::ios::binary);
#endif

    if (!f)
        return 20;

    std::vector<gdr::FrameFix> frameFixes = g.macro.frameFixes;

    std::vector<uint8_t> data;
    if (isPath) {
        auto replay = nlohmann::json::parse(g.macro.exportData(true));
        auto root = geobot::pathfinding::withUpdatedReplay(*g.macro.pathDocument, std::move(replay));
        auto encoded = root.dump(2);
        data.assign(encoded.begin(), encoded.end());
    } else {
        data = g.macro.exportData(json);
    }

    f.write(reinterpret_cast<const char*>(data.data()), data.size());

    if (!f) {
        f.close();
        return 21;
    }

    if (!f)
        return 22;

    f.close();
    if (!f) return 22;
    geobot::macroindex::invalidate(std::filesystem::path(path).parent_path());

    return 0;
}

bool Macro::loadXDFile(std::filesystem::path path) {

    Macro newMacro = Macro::XDtoGDR(path);
    if (newMacro.description == "fail")
        return false;

    Global::get().macro = newMacro;
    Macro::preparePlayback();
    return true;
}

Macro Macro::XDtoGDR(std::filesystem::path path) {

    Macro newMacro;
    newMacro.author = "N/A";
    newMacro.description = "N/A";
    newMacro.gameVersion = GEODE_GD_VERSION;

    std::ifstream file(
#ifdef GEODE_IS_WINDOWS
        Utils::widen(path.string())
#else
        path.string()
#endif
    );
    std::string line;

    if (!file.is_open()) {
        newMacro.description = "fail";
        return newMacro;
    }

    bool firstIt = true;
    bool andr = false;

    float fpsMultiplier = 1.f;

    while (std::getline(file, line)) {
        if (line.empty())
            continue;

        std::string item;
        std::stringstream ss(line);
        std::vector<std::string> action;

        while (std::getline(ss, item, '|'))
            action.push_back(item);

        if (action.empty())
            continue;

        if (action.size() < 5) {
            if (action[0] == "android") {
                fpsMultiplier = 4.f;
            }
            else {
                try {
                    int fps = std::stoi(action[0]);
                    if (fps > 0)
                        fpsMultiplier = 240.f / fps;
                }
                catch (...) {}
            }

            continue;
        }

        try {
            int frame = static_cast<int>(round(static_cast<double>(std::stoi(action[0])) * static_cast<double>(fpsMultiplier)));
            int button = std::stoi(action[2]);
            bool hold = action[1] == "1";
            bool player2 = action[3] == "1";
            bool posOnly = action[4] == "1";

            if (!posOnly) {
                newMacro.inputs.push_back(input(frame, button, player2, hold));
            }
            else {
                // Legacy XD frame-fix rows need at least 13 fields.
                if (action.size() < 13)
                    continue;

                cocos2d::CCPoint p1Pos = ccp(std::stof(action[5]), std::stof(action[6]));
                cocos2d::CCPoint p2Pos = ccp(std::stof(action[11]), std::stof(action[12]));

                newMacro.frameFixes.push_back({ frame, {p1Pos, 0.f, false}, {p2Pos, 0.f, false} });
            }
        }
        catch (...) {
            // Skip malformed lines instead of crashing macro load.
            continue;
        }
    }

    file.close();

    return newMacro;

}

void Macro::preparePlayback() {
    auto& g = Global::get();

    sortByFrameIfNeeded(g.macro.inputs);
    sortByFrameIfNeeded(g.macro.frameFixes);
    Macro::seekPlayback(0);
}

void Macro::seekPlayback(int frame) {
    auto& g = Global::get();

    g.currentAction = firstEntryAtOrAfter(g.macro.inputs, frame);
    g.currentFrameFix = firstEntryAtOrAfter(g.macro.frameFixes, frame);
}

void Macro::resetVariables() {
    auto& g = Global::get();

    g.ignoreFrame = -1;
    g.ignoreJumpButton = -1;

    g.delayedFrameReleaseMain[0] = -1;
    g.delayedFrameReleaseMain[1] = -1;

    g.delayedFrameInput[0] = -1;
    g.delayedFrameInput[1] = -1;

    g.addSideHoldingMembers[0] = false;
    g.addSideHoldingMembers[1] = false;
    for (int x = 0; x < 2; x++) {
        for (int y = 0; y < 2; y++)
            g.delayedFrameRelease[x][y] = -1;
    }
}

void Macro::resetState(bool cp) {
    auto& g = Global::get();

    g.restart = false;
    g.state = state::none;

    if (!cp)
        g.checkpoints.clear();

    Interface::updateLabels();
    Interface::updateButtons();

    Macro::resetVariables();
}

void Macro::togglePlaying() {
    if (Global::isBuildExpired()) {
        Global::showBuildExpiredNotice();
        return;
    }

    if (Global::hasIncompatibleMods()) return;

    auto& g = Global::get();
    
    if (g.layer) {
        static_cast<RecordLayer*>(g.layer)->playing->toggle(Global::get().state != state::playing);
        static_cast<RecordLayer*>(g.layer)->togglePlaying(nullptr);
    } else {
        RecordLayer* layer = RecordLayer::create();
        layer->togglePlaying(nullptr);
        layer->onClose(nullptr);
    }
}

void Macro::toggleRecording() {
    if (Global::isBuildExpired()) {
        Global::showBuildExpiredNotice();
        return;
    }

    if (Global::hasIncompatibleMods()) return;
    
    auto& g = Global::get();
    
    if (g.layer) {
        static_cast<RecordLayer*>(g.layer)->recording->toggle(Global::get().state != state::recording);
        static_cast<RecordLayer*>(g.layer)->toggleRecording(nullptr);
    } else {
        RecordLayer* layer = RecordLayer::create();
        layer->toggleRecording(nullptr);
        layer->onClose(nullptr);
    }
}
