#include "Projectile.hpp"

#include "Global.hpp"
#include "TileMap.hpp"

ProjectilePool::ProjectilePool(std::size_t capacity) : m_pool(capacity) {
    // Entity.active defaults to true; mark every slot as free.
    for (Projectile& p : m_pool) {
        p.entity.active = false;
    }
}

bool ProjectilePool::spawn(const Vector2D& position, const Vector2D& direction,
                           float speed, EntityId owner, EntityId id) {
    for (Projectile& p : m_pool) {
        if (p.entity.active) {
            continue;
        }
        p.entity = Entity{};
        p.entity.active = true;
        p.entity.id = id;
        p.entity.collision.halfExtents = Vector2D{4.0f, 4.0f};
        p.entity.body.position = position;

        Vector2D dir = direction;
        const float len = dir.length();
        if (len > EPSILON) {
            dir = dir / len;
        } else {
            dir = Vector2D{1.0f, 0.0f};
        }
        p.entity.body.velocity = dir * speed;

        p.owner = owner;
        p.life = PROJECTILE_LIFE_SECONDS;
        return true;
    }
    return false;
}

void ProjectilePool::update(float dt, const TileMap& map, const std::vector<AABB>& blockers) {
    for (Projectile& p : m_pool) {
        if (!p.entity.active) {
            continue;
        }
        p.entity.body.integrate(dt);
        p.life -= dt;

        const Vector2D pos = p.entity.body.position;
        int col = 0;
        int row = 0;
        map.toIndices(pos, col, row);

        bool dead = (p.life <= 0.0f);
        if (!dead) {
            if (col < 0 || row < 0 || col >= map.width() || row >= map.height()) {
                dead = true;
            } else if (map.isWall(col, row)) {
                dead = true;
            }
        }
        if (!dead) {
            const AABB box = p.entity.bounds();
            for (const AABB& blocker : blockers) {
                if (box.intersects(blocker)) {
                    dead = true;
                    break;
                }
            }
        }
        if (dead) {
            p.entity.active = false;
            p.entity.body.velocity = Vector2D{0.0f, 0.0f};
        }
    }
}

std::vector<Projectile>& ProjectilePool::items() noexcept {
    return m_pool;
}

Projectile* ProjectilePool::slot(EntityId id) noexcept {
    for (Projectile& p : m_pool) {
        if (p.entity.active && p.entity.id == id) {
            return &p;
        }
    }
    return nullptr;
}

std::size_t ProjectilePool::activeCount() const noexcept {
    std::size_t count = 0;
    for (const Projectile& p : m_pool) {
        if (p.entity.active) {
            ++count;
        }
    }
    return count;
}
