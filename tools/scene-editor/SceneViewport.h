#pragma once

#include <SDL2/SDL.h>
#include <optional>

namespace Tweny2SceneEditor {
    class SceneViewport {
    public:
        void reset();
        SDL_FPoint offset() const { return m_offset; }
        float zoom() const { return m_zoom; }

        SDL_FPoint screenPosition(SDL_FPoint world, SDL_Rect canvas) const;
        std::optional<SDL_FPoint> worldPosition(SDL_Point screen, SDL_Rect canvas) const;
        bool zoomAt(SDL_Point pointer, float wheelSteps, SDL_Rect canvas);
        void pan(float screenX, float screenY);
        bool frame(SDL_FRect worldBounds, SDL_Rect canvas);
        bool center(SDL_FPoint world, SDL_Rect canvas);

    private:
        bool centerView(double worldX, double worldY, SDL_Rect canvas, float zoom);

        SDL_FPoint m_offset{-32.0f, -32.0f};
        float m_zoom = 1.0f;
    };
}
