#pragma once

#include "Tilemap.h"
#include "core/Node2D.h"

namespace Tweny2 {
    class Tilemap2D : public Node2D {
    public:
        explicit Tilemap2D(Tilemap tilemap = {});

        // Tilemap data, dimensions, and collision queries use node-local coordinates.
        Tilemap& tilemap() { return m_tilemap; }
        const Tilemap& tilemap() const { return m_tilemap; }

        // Return the named tile's center in scene world coordinates.
        std::optional<SDL_FPoint> markerPosition(std::string_view name) const;

    protected:
        void onDraw(SDL_Renderer* renderer, const Transform2D& transform) const override;
        std::optional<SDL_FRect> localBounds() const override;
        bool hitTestLocal(SDL_FPoint point) const override { return m_tilemap.hasDrawableTileAt(point); }

    private:
        Tilemap m_tilemap;
    };
}
