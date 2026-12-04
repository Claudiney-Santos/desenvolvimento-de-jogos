#ifndef GAME_COLLISIONMANAGER_HPP
#define GAME_COLLISIONMANAGER_HPP

#include <cstddef>
#include <utility>
#include <vector>

#include "Entity.hpp"

/**
 * @file CollisionManager.hpp
 * @brief Game-wide list of live objects plus narrow-phase pair detection.
 *
 * This is the "Gerente de Colisao" required by the assignment:
 *  - it internally keeps a list of every thing in the game (as Entity
 *    pointers, registered by the game loop);
 *  - it provides a method that returns the list of pairs of things that
 *    collided (identified by their numeric EntityId, see Global.hpp).
 *
 * The manager OWNS NOTHING: the entities live elsewhere and must outlive the
 * manager's list entry. The game loop clears and re-registers every frame.
 */
class CollisionManager {
public:
    CollisionManager() = default;

    /// Registers one live entity for pair detection.
    /// @pre entity != nullptr.
    void add(Entity* entity);

    /// Empties the internal list (call at the start of each frame).
    void clear() noexcept;

    /// Number of entities currently registered.
    [[nodiscard]] std::size_t size() const noexcept;

    /**
     * @brief Narrow-phase sweep over every registered pair.
     * @details Only ACTIVE entities are considered; overlapping boxes
     *          (touching edges count) are reported once per pair.
     * @return Pairs (id, id), in arbitrary order.
     */
    [[nodiscard]] std::vector<std::pair<EntityId, EntityId>> collidingPairs() const;

private:
    std::vector<Entity*> m_entities;
};

#endif // GAME_COLLISIONMANAGER_HPP
