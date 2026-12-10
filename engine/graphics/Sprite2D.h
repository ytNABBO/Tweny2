#pragma once

#include <optional>
#include "core/Node2D.h"

namespace Tweny2 {
    class Texture;

    class Sprite2D : public Node2D {
    public:
        // The texture must outlive the sprite while assigned.
        explicit Sprite2D(Texture* texture = nullptr) : m_texture(texture) {}
        void setTexture(Texture* texture) { m_texture = texture; }

        // A region selects part of the texture. An empty optional uses the whole texture.
        void setRegion(std::optional<SDL_Rect> region) { m_region = region; }

        // The origin is the pivot in pixels from the top left of the selected image.
        void setOrigin(SDL_FPoint origin) { m_origin = origin; }

    protected:
        void onDraw(SDL_Renderer* renderer, const Transform2D& screenTransform) const override;

    private:
        Texture* m_texture;
        std::optional<SDL_Rect> m_region;
        SDL_FPoint m_origin{0.0f, 0.0f};
    };
}
