#include "HUD.hpp"

void HUD::useFont(const sf::Font& font) {
    m_font = &font;
    m_text.setFont(font);
    m_text.setCharacterSize(28);
    m_text.setFillColor(sf::Color::White);
    m_text.setPosition(12.0f, 12.0f);
    rebuild();
}

bool HUD::hasFont() const noexcept {
    return m_font != nullptr;
}

void HUD::setHP(int hp) noexcept {
    m_hp = hp;
    rebuild();
}

void HUD::setPoints(int points) noexcept {
    m_points = points;
    rebuild();
}

void HUD::setDoublePoints(bool active) noexcept {
    m_double = active;
    rebuild();
}

void HUD::draw(sf::RenderWindow& window) const {
    if (m_font != nullptr) {
        window.draw(m_text);
    }
}

void HUD::rebuild() {
    std::string line = "HP: " + std::to_string(m_hp) + "   PTS: " + std::to_string(m_points);
    if (m_double) {
        line += "   x2";
    }
    m_text.setString(line);
}
