#include "CollisionManager.hpp"

void CollisionManager::add(Entity* entity) {
    m_entities.push_back(entity);
}

void CollisionManager::clear() noexcept {
    m_entities.clear();
}

std::size_t CollisionManager::size() const noexcept {
    return m_entities.size();
}

std::vector<std::pair<EntityId, EntityId>> CollisionManager::collidingPairs() const {
    std::vector<std::pair<EntityId, EntityId>> pairs;
    for (std::size_t i = 0; i < m_entities.size(); ++i) {
        const Entity* a = m_entities[i];
        if (!a->active) {
            continue;
        }
        for (std::size_t j = i + 1; j < m_entities.size(); ++j) {
            const Entity* b = m_entities[j];
            if (!b->active) {
                continue;
            }
            if (a->bounds().intersects(b->bounds())) {
                pairs.emplace_back(a->id, b->id);
            }
        }
    }
    return pairs;
}
