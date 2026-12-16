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
        constexpr double ROTATION_HIT_TOLERANCE = 7.0;
        constexpr double ROTATION_DEAD_ZONE = 8.0;
        constexpr double ROTATION_SNAP_STEP = 15.0;
        constexpr double DEGREES_PER_RADIAN = 57.29577951308232;
        constexpr double SCALE_HANDLE_DISTANCE = 44.0;
        constexpr double SCALE_HIT_TOLERANCE = 2.0;
        constexpr double SCALE_SNAP_STEP = 0.1;

        bool visibleCanvas(SDL_Rect canvas) {
            return canvas.w > 0 && canvas.h > 0;
        }

        bool containsCanvasPoint(SDL_Rect canvas, double x, double y, int inset = 0) {
            x -= canvas.x;
            y -= canvas.y;
            return x >= inset && x < static_cast<double>(canvas.w) - inset &&
                   y >= inset && y < static_cast<double>(canvas.h) - inset;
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

        std::optional<double> pointerAngle(SDL_FPoint pivot, SDL_Point pointer) {
            const double x = static_cast<double>(pointer.x) - pivot.x;
            const double y = static_cast<double>(pointer.y) - pivot.y;
            if (!std::isfinite(x) || !std::isfinite(y) ||
                x * x + y * y < ROTATION_DEAD_ZONE * ROTATION_DEAD_ZONE) {
                return std::nullopt;
            }
            return std::atan2(y, x) * DEGREES_PER_RADIAN;
        }
    }

    bool sceneRotationHit(SDL_FPoint pivot, SDL_Point pointer, SDL_Rect canvas) {
        if (!containsCanvasPoint(canvas, pivot.x, pivot.y) || !containsCanvasPoint(canvas, pointer.x, pointer.y)) {
            return false;
        }
        const double radius = std::hypot(static_cast<double>(pointer.x) - pivot.x,
                                         static_cast<double>(pointer.y) - pivot.y);
        return std::abs(radius - SCENE_ROTATION_RADIUS) <= ROTATION_HIT_TOLERANCE;
    }

    SceneRotationDrag::SceneRotationDrag(SDL_FPoint pivot, SDL_Point pointer, float initialRotation)
        : m_pivot(pivot), m_initialRotation(initialRotation), m_previousAngle(pointerAngle(pivot, pointer)) {}

    void SceneRotationDrag::move(SDL_Point pointer) {
        const auto angle = pointerAngle(m_pivot, pointer);
        if (angle && m_previousAngle) {
            // Unwrap each pointer step so crossing the branch cut does not reverse the gesture.
            m_delta += std::remainder(*angle - *m_previousAngle, 360.0);
        }
        m_previousAngle = angle;
    }

    std::optional<float> SceneRotationDrag::rotation(bool snap) const {
        const double delta = snap ? std::round(m_delta / ROTATION_SNAP_STEP) * ROTATION_SNAP_STEP : m_delta;
        const double result = static_cast<double>(m_initialRotation) + delta;
        if (!(std::abs(result) <= std::numeric_limits<float>::max())) {
            return std::nullopt;
        }
        return delta == 0.0 ? m_initialRotation : static_cast<float>(result);
    }

    std::optional<SDL_FPoint> sceneScaleHandle(SDL_FPoint pivot, SDL_Rect canvas) {
        if (!containsCanvasPoint(canvas, pivot.x, pivot.y)) {
            return std::nullopt;
        }

        constexpr int inset = SCENE_SCALE_HANDLE_RADIUS + 1;
        for (const double offset : {SCALE_HANDLE_DISTANCE, -SCALE_HANDLE_DISTANCE}) {
            const SDL_FPoint handle{static_cast<float>(pivot.x + offset), pivot.y};
            if (containsCanvasPoint(canvas, std::round(handle.x), std::round(handle.y), inset)) {
                return handle;
            }
        }
        return std::nullopt;
    }

    bool sceneScaleHit(SDL_FPoint handle, SDL_Point pointer) {
        constexpr double reach = SCENE_SCALE_HANDLE_RADIUS + SCALE_HIT_TOLERANCE;
        return std::abs(static_cast<double>(pointer.x) - std::round(handle.x)) <= reach &&
               std::abs(static_cast<double>(pointer.y) - std::round(handle.y)) <= reach;
    }

    SceneScaleDrag::SceneScaleDrag(SDL_FPoint pivot, SDL_FPoint handle, SDL_Point pointer, float initialScale)
        : m_startX(pointer.x), m_pointerX(pointer.x), m_initialScale(initialScale) {
        const double offset = static_cast<double>(handle.x) - pivot.x;
        if (std::isfinite(offset) && offset != 0.0 && std::isfinite(pivot.y) && std::isfinite(handle.y)) {
            m_direction = std::copysign(1.0, offset);
        }
    }

    void SceneScaleDrag::move(SDL_Point pointer) {
        m_pointerX = pointer.x;
    }

    std::optional<float> SceneScaleDrag::scale(bool snap) const {
        if (!std::isfinite(m_initialScale) || m_direction == 0.0) {
            return std::nullopt;
        }

        const double initialMagnitude = std::abs(static_cast<double>(m_initialScale));
        const double fraction = (static_cast<double>(m_pointerX) - m_startX) * m_direction / SCALE_HANDLE_DISTANCE;
        const double delta = fraction * (initialMagnitude == 0.0 ? 1.0 : initialMagnitude);
        // Reaching the pivot clamps to zero even if a snapped step would leave a little scale.
        const double snappedDelta = snap ? std::round(delta / SCALE_SNAP_STEP) * SCALE_SNAP_STEP : delta;
        const double magnitude = initialMagnitude + delta <= 0.0
            ? 0.0 : std::max(0.0, initialMagnitude + snappedDelta);
        if (!(magnitude <= std::numeric_limits<float>::max())) {
            return std::nullopt;
        }
        return std::copysign(static_cast<float>(magnitude), m_initialScale);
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
