#ifndef GAME_HUD_HPP
#define GAME_HUD_HPP

#include <SFML/Graphics.hpp>

#include <string>

/**
 * @file HUD.hpp
 * @brief Simple text scoreboard (lives + points) drawn at the top-left corner.
 *
 * The assignment requires a plain text scoreboard showing the life count and
 * the point count. The HUD borrows the game font; until a font is bound,
 * draw() does nothing.
 */
class HUD {
public:
    HUD() = default;

    /// Binds the game font (must outlive this HUD).
    void useFont(const sf::Font& font);

    /// True once a font has been bound.
    [[nodiscard]] bool hasFont() const noexcept;

    void setHP(int hp) noexcept;
    void setPoints(int points) noexcept;
    void setDoublePoints(bool active) noexcept;

    /// Draws "HP: n   PTS: n" (plus " x2" while double points are active).
    void draw(sf::RenderWindow& window) const;

private:
    const sf::Font* m_font{nullptr};
    sf::Text m_text;
    int  m_hp{0};
    int  m_points{0};
    bool m_double{false};

    void rebuild();
};

#endif // GAME_HUD_HPP
