#ifndef GAME_GAME_HPP
#define GAME_GAME_HPP

#include <memory>

/**
 * @file Game.hpp
 * @brief The top-down shooter described in Foto1.txt.
 *
 * A fixed-timestep SFML game: the player shoots enemies to score points,
 * enemies shoot back to drain the player's HP, the map has fixed and moving
 * obstacles that block projectiles and bodies, intermittent wind gusts in
 * rectangular regions push the player, the enemies and the moving obstacles,
 * and killed enemies may drop power-ups (extra life / double points).
 *
 * All tunables live in game::cfg below; Global.hpp is not modified.
 */
namespace game {

// --- Game configuration (single source of truth for gameplay values) -------
namespace cfg {

inline constexpr int   WINDOW_WIDTH   = 1280;
inline constexpr int   WINDOW_HEIGHT  = 720;
inline constexpr float FIXED_DT       = 1.0f / 60.0f;

inline constexpr int   MAP_TILES_W    = 40;
inline constexpr int   MAP_TILES_H    = 30;

inline constexpr int   PLAYER_MAX_HP  = 5;
inline constexpr int   POINTS_PER_KILL = 10;

inline constexpr float PLAYER_ACCEL         = 1600.0f;
inline constexpr float PLAYER_MAX_SPEED     = 230.0f;
inline constexpr float PLAYER_FRICTION      = 1400.0f;
inline constexpr float PLAYER_PUSH_FORCE    = 100.0f;
inline constexpr float PLAYER_PUSH_RANGE    = 6.0f;
inline constexpr float ENEMY_ACCEL          = 900.0f;
inline constexpr float ENEMY_MAX_SPEED      = 135.0f;
inline constexpr float ENEMY_FRICTION       = 900.0f;
inline constexpr float ENEMY_SHOOT_RANGE    = 340.0f;
inline constexpr float ENEMY_SHOOT_COOLDOWN = 1.1f;
inline constexpr float PLAYER_SHOOT_COOLDOWN = 0.30f;

inline constexpr float PROJECTILE_SPEED     = 480.0f;

inline constexpr float WIND_CALM_SECONDS    = 5.0f;
inline constexpr float WIND_GUST_SECONDS    = 3.0f;
inline constexpr float WIND_FORCE           = 1500.0f;
inline constexpr float CRATE_MAX_SPEED      = 150.0f;
inline constexpr float CRATE_FRICTION       = 700.0f;

inline constexpr float DOUBLE_POINTS_SECONDS = 10.0f;
inline constexpr float DROP_CHANCE           = 0.5f;
inline constexpr float ENEMY_RESPAWN_SECONDS = 1.5f;
inline constexpr float ENEMY_PATH_REFRESH    = 0.6f;

inline constexpr int   ENEMY_COUNT      = 2;
inline constexpr int   MAX_PROJECTILES  = 128;
inline constexpr int   MAX_POWERUPS     = 16;

} // namespace cfg

class Game {
public:
    Game();
    ~Game();

    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    /// Runs the main loop (fixed timestep) until the window is closed.
    void run();

    /// Opaque state; defined in Game.cpp. Public so the file-local helpers
    /// of Game.cpp can take it by reference (the definition is never visible
    /// to other translation units).
    struct Impl;

private:
    std::unique_ptr<Impl> m_impl;
};

} // namespace game

#endif // GAME_GAME_HPP
