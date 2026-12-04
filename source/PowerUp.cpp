#include "PowerUp.hpp"

PowerUpPool::PowerUpPool(std::size_t capacity) : m_pool(capacity) {
    // Entity.active defaults to true; mark every slot as free.
    for (PowerUp& p : m_pool) {
        p.entity.active = false;
    }
}

bool PowerUpPool::spawn(const Vector2D& position, PowerUpType type, EntityId id) {
    for (PowerUp& p : m_pool) {
        if (p.entity.active) {
            continue;
        }
        p.entity = Entity{};
        p.entity.active = true;
        p.entity.id = id;
        p.entity.collision.halfExtents = Vector2D{20.0f, 20.0f};
        p.entity.body.position = position;
        p.type = type;
        return true;
    }
    return false;
}

std::vector<PowerUp>& PowerUpPool::items() noexcept {
    return m_pool;
}

PowerUp* PowerUpPool::slot(EntityId id) noexcept {
    for (PowerUp& p : m_pool) {
        if (p.entity.active && p.entity.id == id) {
            return &p;
        }
    }
    return nullptr;
}
