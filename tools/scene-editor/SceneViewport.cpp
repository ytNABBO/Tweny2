#include "SceneViewport.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Tweny2SceneEditor {
    namespace {
        constexpr double MIN_ZOOM = 0.125;
        constexpr double MAX_ZOOM = 8.0;
        constexpr double ZOOM_PER_STEP = 1.25;
        constexpr double FRAME_PADDING = 36.0;
        constexpr double MIN_GRID_LINE_SPACING = 8.0;

        bool visibleCanvas(SDL_Rect canvas) {
            return canvas.w > 0 && canvas.h > 0;
        }

        bool storePoint(double x, double y, SDL_FPoint& point) {
            constexpr double limit = std::numeric_limits<float>::max();
            if (!(std::abs(x) <= limit && std::abs(y) <= limit)) {
                return false;
            }
            point = {static_cast<float>(x), static_cast<float>(y)};
            return true;
        }

        double framedExtent(int pixels) {
            return pixels - 2 * std::min(FRAME_PADDING, pixels * 0.25);
        }
    }

    std::optional<SDL_FPoint> snapGridDelta(SDL_FPoint origin, SDL_FPoint worldDelta, int spacing) {
        if (spacing <= 0 || !std::isfinite(origin.x) || !std::isfinite(origin.y)) {
            return std::nullopt;
        }
        if (worldDelta.x == 0.0f && worldDelta.y == 0.0f) {
            return worldDelta;
        }

        const auto snap = [spacing](double start, double delta) {
            return std::round((start + delta) / spacing) * spacing - start;
        };
        SDL_FPoint snapped;
        if (storePoint(snap(origin.x, worldDelta.x), snap(origin.y, worldDelta.y), snapped)) {
            return snapped;
        }
        return std::nullopt;
    }

    void SceneViewport::reset() {
        *this = {};
    }

    SDL_FPoint SceneViewport::screenPosition(SDL_FPoint world, SDL_Rect canvas) const {
        constexpr float invalid = std::numeric_limits<float>::quiet_NaN();
        SDL_FPoint result{invalid, invalid};
        if (visibleCanvas(canvas)) {
            storePoint(canvas.x + (static_cast<double>(world.x) - m_offset.x) * m_zoom,
                       canvas.y + (static_cast<double>(world.y) - m_offset.y) * m_zoom, result);
        }
        return result;
    }

    std::optional<SDL_FPoint> SceneViewport::worldPosition(SDL_Point screen, SDL_Rect canvas) const {
        SDL_FPoint world;
        if (SDL_PointInRect(&screen, &canvas) &&
            storePoint(m_offset.x + (static_cast<double>(screen.x) - canvas.x) / m_zoom,
                       m_offset.y + (static_cast<double>(screen.y) - canvas.y) / m_zoom, world)) {
            return world;
        }
        return std::nullopt;
    }

    std::optional<SceneGridLines> SceneViewport::gridLines(int spacing) const {
        if (spacing <= 0) {
            return std::nullopt;
        }
        double worldStep = spacing;
        while (worldStep * m_zoom < MIN_GRID_LINE_SPACING) {
            worldStep *= 2.0;
        }

        // Measure from the viewport offset to the next grid line on each axis.
        const auto firstLine = [worldStep, this](double offset) {
            const double remainder = std::fmod(-offset, worldStep);
            return (remainder < 0.0 ? remainder + worldStep : remainder) * m_zoom;
        };
        return SceneGridLines{firstLine(m_offset.x), firstLine(m_offset.y), worldStep * m_zoom};
    }

    bool SceneViewport::zoomAt(SDL_Point pointer, float wheelSteps, SDL_Rect canvas) {
        const double x = static_cast<double>(pointer.x) - canvas.x;
        const double y = static_cast<double>(pointer.y) - canvas.y;
        if (x < 0 || y < 0 || x >= canvas.w || y >= canvas.h || !std::isfinite(wheelSteps)) {
            return false;
        }

        // More than 32 steps in either direction would already reach the zoom limit.
        const double factor = std::pow(ZOOM_PER_STEP, std::clamp(wheelSteps, -32.0f, 32.0f));
        const float zoom = static_cast<float>(std::clamp(m_zoom * factor, MIN_ZOOM, MAX_ZOOM));
        if (zoom == m_zoom) {
            return false;
        }

        const double adjustment = 1.0 / m_zoom - 1.0 / zoom;
        if (!storePoint(m_offset.x + x * adjustment, m_offset.y + y * adjustment, m_offset)) {
            return false;
        }
        m_zoom = zoom;
        return true;
    }

    void SceneViewport::pan(float screenX, float screenY) {
        storePoint(m_offset.x - static_cast<double>(screenX) / m_zoom,
                   m_offset.y - static_cast<double>(screenY) / m_zoom, m_offset);
    }

    bool SceneViewport::frame(SDL_FRect worldBounds, SDL_Rect canvas) {
        if (!visibleCanvas(canvas) || !std::isfinite(worldBounds.w) || !std::isfinite(worldBounds.h) ||
            worldBounds.w <= 0.0f || worldBounds.h <= 0.0f) {
            return false;
        }
        const double fit = std::min(framedExtent(canvas.w) / worldBounds.w, framedExtent(canvas.h) / worldBounds.h);
        const float zoom = static_cast<float>(std::clamp(fit, MIN_ZOOM, MAX_ZOOM));
        return centerView(worldBounds.x + worldBounds.w * 0.5, worldBounds.y + worldBounds.h * 0.5, canvas, zoom);
    }

    bool SceneViewport::center(SDL_FPoint world, SDL_Rect canvas) {
        return centerView(world.x, world.y, canvas, m_zoom);
    }

    bool SceneViewport::centerView(double worldX, double worldY, SDL_Rect canvas, float zoom) {
        if (!visibleCanvas(canvas) ||
            !storePoint(worldX - canvas.w * 0.5 / zoom, worldY - canvas.h * 0.5 / zoom, m_offset)) {
            return false;
        }
        m_zoom = zoom;
        return true;
    }
}
