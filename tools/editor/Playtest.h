#pragma once

#include <SDL2/SDL.h>
#include <string>
#include <vector>

#include "graphics/Camera.h"
#include "graphics/Tilemap.h"
#include "physics/Collision.h"

namespace Tweny2Editor {
    SDL_FPoint playtestMovement(SDL_Window* window);

    class PlaytestPlayer {
    public:
        bool start(const Tweny2::Tilemap& map, SDL_Point preferredTile, std::string& error);

        // Pass the same map to step. Movement and the body use its local collision coordinates.
        void step(const Tweny2::Tilemap& map, float moveX, float moveY, float deltaTime);
        SDL_FRect body() const;

    private:
        Tweny2::AABB m_body;
    };

    class Playtest {
    public:
        bool start(const Tweny2::TilemapData& map, int tileSize, const std::vector<int>& solidTiles,
                   SDL_Point preferredTile, SDL_Rect viewport, std::string& error,
                   const std::vector<Tweny2::TilemapLayer>& layers = {});
        void setViewport(SDL_Rect viewport);
        void step(float moveX, float moveY, float deltaTime);

        SDL_FRect body() const { return m_player.body(); }
        float zoom() const { return m_zoom; }
        float panX() const;
        float panY() const;

    private:
        void snapCamera();

        Tweny2::Tilemap m_collisionMap;
        Tweny2::Camera m_camera;
        PlaytestPlayer m_player;
        SDL_Point m_canvasSize{};
        float m_zoom = 1.0f;
    };
}
