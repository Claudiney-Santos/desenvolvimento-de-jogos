#ifndef GAME_WINDSYSTEM_HPP
#define GAME_WINDSYSTEM_HPP

#include <vector>

#include "Collision2D.hpp"
#include "Vector2D.hpp"

/**
 * @file WindSystem.hpp
 * @brief Intermittent wind gusts restricted to rectangular regions.
 *
 * The system alternates between calm periods and gusts (the "vento em dados
 * momentos" of the game description). During a gust, every body inside a
 * registered region is pushed along the current direction; the caller decides
 * the magnitude of the acceleration (see direction()).
 *
 * @invariant direction() returns a unit vector while a gust is active.
 */
class WindSystem {
public:
    WindSystem() = default;

    /// Sets the duration of the calm and gust phases. @pre both > 0.
    void setPeriods(float calmSeconds, float gustSeconds) noexcept;

    /// Restarts the cycle in the calm phase.
    void reset() noexcept;

    /// Adds one rectangular wind region (world coordinates, pixels).
    void addRegion(const AABB& region);

    /// Removes every region.
    void clearRegions() noexcept;

    /// Advances the calm/gust cycle. @pre dt > 0.
    void update(float dt) noexcept;

    /// True while a gust is blowing.
    [[nodiscard]] bool gustActive() const noexcept;

    /// Current gust direction (unit vector).
    [[nodiscard]] Vector2D direction() const noexcept;

    /**
     * @brief Directional acceleration applied at @p position.
     * @return The unit gust direction if a gust is active AND @p position lies
     *         inside at least one region; the zero vector otherwise.
     */
    [[nodiscard]] Vector2D accelerationAt(const Vector2D& position) const noexcept;

    /// Regions (read-only; the game loop uses this to draw them).
    [[nodiscard]] const std::vector<AABB>& regions() const noexcept;

private:
    std::vector<AABB> m_regions;
    float m_calmTime{5.0f};
    float m_gustTime{3.0f};
    float m_timer{0.0f};
    bool  m_gust{false};
    int   m_dirIndex{0};
};

#endif // GAME_WINDSYSTEM_HPP
