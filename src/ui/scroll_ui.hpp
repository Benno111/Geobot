#pragma once
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/Scrollbar.hpp>
#include <algorithm>

namespace geobot::scrollui {
inline float clampOffset(float offset, float view, float content) {
    return std::clamp(offset, std::min(0.f, view - content), 0.f);
}
inline float offsetFromTop(float offset, float view, float content) {
    return clampOffset(offset, view, content) - std::min(0.f, view - content);
}
inline float positionFromTop(float distance, float view, float content) {
    return clampOffset(std::min(0.f, view - content) + distance, view, content);
}
inline void align(geode::ScrollLayer* view, geode::Scrollbar* bar) {
    if (!view || !bar) return;
    auto size = view->getContentSize();
    auto edge = view->convertToWorldSpace({size.width, size.height / 2.f});
    auto center = bar->getParent()->convertToNodeSpace(edge);
    bar->ignoreAnchorPointForPosition(false);
    bar->setAnchorPoint({0.5f, 0.5f});
    bar->setPosition({center.x + bar->getContentSize().width / 2.f + 2.f, center.y});
}
inline void refresh(geode::ScrollLayer* view, geode::Scrollbar* bar) {
    if (!view || !bar) return;
    bool overflow = view->m_contentLayer->getContentSize().height > view->getContentSize().height;
    bar->setVisible(overflow);
    bar->setTouchEnabled(overflow);
    view->enableScrollWheel(overflow);
    view->setTouchEnabled(overflow);
    align(view, bar);
}
}
