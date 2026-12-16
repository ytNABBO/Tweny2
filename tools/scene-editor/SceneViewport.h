#pragma once

#include <SDL2/SDL.h>
#include <optional>

namespace Tweny2SceneEditor {
    inline constexpr int SCENE_ROTATION_RADIUS = 44;
    inline constexpr int SCENE_SCALE_HANDLE_RADIUS = 6;

    bool sceneRotationHit(SDL_FPoint pivot, SDL_Point pointer, SDL_Rect canvas);
    std::optional<SDL_FPoint> sceneScaleHandle(SDL_FPoint pivot, SDL_Rect canvas);
    bool sceneScaleHit(SDL_FPoint handle, SDL_Point pointer);

    class SceneRotationDrag {
    public:
        SceneRotationDrag(SDL_FPoint pivot, SDL_Point pointer, float initialRotation);
        void move(SDL_Point pointer);
        std::optional<float> rotation(bool snap) const;

    private:
        SDL_FPoint m_pivot;
        float m_initialRotation;
        std::optional<double> m_previousAngle;
        double m_delta = 0.0;
    };

    class SceneScaleDrag {
    public:
        SceneScaleDrag(SDL_FPoint pivot, SDL_FPoint handle, SDL_Point pointer, float initialScale);
        void move(SDL_Point pointer);
        std::optional<float> scale(bool snap) const;

    private:
        int m_startX;
        int m_pointerX;
        float m_initialScale;
        double m_direction = 0.0;
    };

    struct SceneGridLines {
        double firstX;
        double firstY;
        double step;
    };

    // Snap the moved origin and return the displacement in world coordinates.
    std::optional<SDL_FPoint> snapGridDelta(SDL_FPoint origin, SDL_FPoint worldDelta, int spacing);

    class SceneViewport {
    public:
        void reset();
        SDL_FPoint offset() const { return m_offset; }
        float zoom() const { return m_zoom; }

        SDL_FPoint screenPosition(SDL_FPoint world, SDL_Rect canvas) const;
        std::optional<SDL_FPoint> worldPosition(SDL_Point screen, SDL_Rect canvas) const;
        // The first visible grid lines and their spacing in viewport pixels.
        std::optional<SceneGridLines> gridLines(int spacing) const;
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
