#ifndef GAME_PROJECTILE_HPP
#define GAME_PROJECTILE_HPP

#include <cstddef>
#include <vector>

#include "Entity.hpp"

class TileMap;

/// Flight time of a projectile before it fades out on its own.
inline constexpr float PROJECTILE_LIFE_SECONDS = 3.0f;

/**
 * @file Projectile.hpp
 * @brief Fixed pool of bullets flying in a straight line.
 *
 * A projectile is an Entity (motion + AABB shape) plus the id of its owner and
 * a remaining life. Slots are reused: entity.active == false marks a free
 * slot, so entity addresses stay stable for the collision manager.
 */
struct Projectile {
    Entity   entity;                 ///< Motion + shape; active == false means "free slot".
    EntityId owner{0};               ///< Who fired it (PLAYER_ID or an enemy id).
    float    life{0.0f};             ///< Remaining flight time, seconds.
};

class ProjectilePool {
public:
    /// Pre-allocates @p capacity slots.
    explicit ProjectilePool(std::size_t capacity);

    /**
     * @brief Activates a free slot at @p position, flying along @p direction.
     * @param direction Any non-zero vector; it is normalized here.
     * @return True if a free slot was found.
     */
    bool spawn(const Vector2D& position, const Vector2D& direction,
               float speed, EntityId owner, EntityId id);

    /**
     * @brief Advances every active projectile by one fixed step.
     * @details A projectile is deactivated when it leaves the map, hits a
     *          WALL_TILE cell, overlaps one of @p blockers, or runs out of
     *          life. @pre dt > 0.
     */
    void update(float dt, const TileMap& map, const std::vector<AABB>& blockers);

    /// All slots; check entity.active before using.
    [[nodiscard]] std::vector<Projectile>& items() noexcept;

    /// Active slot with @p id, or nullptr.
    [[nodiscard]] Projectile* slot(EntityId id) noexcept;

    /// Number of active projectiles.
    [[nodiscard]] std::size_t activeCount() const noexcept;

private:
    std::vector<Projectile> m_pool;
};

#endif // GAME_PROJECTILE_HPP
