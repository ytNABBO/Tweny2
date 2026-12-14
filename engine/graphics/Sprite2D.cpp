#include "Sprite2D.h"
#include "Texture.h"
#include <cmath>

namespace Tweny2 {
    void Sprite2D::setTexture(Texture* texture) {
        if (texture != m_texture) {
            m_texture = texture;
            clearAnimation();
        }
    }

    void Sprite2D::setRegion(std::optional<SDL_Rect> region) {
        m_region = region;
        clearAnimation();
    }

    bool Sprite2D::setAnimation(SpriteAnimationData data) {
        if (!m_texture || !m_texture->isValid() || !m_region || data.frameCount < 2 ||
            !std::isfinite(data.secondsPerFrame) || data.secondsPerFrame <= 0.0f) {
            return false;
        }
        const auto& region = *m_region;
        const int width = m_texture->getWidth();
        const int height = m_texture->getHeight();
        if (region.x < 0 || region.y < 0 || region.w <= 0 || region.h <= 0 ||
            region.x >= width || region.y > height - region.h || data.frameCount > (width - region.x) / region.w) {
            return false;
        }
        m_animation.setup(m_texture, data.frameCount, data.secondsPerFrame);
        m_animation.setPaused(false);
        return true;
    }

    std::optional<SDL_Rect> Sprite2D::frameSource() const {
        if (!m_texture || !m_texture->isValid()) {
            return std::nullopt;
        }

        const int width = m_texture->getWidth();
        const int height = m_texture->getHeight();
        SDL_Rect source = m_region.value_or(SDL_Rect{0, 0, width, height});
        source.x += m_animation.currentFrame() * source.w;
        if (source.x < 0 || source.y < 0 || source.w <= 0 || source.h <= 0 ||
            source.x > width - source.w || source.y > height - source.h) {
            return std::nullopt;
        }
        return source;
    }

    std::optional<SDL_FRect> Sprite2D::localBounds() const {
        const auto source = frameSource();
        if (!source) {
            return std::nullopt;
        }
        return SDL_FRect{-m_origin.x, -m_origin.y, static_cast<float>(source->w), static_cast<float>(source->h)};
    }

    void Sprite2D::onDraw(SDL_Renderer* renderer, const Transform2D& transform) const {
        const auto source = frameSource();
        if (!renderer || !source) {
            return;
        }

        const float scale = std::abs(transform.scale);
        const SDL_FPoint pivot{m_origin.x * scale, m_origin.y * scale};
        const SDL_FRect destination{transform.position.x - pivot.x, transform.position.y - pivot.y,
                                    source->w * scale, source->h * scale};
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
        SDL_RenderCopyExF(renderer, m_texture->getSDLTexture(), &*source, &destination, rotation, &pivot, SDL_FLIP_NONE);
    }
}
