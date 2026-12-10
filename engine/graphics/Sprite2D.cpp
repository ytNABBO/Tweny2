#include "Sprite2D.h"
#include "Texture.h"
#include <cmath>

namespace Tweny2 {
    void Sprite2D::onDraw(SDL_Renderer* renderer, const Transform2D& transform) const {
        if (!renderer || !m_texture || !m_texture->isValid()) {
            return;
        }

        const int width = m_texture->getWidth();
        const int height = m_texture->getHeight();
        const SDL_Rect source = m_region.value_or(SDL_Rect{0, 0, width, height});
        if (source.x < 0 || source.y < 0 || source.w <= 0 || source.h <= 0 ||
            source.x > width - source.w || source.y > height - source.h) {
            return;
        }

        const float scale = std::abs(transform.scale);
        const SDL_FPoint pivot{m_origin.x * scale, m_origin.y * scale};
        const SDL_FRect destination{transform.position.x - pivot.x, transform.position.y - pivot.y,
                                    source.w * scale, source.h * scale};
        if (destination.w <= 0.0f || destination.h <= 0.0f ||
            !std::isfinite(destination.x) || !std::isfinite(destination.y) ||
            !std::isfinite(destination.w) || !std::isfinite(destination.h) ||
            !std::isfinite(transform.rotation)) {
            return;
        }

        double rotation = std::fmod(static_cast<double>(transform.rotation), 360.0);
        if (transform.scale < 0.0f) {
            // A negative uniform scale flips both axes, which is a half turn in 2D.
            rotation += 180.0;
        }
        SDL_RenderCopyExF(renderer, m_texture->getSDLTexture(), &source, &destination, rotation, &pivot, SDL_FLIP_NONE);
    }
}
