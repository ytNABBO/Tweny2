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
}
