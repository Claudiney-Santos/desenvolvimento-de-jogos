#include "Game.hpp"

#include "BehaviorTree.hpp"
#include "CollisionManager.hpp"
#include "Dungeon2D.hpp"
#include "Entity.hpp"
#include "Global.hpp"
#include "HUD.hpp"
#include "NPC.hpp"
#include "PathFind.hpp"
#include "PowerUp.hpp"
#include "Projectile.hpp"
#include "TileMap.hpp"
#include "WindSystem.hpp"

#include <SFML/Graphics.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace game {
namespace {

// --- Local types -------------------------------------------------------------

enum class Phase { Menu, Playing, GameOver };

enum class Kind { None, Player, Enemy, PlayerProj, EnemyProj, Fixed, Crate, PowerUp };

struct Thing {
    Entity* e{nullptr};
    Kind    k{Kind::None};
};

struct Rng {
    std::mt19937 gen{std::random_device{}()};

    int   range(int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(gen); }
    float unit()                { return std::uniform_real_distribution<float>(0.0f, 1.0f)(gen); }
};

/// An enemy: the NPC body plus the AI state (path following, timers).
struct Enemy {
    NPC npc;
    float shootCooldown{0.0f};
    float pathRefresh{0.0f};
    float respawnTimer{0.0f};
    float wanderTimer{0.0f};
    float stuckTimer{0.0f};
    Vector2D wanderDir{1.0f, 0.0f};
    Vector2D lastPos{0.0f, 0.0f};
    std::vector<Vector2D> path;
    std::size_t waypoint{0};
    bool reachable{false};
};

// --- Small helpers -----------------------------------------------------------

bool contains(const AABB& box, const Vector2D& p) {
    return p.x >= box.min.x && p.x <= box.max.x &&
           p.y >= box.min.y && p.y <= box.max.y;
}

bool blockedBy(Entity& e, const TileMap& map, const std::vector<AABB>& blockers) {
    const AABB b = e.bounds();
    int c1 = 0;
    int r1 = 0;
    int c2 = 0;
    int r2 = 0;
    map.toIndices(b.min, c1, r1);
    map.toIndices(b.max, c2, r2);
    for (int row = r1; row <= r2; ++row) {
        for (int col = c1; col <= c2; ++col) {
            if (col < 0 || row < 0 || col >= map.width() || row >= map.height() ||
                map.isWall(col, row)) {
                return true;
            }
        }
    }
    for (const AABB& blocker : blockers) {
        if (b.intersects(blocker)) {
            return true;
        }
    }
    return false;
}

/// True if the box overlaps a wall tile or leaves the map.
bool aabbHitsWall(const AABB& box, const TileMap& map) {
    int c1 = 0;
    int r1 = 0;
    int c2 = 0;
    int r2 = 0;
    map.toIndices(box.min, c1, r1);
    map.toIndices(box.max, c2, r2);
    for (int row = r1; row <= r2; ++row) {
        for (int col = c1; col <= c2; ++col) {
            if (col < 0 || row < 0 || col >= map.width() || row >= map.height() ||
                map.isWall(col, row)) {
                return true;
            }
        }
    }
    return false;
}

/// Axis-separated wall/obstacle collision: integrate, then revert each axis
/// that ended up inside a wall tile or a blocker.
void moveBody(Entity& e, float dt, const TileMap& map, const std::vector<AABB>& blockers) {
    const Vector2D prev = e.body.position;
    e.body.integrate(dt);
    const Vector2D next = e.body.position;

    e.body.position = Vector2D{next.x, prev.y};
    if (blockedBy(e, map, blockers)) {
        e.body.position.x = prev.x;
        e.body.velocity.x = 0.0f;
    }

    e.body.position = Vector2D{e.body.position.x, next.y};
    if (blockedBy(e, map, blockers)) {
        e.body.position.y = prev.y;
        e.body.velocity.y = 0.0f;
    }
}

void clampSpeed(RigidBody2D& body, float maxSpeed) {
    const float s2 = body.velocity.length_squared();
    const float max2 = maxSpeed * maxSpeed;
    if (s2 > max2) {
        body.velocity = body.velocity * (maxSpeed / std::sqrt(s2));
    }
}

/// Linear deceleration along the current velocity, down to a full stop.
void applyFriction(RigidBody2D& body, float friction, float dt) {
    const float speed = body.velocity.length();
    if (speed <= EPSILON) {
        body.velocity = Vector2D{0.0f, 0.0f};
        return;
    }
    const Vector2D dir = body.velocity / speed;
    body.velocity = dir * std::max(0.0f, speed - friction * dt);
}

void collectRooms(const BSPNode* node, std::vector<Rect>& out) {
    if (node == nullptr) {
        return;
    }
    if (node->isLeaf()) {
        out.push_back(node->room);
        return;
    }
    collectRooms(node->left.get(), out);
    collectRooms(node->right.get(), out);
}

Vector2D roomCenter(const TileMap& map, const Rect& r) {
    return map.toWorld((r.left + r.right) / 2, (r.top + r.bottom) / 2);
}

AABB rectToWorldAABB(const Rect& r) {
    AABB box;
    box.min = Vector2D{static_cast<float>(r.left) * TILE_SIZE,
                       static_cast<float>(r.top) * TILE_SIZE};
    box.max = Vector2D{static_cast<float>(r.right + 1) * TILE_SIZE,
                       static_cast<float>(r.bottom + 1) * TILE_SIZE};
    return box;
}

void drawBox(sf::RenderWindow& window, const Entity& e, const sf::Color& color) {
    const AABB b = e.bounds();
    sf::RectangleShape shape(sf::Vector2f(b.max.x - b.min.x, b.max.y - b.min.y));
    shape.setPosition(b.min.x, b.min.y);
    shape.setFillColor(color);
    window.draw(shape);
}

} // namespace

// --- Game::Impl ----------------------------------------------------------------

struct Game::Impl {
    Rng rng;

    sf::RenderWindow window{sf::VideoMode(cfg::WINDOW_WIDTH, cfg::WINDOW_HEIGHT),
                            "Shooter Top-Down"};
    Phase phase{Phase::Menu};

    std::unique_ptr<Dungeon2D> dungeon;
    TileMap tileMap;
    std::unique_ptr<PathFind> pathFind;

    CollisionManager collisions;
    WindSystem wind;
    ProjectilePool projectiles{cfg::MAX_PROJECTILES};
    PowerUpPool powerUps{cfg::MAX_POWERUPS};
    HUD hud;
    BehaviorTree enemyBrain{Selector(
        Sequence(Condition("PlayerVisible"), Condition("PlayerInRange"), Action("Shoot")),
        Sequence(Condition("PlayerVisible"), Action("Chase")),
        Sequence(Condition("CanReachPlayer"), Action("Chase")),
        Action("Roam"))};

    NPC player;
    std::vector<Enemy> enemies;
    std::vector<Entity> fixedObstacles;
    std::vector<Entity> crates;

    sf::Texture pixelTexture;
    sf::VertexArray wallQuads{sf::Quads};
    sf::Font font;
    bool hasFont{false};

    EntityId nextId{INITIAL_ENTITY_ID};
    int hp{cfg::PLAYER_MAX_HP};
    int points{0};
    float playerShootCooldown{0.0f};
    float doublePointsTimer{0.0f};
    Vector2D playerFacing{1.0f, 0.0f};
    Vector2D playerInput{0.0f, 0.0f};
    EntityId aimTarget{0};
};

namespace {

// --- World setup ---------------------------------------------------------------

void buildWallQuads(Game::Impl& g) {
    g.wallQuads.clear();
    const sf::Color wallColor(72, 74, 84);
    for (int row = 0; row < g.tileMap.height(); ++row) {
        for (int col = 0; col < g.tileMap.width(); ++col) {
            if (!g.tileMap.isWall(col, row)) {
                continue;
            }
            const float x = static_cast<float>(col) * TILE_SIZE;
            const float y = static_cast<float>(row) * TILE_SIZE;
            g.wallQuads.append(sf::Vertex(sf::Vector2f(x, y), wallColor));
            g.wallQuads.append(sf::Vertex(sf::Vector2f(x + TILE_SIZE, y), wallColor));
            g.wallQuads.append(sf::Vertex(sf::Vector2f(x + TILE_SIZE, y + TILE_SIZE), wallColor));
            g.wallQuads.append(sf::Vertex(sf::Vector2f(x, y + TILE_SIZE), wallColor));
        }
    }
}

void shuffleRooms(Game::Impl& g, std::vector<Rect>& rooms) {
    for (std::size_t i = rooms.size(); i > 1; --i) {
        const std::size_t j = static_cast<std::size_t>(g.rng.range(0, static_cast<int>(i) - 1));
        std::swap(rooms[i - 1], rooms[j]);
    }
}

bool randomFarCell(Game::Impl& g, const Vector2D& from, float minDist, Vector2D& out) {
    for (int attempt = 0; attempt < 40; ++attempt) {
        int col = 0;
        int row = 0;
        g.tileMap.randomEmptyCell(col, row);
        const Vector2D world = g.tileMap.toWorld(col, row);
        if ((world - from).length() >= minDist) {
            out = world;
            return true;
        }
    }
    int col = 0;
    int row = 0;
    g.tileMap.randomEmptyCell(col, row);
    out = g.tileMap.toWorld(col, row);
    return true;
}

void setupEnemy(Game::Impl& g, Enemy& e, const Vector2D& position) {
    e.npc = NPC{};
    e.npc.id = g.nextId++;
    e.npc.active = true;
    e.npc.collision.halfExtents = Vector2D{TILE_SIZE * 0.45f, TILE_SIZE * 0.45f};
    e.npc.body.position = position;
    e.npc.body.velocity = Vector2D{0.0f, 0.0f};
    e.npc.body.acceleration = Vector2D{0.0f, 0.0f};
    e.npc.sprite.setTexture(g.pixelTexture);
    e.npc.sprite.setOrigin(0.5f, 0.5f);
    e.npc.sprite.setScale(TILE_SIZE, TILE_SIZE);
    e.npc.sprite.setColor(sf::Color(235, 80, 80));

    e.shootCooldown = 0.5f + g.rng.unit() * 0.8f;
    e.pathRefresh = 0.0f;
    e.respawnTimer = 0.0f;
    e.wanderTimer = 0.0f;
    e.stuckTimer = 0.0f;
    e.path.clear();
    e.waypoint = 0;
    e.reachable = false;
    e.lastPos = position;
}

void setupWorld(Game::Impl& g) {
    g.nextId = INITIAL_ENTITY_ID;
    g.hp = cfg::PLAYER_MAX_HP;
    g.points = 0;
    g.playerShootCooldown = 0.0f;
    g.doublePointsTimer = 0.0f;
    g.playerFacing = Vector2D{1.0f, 0.0f};
    g.aimTarget = 0;

    // Map.
    g.dungeon = std::make_unique<Dungeon2D>(cfg::MAP_TILES_W, cfg::MAP_TILES_H);
    g.dungeon->generate(static_cast<unsigned>(g.rng.range(0, 1000000)));
    g.tileMap.loadFromDungeon(*g.dungeon);
    g.pathFind = std::make_unique<PathFind>(g.tileMap.data(), g.tileMap.width(), g.tileMap.height());
    buildWallQuads(g);

    // Rooms (used for wind regions and obstacle placement).
    std::vector<Rect> rooms;
    collectRooms(g.dungeon->root.get(), rooms);
    shuffleRooms(g, rooms);

    // Wind: a few rooms + the first corridor, gusting intermittently.
    g.wind.reset();
    g.wind.clearRegions();
    const std::size_t windRooms = std::min<std::size_t>(4, rooms.size());
    for (std::size_t i = 0; i < windRooms; ++i) {
        g.wind.addRegion(rectToWorldAABB(rooms[i]));
    }
    if (!g.dungeon->corridors.empty()) {
        g.wind.addRegion(rectToWorldAABB(g.dungeon->corridors.front()));
    }

    // Moving obstacles (crates dragged by the wind): one per wind room, so
    // every crate actually lives inside a wind region.
    g.crates.clear();
    const std::size_t crateCount = windRooms;
    for (std::size_t i = 0; i < crateCount; ++i) {
        Entity c;
        c.id = g.nextId++;
        c.body.position = roomCenter(g.tileMap, rooms[i]);
        c.collision.halfExtents = Vector2D{TILE_SIZE * 0.5f, TILE_SIZE * 0.5f};
        g.crates.push_back(c);
    }

    // Fixed obstacles (block projectiles and movement) in the other rooms,
    // outside the wind regions.
    g.fixedObstacles.clear();
    const std::size_t fixedCount = std::min<std::size_t>(4, rooms.size() - crateCount);
    for (std::size_t i = 0; i < fixedCount; ++i) {
        Entity o;
        o.id = g.nextId++;
        o.body.position = roomCenter(g.tileMap, rooms[crateCount + i]);
        o.collision.halfExtents = Vector2D{TILE_SIZE * 0.5f, TILE_SIZE * 0.5f};
        g.fixedObstacles.push_back(o);
    }

    // Player.
    g.player = NPC{};
    g.player.id = PLAYER_ID;
    g.player.active = true;
    g.player.collision.halfExtents = Vector2D{TILE_SIZE * 0.45f, TILE_SIZE * 0.45f};
    int col = 0;
    int row = 0;
    g.tileMap.randomEmptyCell(col, row);
    g.player.body.position = g.tileMap.toWorld(col, row);
    g.player.body.velocity = Vector2D{0.0f, 0.0f};
    g.player.body.acceleration = Vector2D{0.0f, 0.0f};
    g.player.sprite.setTexture(g.pixelTexture);
    g.player.sprite.setOrigin(0.5f, 0.5f);
    g.player.sprite.setScale(TILE_SIZE, TILE_SIZE);
    g.player.sprite.setColor(sf::Color(90, 200, 90));

    // Enemies.
    g.enemies.clear();
    for (int i = 0; i < cfg::ENEMY_COUNT; ++i) {
        Enemy e;
        Vector2D pos;
        randomFarCell(g, g.player.body.position, 8.0f * TILE_SIZE, pos);
        setupEnemy(g, e, pos);
        g.enemies.push_back(e);
    }
}

void initWorldAssets(Game::Impl& g) {
    sf::Image img;
    img.create(1, 1, sf::Color::White);
    g.pixelTexture.loadFromImage(img);

    g.wind.setPeriods(cfg::WIND_CALM_SECONDS, cfg::WIND_GUST_SECONDS);

    const char* candidates[] = {
        "assets/DejaVuSans.ttf",
        "assets/font.ttf",
        "font.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/run/current-system/sw/share/X11/fonts/TTF/DejaVuSans.ttf",
    };
    for (const char* path : candidates) {
        if (g.font.loadFromFile(path)) {
            g.hasFont = true;
            break;
        }
    }
    if (g.hasFont) {
        g.hud.useFont(g.font);
    } else {
        std::fprintf(stderr,
                     "[game] aviso: nenhuma fonte .ttf encontrada; "
                     "placar e textos ficarao desativados.\n");
    }
}

// --- Update ---------------------------------------------------------------------

void fireProjectile(Game::Impl& g, const Vector2D& origin, const Vector2D& direction, EntityId owner) {
    g.projectiles.spawn(origin, direction, cfg::PROJECTILE_SPEED, owner, g.nextId++);
}

const Enemy* nearestEnemy(const Game::Impl& g) {
    const Enemy* best = nullptr;
    float bestDist = 0.0f;
    for (const Enemy& e : g.enemies) {
        if (!e.npc.active) {
            continue;
        }
        const float d = (e.npc.body.position - g.player.body.position).length_squared();
        if (best == nullptr || d < bestDist) {
            best = &e;
            bestDist = d;
        }
    }
    return best;
}

/// The enemy locked by TAB, or nullptr while in automatic (nearest) mode.
const Enemy* aimEnemy(const Game::Impl& g) {
    for (const Enemy& e : g.enemies) {
        if (e.npc.active && e.npc.id == g.aimTarget) {
            return &e;
        }
    }
    return nullptr;
}

/// Cycles the TAB lock among the active enemies by distance (nearest first).
/// After the farthest enemy, the cycle returns to automatic mode.
void cycleAimTarget(Game::Impl& g) {
    std::vector<std::size_t> active;
    for (std::size_t i = 0; i < g.enemies.size(); ++i) {
        if (g.enemies[i].npc.active) {
            active.push_back(i);
        }
    }
    if (active.empty()) {
        g.aimTarget = 0;
        return;
    }
    const Vector2D ppos = g.player.body.position;
    std::sort(active.begin(), active.end(), [&](std::size_t a, std::size_t b) {
        return (g.enemies[a].npc.body.position - ppos).length_squared() <
               (g.enemies[b].npc.body.position - ppos).length_squared();
    });

    // No current target (automatic mode or dead lock): pick the nearest.
    std::size_t current = active.size(); // "not found" sentinel
    for (std::size_t k = 0; k < active.size(); ++k) {
        if (g.enemies[active[k]].npc.id == g.aimTarget) {
            current = k;
            break;
        }
    }
    if (current == active.size()) {
        g.aimTarget = g.enemies[active[0]].npc.id;
        return;
    }
    // Farthest enemy: the next TAB returns to automatic mode.
    if (current + 1 >= active.size()) {
        g.aimTarget = 0;
        return;
    }
    g.aimTarget = g.enemies[active[current + 1]].npc.id;
}

std::vector<AABB> obstacleBounds(const Game::Impl& g, EntityId exclude = 0) {
    std::vector<AABB> out;
    for (const Entity& o : g.fixedObstacles) {
        if (o.active && o.id != exclude) {
            out.push_back(o.bounds());
        }
    }
    for (const Entity& c : g.crates) {
        if (c.active && c.id != exclude) {
            out.push_back(c.bounds());
        }
    }
    return out;
}

bool losClear(const Game::Impl& g, const Vector2D& from, const Vector2D& to) {
    const Vector2D delta = to - from;
    const float len = delta.length();
    if (len <= EPSILON) {
        return true;
    }
    const Vector2D step = delta / len;
    const int samples = std::max(1, static_cast<int>(len / 16.0f));
    for (int i = 0; i <= samples; ++i) {
        const Vector2D p = from + step * (16.0f * static_cast<float>(i));
        int col = 0;
        int row = 0;
        g.tileMap.toIndices(p, col, row);
        if (col < 0 || row < 0 || col >= g.tileMap.width() || row >= g.tileMap.height()) {
            return false;
        }
        if (g.tileMap.isWall(col, row)) {
            return false;
        }
        for (const Entity& o : g.fixedObstacles) {
            if (o.active && contains(o.bounds(), p)) {
                return false;
            }
        }
        for (const Entity& c : g.crates) {
            if (c.active && contains(c.bounds(), p)) {
                return false;
            }
        }
    }
    return true;
}

void clampToMap(const Game::Impl& g, Vector2D& pos) {
    const float mapW = static_cast<float>(g.tileMap.width()) * TILE_SIZE;
    const float mapH = static_cast<float>(g.tileMap.height()) * TILE_SIZE;
    pos.x = std::clamp(pos.x, TILE_SIZE * 0.5f, mapW - TILE_SIZE * 0.5f);
    pos.y = std::clamp(pos.y, TILE_SIZE * 0.5f, mapH - TILE_SIZE * 0.5f);
}

void updatePlayer(Game::Impl& g, float dt) {
    Vector2D move{0.0f, 0.0f};
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Left) || sf::Keyboard::isKeyPressed(sf::Keyboard::A)) {
        move.x -= 1.0f;
    }
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Right) || sf::Keyboard::isKeyPressed(sf::Keyboard::D)) {
        move.x += 1.0f;
    }
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Up) || sf::Keyboard::isKeyPressed(sf::Keyboard::W)) {
        move.y -= 1.0f;
    }
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Down) || sf::Keyboard::isKeyPressed(sf::Keyboard::S)) {
        move.y += 1.0f;
    }
    g.playerInput = move;
    if (move.length_squared() > EPSILON) {
        g.playerFacing = move.normalized();
        g.player.body.acceleration = move * cfg::PLAYER_ACCEL;
    } else {
        g.player.body.acceleration = Vector2D{0.0f, 0.0f};
        applyFriction(g.player.body, cfg::PLAYER_FRICTION, dt);
    }
    g.player.body.acceleration += g.wind.accelerationAt(g.player.body.position) * cfg::WIND_FORCE;

    moveBody(g.player, dt, g.tileMap, obstacleBounds(g));
    clampSpeed(g.player.body, cfg::PLAYER_MAX_SPEED);
    clampToMap(g, g.player.body.position);

    if (g.playerShootCooldown <= 0.0f && sf::Keyboard::isKeyPressed(sf::Keyboard::Space)) {
        Vector2D dir = g.playerFacing;
        const Enemy* target = aimEnemy(g);
        if (target == nullptr) {
            target = nearestEnemy(g);
        }
        if (target != nullptr) {
            const Vector2D delta = target->npc.body.position - g.player.body.position;
            if (delta.length() > EPSILON) {
                dir = delta.normalized();
            }
        }
        fireProjectile(g, g.player.body.position + dir * (TILE_SIZE * 0.6f), dir, PLAYER_ID);
        g.playerShootCooldown = cfg::PLAYER_SHOOT_COOLDOWN;
    }
}

Vector2D wander(Game::Impl& g, Enemy& e, float dt) {
    e.wanderTimer -= dt;
    if (e.wanderTimer <= 0.0f) {
        switch (g.rng.range(0, 7)) {
            case 0:  e.wanderDir = Vector2D{-1.0f, 0.0f};  break;
            case 1:  e.wanderDir = Vector2D{1.0f, 0.0f};   break;
            case 2:  e.wanderDir = Vector2D{0.0f, -1.0f};  break;
            case 3:  e.wanderDir = Vector2D{0.0f, 1.0f};   break;
            case 4:  e.wanderDir = Vector2D{-1.0f, -1.0f}.normalized(); break;
            case 5:  e.wanderDir = Vector2D{1.0f, -1.0f}.normalized();  break;
            case 6:  e.wanderDir = Vector2D{-1.0f, 1.0f}.normalized();  break;
            default: e.wanderDir = Vector2D{1.0f, 1.0f}.normalized();   break;
        }
        e.wanderTimer = 1.0f + g.rng.unit() * 2.0f;
    }
    return e.wanderDir;
}

Vector2D followPath(Game::Impl& g, Enemy& e, float dt) {
    e.pathRefresh -= dt;
    if (e.pathRefresh <= 0.0f) {
        e.path = g.pathFind->findPath(e.npc.body.position, g.player.body.position);
        e.waypoint = 0;
        e.reachable = !e.path.empty();
        e.pathRefresh = cfg::ENEMY_PATH_REFRESH;
    }
    if (e.path.empty()) {
        e.reachable = false;
        return wander(g, e, dt);
    }
    while (e.waypoint < e.path.size() &&
           (e.path[e.waypoint] - e.npc.body.position).length() < TILE_SIZE * 0.5f) {
        ++e.waypoint;
    }
    if (e.waypoint >= e.path.size()) {
        e.path.clear();
        e.reachable = false;
        return Vector2D{0.0f, 0.0f};
    }
    const Vector2D delta = e.path[e.waypoint] - e.npc.body.position;
    if (delta.length() <= EPSILON) {
        return Vector2D{0.0f, 0.0f};
    }
    return delta.normalized();
}

void fireEnemyProjectile(Game::Impl& g, Enemy& e) {
    const Vector2D delta = g.player.body.position - e.npc.body.position;
    if (delta.length() <= EPSILON) {
        return;
    }
    const Vector2D dir = delta.normalized();
    fireProjectile(g, e.npc.body.position + dir * (TILE_SIZE * 0.6f), dir, e.npc.id);
}

void updateEnemies(Game::Impl& g, float dt) {
    const std::vector<AABB> blockers = obstacleBounds(g);
    for (Enemy& e : g.enemies) {
        if (!e.npc.active) {
            continue;
        }
        const Vector2D toPlayer = g.player.body.position - e.npc.body.position;
        const float dist = toPlayer.length();
        const bool visible = losClear(g, e.npc.body.position, g.player.body.position);

        // Anti-stuck: if the enemy barely moved, give up the path for a bit.
        if ((e.npc.body.position - e.lastPos).length_squared() < 0.0001f) {
            e.stuckTimer += dt;
        } else {
            e.stuckTimer = 0.0f;
        }
        e.lastPos = e.npc.body.position;
        if (e.stuckTimer > 0.6f) {
            e.path.clear();
            e.reachable = false;
            e.stuckTimer = 0.0f;
            e.wanderTimer = 1.2f;
        }

        BTContext ctx;
        ctx.emplace_back("PlayerVisible", visible ? 1 : 0);
        ctx.emplace_back("PlayerInRange", dist <= cfg::ENEMY_SHOOT_RANGE ? 1 : 0);
        ctx.emplace_back("CanReachPlayer", e.reachable ? 1 : 0);
        const std::string command = g.enemyBrain.tick(ctx);

        e.shootCooldown = std::max(0.0f, e.shootCooldown - dt);

        Vector2D move{0.0f, 0.0f};
        if (command == "Shoot") {
            if (e.shootCooldown <= 0.0f) {
                fireEnemyProjectile(g, e);
                e.shootCooldown = cfg::ENEMY_SHOOT_COOLDOWN;
            }
        } else if (command == "Chase") {
            if (visible) {
                if (dist > EPSILON) {
                    move = toPlayer / dist;
                }
            } else {
                move = followPath(g, e, dt);
            }
        } else {
            move = wander(g, e, dt);
        }

        if (move.length_squared() > EPSILON) {
            e.npc.body.acceleration = move * cfg::ENEMY_ACCEL;
        } else {
            e.npc.body.acceleration = Vector2D{0.0f, 0.0f};
            applyFriction(e.npc.body, cfg::ENEMY_FRICTION, dt);
        }
        e.npc.body.acceleration += g.wind.accelerationAt(e.npc.body.position) * cfg::WIND_FORCE;
        moveBody(e.npc, dt, g.tileMap, blockers);
        clampSpeed(e.npc.body, cfg::ENEMY_MAX_SPEED);
        clampToMap(g, e.npc.body.position);
    }
}

void updateCrates(Game::Impl& g, float dt) {
    const bool playerPushing = g.player.active && g.playerInput.length_squared() > EPSILON;
    const Vector2D pushDir = playerPushing ? g.playerInput.normalized() : Vector2D{0.0f, 0.0f};

    for (Entity& c : g.crates) {
        if (!c.active) {
            continue;
        }
        // The player can push a crate very slowly (wind and friction are
        // suspended while the crate is being pushed). The player's own
        // movement is blocked by crate AABBs, so the boxes never overlap:
        // use a small contact margin instead, and require the input to
        // point towards the crate.
        AABB reach = g.player.bounds();
        reach.min.x -= cfg::PLAYER_PUSH_RANGE;
        reach.min.y -= cfg::PLAYER_PUSH_RANGE;
        reach.max.x += cfg::PLAYER_PUSH_RANGE;
        reach.max.y += cfg::PLAYER_PUSH_RANGE;
        const Vector2D toCrate = c.body.position - g.player.body.position;
        const bool pushed = playerPushing && c.bounds().intersects(reach) &&
                            pushDir.dot(toCrate) > 0.0f;
        if (pushed) {
            c.body.acceleration = pushDir * cfg::PLAYER_PUSH_FORCE;
        } else {
            const Vector2D windAccel = g.wind.accelerationAt(c.body.position);
            if (windAccel.length_squared() > EPSILON) {
                c.body.acceleration = windAccel * cfg::WIND_FORCE;
            } else {
                c.body.acceleration = Vector2D{0.0f, 0.0f};
                applyFriction(c.body, cfg::CRATE_FRICTION, dt);
            }
        }
        moveBody(c, dt, g.tileMap, obstacleBounds(g, c.id));
        clampSpeed(c.body, cfg::CRATE_MAX_SPEED);
        clampToMap(g, c.body.position);
    }
}

void updateProjectiles(Game::Impl& g, float dt) {
    g.projectiles.update(dt, g.tileMap, obstacleBounds(g));
}

// --- Collision resolution ---------------------------------------------------------

Thing locate(Game::Impl& g, EntityId id) {
    if (id == PLAYER_ID) {
        return Thing{&g.player, Kind::Player};
    }
    for (Enemy& e : g.enemies) {
        if (e.npc.id == id) {
            return Thing{&e.npc, Kind::Enemy};
        }
    }
    for (Entity& o : g.fixedObstacles) {
        if (o.id == id) {
            return Thing{&o, Kind::Fixed};
        }
    }
    for (Entity& c : g.crates) {
        if (c.id == id) {
            return Thing{&c, Kind::Crate};
        }
    }
    Projectile* p = g.projectiles.slot(id);
    if (p != nullptr) {
        return Thing{&p->entity, p->owner == PLAYER_ID ? Kind::PlayerProj : Kind::EnemyProj};
    }
    PowerUp* u = g.powerUps.slot(id);
    if (u != nullptr) {
        return Thing{&u->entity, Kind::PowerUp};
    }
    return Thing{};
}

void maybeDrop(Game::Impl& g, const Vector2D& position) {
    if (g.rng.unit() > cfg::DROP_CHANCE) {
        return;
    }
    const PowerUpType type = (g.rng.unit() < 0.5f) ? PowerUpType::Life : PowerUpType::DoublePoints;
    g.powerUps.spawn(position, type, g.nextId++);
}

void killEnemy(Game::Impl& g, Entity* enemy) {
    for (Enemy& e : g.enemies) {
        if (&e.npc != enemy) {
            continue;
        }
        e.npc.active = false;
        e.respawnTimer = cfg::ENEMY_RESPAWN_SECONDS;
        const int gain = cfg::POINTS_PER_KILL * (g.doublePointsTimer > 0.0f ? 2 : 1);
        g.points += gain;
        maybeDrop(g, enemy->body.position);
        return;
    }
}

void projectileHit(Game::Impl& g, Entity* proj, Kind projKind, const Thing& other) {
    if (other.k == Kind::Fixed || other.k == Kind::Crate) {
        proj->active = false;
        return;
    }
    if (projKind == Kind::PlayerProj && other.k == Kind::Enemy) {
        proj->active = false;
        killEnemy(g, other.e);
        return;
    }
    if (projKind == Kind::EnemyProj && other.k == Kind::Player) {
        proj->active = false;
        --g.hp;
        if (g.hp <= 0) {
            g.hp = 0;
            g.phase = Phase::GameOver;
        }
        return;
    }
    // Friendly fire and anything else: ignored.
}

void pickup(Game::Impl& g, Entity* item, const Thing& other) {
    if (other.k != Kind::Player) {
        return;
    }
    PowerUp* u = g.powerUps.slot(item->id);
    if (u == nullptr) {
        return;
    }
    if (u->type == PowerUpType::Life) {
        g.hp = std::min(cfg::PLAYER_MAX_HP, g.hp + 1);
    } else {
        g.doublePointsTimer = cfg::DOUBLE_POINTS_SECONDS;
    }
    u->entity.active = false;
}

/// Minimal positional separation along the axis of least penetration.
void separate(const Thing& a, const Thing& b) {
    Entity* ea = a.e;
    Entity* eb = b.e;
    const bool fixedA = (a.k == Kind::Fixed);
    const bool fixedB = (b.k == Kind::Fixed);

    const AABB ba = ea->bounds();
    const AABB bb = eb->bounds();
    const float ox = std::min(ba.max.x, bb.max.x) - std::max(ba.min.x, bb.min.x);
    const float oy = std::min(ba.max.y, bb.max.y) - std::max(ba.min.y, bb.min.y);

    if (ox < oy) {
        const float dir = (ba.min.x + ba.max.x < bb.min.x + bb.max.x) ? -1.0f : 1.0f;
        if (!fixedA) {
            ea->body.position.x += dir * ox * (fixedB ? 1.0f : 0.5f);
        }
        if (!fixedB) {
            eb->body.position.x -= dir * ox * (fixedA ? 1.0f : 0.5f);
        }
    } else {
        const float dir = (ba.min.y + ba.max.y < bb.min.y + bb.max.y) ? -1.0f : 1.0f;
        if (!fixedA) {
            ea->body.position.y += dir * oy * (fixedB ? 1.0f : 0.5f);
        }
        if (!fixedB) {
            eb->body.position.y -= dir * oy * (fixedA ? 1.0f : 0.5f);
        }
    }
}

void resolvePair(Game::Impl& g, const Thing& a, const Thing& b) {
    const bool aProj = (a.k == Kind::PlayerProj || a.k == Kind::EnemyProj);
    const bool bProj = (b.k == Kind::PlayerProj || b.k == Kind::EnemyProj);

    if (aProj) {
        projectileHit(g, a.e, a.k, b);
        return;
    }
    if (bProj) {
        projectileHit(g, b.e, b.k, a);
        return;
    }
    if (a.k == Kind::PowerUp) {
        pickup(g, a.e, b);
        return;
    }
    if (b.k == Kind::PowerUp) {
        pickup(g, b.e, a);
        return;
    }

    // Positional separation must never push a body into a wall: remember the
    // previous positions and revert any body that ended up embedded.
    const Vector2D prevA = a.e->body.position;
    const Vector2D prevB = b.e->body.position;
    const bool fixedA = (a.k == Kind::Fixed);
    const bool fixedB = (b.k == Kind::Fixed);
    separate(a, b);
    if (!fixedA && aabbHitsWall(a.e->bounds(), g.tileMap) &&
        !aabbHitsWall(a.e->collision.bounds(prevA), g.tileMap)) {
        a.e->body.position = prevA;
    }
    if (!fixedB && aabbHitsWall(b.e->bounds(), g.tileMap) &&
        !aabbHitsWall(b.e->collision.bounds(prevB), g.tileMap)) {
        b.e->body.position = prevB;
    }
}

/// Safety net: if a body ended up inside a wall, nudge it back out in small
/// steps along the four axes (fixes bodies stuck by old positional pushes).
void escapeWalls(Game::Impl& g, Entity& e) {
    if (!aabbHitsWall(e.bounds(), g.tileMap)) {
        return;
    }
    const Vector2D original = e.body.position;
    const float step = 4.0f;
    for (int radius = 1; radius <= 16; ++radius) {
        const float d = step * static_cast<float>(radius);
        const Vector2D offsets[4] = {
            Vector2D{d, 0.0f}, Vector2D{-d, 0.0f},
            Vector2D{0.0f, d}, Vector2D{0.0f, -d}
        };
        for (const Vector2D& off : offsets) {
            e.body.position = original + off;
            if (!aabbHitsWall(e.bounds(), g.tileMap)) {
                return;
            }
        }
    }
    e.body.position = original;
}

void resolveCollisions(Game::Impl& g) {
    g.collisions.clear();
    g.collisions.add(&g.player);
    for (Enemy& e : g.enemies) {
        if (e.npc.active) {
            g.collisions.add(&e.npc);
        }
    }
    for (Entity& o : g.fixedObstacles) {
        if (o.active) {
            g.collisions.add(&o);
        }
    }
    for (Entity& c : g.crates) {
        if (c.active) {
            g.collisions.add(&c);
        }
    }
    for (Projectile& p : g.projectiles.items()) {
        if (p.entity.active) {
            g.collisions.add(&p.entity);
        }
    }
    for (PowerUp& u : g.powerUps.items()) {
        if (u.entity.active) {
            g.collisions.add(&u.entity);
        }
    }

    const std::vector<std::pair<EntityId, EntityId>> pairs = g.collisions.collidingPairs();
    for (const auto& [a, b] : pairs) {
        const Thing ta = locate(g, a);
        const Thing tb = locate(g, b);
        if (ta.e == nullptr || tb.e == nullptr) {
            continue;
        }
        if (!ta.e->active || !tb.e->active) {
            continue;
        }
        resolvePair(g, ta, tb);
    }

    // Safety net: nobody may stay embedded inside a wall.
    escapeWalls(g, g.player);
    for (Enemy& e : g.enemies) {
        if (e.npc.active) {
            escapeWalls(g, e.npc);
        }
    }
    for (Entity& c : g.crates) {
        if (c.active) {
            escapeWalls(g, c);
        }
    }
}

void respawnEnemies(Game::Impl& g, float dt) {
    for (Enemy& e : g.enemies) {
        if (e.npc.active) {
            continue;
        }
        e.respawnTimer -= dt;
        if (e.respawnTimer <= 0.0f) {
            Vector2D pos;
            randomFarCell(g, g.player.body.position, 8.0f * TILE_SIZE, pos);
            setupEnemy(g, e, pos);
        }
    }
}

void updateHud(Game::Impl& g) {
    g.hud.setHP(g.hp);
    g.hud.setPoints(g.points);
    g.hud.setDoublePoints(g.doublePointsTimer > 0.0f);
}

void update(Game::Impl& g, float dt) {
    g.wind.update(dt);
    if (g.phase != Phase::Playing) {
        return;
    }
    updatePlayer(g, dt);
    updateEnemies(g, dt);
    updateCrates(g, dt);
    updateProjectiles(g, dt);

    g.playerShootCooldown = std::max(0.0f, g.playerShootCooldown - dt);
    if (g.doublePointsTimer > 0.0f) {
        g.doublePointsTimer = std::max(0.0f, g.doublePointsTimer - dt);
    }

    resolveCollisions(g);
    respawnEnemies(g, dt);
    updateHud(g);
}

// --- Events / render --------------------------------------------------------------

void handleEvents(Game::Impl& g) {
    sf::Event ev;
    while (g.window.pollEvent(ev)) {
        if (ev.type == sf::Event::Closed) {
            g.window.close();
            return;
        }
        if (ev.type != sf::Event::KeyPressed) {
            continue;
        }
        if (ev.key.code == sf::Keyboard::Escape) {
            g.window.close();
            return;
        }
        if (ev.key.code == sf::Keyboard::Enter) {
            if (g.phase == Phase::Menu) {
                setupWorld(g);
                g.phase = Phase::Playing;
            } else if (g.phase == Phase::GameOver) {
                g.phase = Phase::Menu;
            }
        }
        if (ev.key.code == sf::Keyboard::Tab && g.phase == Phase::Playing) {
            cycleAimTarget(g);
        }
    }
}

void drawCenteredText(Game::Impl& g, const std::string& text, float y, unsigned size,
                      const sf::Color& color) {
    sf::Text t(text, g.font, size);
    t.setFillColor(color);
    const sf::FloatRect b = t.getLocalBounds();
    t.setOrigin(b.left + b.width * 0.5f, b.top + b.height * 0.5f);
    t.setPosition(cfg::WINDOW_WIDTH * 0.5f, y);
    g.window.draw(t);
}

/// Visual marker over the currently aimed enemy: an outline while the enemy
/// is on screen, or an edge arrow (sized by distance) while off screen.
/// Cyan = automatic aim (nearest), yellow = TAB-locked target.
void drawAimIndicator(Game::Impl& g, float cx, float cy, float halfW, float halfH) {
    const Enemy* target = aimEnemy(g);
    const bool locked = (target != nullptr);
    if (target == nullptr) {
        target = nearestEnemy(g);
    }
    if (target == nullptr) {
        return;
    }
    const sf::Color color = locked ? sf::Color(255, 235, 90) : sf::Color(150, 200, 220);

    const float margin = 24.0f;
    const Vector2D tpos = target->npc.body.position;
    const float dx = tpos.x - cx;
    const float dy = tpos.y - cy;

    if (std::abs(dx) <= halfW - margin && std::abs(dy) <= halfH - margin) {
        const AABB b = target->npc.bounds();
        sf::RectangleShape shape(sf::Vector2f(b.max.x - b.min.x + 8.0f,
                                              b.max.y - b.min.y + 8.0f));
        shape.setPosition(b.min.x - 4.0f, b.min.y - 4.0f);
        shape.setFillColor(sf::Color::Transparent);
        shape.setOutlineColor(color);
        shape.setOutlineThickness(3.0f);
        g.window.draw(shape);
        return;
    }

    // Off screen: arrow pinned to the view border, shrinking with distance.
    const float dist = (tpos - g.player.body.position).length();
    const float radius = 14.0f - 8.0f * std::clamp((dist - 200.0f) / 800.0f, 0.0f, 1.0f);
    const float reachX = halfW - margin;
    const float reachY = halfH - margin;
    const float tx = std::abs(dx) > EPSILON ? reachX / std::abs(dx) : 1000.0f;
    const float ty = std::abs(dy) > EPSILON ? reachY / std::abs(dy) : 1000.0f;
    const float t = std::min(tx, ty);
    const Vector2D marker = Vector2D{cx + dx * t, cy + dy * t};

    sf::CircleShape arrow(radius, 3);
    arrow.setOrigin(radius, radius);
    arrow.setPosition(marker.x, marker.y);
    arrow.setFillColor(color);
    arrow.setRotation(std::atan2(dy, dx) * 180.0f / 3.14159265358979f + 90.0f);
    g.window.draw(arrow);
}

void render(Game::Impl& g) {
    g.window.clear(sf::Color(22, 24, 30));

    // World view (follows the player, clamped to the map).
    sf::View view;
    view.setSize(static_cast<float>(cfg::WINDOW_WIDTH), static_cast<float>(cfg::WINDOW_HEIGHT));
    const float mapW = static_cast<float>(g.tileMap.width()) * TILE_SIZE;
    const float mapH = static_cast<float>(g.tileMap.height()) * TILE_SIZE;
    const float halfW = cfg::WINDOW_WIDTH * 0.5f;
    const float halfH = cfg::WINDOW_HEIGHT * 0.5f;
    float cx = g.player.body.position.x;
    float cy = g.player.body.position.y;
    if (mapW > cfg::WINDOW_WIDTH) {
        cx = std::clamp(cx, halfW, mapW - halfW);
    } else {
        cx = mapW * 0.5f;
    }
    if (mapH > cfg::WINDOW_HEIGHT) {
        cy = std::clamp(cy, halfH, mapH - halfH);
    } else {
        cy = mapH * 0.5f;
    }
    view.setCenter(cx, cy);
    g.window.setView(view);

    g.window.draw(g.wallQuads);

    for (const AABB& region : g.wind.regions()) {
        sf::RectangleShape shape(sf::Vector2f(region.max.x - region.min.x,
                                              region.max.y - region.min.y));
        shape.setPosition(region.min.x, region.min.y);
        shape.setFillColor(g.wind.gustActive() ? sf::Color(90, 150, 255, 70)
                                               : sf::Color(90, 150, 255, 22));
        g.window.draw(shape);
    }

    for (const Entity& o : g.fixedObstacles) {
        if (o.active) {
            drawBox(g.window, o, sf::Color(120, 124, 132));
        }
    }
    for (const Entity& c : g.crates) {
        if (c.active) {
            drawBox(g.window, c, sf::Color(205, 120, 40));
        }
    }
    for (const PowerUp& u : g.powerUps.items()) {
        if (!u.entity.active) {
            continue;
        }
        const sf::Color color = (u.type == PowerUpType::Life) ? sf::Color(80, 220, 120)
                                                              : sf::Color(255, 205, 60);
        drawBox(g.window, u.entity, color);
    }
    for (const Projectile& p : g.projectiles.items()) {
        if (!p.entity.active) {
            continue;
        }
        drawBox(g.window, p.entity, p.owner == PLAYER_ID ? sf::Color(255, 235, 90)
                                                         : sf::Color(255, 110, 110));
    }
    for (Enemy& e : g.enemies) {
        if (!e.npc.active) {
            continue;
        }
        e.npc.sprite.setPosition(e.npc.body.position.x, e.npc.body.position.y);
        g.window.draw(e.npc.sprite);
    }
    g.player.sprite.setPosition(g.player.body.position.x, g.player.body.position.y);
    g.window.draw(g.player.sprite);

    if (g.phase == Phase::Playing) {
        drawAimIndicator(g, cx, cy, halfW, halfH);
    }

    // UI (default view).
    g.window.setView(g.window.getDefaultView());
    if (g.phase == Phase::Playing) {
        g.hud.draw(g.window);
    }
    if (g.hasFont) {
        if (g.phase == Phase::Menu) {
            drawCenteredText(g, "SHOOTER TOP-DOWN", 200.0f, 64, sf::Color::White);
            drawCenteredText(g, "Setas/WASD: mover    ESPACO: atirar", 320.0f, 24,
                             sf::Color(200, 200, 200));
            drawCenteredText(g, "TAB: alternar mira", 352.0f, 24, sf::Color(200, 200, 200));
            drawCenteredText(g, "ENTER: comecar", 390.0f, 28, sf::Color(120, 220, 120));
        } else if (g.phase == Phase::GameOver) {
            drawCenteredText(g, "FIM DE JOGO", 200.0f, 64, sf::Color(235, 90, 90));
            drawCenteredText(g, "PONTOS: " + std::to_string(g.points), 310.0f, 36,
                             sf::Color::White);
            drawCenteredText(g, "ENTER: voltar ao menu", 390.0f, 24, sf::Color(200, 200, 200));
        }
    }

    g.window.display();
}

} // namespace

// --- Public API -------------------------------------------------------------------

Game::Game() : m_impl(std::make_unique<Impl>()) {
    initWorldAssets(*m_impl);
}

Game::~Game() = default;

void Game::run() {
    Game::Impl& g = *m_impl;
    sf::Clock clock;
    float accumulator = 0.0f;

    while (g.window.isOpen()) {
        handleEvents(g);

        accumulator += clock.restart().asSeconds();
        if (accumulator > 0.25f) {
            accumulator = 0.25f;
        }
        while (accumulator >= cfg::FIXED_DT) {
            update(g, cfg::FIXED_DT);
            accumulator -= cfg::FIXED_DT;
        }

        render(g);
    }
}

} // namespace game
