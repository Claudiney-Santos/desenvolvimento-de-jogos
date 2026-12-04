#include "WindSystem.hpp"

void WindSystem::setPeriods(float calmSeconds, float gustSeconds) noexcept {
    m_calmTime = calmSeconds;
    m_gustTime = gustSeconds;
}

void WindSystem::reset() noexcept {
    m_timer = 0.0f;
    m_gust = false;
}

void WindSystem::addRegion(const AABB& region) {
    m_regions.push_back(region);
}

void WindSystem::clearRegions() noexcept {
    m_regions.clear();
}

void WindSystem::update(float dt) noexcept {
    m_timer += dt;
    const float limit = m_gust ? m_gustTime : m_calmTime;
    if (m_timer >= limit) {
        m_timer = 0.0f;
        m_gust = !m_gust;
        if (m_gust) {
            // Each new gust blows in the next direction (left, down, right, up...).
            m_dirIndex = (m_dirIndex + 1) % 4;
        }
    }
}

bool WindSystem::gustActive() const noexcept {
    return m_gust;
}

Vector2D WindSystem::direction() const noexcept {
    switch (m_dirIndex) {
        case 0:  return Vector2D{-1.0f, 0.0f};
        case 1:  return Vector2D{0.0f, 1.0f};
        case 2:  return Vector2D{1.0f, 0.0f};
        default: return Vector2D{0.0f, -1.0f};
    }
}

Vector2D WindSystem::accelerationAt(const Vector2D& position) const noexcept {
    if (!m_gust) {
        return Vector2D{0.0f, 0.0f};
    }
    for (const AABB& region : m_regions) {
        if (position.x >= region.min.x && position.x <= region.max.x &&
            position.y >= region.min.y && position.y <= region.max.y) {
            return direction();
        }
    }
    return Vector2D{0.0f, 0.0f};
}

const std::vector<AABB>& WindSystem::regions() const noexcept {
    return m_regions;
}
