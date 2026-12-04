#ifndef GAME_POWERUP_HPP
#define GAME_POWERUP_HPP

#include <cstddef>
#include <vector>

#include "Entity.hpp"

/**
 * @file PowerUp.hpp
 * @brief Collectible drops (extra life / double points) in a fixed pool.
 *
 * An enemy killed by the player may leave one of these behind. A slot is free
 * when entity.active == false, so addresses stay stable for the collision
 * manager.
 */
enum class PowerUpType {
    Life,          ///< +1 life (capped at the player's maximum HP).
    DoublePoints   ///< Doubles every kill score for a short time.
};

struct PowerUp {
    Entity      entity;                    ///< entity.active == false marks a free slot.
    PowerUpType type{PowerUpType::Life};
};

class PowerUpPool {
public:
    /// Pre-allocates @p capacity slots.
    explicit PowerUpPool(std::size_t capacity);

    /**
     * @brief Activates a free slot at @p position with @p type.
     * @return True if a free slot was found.
     */
    bool spawn(const Vector2D& position, PowerUpType type, EntityId id);

    /// All slots; check entity.active before using.
    [[nodiscard]] std::vector<PowerUp>& items() noexcept;

    /// Active slot with @p id, or nullptr.
    [[nodiscard]] PowerUp* slot(EntityId id) noexcept;

private:
    std::vector<PowerUp> m_pool;
};

#endif // GAME_POWERUP_HPP
