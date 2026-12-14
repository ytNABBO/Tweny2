#include "Tilemap2D.h"

namespace Tweny2 {
    Tilemap2D::Tilemap2D(Tilemap tilemap) : m_tilemap(std::move(tilemap)) {}

    std::optional<SDL_FPoint> Tilemap2D::markerPosition(std::string_view name) const {
        const auto local = m_tilemap.markerPosition(name);
        if (!local) {
            return std::nullopt;
        }
        return worldTransform().transformPoint(*local);
    }

    void Tilemap2D::onDraw(SDL_Renderer* renderer, const Transform2D& transform) const {
        m_tilemap.drawTransformed(renderer, transform);
    }

    std::optional<SDL_FRect> Tilemap2D::localBounds() const {
        const int width = m_tilemap.getWidthPixels();
        const int height = m_tilemap.getHeightPixels();
        if (width <= 0 || height <= 0) {
            return std::nullopt;
        }
        return SDL_FRect{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)};
    }
}
