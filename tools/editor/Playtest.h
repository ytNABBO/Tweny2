#pragma once

#include <SDL2/SDL.h>
#include <string>
#include <vector>

#include "graphics/Camera.h"
#include "graphics/Tilemap.h"
#include "physics/Collision.h"

namespace Tweny2Editor {
    class Playtest {
    public:
        bool start(const Tweny2::TilemapData& map, int tileSize, const std::vector<int>& solidTiles,
                   SDL_Point preferredTile, SDL_Rect viewport, std::string& error,
                   const std::vector<Tweny2::TilemapLayer>& layers = {});
        void setViewport(SDL_Rect viewport);
        void step(float moveX, float moveY, float deltaTime);

        SDL_FRect body() const;
        float zoom() const { return m_zoom; }
        float panX() const;
        float panY() const;

    private:
        void snapCamera();

        Tweny2::Tilemap m_collisionMap;
        Tweny2::Camera m_camera;
        Tweny2::AABB m_body;
        int m_tileSize = 0;
        SDL_Point m_canvasSize{};
        float m_zoom = 1.0f;
    };
}
