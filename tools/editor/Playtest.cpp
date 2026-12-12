#include "Playtest.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace Tweny2Editor {
    namespace {
        constexpr float PREVIEW_TILE_PIXELS = 32.0f;
        constexpr float BODY_TILE_FRACTION = 0.625f;
        constexpr float TILES_PER_SECOND = 4.0f;
        constexpr float MAX_DELTA_TIME = 0.05f;

        Tweny2::AABB bodyAt(SDL_Point tile, int tileSize) {
            const float size = tileSize * BODY_TILE_FRACTION;
            const float inset = (tileSize - size) * 0.5f;
            return {static_cast<float>(tile.x * tileSize) + inset,
                    static_cast<float>(tile.y * tileSize) + inset, size, size};
        }

        SDL_Point findSpawn(const Tweny2::Tilemap& map, SDL_Point dimensions, SDL_Point preferred) {
            const auto walkable = [&](SDL_Point tile) {
                const auto body = bodyAt(tile, map.getTileSize());
                return !map.collides(body.x, body.y, body.w, body.h);
            };
            if (preferred.x >= 0 && preferred.x < dimensions.x &&
                preferred.y >= 0 && preferred.y < dimensions.y && walkable(preferred)) {
                return preferred;
            }

            const SDL_Point center{(dimensions.x - 1) / 2, (dimensions.y - 1) / 2};
            if (walkable(center)) {
                return center;
            }

            const double centerX = (dimensions.x - 1) * 0.5;
            const double centerY = (dimensions.y - 1) * 0.5;
            double nearestDistance = std::numeric_limits<double>::infinity();
            SDL_Point nearest{-1, -1};
            for (int row = 0; row < dimensions.y; ++row) {
                const double dy = row - centerY;
                for (int column = 0; column < dimensions.x; ++column) {
                    const double dx = column - centerX;
                    const double distance = dx * dx + dy * dy;
                    if (distance < nearestDistance && walkable({column, row})) {
                        nearestDistance = distance;
                        nearest = {column, row};
                    }
                }
            }
            return nearest;
        }

        float frameDelta(float deltaTime) {
            return std::isfinite(deltaTime) && deltaTime > 0.0f ? std::min(deltaTime, MAX_DELTA_TIME) : 0.0f;
        }

        int visibleWorldPixels(int canvasPixels, int worldPixels, float zoom) {
            const double extent = static_cast<double>(canvasPixels) / zoom;
            return static_cast<int>(std::clamp(extent, 1.0, static_cast<double>(worldPixels)));
        }

        float canvasPan(int canvasPixels, int worldPixels, float zoom, float cameraOffset) {
            const double emptySpace = canvasPixels - static_cast<double>(worldPixels) * zoom;
            if (emptySpace >= 0.0) {
                return static_cast<float>(emptySpace * 0.5);
            }

            // Correct for the fractional world pixel left out of the camera's integer viewport.
            const double viewportPixels = static_cast<double>(visibleWorldPixels(canvasPixels, worldPixels, zoom)) * zoom;
            const double centeredOffset = (canvasPixels - viewportPixels) * 0.5 - static_cast<double>(cameraOffset) * zoom;
            return static_cast<float>(std::clamp(centeredOffset, emptySpace, 0.0));
        }
    }

    SDL_FPoint playtestMovement(SDL_Window* window) {
        if (!window || SDL_GetKeyboardFocus() != window) {
            return {};
        }

        const auto* keys = SDL_GetKeyboardState(nullptr);
        const bool right = keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT];
        const bool left = keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT];
        const bool down = keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN];
        const bool up = keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP];
        return {static_cast<float>(right - left), static_cast<float>(down - up)};
    }

    bool PlaytestPlayer::start(const Tweny2::Tilemap& map, SDL_Point preferredTile, std::string& error) {
        const int tileSize = map.getTileSize();
        const SDL_Point dimensions{map.getWidthPixels() / tileSize, map.getHeightPixels() / tileSize};
        if (dimensions.x <= 0 || dimensions.y <= 0) {
            error = "Playtest needs a loaded map.";
            return false;
        }

        const SDL_Point spawn = findSpawn(map, dimensions, preferredTile);
        if (spawn.x < 0) {
            error = "The map has no walkable tiles for playtesting.";
            return false;
        }

        m_body = bodyAt(spawn, tileSize);
        error.clear();
        return true;
    }

    void PlaytestPlayer::step(const Tweny2::Tilemap& map, float moveX, float moveY, float deltaTime) {
        deltaTime = frameDelta(deltaTime);
        if (m_body.w <= 0.0f || deltaTime == 0.0f || !std::isfinite(moveX) || !std::isfinite(moveY) ||
            (moveX == 0.0f && moveY == 0.0f)) {
            return;
        }

        const double length = std::hypot(static_cast<double>(moveX), static_cast<double>(moveY));
        const double scale = map.getTileSize() * TILES_PER_SECOND * deltaTime / std::max(length, 1.0);
        Tweny2::moveWithTilemap(m_body, static_cast<float>(moveX * scale), static_cast<float>(moveY * scale), map);
    }

    SDL_FRect PlaytestPlayer::body() const {
        return {m_body.x, m_body.y, m_body.w, m_body.h};
    }

    bool Playtest::start(const Tweny2::TilemapData& map, int tileSize, const std::vector<int>& solidTiles,
                         SDL_Point preferredTile, SDL_Rect viewport, std::string& error,
                         const std::vector<Tweny2::TilemapLayer>& layers) {
        if (viewport.w <= 0 || viewport.h <= 0) {
            error = "Playtest needs a visible canvas.";
            return false;
        }

        Tweny2::Tilemap collisionMap;
        if (!collisionMap.load(map, nullptr, tileSize, 1, layers)) {
            error = "Playtest could not load the current map for collision.";
            return false;
        }
        collisionMap.setSolidTiles(solidTiles);

        if (!m_player.start(collisionMap, preferredTile, error)) {
            return false;
        }

        m_collisionMap = std::move(collisionMap);
        m_canvasSize = {viewport.w, viewport.h};
        m_zoom = PREVIEW_TILE_PIXELS / tileSize;

        const int worldWidth = m_collisionMap.getWidthPixels();
        const int worldHeight = m_collisionMap.getHeightPixels();
        m_camera.setup(visibleWorldPixels(viewport.w, worldWidth, m_zoom),
                       visibleWorldPixels(viewport.h, worldHeight, m_zoom), worldWidth, worldHeight);
        snapCamera();
        return true;
    }

    void Playtest::setViewport(SDL_Rect viewport) {
        if (m_canvasSize.x == 0 || viewport.w <= 0 || viewport.h <= 0 ||
            (viewport.w == m_canvasSize.x && viewport.h == m_canvasSize.y)) {
            return;
        }

        m_canvasSize = {viewport.w, viewport.h};
        m_camera.setViewportSize(visibleWorldPixels(viewport.w, m_collisionMap.getWidthPixels(), m_zoom),
                                 visibleWorldPixels(viewport.h, m_collisionMap.getHeightPixels(), m_zoom));
        snapCamera();
    }

    void Playtest::step(float moveX, float moveY, float deltaTime) {
        deltaTime = frameDelta(deltaTime);
        if (m_canvasSize.x == 0 || deltaTime == 0.0f) {
            return;
        }

        m_player.step(m_collisionMap, moveX, moveY, deltaTime);
        const auto player = body();
        m_camera.update(player.x + player.w * 0.5f, player.y + player.h * 0.5f, deltaTime);
    }

    float Playtest::panX() const {
        return canvasPan(m_canvasSize.x, m_collisionMap.getWidthPixels(), m_zoom, m_camera.getOffsetX());
    }

    float Playtest::panY() const {
        return canvasPan(m_canvasSize.y, m_collisionMap.getHeightPixels(), m_zoom, m_camera.getOffsetY());
    }

    void Playtest::snapCamera() {
        const auto player = body();
        m_camera.snapTo(player.x + player.w * 0.5f, player.y + player.h * 0.5f);
    }
}
