#include "runtime.hpp"
#include "planner.hpp"
#include "../includes.hpp"
#include "../ui/macro_index_service.hpp"
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <fstream>
#include <optional>

namespace geobot::pathfinding {
namespace {
using Json = nlohmann::json;
struct Jump {
    int frame, release;
    float x, y, minY, maxY, startVelocity, maxVelocityChange;
    bool leftGround;
    int observed;
};
struct Session {
    bool active = false, blocked = false, jumpHeld = false, rightHeld = false, platformer = false;
    int lastFrame = -1, startFrame = 0, lastPlan = -1;
    float lastX = 0.f, speed = 311.f;
    Model model;
    Macro route;
    std::vector<Rect> geometry, nearby;
    std::optional<Jump> jump;
    Json samples = Json::array(), measurements = Json::array(), events = Json::array();
};
Session session;

bool supported(PlayLayer* pl) {
    if (!pl || !pl->m_player1 || !pl->m_levelSettings || !pl->m_level) return false;
    auto* p = pl->m_player1;
    return !pl->m_gameState.m_isDualMode && !p->m_isShip && !p->m_isBird &&
        !p->m_isBall && !p->m_isDart && !p->m_isRobot && !p->m_isSpider &&
        !p->m_isSwing && !p->m_isUpsideDown && !p->m_isSideways &&
        !p->m_isDashing && !p->m_isGoingLeft;
}
bool permitted(PlayLayer* pl) {
    return pl && (pl->m_isPracticeMode || LevelEditorLayer::get() != nullptr);
}
int frameOf(PlayLayer* pl) {
    return std::max(0, static_cast<int>(std::llround(pl->m_gameState.m_levelTime * 240.0)) + 1);
}
void action(PlayLayer* pl, int frame, int button, bool down) {
    const bool nativeP1 = true;
    auto pos = pl->m_player1->getPosition();
    session.events.push_back({{"frame", frame}, {"button", button}, {"down", down},
        {"x", pos.x}, {"y", pos.y}});
    pl->handleButton(down, button, nativeP1);
    session.route.inputs.emplace_back(frame, button, Macro::flipControls() ? !nativeP1 : nativeP1, down);
}
void finalizeJump(int frame, bool interrupted) {
    if (!session.jump) return;
    auto const& j = *session.jump;
    const float height = std::max(0.f, j.maxY - j.y);
    const float excursion = std::max(height, j.y - j.minY);
    session.measurements.push_back({
        {"pressFrame", j.frame}, {"releaseFrame", j.release < 0 ? Json(nullptr) : Json(j.release)},
        {"endFrame", frame}, {"startX", j.x}, {"startY", j.y},
        {"peakY", j.maxY}, {"minimumY", j.minY}, {"height", height},
        {"verticalExcursion", excursion}, {"observedTicks", j.observed},
        {"holdTicks", j.release < 0 ? Json(nullptr) : Json(j.release - j.frame)},
        {"suspectedFake", !interrupted && !j.leftGround &&
            suspectedNoResponse(excursion, j.maxVelocityChange, j.observed)},
        {"interrupted", interrupted}
    });
    session.jump.reset();
}
void readGeometry(PlayLayer* pl) {
    if (!pl->m_objects) return;
    auto count = pl->m_objects->count();
    session.geometry.reserve(std::min<size_t>(count, 200000));
    for (unsigned i = 0; i < count; ++i) {
        auto* obj = typeinfo_cast<GameObject*>(pl->m_objects->objectAtIndex(i));
        if (!obj || obj->m_isDisabled || obj->m_isNoTouch) continue;
        auto type = obj->m_objectType;
        const bool hazard = type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard;
        const bool solid = type == GameObjectType::Solid || type == GameObjectType::Slope ||
            type == GameObjectType::Breakable;
        if (!hazard && (!solid || obj->m_isPassable)) continue;
        auto const& rect = obj->getObjectRect();
        if (rect.size.width <= 0.f || rect.size.height <= 0.f) continue;
        const float l = rect.getMinX(), b = rect.getMinY(), r = rect.getMaxX(), t = rect.getMaxY();
        if (!std::isfinite(l) || !std::isfinite(b) || !std::isfinite(r) || !std::isfinite(t)) continue;
        session.geometry.push_back({l, b, r, t, hazard});
        if (session.geometry.size() == 200000) break;
    }
}
void save(char const* outcome) {
    try {
        auto folder = Global::getFolderSettingPath("macros_folder");
        if (folder.empty()) return;
        session.route.duration = std::max(0, session.lastFrame) / 240.f;
        auto raw = session.route.exportData(true);
        auto replay = Json::parse(raw);
        if (!replay.contains("inputs")) replay["inputs"] = Json::array();
        Json root = {
            {"format", "geobot-path"}, {"schemaVersion", 1},
            {"planner", "static-cube-lookahead-v1"}, {"outcome", outcome},
            {"startFrame", session.startFrame}, {"lastFrame", session.lastFrame},
            {"macro", std::move(replay)}, {"measurements", session.measurements},
            {"inputEvents", session.events}, {"routeSamples", session.samples}, {"sampleIntervalTicks", 4},
            {"fakeInputMethod", "observed-motion-heuristic-not-counterfactual"}
        };
        auto stamp = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        auto filename = folder / fmt::format("path-{}-{}.gbpath", session.route.levelInfo.id, stamp);
        auto temporary = filename; temporary += ".tmp";
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) return;
        file << root.dump(2); file.close();
        if (!file) { std::filesystem::remove(temporary); return; }
        std::filesystem::rename(temporary, filename);
        geobot::macroindex::invalidate(folder);
        log::info("Saved pathfinding macro: {}", filename.string());
    } catch (std::exception const& error) {
        log::error("Could not save pathfinding macro: {}", error.what());
    }
}
}
void finish(PlayLayer* pl, char const* outcome) {
    if (!session.active) return;
    session.active = false;
    session.blocked = true;
    const int frame = std::max(0, session.lastFrame);
    if (pl && pl->m_player1) {
        if (session.jumpHeld) {
            action(pl, frame, 1, false);
            if (session.jump) session.jump->release = frame;
        }
        if (session.rightHeld) action(pl, frame, 3, false);
    }
    session.jumpHeld = session.rightHeld = false;
    finalizeJump(frame, true);
    save(outcome);
}
void resetAttempt() { session = Session{}; }

void step(PlayLayer* pl) {
    auto& g = Global::get();
    const bool enabled = !g.buildExpired && g.mod->getSettingValue<bool>("pathfinding_enabled");
    if (!enabled || !permitted(pl) || g.state != state::none ||
        (g.tpsEnabled && Global::getTPS() != 240.f)) {
        if (session.active) finish(pl, "disabled_or_incompatible");
        return;
    }
    if (session.blocked || pl->m_isPaused || !pl->m_player1) return;
    if (!supported(pl)) {
        if (session.active) finish(pl, "unsupported_mode");
        else session.blocked = true;
        return;
    }
    auto* p = pl->m_player1;
    const int frame = frameOf(pl);
    if (p->m_isDead || pl->m_levelEndAnimationStarted) {
        finish(pl, p->m_isDead ? "death" : "completed"); return;
    }
    if (!session.active) {
        if (frame > 8) { session.blocked = true; return; }
        session.active = true; session.startFrame = frame;
        session.platformer = pl->m_levelSettings->m_platformerMode;
        session.route.levelInfo.id = pl->m_level->m_levelID.value();
        session.route.levelInfo.name = pl->m_level->m_levelName;
        session.route.gameVersion = 2.2091;
        session.route.framerate = 240.f;
        session.route.author = "Geobot Pathfinding";
        session.route.description = "Experimental static-cube route";
        const auto pos = p->getPosition();
        session.lastX = pos.x;
        session.speed = session.platformer ? 250.f : 311.f;
        session.model.half = p->m_vehicleSize < 0.9f ? 8.f : 13.f;
        if (!session.platformer && pos.y < 40.f && p->m_isOnGround)
            session.model.floor = pos.y - session.model.half;
        readGeometry(pl);
        g.botUsedInLevelSession = true;
        pl->m_isTestMode = true;
    }
    if (frame <= session.lastFrame) return;
    if (frame - session.startFrame > 120000 || session.route.inputs.size() >= 20000) {
        finish(pl, "budget_exhausted"); return;
    }
    auto pos = p->getPosition();
    if (session.lastFrame >= 0) {
        const float measured = (pos.x - session.lastX) * 240.f / (frame - session.lastFrame);
        if (std::isfinite(measured) && measured > 40.f && measured < 1500.f)
            session.speed = measured;
    }
    session.lastX = pos.x; session.lastFrame = frame;
    if (frame % 4 == 0 || session.samples.empty())
        session.samples.push_back({{"frame", frame}, {"x", pos.x}, {"y", pos.y}});
    if (session.jump) {
        auto& j = *session.jump;
        j.minY = std::min(j.minY, pos.y); j.maxY = std::max(j.maxY, pos.y);
        j.maxVelocityChange = std::max(j.maxVelocityChange,
            std::abs(static_cast<float>(p->m_yVelocity) - j.startVelocity));
        j.leftGround |= !p->m_isOnGround; ++j.observed;
        if (!session.jumpHeld && ((j.leftGround && p->m_isOnGround) ||
            (!j.leftGround && j.observed >= 12) || j.observed >= 240))
            finalizeJump(frame, false);
    }
    if (session.jumpHeld && session.jump && frame > session.jump->frame) {
        action(pl, frame, 1, false); session.jumpHeld = false;
        session.jump->release = frame;
    }
    if (p->m_controlsDisabled || p->m_inputsLocked) {
        finish(pl, "input_locked"); return;
    }
    if (session.platformer && frame <= g.clearMovementUntilFrame) return;
    if (session.platformer && !session.rightHeld) {
        action(pl, frame, 3, true); session.rightHeld = true;
    }
    if (!p->m_isOnGround || session.jump || session.jumpHeld) return;
    if (session.lastPlan < 0 || frame - session.lastPlan >= 8) {
        session.lastPlan = frame; session.nearby.clear();
        const float right = pos.x + std::max(300.f, session.speed * 0.8f);
        for (auto const& rect : session.geometry) {
            if (rect.right < pos.x - 25.f || rect.left > right ||
                rect.top < pos.y - 220.f || rect.bottom > pos.y + 250.f) continue;
            session.nearby.push_back(rect);
        }
        if (session.nearby.size() > 1500) {
            finish(pl, "geometry_budget_exhausted"); return;
        }
    }
    auto decision = choose(State{pos.x, pos.y, session.speed, 0.f, true}, session.model, session.nearby);
    if (decision.jump) {
        session.jump = Jump{frame, -1, pos.x, pos.y, pos.y, pos.y,
            static_cast<float>(p->m_yVelocity), 0.f, false, 0};
        action(pl, frame, 1, true); session.jumpHeld = true;
    }
}
}
